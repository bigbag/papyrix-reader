#include "JpegToBmpConverter.h"

#include <Logging.h>
#include <RuntimeState.h>

#define TAG "JPEG"
#include <SdFat.h>
#include <esp_heap_caps.h>
#include <picojpeg.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

#include "BitmapHelpers.h"

// Context structure for picojpeg callback
struct JpegReadContext {
  FsFile& file;
  uint8_t buffer[512];
  size_t bufferPos;
  size_t bufferFilled;
  const std::function<bool()>* shouldAbort;
  bool aborted;
  bool readFailed;
};

// ============================================================================
// IMAGE PROCESSING OPTIONS - Toggle these to test different configurations
// ============================================================================
constexpr bool USE_8BIT_OUTPUT = false;  // true: 8-bit grayscale (no quantization), false: 2-bit (4 levels)
// Dithering method selection (only one should be true, or all false for simple quantization):
constexpr bool USE_ATKINSON = true;          // Atkinson dithering (cleaner than F-S, less error diffusion)
constexpr bool USE_FLOYD_STEINBERG = false;  // Floyd-Steinberg error diffusion (can cause "worm" artifacts)
constexpr bool USE_NOISE_DITHERING = false;  // Hash-based noise dithering (good for downsampling)
// Pre-resize to target display size (CRITICAL: avoids dithering artifacts from post-downsampling)
constexpr bool USE_PRESCALE = true;     // true: scale image to target size before dithering
constexpr int TARGET_MAX_WIDTH = 450;   // Max width for cover images (0.6 aspect ratio to avoid scaling artifacts)
constexpr int TARGET_MAX_HEIGHT = 750;  // Max height for cover images (0.6 aspect ratio to avoid scaling artifacts)
// ============================================================================

inline void write16(Print& out, const uint16_t value) {
  out.write(value & 0xFF);
  out.write((value >> 8) & 0xFF);
}

inline void write32(Print& out, const uint32_t value) {
  out.write(value & 0xFF);
  out.write((value >> 8) & 0xFF);
  out.write((value >> 16) & 0xFF);
  out.write((value >> 24) & 0xFF);
}

inline void write32Signed(Print& out, const int32_t value) {
  out.write(value & 0xFF);
  out.write((value >> 8) & 0xFF);
  out.write((value >> 16) & 0xFF);
  out.write((value >> 24) & 0xFF);
}

// Helper function: Write BMP header with 8-bit grayscale (256 levels)
void writeBmpHeader8bit(Print& bmpOut, const int width, const int height) {
  // Calculate row padding (each row must be multiple of 4 bytes)
  const int bytesPerRow = (width + 3) / 4 * 4;  // 8 bits per pixel, padded
  const int imageSize = bytesPerRow * height;
  const uint32_t paletteSize = 256 * 4;  // 256 colors * 4 bytes (BGRA)
  const uint32_t fileSize = 14 + 40 + paletteSize + imageSize;

  // BMP File Header (14 bytes)
  bmpOut.write('B');
  bmpOut.write('M');
  write32(bmpOut, fileSize);
  write32(bmpOut, 0);                      // Reserved
  write32(bmpOut, 14 + 40 + paletteSize);  // Offset to pixel data

  // DIB Header (BITMAPINFOHEADER - 40 bytes)
  write32(bmpOut, 40);
  write32Signed(bmpOut, width);
  write32Signed(bmpOut, -height);  // Negative height = top-down bitmap
  write16(bmpOut, 1);              // Color planes
  write16(bmpOut, 8);              // Bits per pixel (8 bits)
  write32(bmpOut, 0);              // BI_RGB (no compression)
  write32(bmpOut, imageSize);
  write32(bmpOut, 2835);  // xPixelsPerMeter (72 DPI)
  write32(bmpOut, 2835);  // yPixelsPerMeter (72 DPI)
  write32(bmpOut, 256);   // colorsUsed
  write32(bmpOut, 256);   // colorsImportant

  // Color Palette (256 grayscale entries x 4 bytes = 1024 bytes)
  for (int i = 0; i < 256; i++) {
    bmpOut.write(static_cast<uint8_t>(i));  // Blue
    bmpOut.write(static_cast<uint8_t>(i));  // Green
    bmpOut.write(static_cast<uint8_t>(i));  // Red
    bmpOut.write(static_cast<uint8_t>(0));  // Reserved
  }
}

// JPEG SOF markers - detect unsupported encoding types
// SOF0 (0xC0) = Baseline DCT (supported)
// SOF1 (0xC1) = Extended sequential DCT (supported)
// SOF2 (0xC2) = Progressive DCT (NOT supported)
// SOF9 (0xC9) = Extended sequential DCT, arithmetic (NOT supported)
// SOF10 (0xCA) = Progressive DCT, arithmetic (NOT supported)
static bool isUnsupportedJpeg(FsFile& file, const std::function<bool()>& shouldAbort, bool& aborted, bool& ioFailure) {
  const uint64_t originalPos = file.position();
  bool isProgressive = false;
  aborted = false;
  ioFailure = false;
  auto readBytes = [&](uint8_t* buf, size_t count) {
    const auto position = file.position();
    if (position > file.size() || count > file.size() - position) return false;
    if (file.read(buf, count) == static_cast<int>(count)) return true;
    ioFailure = true;
    return false;
  };
  if (!file.seek(0)) ioFailure = true;

  uint8_t buf[2];
  // Scan for SOF marker
  while (!ioFailure && readBytes(buf, 1)) {
    if (shouldAbort && shouldAbort()) {
      aborted = true;
      break;
    }
    if (buf[0] != 0xFF) continue;

    if (!readBytes(buf, 1)) break;

    // Skip padding FFs
    while (buf[0] == 0xFF && readBytes(buf, 1)) {
    }
    if (buf[0] == 0xFF) break;

    const uint8_t marker = buf[0];

    // Check for unsupported SOF markers (progressive or arithmetic coding)
    if (marker == 0xC2 || marker == 0xC9 || marker == 0xCA) {
      isProgressive = true;
      break;
    }

    // Baseline/extended sequential DCT - supported
    if (marker == 0xC0 || marker == 0xC1) {
      isProgressive = false;
      break;
    }

    // Skip variable-length segments (not SOF, SOS, or standalone markers)
    if (marker != 0xD8 && marker != 0xD9 && marker != 0x01 && !(marker >= 0xD0 && marker <= 0xD7)) {
      if (!readBytes(buf, 2)) break;
      const uint16_t len = (buf[0] << 8) | buf[1];
      const auto position = file.position();
      if (len < 2 || position > file.size() || len - 2 > file.size() - position) break;
      if (!file.seek(position + len - 2)) {
        ioFailure = true;
        break;
      }
    }
  }

  if (!file.seek(originalPos)) ioFailure = true;
  return isProgressive;
}

// Callback function for picojpeg to read JPEG data
unsigned char JpegToBmpConverter::jpegReadCallback(unsigned char* pBuf, const unsigned char buf_size,
                                                   unsigned char* pBytes_actually_read, void* pCallback_data) {
  auto* context = static_cast<JpegReadContext*>(pCallback_data);

  *pBytes_actually_read = 0;
  if (!context || !context->file || context->aborted || context->readFailed) {
    return PJPG_STREAM_READ_ERROR;
  }
  if (context->shouldAbort && *context->shouldAbort && (*context->shouldAbort)()) {
    context->aborted = true;
    return PJPG_STREAM_READ_ERROR;
  }

  // Check if we need to refill our context buffer
  if (context->bufferPos >= context->bufferFilled) {
    const int bytesRead = context->file.read(context->buffer, sizeof(context->buffer));
    context->bufferFilled = bytesRead > 0 ? static_cast<size_t>(bytesRead) : 0;
    context->bufferPos = 0;

    if (context->bufferFilled == 0) {
      context->readFailed = bytesRead < 0;
      return context->readFailed ? PJPG_STREAM_READ_ERROR : 0;
    }
  }

  // Copy available bytes to picojpeg's buffer
  const size_t available = context->bufferFilled - context->bufferPos;
  const size_t toRead = available < buf_size ? available : buf_size;

  memcpy(pBuf, context->buffer + context->bufferPos, toRead);
  context->bufferPos += toRead;
  *pBytes_actually_read = static_cast<unsigned char>(toRead);

  return 0;  // Success
}

// Internal implementation with configurable target size and bit depth
bool JpegToBmpConverter::jpegFileToBmpStreamInternal(FsFile& jpegFile, Print& bmpOut, int targetWidth, int targetHeight,
                                                     bool oneBit, bool requireDithering,
                                                     const std::function<bool()>& shouldAbort, bool* transientFailure) {
  if (transientFailure) *transientFailure = false;
  LOG_INF(TAG, "Converting JPEG to %s BMP (target: %dx%d)", oneBit ? "1-bit" : "2-bit", targetWidth, targetHeight);

  // Check for unsupported JPEG encoding (progressive or arithmetic) before attempting decode
  bool scanAborted = false;
  bool scanIoFailure = false;
  const bool unsupported = isUnsupportedJpeg(jpegFile, shouldAbort, scanAborted, scanIoFailure);
  if (scanIoFailure) {
    if (transientFailure) *transientFailure = true;
    return false;
  }
  if (unsupported) {
    LOG_ERR(TAG, "Unsupported JPEG encoding (progressive or arithmetic), skipping");
    return false;
  }
  if (scanAborted) return false;

  // Setup context for picojpeg callback
  JpegReadContext context = {
      .file = jpegFile,
      .bufferPos = 0,
      .bufferFilled = 0,
      .shouldAbort = &shouldAbort,
      .aborted = false,
      .readFailed = false,
  };

  RuntimeState<pjpeg_decoder_t> decoder;
  if (!decoder.create()) {
    if (transientFailure) *transientFailure = true;
    return false;
  }

  // Initialize picojpeg decoder
  pjpeg_image_info_t imageInfo;
  const unsigned char status =
      pjpeg_decode_init(decoder.get(), &imageInfo, jpegReadCallback, &context, PJPG_GRAYSCALE_ONLY);
  if (context.aborted) return false;
  if (status != 0) {
    LOG_ERR(TAG, "JPEG decode init failed with error code: %d", status);
    if (transientFailure && status == PJPG_STREAM_READ_ERROR) *transientFailure = true;
    return false;
  }

  LOG_INF(TAG, "JPEG dimensions: %dx%d, components: %d, MCUs: %dx%d", imageInfo.m_width, imageInfo.m_height,
          imageInfo.m_comps, imageInfo.m_MCUSPerRow, imageInfo.m_MCUSPerCol);

  // Safety limits to prevent memory issues on ESP32
  constexpr int MAX_IMAGE_WIDTH = 2048;
  constexpr int MAX_IMAGE_HEIGHT = 3072;
  constexpr int MAX_MCU_ROW_BYTES = 65536;

  if (imageInfo.m_width > MAX_IMAGE_WIDTH || imageInfo.m_height > MAX_IMAGE_HEIGHT) {
    LOG_ERR(TAG, "Image too large (%dx%d), max supported: %dx%d", imageInfo.m_width, imageInfo.m_height,
            MAX_IMAGE_WIDTH, MAX_IMAGE_HEIGHT);
    return false;
  }

  // Calculate output dimensions (pre-scale to fit display exactly)
  int outWidth = imageInfo.m_width;
  int outHeight = imageInfo.m_height;
  // Use fixed-point scaling (16.16) for sub-pixel accuracy
  uint32_t scaleX_fp = 65536;  // 1.0 in 16.16 fixed point
  uint32_t scaleY_fp = 65536;
  bool needsScaling = false;

  if (targetWidth > 0 && targetHeight > 0 && (imageInfo.m_width > targetWidth || imageInfo.m_height > targetHeight)) {
    const float scaleToFitWidth = static_cast<float>(targetWidth) / imageInfo.m_width;
    const float scaleToFitHeight = static_cast<float>(targetHeight) / imageInfo.m_height;
    const float scale = std::min(scaleToFitWidth, scaleToFitHeight);

    outWidth = static_cast<int>(imageInfo.m_width * scale);
    outHeight = static_cast<int>(imageInfo.m_height * scale);

    if (outWidth < 1) outWidth = 1;
    if (outHeight < 1) outHeight = 1;

    scaleX_fp = (static_cast<uint32_t>(imageInfo.m_width) << 16) / outWidth;
    scaleY_fp = (static_cast<uint32_t>(imageInfo.m_height) << 16) / outHeight;
    needsScaling = true;

    LOG_INF(TAG, "Scaling %dx%d -> %dx%d (target %dx%d)", imageInfo.m_width, imageInfo.m_height, outWidth, outHeight,
            targetWidth, targetHeight);
  }

  // Write BMP header with output dimensions
  int bytesPerRow;
  if (USE_8BIT_OUTPUT && !oneBit) {
    writeBmpHeader8bit(bmpOut, outWidth, outHeight);
    bytesPerRow = (outWidth + 3) / 4 * 4;
  } else if (oneBit) {
    if (!write1BitBmpHeader(bmpOut, outWidth, outHeight)) {
      if (transientFailure) *transientFailure = true;
      return false;
    }
    bytesPerRow = (outWidth + 31) / 32 * 4;  // 1 bit per pixel
  } else {
    if (!write2BitBmpHeader(bmpOut, outWidth, outHeight)) {
      if (transientFailure) *transientFailure = true;
      return false;
    }
    bytesPerRow = (outWidth * 2 + 31) / 32 * 4;
  }

  // Allocate row buffer
  std::unique_ptr<uint8_t, decltype(&free)> rowBufferOwner(static_cast<uint8_t*>(malloc(bytesPerRow)), &free);
  auto* rowBuffer = rowBufferOwner.get();
  if (!rowBuffer) {
    LOG_ERR(TAG, "Failed to allocate row buffer");
    if (transientFailure) *transientFailure = true;
    return false;
  }

  // Allocate a buffer for one MCU row worth of grayscale pixels
  // This is the minimal memory needed for streaming conversion
  const int mcuPixelHeight = imageInfo.m_MCUHeight;
  const int mcuRowPixels = imageInfo.m_width * mcuPixelHeight;

  // Validate MCU row buffer size before allocation
  if (mcuRowPixels > MAX_MCU_ROW_BYTES) {
    LOG_ERR(TAG, "MCU row buffer too large (%d bytes), max: %d", mcuRowPixels, MAX_MCU_ROW_BYTES);
    return false;
  }

  const size_t totalWorkingSet = mcuRowPixels + (needsScaling ? outWidth * 8 : 0) + 2048;
  constexpr size_t HEAP_RESERVE = 20 * 1024;
  const size_t availableHeap = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (totalWorkingSet + HEAP_RESERVE > availableHeap) {
    LOG_ERR(TAG, "Insufficient heap for JPEG decode: need %zu + %zuK reserve, have %zu", totalWorkingSet,
            HEAP_RESERVE / 1024, availableHeap);
    if (transientFailure) *transientFailure = true;
    return false;
  }

  std::unique_ptr<uint8_t, decltype(&free)> mcuRowBufferOwner(static_cast<uint8_t*>(malloc(mcuRowPixels)), &free);
  auto* mcuRowBuffer = mcuRowBufferOwner.get();
  if (!mcuRowBuffer) {
    LOG_ERR(TAG, "Failed to allocate MCU row buffer (%d bytes)", mcuRowPixels);
    if (transientFailure) *transientFailure = true;
    return false;
  }

  std::unique_ptr<AtkinsonDitherer> atkinsonOwner;
  std::unique_ptr<FloydSteinbergDitherer> fsOwner;
  std::unique_ptr<Atkinson1BitDitherer> atkinson1BitOwner;
  AtkinsonDitherer* atkinsonDitherer = nullptr;
  FloydSteinbergDitherer* fsDitherer = nullptr;
  Atkinson1BitDitherer* atkinson1BitDitherer = nullptr;

  if (oneBit) {
    atkinson1BitOwner.reset(new (std::nothrow) Atkinson1BitDitherer(outWidth));
    atkinson1BitDitherer = atkinson1BitOwner.get();
    if (atkinson1BitDitherer && !atkinson1BitDitherer->valid()) {
      atkinson1BitOwner.reset();
      atkinson1BitDitherer = nullptr;
    }
    if (requireDithering && !atkinson1BitDitherer) {
      if (transientFailure) *transientFailure = true;
      return false;
    }
  } else if (!USE_8BIT_OUTPUT) {
    if (USE_ATKINSON) {
      atkinsonOwner.reset(new (std::nothrow) AtkinsonDitherer(outWidth));
      atkinsonDitherer = atkinsonOwner.get();
      if (atkinsonDitherer && !atkinsonDitherer->valid()) {
        atkinsonOwner.reset();
        atkinsonDitherer = nullptr;
      }
    } else if (USE_FLOYD_STEINBERG) {
      fsOwner.reset(new (std::nothrow) FloydSteinbergDitherer(outWidth));
      fsDitherer = fsOwner.get();
      if (fsDitherer && !fsDitherer->valid()) {
        fsOwner.reset();
        fsDitherer = nullptr;
      }
    }
  }

  // For scaling: accumulate source rows into scaled output rows
  // We need to track which source Y maps to which output Y
  // Using fixed-point: srcY_fp = outY * scaleY_fp (gives source Y in 16.16 format)
  std::unique_ptr<uint32_t[]> rowAccumOwner;
  std::unique_ptr<uint32_t[]> rowCountOwner;
  uint32_t* rowAccum = nullptr;  // Accumulator for each output X (32-bit for larger sums)
  uint32_t* rowCount = nullptr;
  int currentOutY = 0;             // Current output row being accumulated
  uint32_t nextOutY_srcStart = 0;  // Source Y where next output row starts (16.16 fixed point)

  if (needsScaling) {
    rowAccumOwner.reset(new (std::nothrow) uint32_t[outWidth]());
    rowCountOwner.reset(new (std::nothrow) uint32_t[outWidth]());
    rowAccum = rowAccumOwner.get();
    rowCount = rowCountOwner.get();
    if (!rowAccum || !rowCount) {
      if (transientFailure) *transientFailure = true;
      return false;
    }
    nextOutY_srcStart = scaleY_fp;  // First boundary is at scaleY_fp (source Y for outY=1)
  }

  // Process MCUs row-by-row and write to BMP as we go (top-down)
  const int mcuPixelWidth = imageInfo.m_MCUWidth;

  bool writeOk = true;
  for (int mcuY = 0; mcuY < imageInfo.m_MCUSPerCol && writeOk; mcuY++) {
    if (shouldAbort && shouldAbort()) {
      LOG_INF(TAG, "Abort requested during JPEG conversion");
      return false;
    }

    // Clear the MCU row buffer
    memset(mcuRowBuffer, 0, mcuRowPixels);

    // Decode one row of MCUs
    for (int mcuX = 0; mcuX < imageInfo.m_MCUSPerRow; mcuX++) {
      const unsigned char mcuStatus = pjpeg_decode_mcu(decoder.get());
      if (context.aborted) return false;
      if (mcuStatus != 0) {
        if (mcuStatus == PJPG_NO_MORE_BLOCKS) {
          LOG_ERR(TAG, "Unexpected end of blocks at MCU (%d, %d)", mcuX, mcuY);
        } else {
          LOG_ERR(TAG, "JPEG decode MCU failed at (%d, %d) with error code: %d", mcuX, mcuY, mcuStatus);
        }
        if (transientFailure && mcuStatus == PJPG_STREAM_READ_ERROR) *transientFailure = true;
        return false;
      }

      // picojpeg stores MCU data in 8x8 blocks
      // Block layout: H2V2(16x16)=0,64,128,192 H2V1(16x8)=0,64 H1V2(8x16)=0,128
      for (int blockY = 0; blockY < mcuPixelHeight; blockY++) {
        for (int blockX = 0; blockX < mcuPixelWidth; blockX++) {
          const int pixelX = mcuX * mcuPixelWidth + blockX;
          if (pixelX >= imageInfo.m_width) continue;

          // Calculate proper block offset for picojpeg buffer
          const int blockCol = blockX / 8;
          const int blockRow = blockY / 8;
          const int localX = blockX % 8;
          const int localY = blockY % 8;
          const int blocksPerRow = mcuPixelWidth / 8;
          const int blockIndex = blockRow * blocksPerRow + blockCol;
          const int pixelOffset = blockIndex * 64 + localY * 8 + localX;

          const uint8_t gray = imageInfo.m_pMCUBufR[pixelOffset];

          mcuRowBuffer[blockY * imageInfo.m_width + pixelX] = gray;
        }
      }

      if (shouldAbort && (mcuX & 3) == 3 && shouldAbort()) {
        LOG_INF(TAG, "Abort requested during JPEG decode (MCU %d,%d)", mcuX, mcuY);
        return false;
      }
    }

    // Process source rows from this MCU row
    const int startRow = mcuY * mcuPixelHeight;
    const int endRow = (mcuY + 1) * mcuPixelHeight;

    for (int y = startRow; y < endRow && y < imageInfo.m_height && writeOk; y++) {
      const int bufferY = y - startRow;

      if (!needsScaling) {
        // No scaling - direct output (1:1 mapping)
        memset(rowBuffer, 0, bytesPerRow);

        if (USE_8BIT_OUTPUT && !oneBit) {
          for (int x = 0; x < outWidth; x++) {
            const uint8_t gray = mcuRowBuffer[bufferY * imageInfo.m_width + x];
            rowBuffer[x] = adjustPixel(gray);
          }
        } else if (oneBit) {
          // 1-bit output with Atkinson dithering for better quality
          for (int x = 0; x < outWidth; x++) {
            const uint8_t gray = mcuRowBuffer[bufferY * imageInfo.m_width + x];
            const uint8_t bit =
                atkinson1BitDitherer ? atkinson1BitDitherer->processPixel(gray, x) : quantize1bit(gray, x, y);
            // Pack 1-bit value: MSB first, 8 pixels per byte
            const int byteIndex = x / 8;
            const int bitOffset = 7 - (x % 8);
            rowBuffer[byteIndex] |= (bit << bitOffset);
          }
          if (atkinson1BitDitherer) atkinson1BitDitherer->nextRow();
        } else {
          // 2-bit output
          for (int x = 0; x < outWidth; x++) {
            const uint8_t gray = adjustPixel(mcuRowBuffer[bufferY * imageInfo.m_width + x]);
            uint8_t twoBit;
            if (atkinsonDitherer) {
              twoBit = atkinsonDitherer->processPixel(gray, x);
            } else if (fsDitherer) {
              twoBit = fsDitherer->processPixel(gray, x);
            } else {
              twoBit = quantize(gray, x, y);
            }
            const int byteIndex = (x * 2) / 8;
            const int bitOffset = 6 - ((x * 2) % 8);
            rowBuffer[byteIndex] |= (twoBit << bitOffset);
          }
          if (atkinsonDitherer)
            atkinsonDitherer->nextRow();
          else if (fsDitherer)
            fsDitherer->nextRow();
        }
        writeOk = bmpOut.write(rowBuffer, bytesPerRow) == static_cast<size_t>(bytesPerRow);
      } else {
        // Fixed-point area averaging for exact fit scaling
        // For each output pixel X, accumulate source pixels that map to it
        // srcX range for outX: [outX * scaleX_fp >> 16, (outX+1) * scaleX_fp >> 16)
        const uint8_t* srcRow = mcuRowBuffer + bufferY * imageInfo.m_width;

        for (int outX = 0; outX < outWidth; outX++) {
          // Calculate source X range for this output pixel
          const int srcXStart = (static_cast<uint32_t>(outX) * scaleX_fp) >> 16;
          const int srcXEnd = (static_cast<uint32_t>(outX + 1) * scaleX_fp) >> 16;

          // Accumulate all source pixels in this range
          int sum = 0;
          int count = 0;
          for (int srcX = srcXStart; srcX < srcXEnd && srcX < imageInfo.m_width; srcX++) {
            sum += srcRow[srcX];
            count++;
          }

          // Handle edge case: if no pixels in range, use nearest
          if (count == 0 && srcXStart < imageInfo.m_width) {
            sum = srcRow[srcXStart];
            count = 1;
          }

          rowAccum[outX] += sum;
          rowCount[outX] += count;
        }

        // Output all rows whose boundaries we've crossed (handles both up- and downscaling).
        // For upscaling, one source row may produce multiple output rows.
        const uint32_t srcY_fp = static_cast<uint32_t>(y + 1) << 16;

        while (srcY_fp >= nextOutY_srcStart && currentOutY < outHeight && writeOk) {
          memset(rowBuffer, 0, bytesPerRow);

          if (USE_8BIT_OUTPUT && !oneBit) {
            for (int x = 0; x < outWidth; x++) {
              const uint8_t gray = (rowCount[x] > 0) ? (rowAccum[x] / rowCount[x]) : 0;
              rowBuffer[x] = adjustPixel(gray);
            }
          } else if (oneBit) {
            // 1-bit output with Atkinson dithering for better quality
            for (int x = 0; x < outWidth; x++) {
              const uint8_t gray = (rowCount[x] > 0) ? (rowAccum[x] / rowCount[x]) : 0;
              const uint8_t bit = atkinson1BitDitherer ? atkinson1BitDitherer->processPixel(gray, x)
                                                       : quantize1bit(gray, x, currentOutY);
              // Pack 1-bit value: MSB first, 8 pixels per byte
              const int byteIndex = x / 8;
              const int bitOffset = 7 - (x % 8);
              rowBuffer[byteIndex] |= (bit << bitOffset);
            }
            if (atkinson1BitDitherer) atkinson1BitDitherer->nextRow();
          } else {
            // 2-bit output
            for (int x = 0; x < outWidth; x++) {
              const uint8_t gray = adjustPixel((rowCount[x] > 0) ? (rowAccum[x] / rowCount[x]) : 0);
              uint8_t twoBit;
              if (atkinsonDitherer) {
                twoBit = atkinsonDitherer->processPixel(gray, x);
              } else if (fsDitherer) {
                twoBit = fsDitherer->processPixel(gray, x);
              } else {
                twoBit = quantize(gray, x, currentOutY);
              }
              const int byteIndex = (x * 2) / 8;
              const int bitOffset = 6 - ((x * 2) % 8);
              rowBuffer[byteIndex] |= (twoBit << bitOffset);
            }
            if (atkinsonDitherer)
              atkinsonDitherer->nextRow();
            else if (fsDitherer)
              fsDitherer->nextRow();
          }

          writeOk = bmpOut.write(rowBuffer, bytesPerRow) == static_cast<size_t>(bytesPerRow);
          currentOutY++;

          nextOutY_srcStart = static_cast<uint32_t>(currentOutY + 1) * scaleY_fp;

          // For upscaling, the next output row may pull from the same source data —
          // keep the accumulators around. Only reset when we're advancing past this source row.
          if (srcY_fp >= nextOutY_srcStart) {
            continue;
          }
          memset(rowAccum, 0, outWidth * sizeof(uint32_t));
          memset(rowCount, 0, outWidth * sizeof(uint32_t));
        }
      }
    }
  }

  if (!writeOk) {
    if (transientFailure) *transientFailure = true;
    return false;
  }
  if (context.aborted || (shouldAbort && shouldAbort())) return false;
  LOG_INF(TAG, "Successfully converted JPEG to BMP");
  return true;
}

// Core function: Convert JPEG file to 2-bit BMP (uses default target size)
bool JpegToBmpConverter::jpegFileToBmpStream(FsFile& jpegFile, Print& bmpOut) {
  return jpegFileToBmpStreamInternal(jpegFile, bmpOut, TARGET_MAX_WIDTH, TARGET_MAX_HEIGHT, false, false, nullptr);
}

// Convert with custom target size (for thumbnails, 2-bit)
bool JpegToBmpConverter::jpegFileToBmpStreamWithSize(FsFile& jpegFile, Print& bmpOut, int targetMaxWidth,
                                                     int targetMaxHeight, const std::function<bool()>& shouldAbort,
                                                     bool* transientFailure) {
  return jpegFileToBmpStreamInternal(jpegFile, bmpOut, targetMaxWidth, targetMaxHeight, false, false, shouldAbort,
                                     transientFailure);
}

// Convert to 1-bit BMP (black and white only, no grays) using default target size
bool JpegToBmpConverter::jpegFileTo1BitBmpStream(FsFile& jpegFile, Print& bmpOut) {
  return jpegFileToBmpStreamInternal(jpegFile, bmpOut, TARGET_MAX_WIDTH, TARGET_MAX_HEIGHT, true, false, nullptr);
}

// Convert to 1-bit BMP with custom target size (for thumbnails)
bool JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(FsFile& jpegFile, Print& bmpOut, int targetMaxWidth,
                                                         int targetMaxHeight, const std::function<bool()>& shouldAbort,
                                                         const bool requireDithering, bool* transientFailure) {
  return jpegFileToBmpStreamInternal(jpegFile, bmpOut, targetMaxWidth, targetMaxHeight, true, requireDithering,
                                     shouldAbort, transientFailure);
}

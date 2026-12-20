#include "test_utils.h"

#include <ImageConverter.h>
#include <PngToBmpConverter.h>
#include <SDCardManager.h>
#include <esp_heap_caps.h>
#include <pngle.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>

namespace {

const std::string kPngSource = std::string("\x89PNG\r\n\x1A\n\0\0\0\rIHDR\0\0\0\2\0\0\0\2", 24) + "fake";

std::string pngWithDimensions(uint32_t width, uint32_t height) {
  std::string data = kPngSource;
  for (int i = 0; i < 4; ++i) {
    data[16 + i] = static_cast<char>(width >> (24 - 8 * i));
    data[20 + i] = static_cast<char>(height >> (24 - 8 * i));
  }
  return data;
}

class ShortHeaderPrint : public Print {
 public:
  size_t write(const uint8_t* data, size_t size) override {
    const size_t written = size == 70 ? size - 1 : size;
    bytes.append(reinterpret_cast<const char*>(data), written);
    return written;
  }
  std::string bytes;
};

uint16_t read16(const std::string& data, const size_t offset) {
  return static_cast<uint16_t>(static_cast<uint8_t>(data[offset]) |
                               static_cast<uint16_t>(static_cast<uint8_t>(data[offset + 1])) << 8);
}

int32_t read32Signed(const std::string& data, const size_t offset) {
  uint32_t value = 0;
  memcpy(&value, data.data() + offset, sizeof(value));
  return static_cast<int32_t>(value);
}

ImageConvertConfig thumbnailConfig() {
  ImageConvertConfig config;
  config.maxWidth = 316;
  config.maxHeight = 480;
  config.oneBit = true;
  config.requireDithering = true;
  config.logTag = "TEST";
  config.validateOutput = [](const std::string& path) {
    const std::string data = SdMan.getWrittenData(path);
    return data.size() == 70 && data[0] == 'B' && data[1] == 'M';
  };
  return config;
}

}  // namespace

int main() {
  TestUtils::TestRunner runner("PngOneBit");
  SdMan.reset();
  SdMan.registerFile("/cover.img", kPngSource);

  ImageConvertConfig config = thumbnailConfig();
  runner.expectTrue(ImageConverterFactory::convertToBmp("/cover.img", "/cover.bmp", config),
                    "PNG one-bit conversion succeeds");
  const std::string first = SdMan.getWrittenData("/cover.bmp");
  runner.expectEq(static_cast<uint16_t>(1), read16(first, 28), "PNG output is 1-bit");
  runner.expectEq(2, read32Signed(first, 18), "small PNG width is not upscaled");
  runner.expectEq(-2, read32Signed(first, 22), "PNG output is top-down at native height");
  runner.expectTrue(first.size() == 70, "PNG output contains every declared row");
  runner.expectTrue((static_cast<uint8_t>(first[66]) & 0x80U) != 0,
                    "transparent black blends to white");


  SdMan.remove("/cover.bmp");
  runner.expectTrue(ImageConverterFactory::convertToBmp("/cover.img", "/second.bmp", config),
                    "repeat PNG conversion succeeds");
  runner.expectTrue(first == SdMan.getWrittenData("/second.bmp"), "PNG Atkinson output is deterministic");

  {
    std::string stream = kPngSource;
    for (int i = 0; i < 1100; ++i) stream.push_back(static_cast<char>(i % 251));
    const auto* previousStream = gPngleExpectedStream;
    const size_t previousConsumption = gPnglePartialConsumption;
    const size_t previousReadCalls = gMockBufferReadCalls;
    gPngleExpectedStream = &stream;
    gPnglePartialConsumption = 700;
    FsFile input;
    input.setBuffer(stream);
    FsFile output;
    output.setBuffer("");
    const bool converted = PngToBmpConverter::pngFileToBmpStreamWithSize(input, output, 316, 480, true, true);
    const std::string bmp = output.getBuffer();
    runner.expectTrue(converted, "PNG conversion preserves partially consumed input");
    runner.expectTrue(bmp.size() == 70 && (static_cast<uint8_t>(bmp[62]) & 0x80U) == 0 &&
                          (static_cast<uint8_t>(bmp[66]) & 0x80U) != 0,
                      "PNG conversion retains black and transparent-white pixels across input chunks");
    gPngleExpectedStream = previousStream;
    gPnglePartialConsumption = previousConsumption;
    gMockBufferReadCalls = previousReadCalls;
  }

  {
    SdMan.reset();
    SdMan.registerFile("/cover.img", kPngSource);
    config = thumbnailConfig();
    bool transient = false;
    config.transientFailure = &transient;
    SdMan.setFailBufferReadAfter(0);
    runner.expectFalse(ImageConverterFactory::convertToBmp("/cover.img", "/read-error.bmp", config),
                       "PNG input read error fails conversion");
    runner.expectTrue(transient, "PNG input read error reports a transient failure");
    SdMan.reset();
    SdMan.registerFile("/cover.img", kPngSource);
    SdMan.setFailBufferReadAfter(2);
    const unsigned errors = testLogErrorCount;
    config.shouldAbort = [] { return gMockBufferReadCalls > 2; };
    runner.expectFalse(ImageConverterFactory::convertToBmp("/cover.img", "/read-error.bmp", config),
                       "a late stop cannot publish a failed PNG");
    runner.expectTrue(transient && testLogErrorCount > errors, "a late stop preserves the PNG read error");
    FsFile input;
    input.setBuffer(kPngSource);
    input.setFailBufferReadAfter(0);
    FsFile output;
    output.setBuffer("");
    transient = false;
    runner.expectFalse(PngToBmpConverter::pngFileToBmpStreamWithSize(input, output, 316, 480, true, true, nullptr,
                                                                     &transient),
                       "PNG decoder input read error fails conversion");
    runner.expectTrue(transient, "PNG decoder input read error reports a transient failure");
  }
  {
    FsFile input;
    input.setBuffer(kPngSource);
    FsFile output;
    output.setBuffer("");
    const size_t previousReadCalls = gMockBufferReadCalls;
    gMockBufferReadCalls = 0;
    input.setFailBufferReadAfter(1);
    bool transient = false;
    runner.expectFalse(
        PngToBmpConverter::pngFileToBmpStreamWithSize(input, output, 316, 480, true, true, nullptr, &transient),
        "PNG decoder read error after preflight fails conversion");
    runner.expectTrue(transient, "PNG decoder read error after preflight is transient");
    gMockBufferReadCalls = previousReadCalls;
  }
  {
    SdMan.reset();
    SdMan.registerFile("/cover.img", kPngSource);
    config = thumbnailConfig();
    bool transient = false;
    config.transientFailure = &transient;
    const char* previousFeedError = gPngleFeedError;
    gPngleFeedError = "Insufficient memory";
    runner.expectFalse(ImageConverterFactory::convertToBmp("/cover.img", "/allocation-error.bmp", config),
                       "PNGLE allocation failure fails conversion");
    runner.expectTrue(transient, "PNGLE allocation failure reports a transient failure");
    gPngleFeedError = previousFeedError;
  }

  {
    FsFile input;
    input.setBuffer(pngWithDimensions(512, 2));
    FsFile output;
    output.setBuffer("");
    bool transient = false;
    testSetLargestFreeBlock(100);
    runner.expectFalse(PngToBmpConverter::pngFileToBmpStreamWithSize(input, output, 316, 480, false, false, nullptr,
                                                                     &transient),
                       "valid PNG fails when conversion heap is unavailable");
    runner.expectTrue(transient, "valid PNG heap failure is transient");
    testResetLargestFreeBlock();
  }

  {
    for (const auto& dimensions : {std::pair<uint32_t, uint32_t>{0, 2}, {2, 0}, {2049, 2}, {2, 3073},
                                   {0xffffffffU, 2}}) {
      FsFile input;
      input.setBuffer(pngWithDimensions(dimensions.first, dimensions.second));
      FsFile output;
      output.setBuffer("");
      bool transient = false;
      const char* previousFeedError = gPngleFeedError;
      gPngleFeedError = "Insufficient memory";
      runner.expectFalse(PngToBmpConverter::pngFileToBmpStreamWithSize(input, output, 316, 480, false, false, nullptr,
                                                                       &transient),
                         "invalid PNG dimensions fail conversion");
      runner.expectFalse(transient, "invalid PNG dimensions are permanent even if decoder allocation would fail");
      gPngleFeedError = previousFeedError;
    }
  }
  {
    FsFile input;
    input.setBuffer(kPngSource);
    ShortHeaderPrint output;
    bool transient = false;
    runner.expectFalse(PngToBmpConverter::pngFileToBmpStreamWithSize(input, output, 316, 480, false, false, nullptr,
                                                                     &transient),
                       "short 2-bit header fails even when row writes would succeed");
    runner.expectTrue(transient, "short 2-bit header reports a transient failure");

    SdMan.reset();
    SdMan.registerFile("/cover.img", kPngSource);
    config = thumbnailConfig();
    config.oneBit = false;
    config.validateOutput = nullptr;
    config.transientFailure = &transient;
    SdMan.setWriteLimit(69);
    transient = false;
    runner.expectFalse(ImageConverterFactory::convertToBmp("/cover.img", "/short.bmp", config),
                       "short 2-bit header is not published");
    runner.expectTrue(transient, "factory reports short header as transient");
    runner.expectFalse(SdMan.exists("/short.bmp"), "short header leaves no final BMP");
    SdMan.reset();
    SdMan.registerFile("/cover.img", kPngSource);
    transient = false;
    runner.expectTrue(ImageConverterFactory::convertToBmp("/cover.img", "/short.bmp", config),
                      "2-bit PNG retry succeeds");
    const std::string retry = SdMan.getWrittenData("/short.bmp");
    runner.expectTrue(retry.size() == 78 && retry[0] == 'B' && retry[1] == 'M' && read16(retry, 28) == 2,
                      "2-bit PNG retry produces a complete BMP");
  }

  SdMan.reset();
  SdMan.registerFile("/cover.img", kPngSource);
  config = thumbnailConfig();
  bool cancellationTransient = false;
  config.transientFailure = &cancellationTransient;
  int checks = 0;
  config.shouldAbort = [&checks]() { return ++checks >= 3; };
  const unsigned errors = testLogErrorCount;
  runner.expectFalse(ImageConverterFactory::convertToBmp("/cover.img", "/cancelled.bmp", config),
                     "final-feed cancellation rejects PNG output");
  runner.expectFalse(SdMan.exists("/cancelled.bmp"), "cancelled PNG is not published");
  runner.expectFalse(SdMan.exists("/cancelled.bmp.part"), "cancelled PNG partial is removed");
  runner.expectFalse(cancellationTransient, "PNG cancellation is not a transient failure");
  runner.expectTrue(testLogErrorCount == errors, "PNG cancellation is not a conversion error");

  return runner.allPassed() ? 0 : 1;
}

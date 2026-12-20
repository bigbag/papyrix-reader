#include <ImageConverter.h>
#include <JpegToBmpConverter.h>
#include <SDCardManager.h>
#include <TargetConfig.h>
#include <esp_heap_caps.h>
#include <freertos/task.h>
#include <platform_stubs.h>

#include <algorithm>
#include <cassert>

#include "test_utils.h"


namespace {
std::string fixture(const char* name) { return TestUtils::readFile(std::string(PROGRESSIVE_FIXTURES) + "/" + name); }
uint32_t word(const std::string& bytes, size_t offset) {
  if (offset + 4 > bytes.size()) return 0;
  return uint8_t(bytes[offset]) | (uint32_t(uint8_t(bytes[offset + 1])) << 8) |
         (uint32_t(uint8_t(bytes[offset + 2])) << 16) | (uint32_t(uint8_t(bytes[offset + 3])) << 24);
}
bool blackBmp(const std::string& bytes, bool oneBit) {
  if (bytes.size() < 62 || bytes.substr(0, 2) != "BM" || word(bytes, 18) != 20 || int32_t(word(bytes, 22)) != -20 ||
      uint8_t(bytes[28]) != (oneBit ? 1 : 2))
    return false;
  const size_t offset = word(bytes, 10);
  const size_t expected = offset + 20 * (oneBit ? 4 : 8);
  return bytes.size() == expected && offset <= bytes.size() &&
         std::all_of(bytes.begin() + offset, bytes.end(), [](char byte) { return byte == 0; });
}
}  // namespace

int main() {
  TestUtils::TestRunner runner("ProgressiveJpegFactory");
  mockTaskFreeStackBytes = 8192;
  for (bool oneBit : {false, true}) {
    for (const char* name : {"black.jpg", "black-baseline.jpg", "black.png", "black.bmp"}) {
      SdMan.reset();
      const bool progressive = std::string(name) == "black.jpg";
      SdMan.registerFile("/source.wrong", fixture(name));
      ImageConvertConfig config;
      config.oneBit = oneBit;
      config.requireDithering = true;
      config.validateOutput = [&](const std::string& path) { return blackBmp(SdMan.getWrittenData(path), oneBit); };
      const bool converted = ImageConverterFactory::convertToBmp("/source.wrong", "/result.bmp", config);
      if (progressive && PAPYRIX_TARGET_XTEINK_C3) {
        runner.expectFalse(converted, "C3 rejects progressive JPEG");
        runner.expectFalse(SdMan.exists("/result.bmp"), "C3 publishes no progressive output");
      } else {
        runner.expectTrue(converted, std::string(name) + " converts by signature");
        runner.expectTrue(blackBmp(SdMan.getWrittenData("/result.bmp"), oneBit),
                          "production factory preserves black pixels");
      }
      runner.expectFalse(SdMan.exists("/result.bmp.part"), "conversion removes temporary output");
    }
  }
  const std::string source = fixture(PAPYRIX_TARGET_XTEINK_C3 ? "baseline.jpg" : "color-420.jpg");
  for (int fault = 0; fault < 7; ++fault) {
    SdMan.reset();
    testResetLargestFreeBlock();
    SdMan.registerFile("/input.jpg", source);
    SdMan.registerFile("/output.bmp", "previous-output");
    ImageConvertConfig config;
    int polls = 0;
    if (fault == 0) SdMan.setSyncResult(false);
    if (fault == 1) SdMan.setWriteLimit(70);
    if (fault == 2) SdMan.setReadLimit(12);
    if (fault == 3) config.validateOutput = [](const std::string&) { return false; };
    if (fault == 4) config.shouldAbort = [] { return true; };
    if (fault == 5) mockTaskFreeStackBytes = 2048;
    if (fault == 6) config.shouldAbort = [&] { return ++polls > 3; };
    runner.expectFalse(ImageConverterFactory::convertToBmp("/input.jpg", "/output.bmp", config),
                       "conversion fault blocks publication");
    runner.expectEq(std::string("previous-output"), SdMan.open("/output.bmp").getBuffer(),
                    "fault preserves completed output");
    runner.expectFalse(SdMan.exists("/output.bmp.part"), "fault removes partial output");
    mockTaskFreeStackBytes = 8192;
  }
  for (bool oneBit : {false, true}) {
    SdMan.reset();
    SdMan.registerFile("/baseline.jpg", fixture("baseline.jpg"));
    SdMan.setWriteLimit(oneBit ? 70 : 1);
    ImageConvertConfig config;
    config.oneBit = oneBit;
    config.maxWidth = config.maxHeight = 17;
    runner.expectFalse(ImageConverterFactory::convertToBmp("/baseline.jpg", "/short.bmp", config),
                       "baseline header or scaled row failure rejects output");
    runner.expectFalse(SdMan.exists("/short.bmp"), "baseline short write publishes no file");
    runner.expectFalse(SdMan.exists("/short.bmp.part"), "baseline short write removes partial output");
    SdMan.reset();
    SdMan.registerFile("/large.jpg", fixture("gray-maximum-baseline.jpg"));
    config.maxWidth = config.maxHeight = 1;
    runner.expectTrue(ImageConverterFactory::convertToBmp("/large.jpg", "/tiny.bmp", config),
                      "baseline maximum image reduces to one pixel");
    const std::string bmp = SdMan.getWrittenData("/tiny.bmp");
    const size_t offset = word(bmp, 10);
    runner.expectTrue(offset < bmp.size() && uint8_t(bmp[offset]) == 128, "baseline extreme reduction retains gray");
  }
  {
    std::string baseline = fixture("black-baseline.jpg");
    baseline.insert(2, std::string("\xff\xe1\x00\x04\x12\x34", 6));
#if PAPYRIX_CAP_PROGRESSIVE_JPEG
    for (int fault = 0; fault < 4; ++fault) {
      SdMan.reset();
      SdMan.registerFile("/input.jpg", baseline);
      if (fault < 3) SdMan.setFailSeekAfter(2 + fault);
      else SdMan.setReadLimit(8 + 3);
      bool transient = false;
      ImageConvertConfig config;
      config.transientFailure = &transient;
      runner.expectFalse(ImageConverterFactory::convertToBmp("/input.jpg", "/output.bmp", config),
                         "JPEG SOF scan I/O failure stops conversion");
      runner.expectTrue(transient, "JPEG SOF scan I/O failure is retryable");
      runner.expectFalse(SdMan.exists("/output.bmp"), "JPEG SOF scan failure publishes nothing");
      SdMan.reset();
      SdMan.registerFile("/input.jpg", baseline);
      runner.expectTrue(ImageConverterFactory::convertToBmp("/input.jpg", "/output.bmp", config),
                        "JPEG factory recovers after SOF scan I/O failure");
      runner.expectFalse(transient, "recovered JPEG factory clears transient failure");
      runner.expectTrue(blackBmp(SdMan.getWrittenData("/output.bmp"), false), "recovered JPEG retains pixels");
    }
    for (const std::string& bad : {std::string("\xff\xd8\xff\xe1\xff\xff", 6),
                                   std::string("\xff\xd8\xff", 3),
                                   std::string("\xff\xd8\xff\xc9\x00\x02", 6)}) {
      SdMan.reset();
      SdMan.registerFile("/input.jpg", bad);
      bool transient = true;
      ImageConvertConfig config;
      config.transientFailure = &transient;
      runner.expectFalse(ImageConverterFactory::convertToBmp("/input.jpg", "/output.bmp", config),
                         "malformed or unsupported SOF scan is rejected");
      runner.expectFalse(transient, "malformed or unsupported SOF scan is not retryable");
    }
    SdMan.reset();
    SdMan.registerFile("/input.jpg", baseline);
    bool cancelledTransient = true;
    ImageConvertConfig cancelled;
    cancelled.transientFailure = &cancelledTransient;
    cancelled.shouldAbort = [] { return true; };
    const unsigned errors = testLogErrorCount;
    runner.expectFalse(ImageConverterFactory::convertToBmp("/input.jpg", "/output.bmp", cancelled),
                       "JPEG SOF scan cancellation stops conversion");
    runner.expectFalse(cancelledTransient, "JPEG SOF scan cancellation is not retryable");
    runner.expectTrue(testLogErrorCount == errors, "cancelled JPEG detection is not a format error");
    SdMan.setFailSeekAfter(3);
    runner.expectFalse(ImageConverterFactory::convertToBmp("/input.jpg", "/output.bmp", cancelled),
                       "abort with a failed JPEG position restore");
    runner.expectTrue(cancelledTransient && testLogErrorCount > errors, "report the failed restore after a stop");
#endif
    for (int fault = 0; fault < 4; ++fault) {
      FsFile input;
      input.setBuffer(baseline);
      if (fault < 3) input.setFailSeekAfter(fault);
      else input.setReadLimit(3);
      FsFile output;
      output.setBuffer("");
      bool transient = false;
      runner.expectFalse(JpegToBmpConverter::jpegFileToBmpStreamWithSize(input, output, 0, 0, {}, &transient),
                         "baseline JPEG prescan I/O failure stops conversion");
      runner.expectTrue(transient, "baseline JPEG prescan I/O failure is retryable");
      input.setBuffer(baseline);
      output.setBuffer("");
      runner.expectTrue(JpegToBmpConverter::jpegFileToBmpStreamWithSize(input, output, 0, 0, {}, &transient),
                        "baseline JPEG recovers after prescan I/O failure");
      runner.expectFalse(transient, "recovered baseline JPEG clears transient failure");
      runner.expectTrue(blackBmp(output.getBuffer(), false), "recovered baseline JPEG retains pixels");
    }
    for (const std::string& bad : {std::string("\xff\xd8\xff\xe1\xff\xff", 6),
                                   std::string("\xff\xd8\xff", 3), fixture("black.jpg")}) {
      FsFile input;
      input.setBuffer(bad);
      FsFile output;
      output.setBuffer("");
      bool transient = true;
      runner.expectFalse(JpegToBmpConverter::jpegFileToBmpStreamWithSize(input, output, 0, 0, {}, &transient),
                         "malformed or unsupported JPEG is rejected");
      runner.expectFalse(transient, "malformed or unsupported JPEG is not retryable");
    }
    FsFile input;
    input.setBuffer(baseline);
    FsFile output;
    output.setBuffer("");
    bool transient = true;
    runner.expectFalse(JpegToBmpConverter::jpegFileToBmpStreamWithSize(input, output, 0, 0, [] { return true; },
                                                                       &transient),
                       "baseline JPEG scan cancellation stops conversion");
    runner.expectFalse(transient, "baseline JPEG scan cancellation is not retryable");
  }
  {
    FsFile input;
    std::string jpeg = fixture("black-baseline.jpg");
    jpeg.insert(2, std::string("\xff\xe1\x04\x02", 4) + std::string(1024, 'x'));
    input.setBuffer(jpeg);
    FsFile output;
    output.setBuffer("");
    bool transient = false;
    const unsigned errors = testLogErrorCount;
    const auto stopAfterReadError = [&] {
      if (input.getError()) return true;
      if (input.position() == 512) input.setFailBufferReadAfter(gMockBufferReadCalls);
      return false;
    };
    runner.expectFalse(JpegToBmpConverter::jpegFileToBmpStreamWithSize(input, output, 0, 0, stopAfterReadError,
                                                                       &transient),
                       "a JPEG refill fails inside a long APP segment");
    runner.expectTrue(input.getError() && transient && testLogErrorCount > errors,
                      "a late stop preserves the JPEG read error");
  }
#if !PAPYRIX_TARGET_XTEINK_C3
  SdMan.reset();
  SdMan.registerFile("/invalid.jpg", source.substr(0, source.size() - 2));
  runner.expectFalse(ImageConverterFactory::convertToBmp("/invalid.jpg", "/invalid.bmp"),
                     "missing EOI refuses publication");
  runner.expectFalse(SdMan.exists("/invalid.bmp"), "malformed JPEG leaves no completed file");
  runner.expectFalse(SdMan.exists("/invalid.bmp.part"), "malformed JPEG leaves no temporary file");
  SdMan.registerFile("/valid.jpg", source);
  testSetHeapPool(MALLOC_CAP_SPIRAM, 0, 0);
  runner.expectFalse(ImageConverterFactory::convertToBmp("/valid.jpg", "/valid.bmp"), "factory requires PSRAM");
  testResetLargestFreeBlock();
  runner.expectTrue(ImageConverterFactory::convertToBmp("/valid.jpg", "/valid.bmp"),
                    "factory recovers after allocation failure");
#endif
  return runner.allPassed() ? 0 : 1;
}

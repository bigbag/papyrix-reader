#!/usr/bin/env python3
"""Check that reader indexes reject page numbers from an older layout."""

import subprocess
import tempfile
from pathlib import Path

from test_reader_resume import block

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r'''
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <SDCardManager.h>
#include <Serialization.h>
#include <PageCachePolicy.h>
#include <RenderConfig.h>
#include <content/GlobalPageMetrics.h>
#include <platform_stubs.h>
namespace page_metrics = papyrix::page_metrics;
MockSerial Serial;
#ifndef TAG
#define TAG "TEST"
#endif

@CONSTANTS@
@METRICS_READER@
class ContentParser {
 public:
  void reset() { ++resets; }
  bool canResume() const { return false; }
  const std::vector<std::pair<std::string, uint32_t>>& getAnchorMap() const { return anchors; }
  std::vector<std::pair<std::string, uint32_t>> anchors;
  int resets = 0;
};
// Minimal model of a complete on-disk section cache
uint32_t anchorLut = 100;
RenderConfig cachedConfig;
uint32_t previousAnchorLut = 0;
class PageCache {
 public:
  static constexpr size_t DEFAULT_CACHE_CHUNK = 4;
  explicit PageCache(std::string path) : path_(std::move(path)), storagePath_(path_ + ".generation") {}
  bool load(const RenderConfig& config, bool = false) {
    ++loads;
    return loadResult && config == cachedConfig;
  }
  const std::string& storagePath() const { return storagePath_; }
  uint32_t lutOffset() const { return anchorLut; }
  uint32_t previousLutOffset() const { return previousAnchorLut; }
  bool isPartial() const { return partial; }
  uint32_t pageCount() const { return 0; }
  bool requiresImageRebuild() const { return false; }
  struct PageTurn {
    int page = -1;
    int resolve(const PageCache&, int requested) const { return requested; }
  };
  bool extend(ContentParser&, size_t, const std::function<bool()>&, bool, PageTurn*) {
    ++extends;
    return true;
  }
  bool create(ContentParser&, const RenderConfig&, size_t, uint32_t, const std::function<bool()>&, bool, PageTurn*) {
    ++creates;
    return true;
  }
  std::string path_;
  std::string storagePath_;
  bool loadResult = true;
  bool partial = false;
  int loads = 0, creates = 0, extends = 0;
};
class ReaderState {
 public:
  static int loadAnchorPage(const std::string&, const std::string&, const RenderConfig&);
  static std::vector<std::pair<std::string, uint32_t>> loadAnchorMap(const std::string&, const RenderConfig&);
  static void saveAnchorMap(const ContentParser&, const PageCache&, const std::function<bool()>& = nullptr);
  static bool anchorMapCurrent(const PageCache&, const std::function<bool()>& = nullptr);
  void createOrExtendCacheImpl(ContentParser&, const std::string&, const RenderConfig&, bool);
  bool initialImageRetryPending_ = true;
  bool hasRenderedPage_ = false;
  int currentSectionPage_ = 0;
  int currentSpineIndex_ = 0, lastRenderedSpineIndex_ = 0, lastRenderedSectionPage_ = 0;
  int cachedChapterSpine_ = -1;
  std::unique_ptr<PageCache> pageCache_;
};
@ANCHOR_READERS@
void check(bool value, const char* message) {
  if (!value) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
void metricsFixture(uint8_t version, const RenderConfig& config) {
  FsFile file;
  check(SdMan.openFileForWrite("TEST", "/sections/metrics.bin", file), "create metrics fixture");
  serialization::writePod(file, version);
  serialization::writePod(file, config.fontId);
  serialization::writePod(file, config.lineCompression);
  serialization::writePod(file, config.indentLevel);
  serialization::writePod(file, config.spacingLevel);
  serialization::writePod(file, config.paragraphAlignment);
  serialization::writePod(file, config.hyphenation);
  serialization::writePod(file, config.showImages);
  serialization::writePod(file, config.viewportWidth);
  serialization::writePod(file, config.viewportHeight);
  serialization::writePod(file, config.sourceFingerprint);
  serialization::writePod(file, config.fontFingerprint);
  serialization::writePod(file, uint16_t{1});
  serialization::writePod(file, uint32_t{19});
  serialization::writePod(file, uint8_t{1});
  serialization::writePod(file, uint32_t{2300});
  file.close();
}
void anchorFixture(uint8_t version, uint32_t lutOffset = 100) {
  FsFile file;
  check(SdMan.openFileForWrite("TEST", "/sections/0.bin.generation.anchors", file), "create anchor fixture");
  serialization::writePod(file, uint32_t{0x48434E41});
  serialization::writePod(file, version);
  serialization::writePod(file, lutOffset);
  serialization::writePod(file, uint16_t{1});
  check(serialization::writeStringChecked(file, "heading"), "write anchor identifier");
  serialization::writePod(file, uint32_t{7});
  file.close();
}
int main() {
  RenderConfig config;
  std::vector<page_metrics::Section> metrics;
  metricsFixture(9, config);
  check(!readMetricsIndexFile("/sections", config, 1, metrics), "old metrics must not supply exact page counts");
  metricsFixture(kMetricsIndexVersion, config);
  check(readMetricsIndexFile("/sections", config, 1, metrics), "current metrics must load");
  check(metrics.size() == 1 && metrics[0].pages == 19 && metrics[0].exact && metrics[0].byteSize == 2300,
        "current metrics preserve page counts and byte sizes");
  testSetLargestFreeBlock(sizeof(page_metrics::Section) - 1);
  check(!readMetricsIndexFile("/sections", config, 1, metrics), "low memory defers metrics decoding");
  testResetLargestFreeBlock();
  check(metrics.size() == 1 && metrics[0].pages == 19 && metrics[0].exact && metrics[0].byteSize == 2300,
        "deferred decoding preserves the previous counts");
  check(SdMan.exists("/sections/metrics.bin"), "deferred decoding preserves the stored index");
  anchorFixture(8);
  check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == -1,
        "old anchor must not choose a page before the section cache is rebuilt");
  check(ReaderState::loadAnchorMap("/sections/0.bin", config).empty(), "old anchors must not supply chapter ranges");
  anchorFixture(kAnchorMapVersion);
  check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 7, "current anchor selects its page");
  const auto anchors = ReaderState::loadAnchorMap("/sections/0.bin", config);
  check(anchors.size() == 1 && anchors[0].first == "heading" && anchors[0].second == 7,
        "current anchor map preserves chapter ranges");
  RenderConfig otherConfig = config;
  otherConfig.fontId = config.fontId + 1;
  check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", otherConfig) == -1,
        "anchors from another font cannot select a page");
  check(ReaderState::loadAnchorMap("/sections/0.bin", otherConfig).empty(),
        "anchors from another font cannot supply chapter ranges");
  otherConfig = config;
  ++otherConfig.viewportWidth;
  check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", otherConfig) == -1,
        "anchors from another viewport cannot select a page");
  check(ReaderState::loadAnchorMap("/sections/0.bin", otherConfig).empty(),
        "anchors from another viewport cannot supply chapter ranges");
  anchorFixture(kAnchorMapVersion, 50);
  check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == -1,
        "an anchor from an older cache snapshot does not choose a page");
  check(ReaderState::loadAnchorMap("/sections/0.bin", config).empty(),
        "an anchor map from an older cache snapshot does not supply chapter ranges");
  const PageCache snapshot("/sections/0.bin");
  ContentParser parser;
  parser.anchors = {{"heading", 7}};
  check(!ReaderState::anchorMapCurrent(snapshot), "an older snapshot map is not current");
  {
    FsFile file;
    check(SdMan.openFileForWrite("TEST", "/sections/0.bin.generation.anchors", file), "create truncated map");
    serialization::writePod(file, uint32_t{0x48434E41});
    serialization::writePod(file, kAnchorMapVersion);
    serialization::writePod(file, uint32_t{100});
    serialization::writePod(file, uint16_t{2});
    check(serialization::writeStringChecked(file, "heading"), "write first anchor");
    serialization::writePod(file, uint32_t{7});
    file.close();
    check(ReaderState::loadAnchorMap("/sections/0.bin", config).empty(), "truncated map cannot supply partial chapter ranges");
    check(!ReaderState::anchorMapCurrent(snapshot), "truncated payload requires regeneration");
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == -1,
          "a valid first entry in a truncated map cannot resolve");
    ReaderState state;
    state.createOrExtendCacheImpl(parser, "/sections/0.bin", config, true);
    check(state.pageCache_ && state.pageCache_->creates == 1, "truncated payload forces regeneration");
  }

  {
    anchorFixture(kAnchorMapVersion);
    const auto valid = SdMan.getWrittenData("/sections/0.bin.generation.anchors");
    auto understated = valid;
    understated[9] = 0;
    understated[10] = 0;
    SdMan.registerFile("/sections/0.bin.generation.anchors", understated);
    SdMan.registerFile("/sections/0.bin.generation.anchors.bak", valid);
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 7,
          "understated primary count falls back to the valid backup");
    SdMan.registerFile("/sections/0.bin.generation.anchors.bak", understated);
    check(!ReaderState::anchorMapCurrent(snapshot), "understated backup count is rejected");
    check(ReaderState::loadAnchorMap("/sections/0.bin", config).empty(), "trailing entries cannot supply ranges");
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == -1,
          "trailing entries cannot resolve an anchor");
    SdMan.remove("/sections/0.bin.generation.anchors.bak");
  }

  SdMan.remove("/sections/0.bin.generation.anchors");
  check(!ReaderState::anchorMapCurrent(snapshot), "missing anchor file is not current");
  {
    ReaderState state;
    state.createOrExtendCacheImpl(parser, "/sections/0.bin", config, true);
    check(state.pageCache_ && state.pageCache_->creates == 1, "missing anchors force cache regeneration");
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 7, "regeneration writes current anchors");
  }

  anchorFixture(8);
  check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == -1, "old anchors still do not resolve");
  check(SdMan.exists("/sections/0.bin.generation.anchors"), "old anchor file exists beside the complete cache");
  {
    ReaderState state;
    state.pageCache_ = std::make_unique<PageCache>("/sections/0.bin");
    state.createOrExtendCacheImpl(parser, "/sections/0.bin", config, true);
    check(state.pageCache_ && state.pageCache_->creates == 1,
          "old anchors beside a complete cache force regeneration");
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 7,
          "regenerated anchors resolve the heading");
  }

  {
    FsFile file;
    check(SdMan.openFileForWrite("TEST", "/sections/0.bin.generation.anchors", file), "truncate anchor fixture");
    serialization::writePod(file, uint32_t{0x48434E41});
    file.close();
    check(!ReaderState::anchorMapCurrent(snapshot), "truncated anchor header is not current");
    check(SdMan.openFileForWrite("TEST", "/sections/0.bin.generation.anchors", file), "rewrite anchor fixture");
    serialization::writePod(file, uint32_t{0x44434241});
    serialization::writePod(file, kAnchorMapVersion);
    serialization::writePod(file, uint32_t{100});
    serialization::writePod(file, uint16_t{1});
    file.close();
    check(!ReaderState::anchorMapCurrent(snapshot), "bad magic is not current");
  }

  {
    ContentParser empty;
    ReaderState::saveAnchorMap(empty, PageCache("/sections/0.bin"));
    check(ReaderState::anchorMapCurrent(snapshot), "current header counts as current");
    ReaderState state;
    state.pageCache_ = std::make_unique<PageCache>("/sections/0.bin");
    state.createOrExtendCacheImpl(empty, "/sections/0.bin", config, true);
    check(state.pageCache_ && state.pageCache_->creates == 0 && state.pageCache_->extends == 0,
          "valid empty anchor map does not rebuild a complete cache");
  }
  {
    SdMan.remove("/sections/0.bin.generation.anchors");
    FsFile file;
    check(SdMan.openFileForWrite("TEST", "/sections/0.bin.generation.anchors.bak", file), "create stale backup");
    serialization::writePod(file, uint32_t{0x48434E41});
    serialization::writePod(file, kAnchorMapVersion);
    serialization::writePod(file, uint32_t{50});
    serialization::writePod(file, uint16_t{1});
    check(serialization::writeStringChecked(file, "heading"), "write stale anchor identifier");
    serialization::writePod(file, uint32_t{7});
    file.close();
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == -1,
          "a stale backup cannot select a page in the current generation");
    check(ReaderState::loadAnchorMap("/sections/0.bin", config).empty(), "a stale backup cannot supply chapter ranges");
  }
  {
    anchorFixture(kAnchorMapVersion);
    ContentParser updated;
    updated.anchors = {{"heading", 9}};
    ReaderState::saveAnchorMap(updated, snapshot, [] { return true; });
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 7,
          "cancelled write preserves the current map");
    SdMan.setPathWriteLimit("/sections/0.bin.generation.anchors.tmp", 5);
    ReaderState::saveAnchorMap(updated, snapshot);
    SdMan.clearPathWriteLimit("/sections/0.bin.generation.anchors.tmp");
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 7,
          "failed write preserves the current map");
    anchorLut = 200;
    previousAnchorLut = 100;
    ReaderState::saveAnchorMap(updated, snapshot);
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 9, "new map is published");
    anchorLut = 100;
    check(ReaderState::anchorMapCurrent(snapshot), "matching previous snapshot is current");
    check(ReaderState::loadAnchorPage("/sections/0.bin", "heading", config) == 7,
          "matching previous snapshot resolves anchors");
    check(ReaderState::loadAnchorMap("/sections/0.bin", config).size() == 1,
          "matching previous snapshot supplies chapter ranges");
  }
  {
    const std::string primary = "/sections/0.bin.generation.anchors";
    const std::string backup = primary + ".bak";
    const auto contents = [](const std::string& path) { return SdMan.open(path.c_str()).getBuffer(); };
    anchorFixture(kAnchorMapVersion);
    const auto recovered = SdMan.getWrittenData(primary);
    anchorFixture(kAnchorMapVersion, 200);
    const auto stale = SdMan.getWrittenData(primary);
    SdMan.registerFile(backup, recovered);
    ContentParser updated;
    updated.anchors = {{"heading", 9}};
    anchorLut = 300;
    SdMan.setReadObserver([&](const char* path) {
      if (backup == path) SdMan.setOpenFileForReadFailCount(1);
    });
    ReaderState::saveAnchorMap(updated, snapshot);
    SdMan.setReadObserver({});
    check(contents(backup) == recovered, "read failure preserves recovered backup");
    check(contents(primary) == stale, "read failure preserves the unverified primary");
    SdMan.registerFile(primary, recovered);
    SdMan.registerFile(backup, stale);
    SdMan.setReadObserver([&](const char* path) {
      if (primary == path) SdMan.setOpenFileForReadFailCount(1);
    });
    ReaderState::saveAnchorMap(updated, snapshot);
    SdMan.setReadObserver({});
    check(contents(primary) == recovered, "read failure preserves a potentially matching primary");
    check(contents(backup) == stale, "unverified primary cannot replace backup");

    for (int cancelAt : {3, 4, 5}) {
      SdMan.registerFile(primary, recovered);
      SdMan.registerFile(backup, stale);
      int calls = 0;
      ReaderState::saveAnchorMap(updated, snapshot, [&] { return ++calls == cancelAt; });
      check(contents(primary) == recovered, "one-shot cancellation preserves primary");
      check(contents(backup) == stale, "one-shot cancellation preserves backup");
    }
    for (int cancelAt : {4, 5, 6}) {
      SdMan.registerFile(primary, stale);
      SdMan.registerFile(backup, recovered);
      int calls = 0;
      ReaderState::saveAnchorMap(updated, snapshot, [&] { return ++calls == cancelAt; });
      check(contents(primary) == stale, "cancellation during backup validation preserves primary");
      check(contents(backup) == recovered, "cancellation during backup validation preserves backup");
    }
    SdMan.remove(primary.c_str());
    SdMan.registerFile(backup, recovered);
    int calls = 0;
    ReaderState::saveAnchorMap(updated, snapshot, [&] { return ++calls == 3; });
    check(!SdMan.exists(primary), "cancellation prevents publication when primary is absent");
    check(contents(backup) == recovered, "cancellation preserves the only backup");
    anchorLut = 100;
    previousAnchorLut = 0;
  }
  std::puts("PASS: old metrics and anchor maps are rejected; current layout indexes load; stale anchors regenerate");
}
'''


def main():
    reader = (ROOT / "src/states/ReaderState.cpp").read_text()
    names = ("kMetricsIndexVersion", "kMetricsIndexFilename", "kAnchorMapMagic", "kAnchorMapVersion")
    constants = "\n".join(line for line in reader.splitlines()
                          if line.startswith("constexpr ") and any(name in line for name in names))
    harness = HARNESS.replace("@CONSTANTS@", constants)
    harness = harness.replace("@METRICS_READER@", block(reader, "bool readMetricsIndexFile("))
    harness = harness.replace("@ANCHOR_READERS@", block(reader, "static bool anchorMapValid(") + "\n" +
                              block(reader, "int ReaderState::loadAnchorPage(") + "\n" +
                              block(reader, "std::vector<std::pair<std::string, uint32_t>> ReaderState::loadAnchorMap(") +
                              "\n" + block(reader, "bool ReaderState::anchorMapCurrent(") + "\n" +
                              block(reader, "void ReaderState::saveAnchorMap(") + "\n" +
                              block(reader, "void ReaderState::createOrExtendCacheImpl("))
    with tempfile.TemporaryDirectory(prefix="papyrix-layout-indexes-") as directory:
        source = Path(directory) / "indexes.cpp"
        binary = Path(directory) / "indexes"
        source.write_text(harness)
        includes = ["test/mocks", "lib/Serialization/src", "lib/RenderTypes/src", "lib/EpdFont/src",
                    "lib/PageCache/src", "lib/BoardSupport/include", "src"]
        subprocess.run(["c++", "-std=c++17"] +
                       ["-I" + str(ROOT / path) for path in includes] + [str(source), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()

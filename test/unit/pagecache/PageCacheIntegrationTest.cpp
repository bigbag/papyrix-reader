#include <ContentParser.h>
#include <HtmlLayoutFingerprint.h>
#include <Page.h>
#include <PageCache.h>
#include <PageCachePolicy.h>
#include <RenderConfig.h>
#include <Serialization.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<PageCache>().pageCount()), uint32_t>,
              "PageCache page counts must exceed the 16-bit legacy limit");
static_assert(std::is_same_v<decltype(PageCache::ProbeResult{}.pageCount), uint32_t>,
              "probed page counts must preserve the on-disk width");

#include "SDCardManager.h"
#include "platform_stubs.h"
#include "test_utils.h"

// Page.cpp references image-page methods even though these tests serialize only
// empty pages. Keep the test target focused by supplying inert link stubs.
void ImageBlock::render(GfxRenderer&, int, int, int) const {}
bool ImageBlock::serialize(FsFile&) const { return false; }
std::unique_ptr<ImageBlock> ImageBlock::deserialize(FsFile&) { return nullptr; }

namespace {

class CountingParser final : public ContentParser {
 public:
  CountingParser(uint32_t totalPages, bool resumable) : totalPages_(totalPages), resumable_(resumable) {}

  bool parsePages(const std::function<void(std::unique_ptr<Page>)>& onPageComplete, uint32_t maxPages,
                  const AbortCallback& shouldAbort) override {
    uint32_t produced = 0;
    while (emittedPages_ < totalPages_ && (maxPages == 0 || produced < maxPages)) {
      if (shouldAbort && shouldAbort()) return false;
      auto page = std::make_unique<Page>();
      if (!positions.empty()) page->sourceEnd = positions.at(emittedPages_);
      if (!text.empty()) {
        std::vector<TextBlock::WordData> words = {{text.at(emittedPages_), 0, {}}};
        auto block = std::make_shared<TextBlock>(std::move(words), TextBlock::JUSTIFIED);
        page->elements.push_back(std::make_shared<PageLine>(block, 0, 0));
      }
      onPageComplete(std::move(page));
      ++emittedPages_;
      if (afterPage) afterPage();
      ++produced;
      if (failAfterPage) return reportFailureAsSuccess;
    }
    return true;
  }

  bool hasMoreContent() const override { return emittedPages_ < totalPages_; }
  bool canResume() const override { return resumable_ && emittedPages_ > 0; }
  void reset() override { emittedPages_ = 0; }
  bool requiresImageRebuild() const override { return retryImages; }
  uint32_t bytesConsumed() const override {
    return positions.empty() || !emittedPages_ ? 0 : positions.at(emittedPages_ - 1);
  }
  std::vector<std::string> text;
  std::vector<uint32_t> positions;
  bool retryImages = false;
  bool failAfterPage = false;
  bool reportFailureAsSuccess = false;
  std::function<void()> afterPage;

 private:
  uint32_t totalPages_;
  uint32_t emittedPages_ = 0;
  bool resumable_;
};

bool writeSyntheticCache(const char* path, const RenderConfig& config, uint32_t pageCount) {
  FsFile file;
  if (!SdMan.openFileForWrite("CACHE", path, file)) return false;

  constexpr uint8_t version = 30;
  constexpr uint32_t headerSize = 44;
  constexpr uint32_t lutOffset = 46;
  constexpr uint32_t pagePosition = headerSize;
  const uint8_t partial = 1;
  const uint32_t bytesConsumed = 1;
  const uint32_t totalBytes = 2;
  bool ok = serialization::writePodChecked(file, version) && serialization::writePodChecked(file, config.fontId) &&
            serialization::writePodChecked(file, config.lineCompression) &&
            serialization::writePodChecked(file, config.indentLevel) &&
            serialization::writePodChecked(file, config.spacingLevel) &&
            serialization::writePodChecked(file, config.paragraphAlignment) &&
            serialization::writePodChecked(file, config.hyphenation) &&
            serialization::writePodChecked(file, config.showImages) &&
            serialization::writePodChecked(file, config.viewportWidth) &&
            serialization::writePodChecked(file, config.viewportHeight) &&
            serialization::writePodChecked(file, pageCount) && serialization::writePodChecked(file, partial) &&
            serialization::writePodChecked(file, lutOffset) && serialization::writePodChecked(file, bytesConsumed) &&
            serialization::writePodChecked(file, totalBytes) &&
            serialization::writePodChecked(file, config.sourceFingerprint) &&
            serialization::writePodChecked(file, config.fontFingerprint) &&
            serialization::writePodChecked(file, uint8_t{0});
  const uint16_t emptyPageElements = 0;
  ok = ok && serialization::writePodChecked(file, emptyPageElements);
  for (uint32_t i = 0; ok && i < pageCount; ++i) {
    ok = serialization::writePodChecked(file, pagePosition);
  }
  ok = ok && file.sync();
  file.close();
  return ok;
}

bool readCommittedSpan(const char* path, uint32_t& pageCount, uint32_t& lutOffset, uint32_t& fileSize) {
  PageCache cache(path);
  if (!cache.loadRaw()) return false;
  FsFile file;
  if (!SdMan.openFileForRead("CACHE", cache.storagePath(), file)) return false;
  pageCount = cache.pageCount();
  lutOffset = cache.lutOffset();
  fileSize = static_cast<uint32_t>(file.size());
  return true;
}

}  // namespace

int main() {
  TestUtils::TestRunner runner("PageCacheIntegration");
  const RenderConfig config{};

  {
    SdMan.reset();
    constexpr const char* path = "/cache/book/sections/0.bin";
    CountingParser parser(1, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 0), "layout fixture is created");
    PageCache current(path);
    runner.expectTrue(current.loadRaw(), "the current layout remains readable without a config");
    std::string previousLayout = SdMan.getWrittenData(cache.storagePath());
    previousLayout[0] = 29;
    SdMan.setFileData(cache.storagePath(), previousLayout);
    SdMan.registerFile("/cache/book/progress.bin", "progress");
    SdMan.registerFile("/cache/book/bookmarks.bin", "bookmarks");
    SdMan.registerFile("/cache/book/images/usable.bmp", "bitmap");
    runner.expectFalse(PageCache::probe(path, config).valid, "version 29 does not supply page counts");
    PageCache raw(path);
    runner.expectFalse(raw.loadRaw(), "version 29 is not accepted by the raw loader");
    PageCache configured(path);
    runner.expectFalse(configured.load(config), "version 29 is not used for rendering");
    runner.expectTrue(SdMan.exists(path), "an obsolete section cache remains until replacement");
    runner.expectTrue(SdMan.exists("/cache/book/progress.bin"), "cache migration preserves reading progress");
    runner.expectTrue(SdMan.exists("/cache/book/bookmarks.bin"), "cache migration preserves bookmarks");
    runner.expectTrue(SdMan.exists("/cache/book/images/usable.bmp"), "cache migration preserves usable images");
  }

  for (const auto& [root, layout] : {std::pair{"/cache/epub_123", "/sections/0.bin"},
                                     std::pair{"/cache/html_123", "/pages_0.bin"}}) {
    SdMan.reset();
    const std::string base(root);
    const std::string path = base + layout;
    constexpr uint32_t source = 0x12345678u;
    auto previous = config;
    previous.sourceFingerprint = source ^ 0x48544D01u;
    CountingParser oldParser(1, false);
    PageCache oldCache(path);
    runner.expectTrue(oldCache.create(oldParser, previous, 0) && PageCache::probe(path, previous).valid,
                      "The previous HTML layout is readable with the previous configuration");
    SdMan.registerFile(base + "/progress.bin", "progress");
    SdMan.registerFile(base + "/bookmarks.bin", "bookmarks");

    auto revised = config;
    revised.sourceFingerprint = chapter_html::layoutFingerprint(source);
    PageCache replacement(path);
    runner.expectFalse(PageCache::probe(path, revised).valid, "Do not index page counts from the previous HTML layout");
    runner.expectFalse(replacement.load(revised), "Do not render pages from the previous HTML layout");
    CountingParser newParser(2, false);
    runner.expectTrue(replacement.create(newParser, revised, 0), "Replace the previous HTML layout");
    const auto rebuilt = PageCache::probe(path, revised);
    runner.expectTrue(rebuilt.valid && rebuilt.pageCount == 2, "Use the page counts from the rebuilt layout");
    runner.expectTrue(SdMan.exists((base + "/progress.bin").c_str()) && SdMan.exists((base + "/bookmarks.bin").c_str()),
                      "Replacing HTML layouts preserves progress and bookmarks");
  }

  for (uint8_t version : {27, 28, 29}) {
    SdMan.reset();
    constexpr const char* path = "/cache/old-layout.bin";
    runner.expectTrue(writeSyntheticCache(path, config, 4096), "large legacy layout is created");
    std::string old = SdMan.getWrittenData(path);
    old[0] = version;
    old.erase(43, 1);
    const uint32_t oldLut = 45;
    memcpy(old.data() + 23, &oldLut, sizeof(oldLut));
    SdMan.registerFile(path, old);
    PageCache cache(path);
    runner.expectFalse(cache.load(config), "old layout cannot supply pages");
    runner.expectTrue(gMockBufferReadCalls < 32, "legacy detection does not scan the page data");
    CountingParser replacement(2, false);
    runner.expectTrue(cache.create(replacement, config, 0), "new log appends after the old payload");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.loadPage(1), "new commit wins over the legacy prefix");
    std::string damaged = SdMan.getWrittenData(path);
    damaged.append(1024, '\0');
    SdMan.registerFile(path, damaged);
    PageCache interrupted(path);
    runner.expectFalse(interrupted.load(config, [] { return true; }), "cancellation stops damaged-tail recovery");
    runner.expectTrue(interrupted.load(config) && interrupted.loadPage(1), "a later load recovers the valid commit");
  }

  for (const uint32_t truncatedLut : {140u, 180u}) {
    SdMan.reset();
    constexpr const char* path = "/cache/truncated-legacy.bin";
    runner.expectTrue(writeSyntheticCache(path, config, 2), "legacy prefix fixture");
    auto prefix = SdMan.getWrittenData(path);
    prefix[0] = 29;
    prefix.resize(72);
    memcpy(prefix.data() + 23, &truncatedLut, sizeof(truncatedLut));
    SdMan.registerFile(path, prefix);
    CountingParser first(2, false);
    CountingParser second(3, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(first, config, 0) && cache.create(second, config, 0), "publish after truncation");
    auto log = SdMan.getWrittenData(path);
    if (truncatedLut == 180) {
      // The generation at byte 184 also looks like the last page offset.
      log.at(180) ^= 1;
    } else {
      log.back() ^= 1;
    }
    SdMan.registerFile(path, log);
    PageCache recovered(path);
    runner.expectTrue(recovered.load(config) && recovered.pageCount() == 2 && recovered.loadPage(1),
                      "a truncated legacy span cannot hide the previous commit");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/torn-pending.bin";
    runner.expectTrue(writeSyntheticCache(path, config, 2), "create legacy payload");
    auto prefix = SdMan.getWrittenData(path);
    prefix.resize(72);
    prefix[0] = 29;
    const uint32_t truncatedLut = 140;
    memcpy(prefix.data() + 23, &truncatedLut, sizeof(truncatedLut));
    SdMan.registerFile(path, prefix);
    PageCache cache(path);
    CountingParser first(2, false);
    CountingParser retry(3, false);
    runner.expectTrue(cache.create(first, config, 0), "publish a generation after the truncated payload");
    SdMan.setPathWriteLimit(path, 1);
    runner.expectFalse(cache.create(retry, config, 0), "tear the next pending record after one byte");
    SdMan.clearPathWriteLimit(path);
    retry.failAfterPage = true;
    runner.expectFalse(cache.create(retry, config, 0), "stop after publishing the next aligned pending record");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 2 && reopened.loadPage(1),
                      "padding a torn pending record cannot hide the committed generation");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/partial-first-parse.bin";
    CountingParser parser(3, false);
    parser.failAfterPage = parser.reportFailureAsSuccess = true;
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 0), "first parse retains a readable prefix");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.isPartial() && reopened.pageCount() == 1 &&
                          reopened.loadPage(0),
                      "an interrupted first layout keeps the first page without marking the chapter complete");
    const auto log = SdMan.getWrittenData(path);
    parser.reset();
    runner.expectFalse(reopened.extend(parser, 5), "a cold replay that stops at the same page fails");
    runner.expectTrue(log == SdMan.getWrittenData(path) && reopened.loadPage(0),
                      "a stalled replay does not republish the same partial prefix");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/early-suspension.bin";
    CountingParser initial(4, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 0), "create complete layout before early suspension");
    CountingParser suspended(8, true);
    suspended.failAfterPage = suspended.reportFailureAsSuccess = true;
    for (uint32_t limit : {0u, 6u}) {
      runner.expectFalse(cache.create(suspended, config, limit), "early resumable suspension cannot replace pages");
      PageCache reopened(path);
      runner.expectTrue(reopened.load(config) && !reopened.isPartial() && reopened.loadPage(3),
                        "suspended replacement leaves the complete layout selected");
    }
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/page-boundary.bin";
    CountingParser parser(2, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 0), "page boundary fixture is created");

    std::string bytes = SdMan.getWrittenData(cache.storagePath());
    uint32_t lutOffset = 0;
    memcpy(&lutOffset, bytes.data() + 23, sizeof(lutOffset));
    uint32_t wrongNextPage = 44;
    memcpy(bytes.data() + lutOffset + sizeof(uint32_t), &wrongNextPage, sizeof(wrongNextPage));
    SdMan.registerFile(cache.storagePath(), bytes);

    PageCache corrupted(path);
    runner.expectTrue(corrupted.load(config), "cache with in-range page boundary loads");
    runner.expectTrue(corrupted.loadPage(0) == nullptr, "page record must end at the next LUT boundary");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/fingerprint.bin";
    RenderConfig originalConfig{};
    originalConfig.sourceFingerprint = 0x12345678u;
    originalConfig.fontFingerprint = 0x89ABCDEFu;
    CountingParser parser(1, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, originalConfig, 0), "fingerprinted cache is created");

    RenderConfig replacedSource = originalConfig;
    replacedSource.sourceFingerprint ^= 1u;
    PageCache sourceMismatch(path);
    runner.expectFalse(sourceMismatch.load(replacedSource), "replaced source invalidates page cache");
    runner.expectTrue(SdMan.exists(path), "source mismatch keeps the committed cache");

    CountingParser recreatedParser(1, false);
    PageCache recreated(path);
    runner.expectTrue(recreated.create(recreatedParser, originalConfig, 0),
                      "font mismatch gets an independent cache fixture");
    RenderConfig replacedFont = originalConfig;
    replacedFont.fontFingerprint ^= 1u;
    PageCache fontMismatch(path);
    runner.expectFalse(fontMismatch.load(replacedFont), "replaced font invalidates page cache");
    runner.expectTrue(SdMan.exists(path), "font mismatch keeps the committed cache");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/probe.bin";
    runner.expectTrue(writeSyntheticCache(path, config, 1), "probe fixture is created");

    const auto validProbe = PageCache::probe(path, config);
    runner.expectTrue(validProbe.valid, "real probe accepts a matching cache");
    runner.expectEq(static_cast<uint32_t>(1), validProbe.pageCount, "real probe returns the page count");
    runner.expectTrue(validProbe.partial, "real probe returns partial state");

    RenderConfig mismatch = config;
    mismatch.fontFingerprint ^= 1u;
    runner.expectFalse(PageCache::probe(path, mismatch).valid, "real probe rejects a font mismatch");
    runner.expectTrue(SdMan.exists(path), "probe rejects without deleting the cache");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/cold-large.bin";
    CountingParser initialParser(1002, false);
    PageCache initialCache(path);
    runner.expectTrue(initialCache.create(initialParser, config, 1000), "large partial cache is created");
    runner.expectTrue(initialCache.isPartial(), "large initial cache remains partial");

    PageCache reloadedCache(path);
    runner.expectTrue(reloadedCache.load(config), "large partial cache reloads after parser reset");
    CountingParser coldParser(1002, false);
    runner.expectTrue(reloadedCache.extend(coldParser, 5), "cold extend continues beyond one thousand pages");
    runner.expectEq(static_cast<uint32_t>(1002), reloadedCache.pageCount(),
                    "cold extend preserves and appends all pages");
    runner.expectTrue(reloadedCache.loadPage(999) != nullptr, "cold extend keeps the former last page readable");
    runner.expectFalse(reloadedCache.isPartial(), "cold extend marks exhausted content complete");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/lut-size-overflow.bin";
    runner.expectTrue(writeSyntheticCache(path, config, 1), "LUT overflow legacy fixture is created");
    std::string bytes = SdMan.getWrittenData(path);
    constexpr size_t kPageCountOffset = 18;
    const uint32_t overflowingPageCount = UINT32_C(1) << 30;
    memcpy(bytes.data() + kPageCountOffset, &overflowingPageCount, sizeof(overflowingPageCount));
    SdMan.registerFile(path, bytes);

    PageCache corrupted(path);
    runner.expectFalse(corrupted.load(config), "page count whose LUT byte size overflows is rejected");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/background-read-ahead.bin";
    CountingParser parser(12, true);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 5), "background read-ahead fixture is created");
    runner.expectTrue(cache.isPartial(), "background read-ahead fixture is partial");
    runner.expectFalse(cache.needsExtension(0), "foreground threshold is not reached on the first page");

    if (page_cache::backgroundShouldExtend(true, cache.isPartial(), parser.canResume(), cache.pageCount(), 0)) {
      runner.expectTrue(cache.extend(parser, PageCache::DEFAULT_CACHE_CHUNK),
                        "background path extends a partial cache before the foreground threshold");
    }
    runner.expectEq(static_cast<uint32_t>(10), cache.pageCount(), "background path appends the next read-ahead chunk");
    runner.expectTrue(cache.loadPage(4) != nullptr, "hot extend keeps the former last page readable");
    runner.expectTrue(cache.isPartial(), "background path leaves remaining content partial");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/wide-load.bin";
    runner.expectTrue(writeSyntheticCache(path, config, 70000), "wide cache fixture is written");
    PageCache cache(path);
    runner.expectTrue(cache.load(config), "real cache load accepts more than 65535 LUT entries");
    runner.expectEq(static_cast<uint32_t>(70000), cache.pageCount(), "real cache load preserves wide page count");
    runner.expectTrue(cache.loadPage(69999) != nullptr, "wide cache loads a page through its 32-bit LUT");
    CountingParser parser(70001, false);
    runner.expectTrue(cache.extend(parser, 5), "cold extend resumes beyond the legacy page limit");
    runner.expectEq(static_cast<uint32_t>(70001), cache.pageCount(), "cold extend preserves the wide page count");
    runner.expectTrue(cache.loadPage(70000) != nullptr, "cold extend commits the appended wide-index page");
    uint32_t committedCount = 0;
    uint32_t committedLut = 0;
    uint32_t committedSize = 0;
    runner.expectTrue(readCommittedSpan(path, committedCount, committedLut, committedSize),
                      "cold extend header remains readable");
    runner.expectEq(static_cast<uint32_t>(70001), committedCount, "cold extend header count is committed");
    runner.expectEq(committedLut + committedCount * static_cast<uint32_t>(sizeof(uint32_t)), committedSize,
                    "cold extend commits a complete LUT span");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/hot-header-rollback.bin";
    CountingParser parser(4, true);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "hot header rollback fixture is created");

    uint32_t oldCount = 0;
    uint32_t oldLut = 0;
    uint32_t oldSize = 0;
    runner.expectTrue(readCommittedSpan(path, oldCount, oldLut, oldSize), "hot committed header is readable");
    PageCache::setFailHeaderCommitOnce(true);
    runner.expectFalse(cache.extend(parser, 2), "hot partial header commit fails");
    runner.expectTrue(SdMan.exists(path), "hot header rollback preserves the cache file");

    PageCache recovered(path);
    runner.expectTrue(recovered.load(config), "hot header rollback restores a readable cache");
    runner.expectEq(oldCount, recovered.pageCount(), "hot header rollback restores page count");
    runner.expectTrue(recovered.isPartial(), "hot header rollback restores partial state");
    runner.expectTrue(recovered.loadPage(oldCount - 1) != nullptr, "hot header rollback preserves the last page");
    uint32_t recoveredCount = 0;
    uint32_t recoveredLut = 0;
    uint32_t recoveredSize = 0;
    runner.expectTrue(readCommittedSpan(path, recoveredCount, recoveredLut, recoveredSize),
                      "hot rolled-back span is readable");
    runner.expectEq(oldLut, recoveredLut, "hot header rollback restores LUT offset");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/cold-header-rollback.bin";
    CountingParser initialParser(4, false);
    PageCache initialCache(path);
    runner.expectTrue(initialCache.create(initialParser, config, 2), "cold header rollback fixture is created");

    PageCache cache(path);
    runner.expectTrue(cache.load(config), "cold header rollback fixture reloads");
    uint32_t oldCount = 0;
    uint32_t oldLut = 0;
    uint32_t oldSize = 0;
    runner.expectTrue(readCommittedSpan(path, oldCount, oldLut, oldSize), "cold committed header is readable");
    CountingParser coldParser(4, false);
    PageCache::setFailHeaderCommitOnce(true);
    runner.expectFalse(cache.extend(coldParser, 2), "cold partial header commit fails");
    runner.expectTrue(SdMan.exists(path), "cold header rollback preserves the cache file");

    PageCache recovered(path);
    runner.expectTrue(recovered.load(config), "cold header rollback restores a readable cache");
    runner.expectEq(oldCount, recovered.pageCount(), "cold header rollback restores page count");
    runner.expectTrue(recovered.isPartial(), "cold header rollback restores partial state");
    runner.expectTrue(recovered.loadPage(oldCount - 1) != nullptr, "cold header rollback preserves the last page");
    uint32_t recoveredCount = 0;
    uint32_t recoveredLut = 0;
    uint32_t recoveredSize = 0;
    runner.expectTrue(readCommittedSpan(path, recoveredCount, recoveredLut, recoveredSize),
                      "cold rolled-back span is readable");
    runner.expectEq(oldLut, recoveredLut, "cold header rollback restores LUT offset");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/hot-seek-end-failure.bin";
    CountingParser parser(4, true);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "hot seek failure fixture is created");

    SdMan.setSeekEndResult(false);
    runner.expectFalse(cache.extend(parser, 2), "hot extend reports seek-to-end failure");
    SdMan.setSeekEndResult(true);
    runner.expectTrue(SdMan.exists(path), "seek-to-end failure preserves the cache file");
    PageCache recovered(path);
    runner.expectTrue(recovered.load(config), "cache remains readable after seek-to-end failure");
    runner.expectEq(static_cast<uint32_t>(2), recovered.pageCount(),
                    "seek-to-end failure preserves committed page count");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/rollback-sync-failure.bin";
    CountingParser parser(4, true);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "rollback sync failure fixture is created");

    SdMan.setSyncResult(false);
    runner.expectFalse(cache.extend(parser, 2), "extension fails when payload cannot sync");
    SdMan.setSyncResult(true);
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 2 && reopened.loadPage(1),
                      "failed payload sync keeps committed pages readable");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/rollback.bin";
    CountingParser parser(4, true);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "rollback fixture cache is created");
    runner.expectTrue(cache.isPartial(), "rollback fixture cache is partial");

    // Fail the second appended page after the first one has already reached
    // the file. The cache must not commit a parser position with a missing page.
    PageCache::setFailSerializeInterval(2);
    runner.expectFalse(cache.extend(parser, 2), "hot extend reports append failure");
    PageCache::setFailSerializeInterval(0);
    runner.expectTrue(SdMan.exists(path), "failed append preserves the previous cache file");

    PageCache recovered(path);
    runner.expectTrue(recovered.load(config), "previous cache remains readable after failed append");
    runner.expectEq(static_cast<uint32_t>(2), recovered.pageCount(), "rollback keeps the committed page count");
    runner.expectTrue(recovered.isPartial(), "rollback keeps the committed partial state");
    runner.expectTrue(recovered.extend(parser, 2), "retry restarts the parser from the committed cache boundary");
    runner.expectEq(static_cast<uint32_t>(4), recovered.pageCount(), "retry recovers every source page");
    runner.expectFalse(recovered.isPartial(), "successful retry completes the cache");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/reflow.bin";
    CountingParser initial(4, false);
    initial.text = {"image", "A", "B", "C"};
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 2), "cache stores the original image and first text page");
    CountingParser replay(3, false);
    replay.retryImages = true;
    replay.text = {"[Image] A", "B", "C"};
    const auto original = SdMan.getWrittenData(cache.storagePath());
    CountingParser lateFailure(5, false);
    unsigned emitted = 0;
    lateFailure.afterPage = [&] { lateFailure.retryImages = ++emitted >= 3; };
    runner.expectFalse(cache.extend(lateFailure, 2, nullptr, false), "late image failure rejects speculative pages");
    runner.expectFalse(cache.extend(replay, 2, nullptr, false), "read-ahead defers a changed replay");
    runner.expectFalse(cache.extend(replay, 2, nullptr, false), "repeated speculative replay remains deferred");
    runner.expectTrue(original == SdMan.getWrittenData(cache.storagePath()), "deferred replay leaves no page tail");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 2 && reopened.loadPage(1),
                      "read-ahead preserves the displayed prefix");
    runner.expectTrue(reopened.extend(replay, 2), "required page growth rebuilds the changed layout");
    PageCache rebuilt(path);
    runner.expectTrue(rebuilt.load(config) && rebuilt.requiresImageRebuild() && rebuilt.pageCount() == 3,
                      "replacement retains retry status");
    std::string text;
    for (uint32_t i = 0; i < rebuilt.pageCount(); ++i) {
      auto page = rebuilt.loadPage(i);
      if (page && !page->elements.empty()) {
        text += static_cast<PageLine&>(*page->elements.front()).getTextBlock().getWords().front().word;
      }
    }
    runner.expectTrue(text == "[Image] ABC", "cold replay does not skip text after a changed image");
  }

  for (bool hot : {false, true}) {
    SdMan.reset();
    constexpr const char* path = "/cache/source-boundary.bin";
    CountingParser initial(4, hot);
    initial.retryImages = true;
    initial.positions = {1, 2, 3, 4};
    initial.text = {"A", "[Image: 例]", "B", "C"};
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, hot ? 1 : 2), "store the source boundary");
    if (hot) runner.expectTrue(cache.extend(initial, 1), "advance the boundary on hot extension");
    PageCache reopened(path);
    CountingParser recovered(3, false);
    recovered.positions = {1, 3, 4};
    recovered.text = {"A", "B", "C"};
    PageCache::PageTurn turn;
    runner.expectTrue(reopened.load(config) && reopened.create(recovered, config, 3, 0, nullptr, false, &turn),
                      "recover a placeholder as a skipped decorative image");
    const auto page = reopened.loadPage(turn.resolve(reopened, 2));
    runner.expectTrue(page && !page->elements.empty() &&
                          static_cast<const PageLine&>(*page->elements.front()).getTextBlock().getWords()[0].word == "B",
                      "the next turn starts with the first unread word");
  }

  enum class CommitFault { ShortWrite, Sync, Close };
  for (const auto fault : {CommitFault::ShortWrite, CommitFault::Sync, CommitFault::Close}) {
    SdMan.reset();
    constexpr const char* path = "/cache/reflow-commit.bin";
    PageCache cache(path);
    CountingParser original(4, false);
    original.positions = {1, 2, 3, 4};
    original.text = {"Image", "A", "B", "C"};
    runner.expectTrue(cache.create(original, config, 2), "cache through A before image failure");
    CountingParser replacement(3, false);
    replacement.positions = {2, 3, 4};
    replacement.text = {"[Image] A", "B", "C"};
    replacement.afterPage = [&] {
      if (fault == CommitFault::ShortWrite) SdMan.setPathWriteLimit(path, 1);
      if (fault == CommitFault::Sync) SdMan.setPathSyncResult(path, false);
      if (fault == CommitFault::Close) SdMan.setCloseResult(false);
    };
    PageCache::PageTurn turn;
    runner.expectFalse(cache.create(replacement, config, 0, 0, nullptr, false, &turn),
                       "report publication errors even when the replacement reaches storage");
    SdMan.clearPathWriteLimit(path);
    SdMan.setPathSyncResult(path, true);
    SdMan.setCloseResult(true);
    runner.expectTrue(cache.load(config), "recover the committed layout after a publication fault");
    const int next = turn.resolve(cache, 2);
    if (fault == CommitFault::ShortWrite) {
      runner.expectTrue(cache.pageCount() == 2 && next == 2, "keep the original request after a torn commit");
    } else {
      const auto page = cache.loadPage(next);
      runner.expectTrue(page && !page->elements.empty() &&
                            static_cast<const PageLine&>(*page->elements.front()).getTextBlock().getWords()[0].word == "B",
                        "the recovered layout continues at B after an ambiguous commit");
    }
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/image-retry.bin";
    CountingParser parser(1, false);
    parser.retryImages = true;
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 0), "transient image failure still creates readable pages");
    runner.expectTrue(cache.loadPage(0) != nullptr, "placeholder layout remains readable in the current session");
    PageCache rollback(path);
    runner.expectTrue(rollback.load(config), "failed-extension recovery retains the committed retry cache");
    runner.expectTrue(rollback.loadPage(0) != nullptr, "rollback reload keeps the committed page readable");
    PageCache retry(path);
    runner.expectTrue(retry.load(config), "ordinary load retains a retry-marked section");
    runner.expectTrue(retry.loadPage(0) != nullptr, "ordinary load keeps the committed page readable");
    CountingParser stillFailing(2, false);
    stillFailing.retryImages = true;
    runner.expectFalse(retry.create(stillFailing, config, 0, 0, nullptr, true),
                       "a failed image-only retry does not publish a new layout");
    PageCache preserved(path);
    runner.expectTrue(preserved.load(config) && preserved.storagePath() == cache.storagePath() &&
                          preserved.pageCount() == 1 && preserved.loadPage(0),
                      "the previous retry snapshot remains selected");
    CountingParser cleanParser(1, false);
    PageCache rebuilt(path);
    runner.expectTrue(rebuilt.create(cleanParser, config, 0), "recovered image layout rebuilds from the section start");
    PageCache recovered(path);
    runner.expectTrue(recovered.load(config), "recovered image layout remains stable on the following load");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/image-retry-cold.bin";
    CountingParser parser(4, true);
    parser.retryImages = true;
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "retryable partial cache is created");
    runner.expectTrue(cache.isPartial(), "retryable partial cache retains more content");
    parser.reset();
    parser.retryImages = false;
    runner.expectFalse(cache.extend(parser, 2), "cold retry preserves committed pages and defers rebuilding");
    runner.expectEq(uint32_t{2}, cache.pageCount(), "deferred cold retry keeps the committed page count");
    PageCache retry(path);
    runner.expectTrue(retry.load(config), "ordinary load retains the retry-marked partial cache");
    CountingParser cleanParser(4, false);
    PageCache rebuilt(path);
    runner.expectTrue(rebuilt.create(cleanParser, config, 0), "next load rebuild succeeds from page zero");
    runner.expectEq(uint32_t{4}, rebuilt.pageCount(), "ordinary-load retry publishes the complete chapter");
    PageCache recovered(path);
    runner.expectTrue(recovered.load(config), "cold retry clears the retry state after a clean rebuild");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/image-retry-cold-preserved.bin";
    CountingParser parser(4, true);
    parser.retryImages = true;
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "cold retry preservation fixture is created");
    PageCache reloaded(path);
    runner.expectTrue(reloaded.load(config), "cold retry cache loads in the current session");
    CountingParser cleanParser(4, false);
    runner.expectFalse(reloaded.extend(cleanParser, 2), "cold image retry defers extension");
    runner.expectTrue(SdMan.exists(path), "deferred cold image retry preserves the committed cache file");
    PageCache committed(path);
    runner.expectTrue(committed.load(config), "committed retry cache survives deferred cold extension");
    runner.expectEq(uint32_t{2}, committed.pageCount(), "deferred cold extension preserves committed pages");
    runner.expectTrue(committed.isPartial(), "deferred cold extension preserves partial state");
    runner.expectTrue(committed.loadPage(0) != nullptr, "deferred cold extension keeps a committed page readable");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/image-retry-hot.bin";
    CountingParser parser(4, true);
    parser.retryImages = true;
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "hot retry fixture is created");
    runner.expectTrue(cache.extend(parser, 2), "hot extend retains retry-marked pages");
    runner.expectEq(uint32_t{4}, cache.pageCount(), "hot retry extend publishes all pages");
    runner.expectTrue(PageCache::probe(path, config).valid, "probe accepts a retry-marked cache");
    PageCache current(path);
    runner.expectTrue(current.load(config), "current session accepts a retry-marked cache");
    PageCache ordinary(path);
    runner.expectTrue(ordinary.load(config), "ordinary load accepts a retry-marked cache");

    SdMan.reset();
    CountingParser rollbackParser(4, true);
    rollbackParser.retryImages = true;
    PageCache rollbackCache(path);
    runner.expectTrue(rollbackCache.create(rollbackParser, config, 2), "hot retry rollback fixture is created");
    PageCache::setFailHeaderCommitOnce(true);
    runner.expectFalse(rollbackCache.extend(rollbackParser, 2), "hot retry header failure rolls back");
    PageCache rolledBack(path);
    runner.expectTrue(rolledBack.load(config), "hot retry rollback preserves readable pages");
    runner.expectEq(uint32_t{2}, rolledBack.pageCount(), "hot retry rollback preserves committed page count");
    PageCache rejected(path);
    runner.expectTrue(rejected.load(config) && rejected.requiresImageRebuild(), "rollback preserves the retry flag");
  }

  for (bool partial : {false, true}) {
    for (int failure = 0; failure < 12; ++failure) {
      if (failure >= 4 && failure < 8) continue;
      SdMan.reset();
      constexpr const char* path = "/cache/retry-replacement.bin";
      CountingParser initial(5, false);
      initial.retryImages = true;
      PageCache seed(path);
      runner.expectTrue(seed.create(initial, config, partial ? 2 : 0), "replacement fixture is created");
      const std::string committed = SdMan.getWrittenData(seed.storagePath());
      PageCache cache(path);
      runner.expectTrue(cache.load(config), "replacement fixture reopens");
      CountingParser replacement(8, false);
      if (failure == 1) PageCache::setFailSerializeInterval(1);
      if (failure == 8) replacement.failAfterPage = true;
      if (failure == 9) SdMan.setWriteLimit(3);
      if (failure == 11) {
        replacement.failAfterPage = true;
        replacement.reportFailureAsSuccess = true;
      }
      if (failure == 2) PageCache::setFailHeaderCommitOnce(true);
      if (failure == 3) SdMan.setSyncResult(false);
      const std::string oldPayload = seed.storagePath();
      auto abort = [&] { return failure == 0 || (failure == 10 && !replacement.hasMoreContent()); };
      runner.expectFalse(cache.create(replacement, config, 8, 0, abort), "failed replacement reports failure");
      PageCache::setFailSerializeInterval(0);
      SdMan.setSyncResult(true);
      runner.expectTrue(cache.loadPage(0) != nullptr, "failed replacement keeps in-memory pages readable");
      PageCache reopened(path);
      runner.expectTrue(reopened.load(config), "failed replacement reopens committed cache");
      runner.expectEq(partial ? uint32_t{2} : uint32_t{5}, reopened.pageCount(), "committed count remains unchanged");
      runner.expectTrue(reopened.loadPage(0) != nullptr, "failed replacement preserves a committed page");
      runner.expectTrue(SdMan.getWrittenData(oldPayload) == committed, "failed replacement preserves committed bytes");
    }
  }

  for (bool afterMutation : {false, true}) {
    SdMan.reset();
    constexpr const char* path = "/cache/cleanup-failure.bin";
    CountingParser initial(2, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 0), "cleanup fixture is created");
    const std::string previous = cache.storagePath();
    CountingParser second(2, false);
    runner.expectTrue(cache.create(second, config, 0), "cleanup fixture keeps a recovery generation");
    if (afterMutation)
      SdMan.failRemoveAfterMutation(previous);
    else
      SdMan.failRemoveBeforeMutation(previous);
    CountingParser replacement(3, false);
    runner.expectTrue(cache.create(replacement, config, 0), "cleanup failure does not undo publication");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 3 && reopened.loadPage(2),
                      "cleanup failure keeps the replacement readable");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/damaged-tail.bin";
    PageCache cache(path);
    CountingParser first(1, false);
    runner.expectTrue(cache.create(first, config, 0), "create oldest generation");
    const std::string oldest = cache.storagePath();
    CountingParser second(3, true);
    runner.expectTrue(cache.create(second, config, 1) && cache.extend(second, 2), "extend recovery generation");
    const std::string recovery = cache.storagePath();
    PageCache::Snapshot displayed;
    displayed.capture(cache);
    auto payload = SdMan.getWrittenData(recovery);
    if (payload.size() <= 22) return 1;
    payload[22] = static_cast<char>(0xff);
    SdMan.registerFile(recovery, payload);
    runner.expectTrue(cache.loadPage(2) != nullptr, "The committed partial flag takes precedence over the payload");
    SdMan.registerFile(recovery + ".anchors", "anchors");
    CountingParser third(4, false);
    runner.expectTrue(cache.create(third, config, 0), "publish third generation");
    runner.expectTrue(displayed.loadPage(2) && !displayed.loadPage(3),
                      "The overlay reads the displayed layout after a replacement");
    runner.expectFalse(SdMan.exists(oldest), "only the preceding generation stays on disk");
    std::string log = SdMan.getWrittenData(path);
    log.back() ^= 1;
    SdMan.registerFile(path, log);
    PageCache recovered(path);
    runner.expectTrue(recovered.load(config) && recovered.storagePath() == recovery && recovered.pageCount() == 3 &&
                          recovered.loadPage(2) && SdMan.exists(recovery + ".anchors"),
                      "a damaged final commit recovers the previous pages and anchors");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/legacy-alias.bin";
    runner.expectTrue(writeSyntheticCache(path, config, 1), "legacy cache is created");
    SdMan.aliasFile(path, std::string(path) + ".bak");
    SdMan.aliasFile(path, std::string(path) + ".tmp");
    PageCache legacy(path);
    runner.expectTrue(legacy.load(config) && legacy.loadPage(0), "legacy aliases load without mutation");
    CountingParser replacement(2, false);
    runner.expectTrue(legacy.create(replacement, config, 0), "legacy cache migrates to a new generation");
    runner.expectTrue(SdMan.exists(std::string(path) + ".bak") && SdMan.exists(std::string(path) + ".tmp"),
                      "legacy aliases are not deleted");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 2 && reopened.loadPage(1),
                      "new generation wins over legacy aliases");
  }

  for (bool syncFailure : {false, true}) {
    SdMan.reset();
    constexpr const char* path = "/cache/torn-publication.bin";
    CountingParser initial(2, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 0), "publication fault fixture is created");
    CountingParser replacement(3, false);
    replacement.afterPage = [&] {
      if (syncFailure)
        SdMan.setPathSyncResult(path, false);
      else
        SdMan.setPathWriteLimit(path, 7);
    };
    runner.expectFalse(cache.create(replacement, config, 0), "publication fault reports failure");
    SdMan.clearPathWriteLimit(path);
    SdMan.setPathSyncResult(path, true);
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config), "publication fault leaves a readable selection");
    runner.expectTrue((reopened.pageCount() == 2 || (syncFailure && reopened.pageCount() == 3)) &&
                          reopened.loadPage(reopened.pageCount() - 1),
                      "publication fault selects a complete old or new generation");
    CountingParser retry(4, false);
    runner.expectTrue(reopened.create(retry, config, 0), "publication retries after a torn tail");
    PageCache retried(path);
    runner.expectTrue(retried.load(config) && retried.pageCount() == 4 && retried.loadPage(3),
                      "a later publication wins");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/first-open.bin";
    PageCache cache(path);
    bool missing = false;
    runner.expectTrue(!cache.load(config, nullptr, &missing) && missing, "Both cache files are absent");
    const auto backup = std::string(path) + ".bak";
    runner.expectTrue(writeSyntheticCache(backup.c_str(), config, 1), "Create a backup without a primary");
    SdMan.setOpenFailCount(2);
    SdMan.setOpenFileForReadFailCount(1);
    runner.expectTrue(!cache.load(config, nullptr, &missing) && !missing, "A failed backup lookup stays retryable");
    runner.expectTrue(cache.load(config) && cache.storagePath() == backup && cache.loadPage(0),
                      "A retry recovers the backup");
    SdMan.remove(backup.c_str());
    runner.expectTrue(writeSyntheticCache(path, config, 1), "Create a chapter after a miss");
    SdMan.setFailBufferReadAfter(0);
    runner.expectTrue(!cache.load(config, nullptr, &missing) && !missing, "An SD error is not a cache miss");
    SdMan.setFailBufferReadAfter(SIZE_MAX);
    runner.expectTrue(cache.load(config) && cache.loadPage(0), "Retry reads the original chapter");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/legacy-backup.bin";
    const std::string backup = std::string(path) + ".bak";
    runner.expectTrue(writeSyntheticCache(backup.c_str(), config, 1), "legacy backup is created");
    SdMan.registerFile(path, "unfinished");
    SdMan.aliasFile(backup, std::string(path) + ".tmp");
    const std::string before = SdMan.getWrittenData(backup);
    PageCache cache(path);
    runner.expectTrue(cache.load(config) && cache.storagePath() == backup && cache.loadPage(0),
                      "legacy backup loads without restoring aliases");
    CountingParser failed(2, false);
    runner.expectFalse(cache.create(failed, config, 0, 0, [] { return true; }), "cancelled migration reports failure");
    runner.expectTrue(SdMan.getWrittenData(backup) == before && cache.loadPage(0),
                      "cancelled migration does not free the shared backup clusters");
  }

  for (bool syncFailure : {false, true}) {
    SdMan.reset();
    constexpr const char* path = "/cache/extension-publication.bin";
    CountingParser parser(4, true);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "extension publication fixture is created");
    parser.afterPage = [&] {
      if (syncFailure)
        SdMan.setPathSyncResult(path, false);
      else
        SdMan.setPathWriteLimit(path, 7);
    };
    runner.expectFalse(cache.extend(parser, 2), "failed snapshot publication reports failure");
    SdMan.clearPathWriteLimit(path);
    SdMan.setPathSyncResult(path, true);
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config), "extension publication leaves a readable snapshot");
    runner.expectTrue((reopened.pageCount() == 2 || (syncFailure && reopened.pageCount() == 4)) &&
                          reopened.loadPage(reopened.pageCount() - 1),
                      "extension publication selects a complete old or new page range");
  }

  for (bool resumable : {false, true}) {
    SdMan.reset();
    constexpr const char* path = "/cache/cancel.bin";
    CountingParser parser(4, resumable);
    PageCache cache(path);
    runner.expectTrue(cache.create(parser, config, 2), "cancellation fixture is created");
    const unsigned errors = testLogErrorCount;
    bool cancelled = false;
    parser.afterPage = [&] { cancelled = true; };
    runner.expectFalse(cache.extend(parser, 2, [&] { return std::exchange(cancelled, false); }),
                       "one-shot cancellation stops the extension");
    runner.expectTrue(testLogErrorCount == errors, "cancelling an extension is not a parse error");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 2 && reopened.loadPage(1),
                      "cancellation preserves the committed snapshot");
  }

  for (bool parseFailure : {false, true}) {
    SdMan.reset();
    PageCache cache("/cache/stop-during-parse.bin");
    CountingParser parser(4, false);
    bool stop = false;
    parser.afterPage = [&] { stop = true; };
    parser.failAfterPage = parseFailure;
    const unsigned errors = testLogErrorCount;
    runner.expectFalse(cache.create(parser, config, 4, 0, [&] { return stop; }), "discard interrupted page data");
    runner.expectTrue((testLogErrorCount > errors) == parseFailure, "report a parse error only if it precedes a stop");
    runner.expectTrue(cache.pageCount() == 0 && !cache.load(config), "interrupted creation publishes no pages");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/write-open-retry.bin";
    CountingParser initial(2, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 0), "write retry fixture is created");
    SdMan.failPathWriteOpens(path, 1);
    CountingParser replacement(3, false);
    runner.expectTrue(cache.create(replacement, config, 0), "transient log write-open failure is retried");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 3 && reopened.loadPage(2),
                      "write-open retry publishes all replacement pages");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/generation-publication.bin";
    CountingParser initial(2, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 0), "generation fixture is created");
    const std::string oldPayload = cache.storagePath();
    const std::string oldBytes = SdMan.getWrittenData(oldPayload);
    SdMan.registerFile(std::string(path) + ".bak", oldBytes);
    SdMan.failNextExists(path);
    CountingParser replacement(3, false);
    runner.expectTrue(cache.create(replacement, config, 0), "replacement does not depend on exists");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 3 && reopened.loadPage(2),
                      "committed generation wins over a stale backup");
    runner.expectTrue(reopened.clear(), "clear publishes a tombstone");
    PageCache cleared(path);
    runner.expectFalse(cleared.load(config), "clear masks both the generation and backup");
    CountingParser again(1, false);
    runner.expectTrue(cleared.create(again, config, 0), "create succeeds after clear");
    PageCache recreated(path);
    runner.expectTrue(recreated.load(config) && recreated.pageCount() == 1 && recreated.loadPage(0),
                      "recreated generation is readable");
  }

  {
    SdMan.reset();
    constexpr const char* path = "/cache/pending-generation.bin";
    CountingParser initial(2, false);
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 0), "pending fixture is created");
    const auto oldPayload = cache.storagePath();
    CountingParser failed(3, false);
    PageCache::setFailSerializeInterval(1);
    runner.expectFalse(cache.create(failed, config, 0), "failed payload remains unpublished");
    PageCache::setFailSerializeInterval(0);
    PageCache pending(path);
    runner.expectTrue(pending.load(config) && pending.storagePath() == oldPayload && pending.loadPage(1),
                      "pending record keeps the committed payload");
    CountingParser replacement(3, false);
    runner.expectTrue(pending.create(replacement, config, 0), "publication succeeds after a pending record");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.pageCount() == 3 && reopened.loadPage(2),
                      "later commit wins after a pending record");
  }

  for (const bool backup : {false, true}) {
    SdMan.reset();
    constexpr const char* path = "/cache/legacy-direct-create.bin";
    const std::string legacyPath = backup ? std::string(path) + ".bak" : path;
    runner.expectTrue(writeSyntheticCache(legacyPath.c_str(), config, 2), "legacy direct-create fixture is written");
    PageCache cache(path);
    runner.expectTrue(cache.load(config) && cache.loadPage(1), "legacy direct-create prefix is readable");

    CountingParser failed(4, false);
    failed.failAfterPage = true;
    runner.expectFalse(cache.create(failed, config, 4, 2), "failed legacy direct create preserves the prefix");
    PageCache preserved(path);
    runner.expectTrue(preserved.load(config) && preserved.pageCount() == 2 && preserved.loadPage(1),
                      "legacy direct-create failure reopens the committed prefix");

    CountingParser parser(4, false);
    runner.expectTrue(cache.create(parser, config, 4, 2), "direct create migrates a legacy prefix");
    runner.expectTrue(cache.pageCount() == 4 && cache.loadPage(0) && cache.loadPage(3),
                      "direct legacy create exposes both old and new pages");
    PageCache reopened(path);
    runner.expectTrue(
        reopened.load(config) && reopened.pageCount() == 4 && reopened.loadPage(0) && reopened.loadPage(3),
        "direct legacy create publishes a readable generation");
  }

  return runner.allPassed() ? 0 : 1;
}

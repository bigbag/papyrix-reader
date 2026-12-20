#!/usr/bin/env python3
"""Check cache ownership when background parsing stops before it starts."""

import subprocess
import tempfile
from pathlib import Path

from test_reader_resume import block

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r'''
#include <cassert>
#include <climits>
#include <ContentParser.h>
#include <Page.h>
#include <PageCache.h>
#include <PageCachePolicy.h>
#include <RenderConfig.h>
#include <SDCardManager.h>
#include <Serialization.h>
#include <platform_stubs.h>

#define TAG "TEST"
@CONSTANTS@

void ImageBlock::render(GfxRenderer&, int, int, int) const {}
@IMAGE_RECORDS@

class Parser : public ContentParser {
 public:
  bool parsePages(const std::function<void(std::unique_ptr<Page>)>& emit, uint32_t maxPages,
                  const AbortCallback& abort) override {
    if (onParse) onParse();
    uint32_t made = 0;
    while (hasMoreContent() && (maxPages == 0 || made < maxPages)) {
      if (abort && abort()) return false;
      auto page = std::make_unique<Page>();
      if (!words.empty() && words.at(emitted).empty()) {
        auto image = std::make_shared<ImageBlock>("/cache/image.bmp", 100, 400);
        page->elements.push_back(std::make_shared<PageImage>(image, 0, 0));
      } else if (!words.empty()) {
        std::vector<TextBlock::WordData> data;
        for (const auto& word : words.at(emitted)) data.push_back({word, 0, {}});
        auto block = std::make_shared<TextBlock>(std::move(data), TextBlock::JUSTIFIED);
        page->elements.push_back(std::make_shared<PageLine>(block, 0, 0));
      }
      if (!words.empty()) {
        position += words[emitted].empty() ? 1 : words[emitted].size();
        page->sourceEnd = position;
      }
      emit(std::move(page));
      ++emitted;
      ++made;
    }
    return true;
  }
  std::vector<std::vector<std::string>> words;
  bool hasMoreContent() const override { return emitted < (words.empty() ? 10 : words.size()); }
  bool canResume() const override { return emitted > 0; }
  void reset() override { emitted = position = 0; ++resets; }
  bool requiresImageRebuild() const override { return retryImages; }
  uint32_t bytesConsumed() const override { return position; }
  const std::vector<std::pair<std::string, uint32_t>>& getAnchorMap() const override { return anchors; }
  std::vector<std::pair<std::string, uint32_t>> anchors;
  bool retryImages = false;
  std::function<void()> onParse;
  uint32_t emitted = 0;
  uint32_t position = 0;
  unsigned resets = 0;
};

enum class ContentType { Epub, Fb2, Markdown, Html, Txt, Xtc };
struct Epub {
  size_t count = 1;
  size_t getSpineItemsCount() const { return count; }
  struct TocItem { std::string anchor; };
  TocItem getTocItem(int) const { return {"late"}; }
  std::string getCachePath() const { return "/cache"; }
};
struct Provider {
  Epub epub;
  Epub* getEpub() { return &epub; }
  const Epub* getEpub() const { return &epub; }
  Epub* getEpubShared() { return &epub; }
  Provider* getFb2() { return this; }
  size_t getSectionCount() const { return epub.count; }
  std::string getSectionCachePath(int i) { return "/cache/sections/" + std::to_string(i) + ".bin"; }
  std::string getLanguage() { return ""; }
};
namespace home_thumbnail { enum class Result { Cancelled, Done }; }
struct Content {
  struct Metadata { ContentType type = ContentType::Epub; } meta;
  Provider provider;
  Metadata metadata() const { return meta; }
  Provider* asEpub() { return &provider; }
  Provider* asFb2() { return &provider; }
  const char* cacheDir() { return "/cache"; }
  void generateCover(bool, const AbortCallback&) {}
  home_thumbnail::Result generateThumbnail(const AbortCallback&) { return home_thumbnail::Result::Done; }
};
struct Core {
  Content content;
  struct { bool showImages = true; int statusBar = 0; } settings;
  int cpu = 0;
};
namespace hal { struct Cpu { struct PerformanceLock { explicit PerformanceLock(int&) {} }; }; }
struct Theme {};
struct ThemeManager { Theme current() { return {}; } } THEME_MANAGER;
struct Renderer {};
class EpubChapterParser : public Parser {
 public:
  EpubChapterParser(Epub*, int, Renderer&, const RenderConfig&, const std::string&) {}
};
class Fb2Parser : public Parser {
 public:
  Fb2Parser(const Provider&, int, Renderer&, const RenderConfig&) {}
};
class HtmlParser : public Parser {
 public:
  HtmlParser(const char*, const char*, Renderer&, const RenderConfig&) {}
};
class MarkdownParser : public Parser {
 public:
  MarkdownParser(const char*, Renderer&, const RenderConfig&) {}
};
class PlainTextParser : public Parser {
 public:
  PlainTextParser(const char*, Renderer&, const RenderConfig&) {}
};
std::string epubSectionCachePath(const std::string& dir, int spine) {
  return dir + "/sections/" + std::to_string(spine) + ".bin";
}
std::string contentCachePath(const char* dir, int font) {
  return std::string(dir) + "/pages_" + std::to_string(font) + ".bin";
}
constexpr int kCacheTaskStackSize = 12288;

class ReaderState {
 public:
  struct Task {
    mutable unsigned checks = 0;
    unsigned stopAfter = 2;
    unsigned stopAfterReads = UINT_MAX;
    std::function<void()> work;
    bool shouldStop() const { return ++checks >= stopAfter || gMockBufferReadCalls >= stopAfterReads; }
    AbortCallback getAbortCallback() { return [this] { return shouldStop(); }; }
    bool start(const char*, int, std::function<void()> fn, int) { work = std::move(fn); return true; }
    void run() { work(); }
  } cacheTask_;
  bool hasRenderedPage_ = false;
  bool initialImageRetryPending_ = true;
  int currentSpineIndex_ = 0, currentSectionPage_ = 0;
  uint32_t currentPage_ = 0;
  bool needsRender_ = false;
  struct TocView { struct Chapter { int pageNum = 0; } chapters[1]; int chapterCount = 1; } tocView_;
  int lastRenderedSpineIndex_ = 0, lastRenderedSectionPage_ = 0;
  uint32_t lastRenderedGeneration_ = 0;
  int parserSpineIndex_ = 0, textStartIndex_ = 0;
  bool coverDone_ = true, thumbnailDone_ = true;
  char contentPath_[1] = {};
  Core* coreForCacheTask_ = nullptr;
  Renderer renderer_;
  std::unique_ptr<ContentParser> parser_;
  std::unique_ptr<PageCache> pageCache_;
  int cachedChapterSpine_ = -1;
  bool stopBackgroundCaching() { return true; }
  int getReaderViewport(bool) { return 0; }
  RenderConfig makeRenderConfig(Core&, const Theme&, int) { return {}; }
  static bool anchorMapCurrent(const PageCache&, const AbortCallback& = nullptr);
  static int loadAnchorPage(const std::string&, const std::string&, const RenderConfig&);
  static std::vector<std::pair<std::string, uint32_t>> loadAnchorMap(const std::string&, const RenderConfig&);
  static void saveAnchorMap(const ContentParser&, const PageCache&, const AbortCallback& = nullptr);
  void startBackgroundCaching(Core&);
  void jumpToTocEntry(Core&, int);
  void recordReadingActivityIfMoved(int, int, uint32_t) {}
  void createOrExtendCacheImpl(ContentParser&, const std::string&, const RenderConfig&, bool);
  void createOrExtendCache(Core&, bool required = false) {
    const std::string path = pageCache_ ? pageCache_->path() : "/cache/chapter.bin";
    createOrExtendCacheImpl(*parser_, path, {}, required);
  }
  bool ensurePageCached(Core&, uint32_t);
  void backgroundCacheImpl(ContentParser&, const std::string&, const RenderConfig&, uint32_t, bool);
};
@FUNCTIONS@

int main() {
  const RenderConfig config{};
  const std::string path = "/cache/chapter.bin";
  for (bool partial : {false, true}) {
    SdMan.reset();
    Parser parser;
    PageCache seed(path);
    assert(seed.create(parser, config, partial ? 5 : 0));
    ReaderState::saveAnchorMap(parser, seed);
    const uint32_t before = seed.pageCount();
    const unsigned resets = parser.resets;
    ReaderState state;
    state.backgroundCacheImpl(parser, path, config, 0, false);
    assert(state.pageCache_ && state.pageCache_->pageCount() == before);
    assert(state.pageCache_->loadPage(before - 1));
    if (partial) {
      assert(state.pageCache_->extend(parser, 2));
      assert(state.pageCache_->pageCount() == 7 && parser.emitted == 7);
      assert(parser.resets == resets);
      assert(state.pageCache_->loadPage(5));
    }
  }
  SdMan.reset();
  Parser parser;
  ReaderState missing;
  missing.backgroundCacheImpl(parser, path, config, 0, false);
  assert(!missing.pageCache_);
  PageCache seed(path);
  assert(seed.create(parser, config, 5));
  ReaderState staleAnchors;
  staleAnchors.backgroundCacheImpl(parser, path, config, 0, false);
  assert(staleAnchors.pageCache_ && staleAnchors.pageCache_->loadPage(4));
  {
    SdMan.reset();
    ReaderState state;
    state.hasRenderedPage_ = true;
    state.parser_ = std::make_unique<Parser>();
    auto& marked = static_cast<Parser&>(*state.parser_);
    marked.retryImages = true;
    PageCache original(path);
    assert(original.create(marked, config, 0));
    marked.reset();
    marked.retryImages = false;
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->load(config));
    state.createOrExtendCacheImpl(marked, path, config, false);
    assert(state.pageCache_->requiresImageRebuild() && state.pageCache_->loadPage(9));
    state.cacheTask_.stopAfter = 1000;
    state.backgroundCacheImpl(marked, path, config, 0, true);
    assert(state.pageCache_->requiresImageRebuild() && state.pageCache_->loadPage(9));
  }
  {
    SdMan.reset();
    Parser marked;
    marked.retryImages = true;
    PageCache seed(path);
    assert(seed.create(marked, config, 0));
    ReaderState::saveAnchorMap(marked, seed);
    marked.reset();
    ReaderState recovered;
    recovered.createOrExtendCacheImpl(marked, path, config, true);
    assert(recovered.pageCache_ && recovered.pageCache_->requiresImageRebuild());
    assert(recovered.initialImageRetryPending_);

    SdMan.reset();
    Parser fresh;
    fresh.retryImages = true;
    ReaderState created;
    created.createOrExtendCacheImpl(fresh, path, config, true);
    assert(created.pageCache_ && created.pageCache_->requiresImageRebuild());
    assert(!created.initialImageRetryPending_);
  }
  {
    SdMan.reset();
    ReaderState state;
    Parser marked;
    marked.retryImages = true;
    PageCache original(path);
    assert(original.create(marked, config, 0));
    ReaderState::saveAnchorMap(marked, original);
    marked.reset();
    state.cachedChapterSpine_ = 0;
    state.cacheTask_.stopAfter = 1000;
    state.backgroundCacheImpl(marked, path, config, 0, false);
    assert(state.pageCache_ && state.pageCache_->requiresImageRebuild());
    assert(state.pageCache_->storagePath() == original.storagePath());
    marked.retryImages = false;
    state.backgroundCacheImpl(marked, path, config, 0, false);
    assert(state.pageCache_ && !state.pageCache_->requiresImageRebuild());
    assert(state.cachedChapterSpine_ == -1);
  }
  {
    SdMan.reset();
    Parser parser;
    parser.anchors = {{"first", 1}, {"second", 2}};
    PageCache cache(path);
    assert(cache.create(parser, config, 0));
    int calls = 0;
    ReaderState::saveAnchorMap(parser, cache, [&] { return ++calls == 2; });
    assert(!SdMan.exists(cache.storagePath() + ".anchors"));
  }
  {
    SdMan.reset();
    ReaderState state;
    state.cacheTask_.stopAfter = 1000;
    Parser fresh;
    fresh.retryImages = true;
    state.backgroundCacheImpl(fresh, path, config, 0, false);
    assert(state.pageCache_ && state.pageCache_->requiresImageRebuild());
    assert(!state.initialImageRetryPending_);
  }
  {
    SdMan.reset();
    ReaderState state;
    state.hasRenderedPage_ = true;
    state.parser_ = std::make_unique<Parser>();
    auto& marked = static_cast<Parser&>(*state.parser_);
    marked.retryImages = true;
    PageCache original(path);
    assert(original.create(marked, config, 5));
    marked.reset();
    marked.retryImages = false;
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->load(config));
    Core core;
    assert(state.ensurePageCached(core, 4));
    assert(state.pageCache_->requiresImageRebuild() && state.pageCache_->pageCount() == 5);
  }

  {
    SdMan.reset();
    ReaderState state;
    Parser parser;
    parser.words = {{}, {"A"}, {"B"}, {"C"}};
    parser.retryImages = true;
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->create(parser, config, 2));
    ReaderState::saveAnchorMap(parser, *state.pageCache_);
    state.hasRenderedPage_ = true;
    state.lastRenderedSpineIndex_ = state.currentSpineIndex_;
    state.lastRenderedSectionPage_ = 1;
    state.currentSectionPage_ = 2;
    parser.reset();
    parser.words = {{"[Image]", "A"}, {"B"}, {"C"}};
    parser.retryImages = false;
    parser.onParse = [] {
      SdMan.setCloseResult(false);
      SdMan.setOpenFileForReadFailCount(1);
    };
    state.createOrExtendCacheImpl(parser, path, config, true);
    SdMan.setCloseResult(true);
    assert(state.pageCache_ && state.pageCache_->pageCount() == 3);
    const auto page = state.pageCache_->loadPage(state.currentSectionPage_);
    assert(page && !page->elements.empty());
    assert(static_cast<const PageLine&>(*page->elements.front()).getTextBlock().getWords().front().word == "B");
  }

  // Exercise both real failed-extension restoration paths, including the retry flag.
  for (int mode = 0; mode < 3; ++mode) {
    SdMan.reset();
    ReaderState state;
    state.parser_ = std::make_unique<Parser>();
    auto& retryParser = static_cast<Parser&>(*state.parser_);
    retryParser.retryImages = true;
    PageCache retrySeed(path);
    assert(retrySeed.create(retryParser, config, 5));
    ReaderState::saveAnchorMap(retryParser, retrySeed);
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->load(config));
    PageCache::setFailSerializeInterval(1);
    if (mode == 2) {
      state.cacheTask_.stopAfter = 1000;
      state.backgroundCacheImpl(retryParser, path, config, 4, true);
    } else {
      Core core;
      if (mode == 0) {
        assert(state.ensurePageCached(core, 4));
      } else {
        assert(!state.ensurePageCached(core, 7));
      }
    }
    PageCache::setFailSerializeInterval(0);
    assert(!retryParser.canResume());
    assert(state.pageCache_ && state.pageCache_->pageCount() == 5);
    assert(state.pageCache_->isPartial() && state.pageCache_->loadPage(4));
    PageCache retained(path);
    assert(retained.load(config) && retained.loadPage(4));

    // A required page rebuilds from zero after the image failure clears.
    retryParser.retryImages = false;
    Core core;
    assert(state.ensurePageCached(core, 7));
    assert(state.pageCache_ && state.pageCache_->loadPage(7));
    PageCache rebuilt(path);
    assert(rebuilt.load(config) && rebuilt.loadPage(7));
  }
  {
    SdMan.reset();
    ReaderState state;
    Parser parser;
    PageCache seed(path);
    assert(seed.create(parser, config, 5));
    ReaderState::saveAnchorMap(parser, seed);
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->load(config));
    parser.onParse = [&] { state.cacheTask_.stopAfterReads = gMockBufferReadCalls + 1; };
    state.cacheTask_.stopAfter = 1000;
    PageCache::setFailSerializeInterval(1);
    state.backgroundCacheImpl(parser, path, config, 4, false);
    PageCache::setFailSerializeInterval(0);
    assert(state.pageCache_ && state.pageCache_->pageCount() == 5 && state.pageCache_->loadPage(4));
  }

  for (int failure = 0; failure < 2; ++failure) {
    SdMan.reset();
    ReaderState state;
    state.parser_ = std::make_unique<Parser>();
    auto& parser = static_cast<Parser&>(*state.parser_);
    parser.retryImages = true;
    parser.anchors = {{"heading", 1}};
    PageCache seed(path);
    assert(seed.create(parser, config, 5));
    ReaderState::saveAnchorMap(parser, seed);
    parser.reset();
    parser.anchors = {{"heading", 3}};
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->load(config));
    if (failure == 0) PageCache::setFailSerializeInterval(1);
    if (failure == 1) PageCache::setFailHeaderCommitOnce(true);
    const std::string originalStorage = seed.storagePath();
    Core core;
    assert(!state.ensurePageCached(core, 7));
    PageCache::setFailSerializeInterval(0);
    assert(state.pageCache_ && state.pageCache_->loadPage(4));
    assert(state.pageCache_->storagePath() == originalStorage);
    assert(ReaderState::loadAnchorPage(path, "heading", config) == 1);
    PageCache reopened(path);
    assert(reopened.load(config) && reopened.loadPage(4));
  }

  SdMan.reset();
  ReaderState retried;
  retried.parser_ = std::make_unique<Parser>();
  auto& retryParser = static_cast<Parser&>(*retried.parser_);
  retryParser.retryImages = true;
  retryParser.anchors = {{"heading", 1}};
  PageCache retrySeed(path);
  assert(retrySeed.create(retryParser, config, 5));
  ReaderState::saveAnchorMap(retryParser, retrySeed);
  retryParser.reset();
  retryParser.retryImages = false;
  retryParser.anchors = {{"heading", 3}};
  retried.pageCache_ = std::make_unique<PageCache>(path);
  assert(retried.pageCache_->load(config));
  Core retryCore;
  assert(retried.ensurePageCached(retryCore, 7));
  assert(ReaderState::loadAnchorPage(path, "heading", config) == 3);
  {
    SdMan.reset();
    Parser parser;
    parser.anchors = {{"heading", 1}};
    PageCache cache(path);
    assert(cache.create(parser, config, 0));
    ReaderState::saveAnchorMap(parser, cache);
    parser.reset();
    parser.anchors = {{"heading", 3}};
    assert(cache.create(parser, config, 0));
    SdMan.setOpenFileForWriteFailCount(1);
    ReaderState::saveAnchorMap(parser, cache);
    assert(cache.loadPage(9));
    assert(ReaderState::loadAnchorPage(path, "heading", config) == -1);
  }
  for (int change : {-8, -1, 1, 8}) {
    const bool expanding = change > 0;
    const int images = expanding ? change : -change;
    SdMan.reset();
    ReaderState state;
    state.parser_ = std::make_unique<Parser>();
    auto& parser = static_cast<Parser&>(*state.parser_);
    std::vector<std::vector<std::string>> wide(images);
    wide.insert(wide.end(), {{"A"}, {"B"}, {"C"}});
    std::vector<std::vector<std::string>> shortLayout = {{}, {"B"}, {"C"}};
    shortLayout.front().assign(images, "[Image]");
    shortLayout.front().push_back("A");
    parser.words = expanding ? shortLayout : wide;
    parser.retryImages = expanding;
    state.pageCache_ = std::make_unique<PageCache>(path);
    const int prefix = expanding ? 1 : images + 1;
    assert(state.pageCache_->create(parser, config, prefix));
    ReaderState::saveAnchorMap(parser, *state.pageCache_);
    parser.reset();
    parser.words = expanding ? wide : shortLayout;
    parser.retryImages = !expanding;
    state.hasRenderedPage_ = true;
    state.lastRenderedSectionPage_ = prefix - 1;
    state.currentSectionPage_ = prefix;
    Core core;
    assert(state.ensurePageCached(core, prefix));
    auto next = state.pageCache_->loadPage(state.currentSectionPage_);
    assert(next && next->elements.front()->getTag() == TAG_PageLine);
    assert(static_cast<PageLine&>(*next->elements.front()).getTextBlock().getWords().front().word == "B");
  }

  {
    SdMan.reset();
    ReaderState state;
    Parser parser;
    parser.retryImages = true;
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->create(parser, config, 5));
    const auto snapshot = state.pageCache_->storagePath();
    parser.reset();
    state.createOrExtendCacheImpl(parser, path, config, false);
    assert(state.pageCache_ && state.pageCache_->storagePath() == snapshot && state.pageCache_->pageCount() == 5);
    SdMan.registerFile(path, SdMan.getWrittenData(path) + std::string(8192, '\0'));
    state.backgroundCacheImpl(parser, path, config, 0, false);
    assert(state.pageCache_ && state.pageCache_->loadPage(4) && state.initialImageRetryPending_);
    ReaderState firstOpen;
    firstOpen.backgroundCacheImpl(parser, path, config, 0, false);
    assert(!firstOpen.pageCache_ && firstOpen.initialImageRetryPending_);
  }

  for (bool failRead : {false, true}) {
    SdMan.reset();
    ReaderState state;
    Parser first;
    PageCache cache(path);
    assert(cache.create(first, config, 5));
    PageCache::Snapshot displayed;
    displayed.capture(cache);
    state.hasRenderedPage_ = true;
    state.lastRenderedGeneration_ = cache.generation();
    Parser replacement;
    assert(cache.create(replacement, config, 5));
    Parser retry;
    state.cacheTask_.stopAfter = UINT_MAX;
    if (failRead) SdMan.setOpenFileForReadFailCount(1);
    state.backgroundCacheImpl(retry, path, config, 0, false);
    assert(displayed.loadPage(4));
  }
  {
    SdMan.reset();
    Parser parser;
    parser.anchors = {{"early", 1}};
    PageCache cache(path);
    assert(cache.create(parser, config, 5));
    ReaderState::saveAnchorMap(parser, cache);
    assert(cache.extend(parser, 5));
    parser.anchors.emplace_back("late", 8);
    ReaderState::saveAnchorMap(parser, cache);
    assert(ReaderState::loadAnchorPage(path, "late", config) == 8);
    auto log = SdMan.getWrittenData(path);
    log.back() ^= 1;
    SdMan.registerFile(path, log);
    assert(ReaderState::loadAnchorPage(path, "early", config) == 1);
    assert(ReaderState::loadAnchorPage(path, "late", config) == -1);
    RenderConfig changed = config;
    ++changed.fontId;
    assert(ReaderState::loadAnchorPage(path, "early", changed) == -1);
    assert(ReaderState::loadAnchorMap(path, config).size() == 1);
    assert(ReaderState::loadAnchorMap(path, changed).empty());
    PageCache recovered(path);
    assert(recovered.load(config));
    parser.reset();
    assert(recovered.extend(parser, 5));
    ReaderState::saveAnchorMap(parser, recovered);
    log = SdMan.getWrittenData(path);
    log.back() ^= 1;
    SdMan.registerFile(path, log);
    assert(ReaderState::loadAnchorPage(path, "early", config) == 1);
    assert(ReaderState::loadAnchorPage(path, "late", config) == -1);
  }

  {
    SdMan.reset();
    ReaderState state;
    Parser parser;
    parser.words = {{"0"}, {"1"}, {"2"}, {"3"}, {"4"}, {"5"}, {"6"}, {"7"}, {"8"}, {"9"}};
    state.pageCache_ = std::make_unique<PageCache>(path);
    assert(state.pageCache_->create(parser, config, 5));
    ReaderState::saveAnchorMap(parser, *state.pageCache_);
    assert(state.pageCache_->extend(parser, 3));
    ReaderState::saveAnchorMap(parser, *state.pageCache_);
    auto log = SdMan.getWrittenData(path);
    log.back() ^= 1;
    SdMan.registerFile(path, log);
    state.cacheTask_.stopAfter = 1000;
    state.backgroundCacheImpl(parser, path, config, 4, false);
    assert(state.pageCache_ && state.pageCache_->loadPage(5));
    auto page = state.pageCache_->loadPage(5);
    assert(static_cast<PageLine&>(*page->elements.front()).getTextBlock().getWords().front().word == "5");
  }
  for (bool ambiguousCommit : {false, true}) {
    SdMan.reset();
    Core core;
    ReaderState state;
    const std::string target = epubSectionCachePath("/cache", 0);
    state.parser_ = std::make_unique<Parser>();
    auto& parser = static_cast<Parser&>(*state.parser_);
    parser.retryImages = true;
    state.hasRenderedPage_ = true;
    state.currentSectionPage_ = state.lastRenderedSectionPage_ = 3;
    parser.anchors = {{"early", 1}};
    PageCache seed(target);
    assert(seed.create(parser, config, 5));
    ReaderState::saveAnchorMap(parser, seed);
    parser.anchors.emplace_back("late", 8);
    state.pageCache_ = std::make_unique<PageCache>(target);
    assert(state.pageCache_->load(config));
    const std::string failedWrite = ambiguousCommit ? target : seed.storagePath() + ".anchors.tmp";
    SdMan.setPathSyncResult(failedWrite, false);
    state.createOrExtendCacheImpl(parser, target, config, true);
    SdMan.setPathSyncResult(failedWrite, true);
    assert(state.pageCache_ && !state.pageCache_->isPartial() && state.pageCache_->loadPage(9));
    assert(ReaderState::loadAnchorPage(target, "early", config) == -1);
    assert(ReaderState::loadAnchorPage(target, "late", config) == -1);
    const auto snapshot = state.pageCache_->storagePath();
    PageCache::setFailSerializeInterval(1);
    state.jumpToTocEntry(core, 0);
    PageCache::setFailSerializeInterval(0);
    assert(state.currentSectionPage_ == 3);
    assert(state.pageCache_ && state.pageCache_->storagePath() == snapshot && state.pageCache_->loadPage(3));
    state.jumpToTocEntry(core, 0);
    assert(state.currentSectionPage_ == 8);
    assert(ReaderState::loadAnchorPage(target, "late", config) == 8);
  }

  for (bool partial : {false, true}) {
    SdMan.reset();
    Parser parser;
    parser.retryImages = true;
    parser.anchors = {{"heading", 1}};
    PageCache seed(path);
    assert(seed.create(parser, config, partial ? 5 : 0));
    ReaderState::saveAnchorMap(parser, seed);
    parser.reset();
    parser.retryImages = false;
    parser.anchors = {{"heading", 3}};
    ReaderState state;
    state.cacheTask_.stopAfter = 1000;
    state.backgroundCacheImpl(parser, path, config, 0, false);
    assert(state.pageCache_ && !state.pageCache_->requiresImageRebuild());
    assert(state.pageCache_->loadPage(4));
    assert(ReaderState::loadAnchorPage(path, "heading", config) == 3);
  }

  struct SnapshotCase {
    int spineCount, currentSpine, sectionPage, renderedSpine, renderedPage, target;
    bool preserve;
  };
  for (const auto& test : {
           SnapshotCase{1, 0, -1, 0, -1, 0, false},
           SnapshotCase{2, 0, -1, 0, -1, 0, false},
           SnapshotCase{2, 0, -1, 0, -1, 1, false},
           SnapshotCase{2, 0, -1, 0, 2, 1, false},
           SnapshotCase{2, 0, -1, 1, 2, 1, true},
           SnapshotCase{2, 1, 3, 1, 2, 1, true},
           SnapshotCase{2, 1, 3, 0, 2, 1, false},
       }) {
    SdMan.reset();
    Core core;
    core.content.provider.epub.count = test.spineCount;
    const std::string target = epubSectionCachePath("/cache", test.target);
    ReaderState state;
    state.textStartIndex_ = test.sectionPage == -1 ? test.target : 0;
    state.hasRenderedPage_ = true;
    state.currentSpineIndex_ = test.currentSpine;
    state.currentSectionPage_ = test.sectionPage;
    state.lastRenderedSpineIndex_ = test.renderedSpine;
    state.lastRenderedSectionPage_ = test.renderedPage;
    state.initialImageRetryPending_ = false;
    state.parserSpineIndex_ = test.target;
    state.parser_ = std::make_unique<Parser>();
    auto& retryParser = static_cast<Parser&>(*state.parser_);
    retryParser.retryImages = true;
    PageCache seedTarget(target);
    assert(seedTarget.create(retryParser, config, 5));
    ReaderState::saveAnchorMap(retryParser, seedTarget);
    retryParser.reset();
    retryParser.retryImages = false;
    retryParser.anchors = {{"heading", 3}};
    state.cacheTask_.stopAfter = 1000;
    state.startBackgroundCaching(core);
    // The worker must use the state captured at scheduling, not these values.
    state.hasRenderedPage_ = !test.preserve;
    state.lastRenderedSpineIndex_ = test.target;
    state.lastRenderedSectionPage_ = 0;
    state.cacheTask_.run();
    assert(state.pageCache_ && state.pageCache_->loadPage(4));
    assert(state.pageCache_->requiresImageRebuild() == test.preserve);
    assert(ReaderState::loadAnchorPage(target, "heading", config) == (test.preserve ? -1 : 3));
  }
  {
    SdMan.reset();
    Core core;
    const std::string target = epubSectionCachePath("/cache", 0);
    Parser seedParser;
    seedParser.retryImages = true;
    seedParser.anchors = {{"heading", 1}};
    PageCache seed(target);
    assert(seed.create(seedParser, config, 0));
    ReaderState::saveAnchorMap(seedParser, seed);

    ReaderState state;
    state.parser_ = std::make_unique<Parser>();
    state.cacheTask_.stopAfter = 1;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    state.hasRenderedPage_ = true;
    state.lastRenderedSectionPage_ = 0;
    state.cacheTask_.checks = 0;
    state.cacheTask_.stopAfter = 1000;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    assert(state.pageCache_ && state.pageCache_->loadPage(9));
    assert(!state.pageCache_->requiresImageRebuild());
    assert(!state.initialImageRetryPending_);
  }
  {
    SdMan.reset();
    Core core;
    const std::string target = epubSectionCachePath("/cache", 0);
    Parser seedParser;
    seedParser.retryImages = true;
    PageCache seed(target);
    assert(seed.create(seedParser, config, 0));
    ReaderState::saveAnchorMap(seedParser, seed);
    ReaderState state;
    state.parser_ = std::make_unique<Parser>();
    auto& parser = static_cast<Parser&>(*state.parser_);
    parser.onParse = [&] { state.cacheTask_.stopAfter = state.cacheTask_.checks + 1; };
    state.cacheTask_.stopAfter = 1000;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    assert(state.pageCache_ && state.pageCache_->requiresImageRebuild() && state.pageCache_->loadPage(9));
    assert(state.initialImageRetryPending_);
    parser.onParse = {};
    state.hasRenderedPage_ = true;
    state.cacheTask_.checks = 0;
    state.cacheTask_.stopAfter = 1000;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    assert(state.pageCache_ && state.pageCache_->loadPage(9) && !state.pageCache_->requiresImageRebuild());
    assert(!state.initialImageRetryPending_);
  }
  {
    SdMan.reset();
    Core core;
    const std::string target = epubSectionCachePath("/cache", 0);
    Parser seedParser;
    seedParser.retryImages = true;
    PageCache seed(target);
    assert(seed.create(seedParser, config, 0));
    ReaderState::saveAnchorMap(seedParser, seed);
    ReaderState state;
    state.hasRenderedPage_ = true;
    state.parser_ = std::make_unique<Parser>();
    auto& parser = static_cast<Parser&>(*state.parser_);
    parser.onParse = [&] { state.cacheTask_.stopAfter = state.cacheTask_.checks + 1; };
    state.cacheTask_.stopAfter = 1000;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    assert(state.pageCache_ && state.pageCache_->requiresImageRebuild() && state.pageCache_->loadPage(9));
    assert(!state.initialImageRetryPending_);
    parser.onParse = {};
    const unsigned resets = parser.resets;
    state.cacheTask_.checks = 0;
    state.cacheTask_.stopAfter = 1000;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    assert(parser.resets == resets && state.pageCache_->requiresImageRebuild() && state.pageCache_->loadPage(9));
  }
  {
    SdMan.reset();
    Core core;
    const std::string target = epubSectionCachePath("/cache", 0);
    Parser seedParser;
    seedParser.retryImages = true;
    PageCache seed(target);
    assert(seed.create(seedParser, config, 0));
    ReaderState::saveAnchorMap(seedParser, seed);
    ReaderState state;
    state.hasRenderedPage_ = true;
    state.parser_ = std::make_unique<Parser>();
    auto& parser = static_cast<Parser&>(*state.parser_);
    parser.retryImages = true;
    state.cacheTask_.stopAfter = 1000;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    assert(state.pageCache_ && state.pageCache_->loadPage(9));
    assert(state.pageCache_->requiresImageRebuild());
    parser.reset();
    const unsigned resets = parser.resets;
    state.startBackgroundCaching(core);
    state.cacheTask_.run();
    assert(parser.resets == resets && state.pageCache_->loadPage(9));
  }
  std::puts("PASS: retry recovery and scheduled target snapshots");
}
'''


def main():
    reader = (ROOT / "src/states/ReaderState.cpp").read_text()
    image = (ROOT / "lib/RenderTypes/src/blocks/ImageBlock.cpp").read_text()
    records = "\n".join(block(image, signature) for signature in (
        "bool ImageBlock::serialize(", "std::unique_ptr<ImageBlock> ImageBlock::deserialize("))
    names = ("kAnchorMapMagic", "kAnchorMapVersion", "kHotMinFreeHeap", "kHotMinLargestBlock",
             "kColdMinFreeHeap", "kColdMinLargestBlock")
    constants = "\n".join(line for line in reader.splitlines()
                          if line.startswith("constexpr ") and any(name in line for name in names))
    functions = "\n".join(block(reader, signature) for signature in (
        "static bool anchorMapValid(", "bool ReaderState::anchorMapCurrent(", "void ReaderState::saveAnchorMap(", "int ReaderState::loadAnchorPage(",
        "std::vector<std::pair<std::string, uint32_t>> ReaderState::loadAnchorMap(",
        "void ReaderState::createOrExtendCacheImpl(",
        "bool ReaderState::ensurePageCached(", "void ReaderState::backgroundCacheImpl(",
        "void ReaderState::jumpToTocEntry(",
        "void ReaderState::startBackgroundCaching("))
    harness = HARNESS.replace("@CONSTANTS@", constants).replace("@FUNCTIONS@", functions)
    harness = harness.replace("@IMAGE_RECORDS@", records)
    includes = ["test/mocks", "test/common", "src", "lib/PageCache/src", "lib/RenderTypes/src",
                "lib/Serialization/src", "lib/GfxRenderer/src", "lib/EpdFont/src", "lib/Utf8/src",
                "lib/BoardSupport/include", "lib/EInkDisplay/include"]
    sources = ["lib/PageCache/src/PageCache.cpp", "lib/RenderTypes/src/Page.cpp",
               "lib/RenderTypes/src/blocks/TextBlock.cpp", "lib/Utf8/src/Utf8.cpp",
               "test/mocks/platform_stubs.cpp"]
    with tempfile.TemporaryDirectory(prefix="papyrix-background-cache-") as directory:
        source = Path(directory) / "cache.cpp"
        binary = Path(directory) / "cache"
        source.write_text(harness)
        subprocess.run(["c++", "-std=c++17", "-DTEST_BUILD"] +
                       ["-I" + str(ROOT / path) for path in includes] + [str(source)] +
                       [str(ROOT / path) for path in sources] + ["-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Check book persistence after a reboot and a page render."""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def block(source, marker):
    start = source.index(marker)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


HARNESS = r'''
#include <algorithm>
#include <TargetConfig.h>
#include <cassert>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <PageCachePolicy.h>
#include "content/GlobalPageMetrics.h"
#include "content/BookmarkManager.h"
#include "core/ReaderButtonDispatcher.h"
#include "states/State.h"
#include "ui/TouchLayout.h"
uint32_t nowMs = 1000;
uint32_t millis() { return nowMs; }
template<class... T> void logMessage(T...) {}
#define TAG "TEST"
#define LOG_DBG(...) logMessage(__VA_ARGS__)
#define LOG_INF(...) logMessage(__VA_ARGS__)
#define LOG_ERR(...) logMessage(__VA_ARGS__)
#define tr(x) #x
constexpr int BOLD = 1;
namespace papyrix { namespace hal { struct Display { enum { FAST_REFRESH, HALF_REFRESH }; }; } }
struct Theme { int backgroundColor = 0; bool primaryTextBlack = true; int uiFontId = 0, itemHeight = 32; };
struct Themes { Theme value; Theme& current() { return value; } Theme& mutableCurrent() { return value; } } THEME_MANAGER;
struct Renderer {
  enum { BW, GRAYSCALE_LSB, GRAYSCALE_MSB };
  enum class Orientation { Portrait };
  void setOrientation(Orientation) {}
  int width = 480, height = 800;
  int getScreenWidth() const { return width; }
  int getScreenHeight() const { return height; }
  int displays = 0;
  bool drawn = false;
  bool scratch = false;
  int footer = 0;
  bool frameBufferBorrowed() const { return scratch; }
  std::string frames;
  template<class... T> void clearScreen(T...) { drawn = false; scratch = false; footer = 0; }
  std::string message;
  void drawCenteredText(int, int, const char* text, bool, int) { message = text; }
  template<class... T> void displayBuffer(T...) { ++displays; frames += drawn ? 'P' : '_'; }
  template<class... T> void fillRect(T...) {}
  bool supportsGrayscale() { return false; }
  bool fontSupportsGrayscale(int) { return false; }
  void setRenderMode(int) {}
  void copyGrayscaleLsbBuffers() {}
  void copyGrayscaleMsbBuffers() {}
  void displayGrayBuffer(bool) {}
  void cleanupGrayscaleWithFrameBuffer() {}
};
using GfxRenderer = Renderer;
struct BitmapTurnCache { explicit BitmapTurnCache(Renderer&) {} };
struct Fonts { void unloadReaderFonts() {} } FONT_MANAGER;
struct ReadingStats { void load() {} } READING_STATS;
namespace ui {
template<class... T> void render(T&...) {}
void centeredMessage(Renderer& renderer, const Theme&, int, const char*) {
  renderer.clearScreen();
  renderer.displayBuffer();
}
@TAP_GUARD@;
@MENU_VIEW@;
void render(Renderer& renderer, const Theme&, ReaderMenuView&) { renderer.displayBuffer(); }
void readerTouchHints(const GfxRenderer&, bool) {}
struct ReaderStatusBarData { int totalPages = 0; };
void readerStatusBar(Renderer& r, const Theme&, int, int, int, const ReaderStatusBarData& data) {
  r.footer = data.totalPages;
}
void overlayBox(Renderer& r, const Theme&, int, int, const char* message) { r.message = message; }
}
struct Page {
  void warmGlyphs(Renderer&, int) {}
  bool illustrated = false;
  bool hasImages() { return illustrated; }
  bool getImageBoundingBox(int16_t&, int16_t&, int16_t&, int16_t&) { return false; }
  template<class... T> void render(T&...) {}
};
struct Cache {
  bool readable = true;
  bool illustrated = false;
  unsigned count = 1;
  unsigned reads = 0;
  bool partial = false;
  bool retryImages = false;
  bool loaded = true;
  uint32_t lutOffset() const { return loaded ? 100 : 0; }
  bool requiresImageRebuild() const { return retryImages; }
  bool isPartial() const { return partial; }
  unsigned pageCount() const { return count; }
  uint32_t generation() const { return 0; }
  bool needsExtension(uint32_t page) const { return partial && page + 3 >= count; }
  void clear() {}
  std::unique_ptr<Page> loadPage(uint32_t) {
    ++reads;
    return readable ? std::make_unique<Page>(Page{illustrated}) : nullptr;
  }
  struct Snapshot {
    Cache* displayed = nullptr;
    void capture(Cache& cache) { displayed = &cache; }
    std::unique_ptr<Page> loadPage(uint32_t page) { return displayed ? displayed->loadPage(page) : nullptr; }
  };
};
struct Parser { bool canResume() { return false; } };
struct Task { bool isRunning() { return false; } };
namespace papyrix {
enum class BootMode { UI, READER };
enum class ReturnTo { HOME, FILE_MANAGER, RECENT };
enum class ExitToUiMode { Graceful, Emergency };
struct ExitToUiPlan { ExitToUiMode mode = ExitToUiMode::Graceful; ReturnTo returnTo = ReturnTo::HOME; };
struct Restart { unsigned count = 0; void restart() { ++count; } } ESP;
constexpr int portTICK_PERIOD_MS = 1;
void vTaskDelay(int) {}
void saveEmergencyUiTransition(ReturnTo) {}
std::string transitionMessage;
void showTransitionNotification(const char* message) { transitionMessage = message; }
@EXIT_POLICY@
struct ModeTransition {
  static constexpr uint32_t MAGIC = 0xB007BADE;
  uint32_t magic = 0;
  BootMode mode = BootMode::UI;
  ReturnTo returnTo = ReturnTo::HOME;
  char bookPath[1024] = {};
  bool openingBook = false;
  bool isValid() const { return magic == MAGIC; }
};
struct SaveResult { bool ok_ = true; bool ok() const { return ok_; } };
struct Settings {
  enum { StartupLastDocument, StartupHome };
  enum { PowerPageTurn, PowerBookmark, NextPrev };
  int shortPwrBtn = PowerPageTurn, touchPageTurns = 0, sideButtonLayout = 0;
  int holdChapterSwitch = 0;
  uint32_t getPowerButtonDuration() const { return 400; }
  char lastBookPath[1024] = {};
  char pendingBookPath[1024] = {};
  uint8_t pendingTransition = 0, transitionReturnTo = 0, startupBehavior = StartupLastDocument;
  bool showImages = false, statusBar = false, sunlightFadingFix = false, textAntiAliasing = false;
  int refreshInterval = 5;
  int getPagesPerRefreshValue() const { return refreshInterval; }
  int getReaderFontId(Theme&) { return 0; }
  int getReaderFontId(const Theme&) { return 0; }
  bool saveToFile() const;
  SaveResult save(hal::Storage&) const;
};
Settings disk;
unsigned saves = 0;
bool saveAllowed = true;
bool Settings::saveToFile() const { if (!saveAllowed) return false; disk = *this; ++saves; return true; }
SaveResult Settings::save(hal::Storage&) const { SaveResult r; r.ok_ = saveToFile(); return r; }
struct Metadata { ContentType type = ContentType::Epub; const char* title = "Book"; const char* author = "Author"; };
struct Provider {
  Provider* getEpub() { return this; }
  Provider* getFb2() { return this; }
  unsigned sections = 1;
  unsigned getSpineItemsCount() const { return sections; }
  unsigned getSectionCount() { return sections; }
  int getParser() { return 0; }
};
struct Content {
  Metadata meta;
  Provider provider;
  Metadata& metadata() { return meta; }
  Provider* asEpub() { return meta.type == ContentType::Epub ? &provider : nullptr; }
  std::string getCoverPath() const { return "/cache/cover.bmp"; }
  Provider* asFb2() { return &provider; }
  Provider* asXtc() { return &provider; }
  unsigned pageCount() { return 5; }
  const char* cacheDir() { return "/cache"; }
  void close() {}
  unsigned tocCount() { return 0; }
  struct Entry {
    struct { uint32_t pageIndex = 0; } value;
    bool ok() { return false; }
  };
  Entry getTocEntry(int) { return {}; }
};
struct Input {
  bool pageButtonsBlocked = false;
  void setPageButtonsBlocked(bool blocked) { pageButtonsBlocked = blocked; }
};
namespace hal {
struct Storage {
  bool writable = true;
  unsigned writes = 0;
  int savedCount = 0;
  Bookmark saved[BookmarkManager::MAX_BOOKMARKS]{};
};
}
bool BookmarkManager::save(hal::Storage& storage, const char*, ContentType, const Bookmark* items, int count) {
  ++storage.writes;
  if (!storage.writable) return false;
  storage.savedCount = count;
  std::copy_n(items, count, storage.saved);
  return true;
}
struct Core {
  Settings settings;
  Content content;
  Input input;
  hal::Storage storage;
  bool bookmarkSaveFailed = false;
  struct {
    bool isAvailable() const { return false; }
    uint8_t brightness() const { return 0; }
    uint8_t warmth() const { return 50; }
    bool setBrightness(uint8_t) { return false; }
    bool setWarmth(uint8_t) { return false; }
  } frontLight;
  EventQueue events;
  struct { char text[1] = {}; } buf;
} core;
struct ProgressManager {
  struct Progress { int spineIndex = 0, sectionPage = 0; uint32_t flatPage = 0; };
  static inline unsigned writes = 0;
  static Progress saved;
  static void save(Core&, const char*, ContentType, const Progress& value) { saved = value; ++writes; }
};
ProgressManager::Progress ProgressManager::saved;
struct RecentBooksStore {
  unsigned adds = 0;
  std::string path;
  static RecentBooksStore& instance() { static RecentBooksStore store; return store; }
  void add(const char* value, const char*, const char*) { path = value; ++adds; }
};
struct Sd {
  bool coverAvailable = false;
  bool exists(const char* path) {
    if (strcmp(path, "/cache/cover.bmp") == 0) return coverAvailable;
    return strcmp(path, "/missing.epub") != 0;
  }
} SdMan;
static ModeTransition cachedTransition;
static bool transitionCached = false;
bool consumeEmergencyUiTransition(ModeTransition&) { return false; }
void clearTransition();
@BOOT@
struct ReaderNavigation {
  struct Position { int spineIndex = 0, sectionPage = 0; uint32_t flatPage = 0; };
  struct NavResult { bool needsRender = false, needsCacheReset = false; Position position; };
  static bool isCoverPosition(int spine, int page) { return spine == 0 && page == -1; }
  static NavResult prev(ContentType, const Position&, const Cache*);
  static NavResult next(ContentType, const Position&, const Cache*, uint32_t);
  static NavResult skipEmptySection(const Position&, int, bool);
};
using PageCache = Cache;
@PAGE_TURNS@
@SKIP_EMPTY@
struct XtcPageRenderer {
  enum class RefreshRequest { GrayscaleBase, Normal };
  enum class RenderResult { Success, EndOfBook, InvalidDimensions, AllocationFailed, PageLoadFailed };
  RenderResult result = RenderResult::Success;
  template<class F> RenderResult render(int, uint32_t, F refresh, void (*)(const GfxRenderer&, bool)) {
    if (result == RenderResult::Success) refresh(RefreshRequest::Normal);
    return result;
  }
};
struct ReaderState {
  Renderer renderer_;
  XtcPageRenderer xtcRenderer_;
  char contentPath_[1024] = "/new.epub";
  bool needsRender_ = true, contentLoaded_ = true, hasRenderedPage_ = false, resumeRegistered_ = false;
  bool progressLoaded_ = true;
  bool indexingInProgress_ = false, bookStatsMode_ = false, menuMode_ = false, bookmarkMode_ = false, tocMode_ = false;
  bool forceDoubleRefresh_ = false, hasCover_ = false, coverSucceeds = false;
  bool thumbnailDone_ = true, coverDone_ = true, canStop = true;
  bool initialImageRetryPending_ = false;
  PageCache::Snapshot displayedCache_;
  ui::ReaderStatusBarData displayedStatus_{};
  bool cacheWaitActive_ = false;
  uint8_t pagesUntilFullRefresh_ = 4;
  bool loadFailed_ = false, indexingCancelled_ = false, indexingFailed_ = false, suppressRender_ = false;
  bool cancelIndexingChunk = false;
  uint32_t bookmarkNotifyMs_ = 0, indexingLastRenderMs_ = 0;
  int bookmarkCount_ = 0;
  Bookmark bookmarks_[BookmarkManager::MAX_BOOKMARKS]{};
  bool bookmarksLoaded_ = true;
  bool bookmarksDirty_ = false;
  struct {
    int selected = 0, itemCount = 0;
    const char* notice = nullptr;
    void clear() { selected = 0; }
    void setItemCount(int count) { itemCount = count; }
  } bookmarkView_;
  char cachedChapterTitle_[64]{};
  int cachedChapterSpine_ = -1;
  void populateBookmarkView();
  void jumpToBookmark(Core&, int);
  ReaderButtonDispatcher readerButtons_;
  ui::OverlayTapGuard overlayTapGuard_;
  int currentSpineIndex_ = 0, currentSectionPage_ = 0, lastRenderedSpineIndex_ = 0, lastRenderedSectionPage_ = 0;
  int textStartIndex_ = 0, parserSpineIndex_ = -1;
  uint32_t currentPage_ = 0, lastRenderedPage_ = 0;
  uint32_t lastRenderedGeneration_ = 0;
  bool lastRenderedAtSectionEnd_ = false;
  int emptyTailStart_ = -1;
  int storedChapterPages = -1, chapterPages = -1;
  bool storedChapterPartial = false;
  bool rebuiltPageReadable = true;
  bool failCacheBuild = false;
  bool freshRetryImages = false;
  bool loadMarkedCacheOnBuild = false;
  bool failCacheExtension = false;
  unsigned cacheBuildCalls = 0;
  unsigned backgroundStarts = 0;
  std::unique_ptr<Cache> pageCache_ = std::make_unique<Cache>();
  std::unique_ptr<Parser> parser_;
  std::unique_ptr<Cache> indexingCache_;
  std::unique_ptr<Parser> indexingParser_;
  Task cacheTask_;
  struct View { bool needsRender = false, showOpen = true; } bookStatsView_;
  ui::ReaderMenuView menuView_;
  struct Session { int progress = -1; void updateProgress(int value) { progress = value; } } readingSession_;
  struct GlobalPageMetrics {};
  GlobalPageMetrics resolveGlobalPageMetrics(Core&) { return {}; }
  std::vector<page_metrics::Section> globalSectionPageMetrics_;
  void updateGlobalPageMetrics(Core&, int first, int count) {
    if (globalSectionPageMetrics_.empty()) return;
    for (int i = first; i < first + count; ++i)
      page_metrics::applyCache(globalSectionPageMetrics_.at(i), 0, false);
  }
  struct Viewport { int marginTop = 0, marginRight = 0, marginBottom = 0, marginLeft = 0; };
  Viewport getReaderViewport(bool) { return {}; }
  void render(Core&);
  StateTransition update(Core&);
  void exit(Core&);
  void exitToUI(Core&);
  StateId sourceState_ = StateId::Home;
  void flushReadingSession(Core&) {}
  void invalidateGlobalPageMetrics() {}
  bool saveBookmarks(Core&);
  void renderCurrentPage(Core&);
  bool openingMessageVisible_ = false;
  void beginCacheWait(Core&);
  void endCacheWait(Core&);
  void renderCachedPage(Core&, bool);
  void renderXtcPage(Core&);
  void onPageRendered(Core&);
  bool stopBackgroundCaching(bool = false) { return canStop; }
  void startBackgroundCaching(Core&) { ++backgroundStarts; }
  void processIndexingChunk(Core&) {
    indexingInProgress_ = false;
    indexingCancelled_ = cancelIndexingChunk;
  }
  void handleBookStatsInput(Core&, const Event&) { assert(false); }
  void handleMenuInput(Core&, const Event&);
  void handleBookmarkInput(Core&, const Event&) { assert(false); }
  void handleTocInput(Core&, const Event&) { assert(false); }
  void enterMenuMode(Core&);
  void exitMenuMode();
  void handleMenuAction(Core&, ui::ReaderMenuView::Item);
  void enterTocMode(Core&) {}
  void enterBookmarkMode(Core&) {}
  void enterBookStatsMode(Core&);
  void populateBookStatsView(Core&) {}
  void navigateNext(Core&);
  void navigatePrev(Core&);
  void applyNavResult(const ReaderNavigation::NavResult&, Core&);
  void refreshReadingProgress(Core&) {}
  void recordReadingActivityIfMoved(int, int, uint32_t) {}
  void navigateNextChapter(Core&);
  void navigatePrevChapter(Core&);
  void addBookmark(Core&);
  void deleteBookmark(Core&, int);
  void restoreOverlayBackground(Core&);
  void showBookmarkNotification(Core&, const char*);
  bool renderCoverPage(Core&, bool present = true) {
    if (coverSucceeds) {
      renderer_.drawn = true;
      if (present) renderer_.displayBuffer();
    }
    return coverSucceeds;
  }
  bool canShowCover(Core&) const;
  bool tryRenderCover(Core&);
  int firstReadable = 0;
  void loadCacheFromDisk(Core&) {
    if (storedChapterPages < 0 && loadMarkedCacheOnBuild) return;
    pageCache_ = std::make_unique<Cache>();
    if (storedChapterPages < 0) {
      pageCache_->loaded = false;
      pageCache_->count = 0;
      return;
    }
    pageCache_->count = currentSpineIndex_ < firstReadable ? 0 : static_cast<unsigned>(storedChapterPages);
    pageCache_->partial = storedChapterPartial;
  }
  void createOrExtendCache(Core&, bool = false) {
    if (pageCache_ && !pageCache_->loaded) pageCache_.reset();
    ++cacheBuildCalls;
    if (failCacheBuild) {
      pageCache_.reset();
      return;
    }
    if (failCacheExtension && pageCache_) return;
    if (!pageCache_ && loadMarkedCacheOnBuild) {
      pageCache_ = std::make_unique<Cache>();
      pageCache_->retryImages = true;
      return;
    }
    if (chapterPages < 0) return;
    if (!pageCache_) {
      pageCache_ = std::make_unique<Cache>();
      pageCache_->count = 0;
      pageCache_->readable = rebuiltPageReadable;
      pageCache_->retryImages = freshRetryImages;
      initialImageRetryPending_ = false;
    }
    pageCache_->count = std::min<unsigned>(pageCache_->count + 5, static_cast<unsigned>(chapterPages));
    pageCache_->partial = pageCache_->count < static_cast<unsigned>(chapterPages);
  }
  bool ensurePageCached(Core&, uint32_t page);
  void renderPageContents(Core&, Page&, int, int, int, int) { renderer_.drawn = true; }
  void renderStatusBar(Core&, int, int, int) {
    displayedStatus_.totalPages = pageCache_->count;
    renderer_.footer = displayedStatus_.totalPages;
  }
  void renderIndexingScreen(Core&) {}
  void renderBookmarkOverlay(Core&) {}
  void renderTocOverlay(Core&) {}
  void displayWithRefresh(Core&) { renderer_.displayBuffer(); }
  void displayGrayscaleBase(Core&) { renderer_.displayBuffer(); }
  void updateReadingProgress(const GlobalPageMetrics&) {}
};
@READER@
void coldBoot() { core.settings = disk; cachedTransition = {}; transitionCached = false; }
void reset() {
  nowMs = 1000;
  core = {};
  transitionMessage.clear();
  cachedTransition = {};
  SdMan.coverAvailable = false;
  strcpy(core.settings.lastBookPath, "/good.epub");
  disk = core.settings;
  saves = 0;
  saveAllowed = true;
  RecentBooksStore::instance() = {};
  ESP.count = 0;
  ProgressManager::writes = 0;
}
void check(bool condition, const char* message) {
  if (!condition) { fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
}  // namespace papyrix
int main() {
  using namespace papyrix;
  for (const auto back : {Event::buttonPress(Button::Back), Event::tap({10, 790}), Event{}}) {
    EventQueue events;
    OpenInput input;
    Renderer renderer;
    events.push(Event::buttonPress(Button::Power));
    events.push(Event::system(EventType::BatteryLow));
    for (int burst = 0; burst < 2; ++burst) {
      while (events.push(Event::buttonRepeat(Button::Up))) {}
      check(!input.drain(events, renderer) && events.empty(),
            "directional repeats leave room for the next input poll");
    }
    if (back.type != EventType::None) {
      check(events.push(back) && input.drain(events, renderer), "Back cancels opening after a full queue of repeats");
      continue;
    }
    events.push(Event::buttonRelease(Button::Up));
    events.push(Event::buttonRepeat(Button::Right));
    check(!input.drain(events, renderer), "another directional hold does not cancel");
    input.restore(events);
    Event event;
    check(events.pop(event) && event.type == EventType::ButtonPress && event.button == Button::Power &&
          events.pop(event) && event.type == EventType::BatteryLow &&
          events.pop(event) && event.type == EventType::ButtonRepeat && event.button == Button::Up &&
          events.pop(event) && event.type == EventType::ButtonRelease &&
          events.pop(event) && event.type == EventType::ButtonRepeat && event.button == Button::Right && events.empty(),
          "successful open restores input in order with one chapter action per hold");
  }
  for (auto type : {ContentType::Fb2, ContentType::Epub}) {
    for (bool parsed : {false, true}) {
      reset();
      core.content.meta.type = type;
      ReaderState reader;
      reader.pageCache_->partial = true;
      reader.pageCache_->count = 5;
      reader.render(core);
      reader.renderer_.scratch = parsed;
      reader.renderer_.drawn = !parsed;
      reader.enterMenuMode(core);
      reader.render(core);
      check(!reader.renderer_.scratch && reader.renderer_.frames == "PP",
            "the first menu preserves the page instead of displaying background parser bytes");
      check(reader.pageCache_->reads == (parsed ? 2u : 1u) && !reader.cacheBuildCalls,
            "restore only the borrowed frame without indexing another batch");
      reader.needsRender_ = true;
      reader.render(core);
      check(reader.pageCache_->reads == (parsed ? 2u : 1u), "moving the selection reuses the restored page");
    }
  }
  for (bool cover : {false, true}) {
    reset();
    core.content.meta.type = ContentType::Epub;
    ReaderState reader;
    reader.hasRenderedPage_ = reader.renderer_.scratch = true;
    reader.coverSucceeds = cover;
    reader.lastRenderedSectionPage_ = reader.currentSectionPage_ = cover ? -1 : 0;
    reader.pageCache_->readable = false;
    reader.showBookmarkNotification(core, tr(BOOKMARK_ADDED));
    check(!reader.renderer_.scratch && reader.renderer_.frames == (cover ? "P" : "_"),
          "bookmark notification restores the cover or uses a clean background after a read error");
  }
  for (int pending : {0, 1}) {
    reset();
    ReaderState reader;
    reader.render(core);
    auto displayed = std::move(reader.pageCache_);
    reader.pageCache_ = std::make_unique<Cache>();
    reader.pageCache_->readable = false;
    reader.pageCache_->count = 3;
    reader.currentSectionPage_ = pending;
    reader.renderer_.scratch = true;
    reader.renderer_.drawn = false;
    reader.enterMenuMode(core);
    reader.render(core);
    check(reader.renderer_.frames == "PP" && displayed->reads == 2 && !reader.pageCache_->reads,
          "queued navigation and a new layout preserve the last displayed page under the menu");
    check(reader.renderer_.footer == 1, "the popup retains the footer of the displayed layout");
  }
  for (bool inList : {false, true}) {
    reset();
    ReaderState reader;
    reader.render(core);
    reader.bookmarkMode_ = inList;
    auto message = [&]() -> std::string {
      return inList ? (reader.bookmarkView_.notice ? reader.bookmarkView_.notice : "") : reader.renderer_.message;
    };
    reader.bookmarksLoaded_ = false;
    reader.addBookmark(core);
    check(!reader.bookmarkCount_ && !core.storage.writes && message() == "BOOKMARKS_UNAVAILABLE",
          "an unreadable bookmark list is never replaced");
    reader.bookmarksLoaded_ = true;
    core.storage.writable = false;
    reader.lastRenderedSectionPage_ = 7;
    reader.addBookmark(core);
    check(reader.bookmarkCount_ == 1 && !core.storage.savedCount && message() == "BOOKMARKS_UNSAVED",
          "a failed add does not claim success");
    reader.addBookmark(core);
    check(message() == "BOOKMARKS_UNSAVED", "a duplicate cannot conceal a failed save");
    core.storage.writable = true;
    reader.progressLoaded_ = false;
    reader.exitToUI(core);
    check(core.storage.savedCount == 1 && core.storage.writes == 2, "library exit retries even without progress");
    ReaderState reopened;
    reopened.bookmarkCount_ = core.storage.savedCount;
    std::copy_n(core.storage.saved, reopened.bookmarkCount_, reopened.bookmarks_);
    reopened.jumpToBookmark(core, 0);
    check(reopened.currentSectionPage_ == 7, "the retried record reopens at the correct page");
    reader.exit(core);
    check(core.storage.writes == 2, "clean exit does not repeat a successful retry");
  }
  reset();
  ReaderState list;
  list.render(core);
  list.bookmarkMode_ = true;
  list.addBookmark(core);
  check(list.bookmarkCount_ == 1 && !list.bookmarkView_.notice && list.needsRender_,
        "a saved bookmark appears in the list without replacing its title");
  reset();
  ReaderState marks;
  marks.render(core);
  for (int page = 0; page < 50; ++page) {
    marks.lastRenderedSectionPage_ = page;
    marks.addBookmark(core);
  }
  check(core.storage.savedCount == 50 && marks.renderer_.message == "BOOKMARK_ADDED", "bookmark 50 is saved");
  marks.addBookmark(core);
  check(marks.renderer_.message == "BOOKMARK_EXISTS" && core.storage.writes == 50, "duplicate does not write");
  const auto starts = marks.backgroundStarts;
  marks.thumbnailDone_ = false;
  nowMs += 1000;
  marks.update(core);
  marks.render(core);
  check(marks.backgroundStarts > starts, "dismissing a duplicate notice resumes pending background work");
  marks.lastRenderedSectionPage_ = 50;
  marks.addBookmark(core);
  check(marks.renderer_.message == "BOOKMARKS_FULL" && core.storage.writes == 50, "bookmark 51 reports full");
  marks.bookmarkMode_ = true;
  core.storage.writable = false;
  marks.deleteBookmark(core, 1);
  check(core.storage.savedCount == 50 && marks.bookmarkCount_ == 49 && marks.bookmarkView_.notice &&
        !strcmp(marks.bookmarkView_.notice, "BOOKMARKS_UNSAVED"), "failed deletion stays pending");
  marks.canStop = false;
  marks.exitToUI(core);
  check(core.storage.writes == 51, "emergency restart does not retry pending bookmarks");
  marks.canStop = true;
  marks.exitToUI(core);
  check(transitionMessage == "BOOKMARKS_UNSAVED", "final failure warns before restart");
  core.storage.writable = true;
  marks.exit(core);
  check(core.storage.savedCount == 49, "normal state exit retries pending deletion");
  check(core.storage.saved[0].sectionPage == 0 && core.storage.saved[1].sectionPage == 2 &&
        core.storage.saved[48].sectionPage == 49, "retry removes the selected record and preserves its neighbors");
  reset();
  ReaderState sleeping;
  sleeping.render(core);
  core.storage.writable = false;
  sleeping.addBookmark(core);
  sleeping.exit(core);
  check(core.bookmarkSaveFailed && transitionMessage.empty(), "sleep receives the warning before it snapshots the page");
  for (auto type : {ContentType::Fb2, ContentType::Epub}) {
    reset();
    core.content.meta.type = type;
    core.content.provider.sections = 3;
    ReaderState reader;
    reader.currentSpineIndex_ = reader.lastRenderedSpineIndex_ = 2;
    reader.lastRenderedSectionPage_ = 1;
    reader.addBookmark(core);
    reader.lastRenderedSpineIndex_ = 0;
    reader.lastRenderedSectionPage_ = 3;
    reader.addBookmark(core);
    reader.parser_ = std::make_unique<Parser>();
    reader.parserSpineIndex_ = 2;
    reader.jumpToBookmark(core, 0);
    check(reader.currentSpineIndex_ == 0 && reader.currentSectionPage_ == 3 &&
              !reader.pageCache_ && !reader.parser_ && reader.parserSpineIndex_ == -1,
          "bookmarks follow chapter order and discard layout from another chapter");
    reader.pageCache_ = std::make_unique<Cache>();
    reader.jumpToBookmark(core, 0);
    check(reader.pageCache_ != nullptr, "a bookmark in the same chapter reuses its layout");
    reader.jumpToBookmark(core, 1);
    check(reader.currentSpineIndex_ == 2 && reader.currentSectionPage_ == 1, "return to a later bookmarked chapter");
    reader.bookmarks_[0].spineIndex = 3;
    reader.jumpToBookmark(core, 0);
    check(reader.currentSpineIndex_ == 2 && reader.currentSectionPage_ == 1, "ignore a chapter removed from the book");
    reader.pageCache_ = std::make_unique<Cache>();
    reader.bookmarks_[0].spineIndex = 1;
    reader.bookmarks_[0].sectionPage = -1;
    reader.jumpToBookmark(core, 0);
    check(reader.currentSpineIndex_ == 2 && reader.currentSectionPage_ == 1 && reader.pageCache_,
          "reject a cover sentinel in a nonzero chapter");
    reader.bookmarks_[0].spineIndex = 0;
    reader.jumpToBookmark(core, 0);
    check(reader.currentSpineIndex_ == 0 && reader.currentSectionPage_ == -1 && !reader.pageCache_,
          "the real cover bookmark remains available");
  }
  for (bool cover : {false, true}) {
    for (bool landscape : {false, true}) {
      for (bool pageTaps : {false, true}) {
        reset();
        saveTransition(BootMode::READER, "/new.epub", ReturnTo::RECENT);
        coldBoot();
        check(detectBootMode() == BootMode::READER, "touch exit starts from a reader boot");
        ReaderState reader;
        reader.sourceState_ = StateId::Recent;
        reader.currentSectionPage_ = cover ? -1 : 0;
        reader.renderer_.width = landscape ? 800 : 480;
        reader.renderer_.height = landscape ? 480 : 800;
        core.settings.touchPageTurns = pageTaps;
        const TouchPoint back{0, int16_t(reader.renderer_.height - 1)};
        const TouchPoint confirm{int16_t(reader.renderer_.width - 1), back.y};
        const TouchPoint footer{int16_t(reader.renderer_.width / 2), back.y};
        check(core.events.push(Event::tap(footer)), "bottom-center tap is queued");
        reader.update(core);
        check(!reader.menuMode_ && ESP.count == 0, "bottom center stays inactive on text and cover");
        check(core.events.push(Event::tap(confirm)), "Confirm tap is queued");
        reader.update(core);
        check(reader.menuMode_, "Confirm opens the reader menu from text and cover");
        check(reader.menuView_.itemCount() == 3, "all touch menus omit the book-exit item");
        check(core.events.push(Event::tap(back)), "Back closes the popup");
        reader.update(core);
        check(!reader.menuMode_ && ESP.count == 0, "corner Back returns to reading without closing the book");
        check(core.events.push(Event::tap(back)), "trailing Back tap is queued");
        reader.update(core);
        check(ESP.count == 0, "close guard prevents a trailing corner tap from exiting");
        nowMs += 300;
        check(core.events.push(Event::tap({int16_t(reader.renderer_.width / 2), 100})), "menu tap is queued");
        reader.update(core);
        check(reader.menuMode_, "menu opens after the close guard expires");
        check(core.events.push(Event::tap(footer)), "outside bottom-center tap is queued");
        reader.update(core);
        check(!reader.menuMode_ && ESP.count == 0, "bottom center dismisses an open popup");
        nowMs += 300;
        check(core.events.push(Event::tap(back)), "Back exits the book after the guard expires");
        reader.update(core);
        check(ESP.count == 1, "corner Back exits on every touch device");
        coldBoot();
        check(detectBootMode() == BootMode::UI, "touch reader exit boots into UI mode");
        check(cachedTransition.returnTo == ReturnTo::RECENT, "touch reader exit keeps the return destination");
      }
    }
  }
  reset();
  ReaderState confirmReader;
  check(core.events.push(Event::tap({479, 799})), "Confirm opens the menu");
  confirmReader.update(core);
  confirmReader.menuView_.selected = static_cast<int8_t>(ui::ReaderMenuView::Item::BookStats);
  check(core.events.push(Event::tap({479, 799})), "Confirm selects the current item");
  confirmReader.update(core);
  check(confirmReader.bookStatsMode_ && !confirmReader.menuMode_ && ESP.count == 0,
        "corner Confirm enters the selected statistics screen without exiting");
  for (bool duringChunk : {false, true}) {
    reset();
    saveTransition(BootMode::READER, "/new.epub", ReturnTo::RECENT);
    coldBoot();
    check(detectBootMode() == BootMode::READER, "indexing starts after the reader boot");
    ReaderState indexing;
    indexing.sourceState_ = StateId::FileList;
    indexing.indexingInProgress_ = true;
    indexing.cancelIndexingChunk = duringChunk;
    if (!duringChunk) check(core.events.push(Event::buttonPress(Button::Back)), "Back enters the event queue");
    const auto next = indexing.update(core);
    check(next.next == StateId::Reader, "indexing cancellation cannot request an absent UI state");
    check(ESP.count == 1, "indexing cancellation restarts the reader");
    check(ProgressManager::writes == 0, "cancel before the first page preserves saved progress");
    coldBoot();
    check(detectBootMode() == BootMode::UI, "indexing cancellation boots into UI mode");
    check(cachedTransition.returnTo == ReturnTo::RECENT, "indexing cancellation retains the return destination");
    check(strcmp(disk.lastBookPath, "/good.epub") == 0, "indexing cancellation retains the previous resume target");
  }
  reset();
  ReaderState indexed;
  indexed.indexingInProgress_ = true;
  check(indexed.update(core).next == StateId::Reader && ESP.count == 0,
        "completed indexing stays in the reader without a restart");
  puts("PASS: indexing cancellation reboots into UI without replacing saved reading progress");
  for (bool fromLibrary : {false, true}) {
    for (bool illustrated : {false, true}) {
      reset();
      if (fromLibrary) saveTransition(BootMode::READER, "/new.epub", ReturnTo::HOME);
      coldBoot();
      check(detectBootMode() == BootMode::READER, "open the selected or last book");
      ReaderState reader;
      reader.openingMessageVisible_ = getTransition().openingBook;
      reader.pageCache_->illustrated = illustrated;
      reader.pagesUntilFullRefresh_ = 4;
      reader.beginCacheWait(core);
      reader.beginCacheWait(core);
      check(core.input.pageButtonsBlocked, "block page turns during opening");
      reader.render(core);
      check(!core.input.pageButtonsBlocked, "restore input after the page");
      check(reader.renderer_.frames == (fromLibrary ? "P" : illustrated ? "__P" : "_P"),
            "only a library open already has a wait message");
      reader.beginCacheWait(core);
      check(reader.renderer_.frames.back() == '_', "later cache waits still show Indexing");
      reader.endCacheWait(core);
    }
  }
  for (bool waiting : {false, true}) {
    for (bool illustrated : {false, true}) {
      for (int interval : {0, 1, 5}) {
        reset();
        core.content.meta.type = ContentType::Fb2;
        core.settings.refreshInterval = interval;
        ReaderState reader;
        reader.cacheWaitActive_ = waiting;
        reader.pageCache_->illustrated = illustrated;
        reader.pagesUntilFullRefresh_ = interval == 5 ? 4 : 1;
        reader.render(core);
        check(reader.renderer_.frames == (waiting && illustrated && interval != 1 ? "_P" : "P"),
              "clear Indexing before a fast image refresh, but not before text or a scheduled clean refresh");
      }
    }
  }
  reset();
  for (auto type : {ContentType::Epub, ContentType::Fb2}) {
    core.content.meta.type = type;
    ReaderState failedFinal;
    failedFinal.hasRenderedPage_ = true;
    failedFinal.currentSpineIndex_ = 1;
    failedFinal.render(core);
    check(failedFinal.readingSession_.progress != 100, "the end screen alone cannot confirm a failed last page");
    core.content.provider.sections = 2;
    for (int lastPage : {0, 2}) {
      ReaderState tail;
      tail.hasRenderedPage_ = true;
      tail.lastRenderedSectionPage_ = lastPage;
      tail.lastRenderedAtSectionEnd_ = lastPage == 2;
      tail.globalSectionPageMetrics_ = {{3, true, 200}, {1, false, 30}};
      tail.currentSpineIndex_ = 1;
      tail.pageCache_->count = 0;
      tail.render(core);
      check((tail.readingSession_.progress == 100) == (lastPage == 2),
            "an empty tail confirms the last readable page but not a chapter jump");
    }
    core.content.provider.sections = 3;
    for (int next : {1, 2}) {
      ReaderState lowHeap;
      lowHeap.hasRenderedPage_ = lowHeap.lastRenderedAtSectionEnd_ = true;
      lowHeap.currentSpineIndex_ = next;
      lowHeap.storedChapterPages = 0;
      lowHeap.pageCache_->count = 0;
      lowHeap.render(core);
      check(lowHeap.currentSpineIndex_ == 2, "all trailing empty sections are traversed");
      check(lowHeap.emptyTailStart_ == next, "the reader remembers the confirmed empty suffix");
      check((lowHeap.readingSession_.progress == 100) == (next == 1),
            "without metrics only a contiguous empty tail confirms completion");
    }
    ReaderState reflow;
    reflow.hasRenderedPage_ = true;
    reflow.globalSectionPageMetrics_ = {{1, true, 200}, {0, true, 10}, {0, true, 20}};
    reflow.currentSpineIndex_ = 2;
    reflow.pageCache_->count = 0;
    reflow.render(core);
    check(reflow.readingSession_.progress != 100, "old metrics cannot confirm a replacement layout");
    core.content.provider.sections = 1;
    for (int pages : {1, 17}) {
      ReaderState cached;
      cached.pageCache_.reset();
      cached.currentSectionPage_ = INT16_MAX;
      cached.storedChapterPages = pages;
      cached.render(core);
      check(cached.renderer_.displays == 1, "cached backward chapter jump must not show an indexing screen");
      check(cached.hasRenderedPage_ && cached.lastRenderedSectionPage_ == pages - 1,
            "cached backward chapter jump renders the final page");
    }
    for (bool hasPartialCache : {false, true}) {
      ReaderState uncached;
      uncached.pageCache_.reset();
      uncached.currentSectionPage_ = INT16_MAX;
      uncached.storedChapterPages = hasPartialCache ? 5 : -1;
      uncached.storedChapterPartial = hasPartialCache;
      uncached.chapterPages = 17;
      uncached.render(core);
      check(uncached.hasRenderedPage_ && uncached.lastRenderedSectionPage_ == 16,
            "uncached backward chapter jump completes the chapter before selecting its final page");
    }
  }
  puts("PASS: backward chapter transitions use complete caches and finish partial or missing caches");
  reset();
  saveTransition(BootMode::READER, "/new.epub", ReturnTo::RECENT);
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "pending open must retain known-good book");
  coldBoot();
  check(detectBootMode() == BootMode::READER, "pending book opens after reboot");
  check(strcmp(cachedTransition.bookPath, "/new.epub") == 0, "reader receives pending book");
  check(cachedTransition.returnTo == ReturnTo::RECENT, "return destination survives reboot");
  coldBoot();
  check(detectBootMode() == BootMode::UI, "reset before first page must not repeat reader attempt");
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "failed attempt retains known-good book");

  reset();
  check(detectBootMode() == BootMode::READER, "last document startup opens known-good book");
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "startup guard does not erase known-good path");
  coldBoot();
  check(detectBootMode() == BootMode::UI, "automatic startup also prevents failed-render loops");
  reset();
  saveTransition(BootMode::READER, "/missing.epub", ReturnTo::FILE_MANAGER);
  coldBoot();
  check(detectBootMode() == BootMode::UI, "missing pending book returns to UI");
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "missing book preserves previous target");

  for (auto type : {ContentType::Epub, ContentType::Fb2, ContentType::Txt, ContentType::Markdown, ContentType::Html, ContentType::Xtc}) {
    reset();
    core.content.meta.type = type;
    core.settings.pendingTransition = 1;
    ReaderState state;
    if (type == ContentType::Xtc) state.xtcRenderer_.result = XtcPageRenderer::RenderResult::PageLoadFailed;
    else state.pageCache_->readable = false;
    state.render(core);
    check(strcmp(disk.lastBookPath, "/good.epub") == 0, "failed page cannot replace resume target");
    check(RecentBooksStore::instance().adds == 0, "failed page stays out of recents");
    state.pageCache_ = std::make_unique<Cache>();
    state.xtcRenderer_.result = XtcPageRenderer::RenderResult::Success;
    state.needsRender_ = true;
    state.render(core);
    check(strcmp(disk.lastBookPath, "/new.epub") == 0, "successful page records new resume target");
    check(disk.pendingTransition == 0, "successful page clears boot-attempt guard");
    check(RecentBooksStore::instance().path == "/new.epub", "successful page enters recents");
    const unsigned afterFirstPage = saves;
    state.currentPage_ = 1;
    state.needsRender_ = true;
    state.render(core);
    check(saves == afterFirstPage && RecentBooksStore::instance().adds == 1, "later pages do not repeat book registration");
    check(state.lastRenderedPage_ == 1, "successful flat-page position advances");
    state.currentPage_ = 2;
    state.pageCache_->readable = false;
    state.xtcRenderer_.result = XtcPageRenderer::RenderResult::PageLoadFailed;
    state.needsRender_ = true;
    state.render(core);
    check(state.lastRenderedPage_ == 1, "failed page does not advance saved position");
    ProgressManager::writes = 0;
    state.exitToUI(core);
    check(ProgressManager::writes == 1 && ProgressManager::saved.flatPage == 1,
          "library exit stores the last successful page, not the failed request");
    ProgressManager::writes = 0;
    state.exit(core);
    check(ProgressManager::writes == 1 && ProgressManager::saved.flatPage == 1,
          "exit stores the last successful page, not the failed request");
  }

  reset();
  core.content.meta.type = ContentType::Epub;
  core.settings.pendingTransition = 1;
  ReaderState flaky;
  saveAllowed = false;
  flaky.render(core);
  check(flaky.lastRenderedPage_ == 0, "rendered page advances position despite the failed settings save");
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "failed save retains the previous resume target");
  check(RecentBooksStore::instance().adds == 0, "failed save stays out of recents");
  ProgressManager::writes = 0;
  flaky.exit(core);
  check(ProgressManager::writes == 1 && ProgressManager::saved.flatPage == 0,
        "exit stores the rendered page even when the settings save failed");

  reset();
  core.content.meta.type = ContentType::Epub;
  core.settings.pendingTransition = 1;
  ReaderState retry;
  saveAllowed = false;
  retry.render(core);
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "storage failure defers resume registration");
  saveAllowed = true;
  retry.currentPage_ = 1;
  retry.needsRender_ = true;
  retry.render(core);
  check(strcmp(disk.lastBookPath, "/new.epub") == 0, "later page retries the resume save after storage recovers");
  check(disk.pendingTransition == 0, "recovered save clears the boot-attempt guard");
  check(RecentBooksStore::instance().adds == 1 && RecentBooksStore::instance().path == "/new.epub",
        "recovered save registers the book exactly once");
  const unsigned afterRecovery = saves;
  retry.currentPage_ = 2;
  retry.needsRender_ = true;
  retry.render(core);
  check(saves == afterRecovery && RecentBooksStore::instance().adds == 1,
        "later pages do not repeat book registration after recovery");
  check(retry.lastRenderedPage_ == 2, "flat-page position keeps advancing after recovery");
  ProgressManager::writes = 0;
  retry.exit(core);
  check(ProgressManager::writes == 1 && ProgressManager::saved.flatPage == 2,
        "exit after recovery stores the newest successful page");
  for (int mode = 0; mode < 5; ++mode) {
    reset();
    ReaderState state;
    state.indexingInProgress_ = mode == 0;
    state.menuMode_ = mode == 1;
    state.bookmarkMode_ = mode == 2;
    state.tocMode_ = mode == 3;
    state.bookStatsMode_ = mode == 4;
    state.render(core);
    check(strcmp(disk.lastBookPath, "/good.epub") == 0, "overlay does not register a book");
  }
  reset();
  core.content.meta.type = ContentType::Html;
  ReaderState hidden;
  hidden.pageCache_->count = 0;
  hidden.render(core);
  check(hidden.renderer_.message == "END_OF_BOOK" && !hidden.hasRenderedPage_,
        "a complete HTML document without visible content is not a page read failure");
  reset();
  ReaderState empty;
  empty.globalSectionPageMetrics_.resize(1);
  empty.pageCache_->count = 0;
  empty.render(core);
  check(empty.readingSession_.progress != 100, "an empty book has no final page");
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "empty book does not register");
  ProgressManager::writes = 0;
  empty.exitToUI(core);
  check(ProgressManager::writes == 0, "library exit without a page preserves saved progress");
  ProgressManager::writes = 0;
  empty.exit(core);
  check(ProgressManager::writes == 0, "exit without a page leaves saved progress unchanged");
  reset();
  ReaderState unread;
  unread.progressLoaded_ = false;
  unread.render(core);
  check(unread.hasRenderedPage_, "a progress read failure does not block reading");
  unread.exitToUI(core);
  check(!core.storage.writes, "library exit without edits leaves bookmarks alone");
  unread.exit(core);
  check(ProgressManager::writes == 0, "neither exit replaces unread progress");
  reset();
  ReaderState busy;
  busy.canStop = false;
  busy.render(core);
  check(strcmp(disk.lastBookPath, "/good.epub") == 0, "busy cache owner does not register a book");
  reset();
  ReaderState cover;
  core.settings.showImages = true;
  cover.currentSectionPage_ = -1;
  cover.coverSucceeds = true;
  cover.render(core);
  check(strcmp(disk.lastBookPath, "/new.epub") == 0, "rendered cover records the book");
  for (bool images : {false, true}) {
    for (bool available : {false, true}) {
      reset();
      core.content.meta.type = ContentType::Fb2;
      core.content.provider.sections = 184;
      core.settings.showImages = images;
      SdMan.coverAvailable = available;
      ReaderState reader;
      reader.coverSucceeds = available;
      reader.currentSpineIndex_ = 8;
      reader.render(core);
      reader.currentSpineIndex_ = 0;
      reader.currentSectionPage_ = 0;
      reader.needsRender_ = true;
      reader.render(core);
      reader.navigatePrev(core);
      if (images && available) {
        reader.render(core);
        check(reader.lastRenderedSectionPage_ == -1, "previous page reaches the cover after resuming FB2");
        reader.navigateNext(core);
        check(reader.currentSpineIndex_ == 0 && reader.currentSectionPage_ == 0 && reader.needsRender_,
              "next page from the cover returns to the first FB2 section");
      } else {
        check(reader.currentSectionPage_ == 0 && !reader.needsRender_ && reader.pageCache_,
              "a missing or disabled cover leaves the first page in place");
      }
    }
  }
  reset();
  core.content.meta.type = ContentType::Fb2;
  core.settings.showImages = true;
  for (bool available : {false, true}) {
    ReaderState pending;
    pending.coverDone_ = false;
    pending.coverSucceeds = available;
    pending.storedChapterPages = 2;
    pending.render(core);
    pending.navigatePrev(core);
    pending.render(core);
    check(pending.lastRenderedSectionPage_ == (available ? -1 : 0) && pending.currentSpineIndex_ == 0,
          "after background cancellation show the FB2 cover or keep the first text page");
  }
  for (auto type : {ContentType::Epub, ContentType::Fb2}) {
    for (bool available : {false, true}) {
      reset();
      core.content.meta.type = type;
      core.content.provider.sections = 4;
      core.settings.showImages = true;
      ReaderState resumed;
      resumed.coverSucceeds = SdMan.coverAvailable = available;
      resumed.textStartIndex_ = type == ContentType::Epub ? 1 : 0;
      resumed.firstReadable = resumed.currentSpineIndex_ = 3;
      resumed.storedChapterPages = 2;
      resumed.render(core);
      resumed.navigatePrevChapter(core);
      resumed.render(core);
      check(resumed.lastRenderedSpineIndex_ == 3 && resumed.lastRenderedSectionPage_ == 0,
            "previous chapter does not cross leading empty sections to the cover");
      resumed.navigatePrev(core);
      resumed.render(core);
      check(resumed.lastRenderedSpineIndex_ == (available ? 0 : 3) &&
                resumed.lastRenderedSectionPage_ == (available ? -1 : 0),
            "previous skips empty leading sections to reach a cover or restore the text");
      if (available) {
        resumed.navigateNext(core);
        resumed.render(core);
        check(resumed.lastRenderedSpineIndex_ == 3 && resumed.lastRenderedSectionPage_ == 0,
              "return from the cover across empty sections");
      }
    }
  }
  reset();
  core.settings.showImages = true;
  core.content.provider.sections = 4;
  ReaderState fallback;
  fallback.firstReadable = 1;
  fallback.storedChapterPages = 2;
  fallback.currentSpineIndex_ = 3;
  fallback.render(core);
  fallback.bookmarkCount_ = 1;
  fallback.bookmarks_[0].sectionPage = -1;
  fallback.jumpToBookmark(core, 0);
  fallback.render(core);
  check(fallback.lastRenderedSpineIndex_ == 1, "a missing cover bookmark searches forward for text");
  for (unsigned pages : {1u, 2u}) {
    ReaderState duplicate;
    duplicate.currentSectionPage_ = -1;
    duplicate.coverSucceeds = true;
    duplicate.render(core);
    duplicate.pageCache_->illustrated = true;
    duplicate.pageCache_->count = pages;
    duplicate.storedChapterPages = 2;
    duplicate.navigateNextChapter(core);
    duplicate.render(core);
    check(duplicate.lastRenderedSpineIndex_ == 0 && duplicate.lastRenderedSectionPage_ == 0,
          "keep the first authored illustration even after a synthetic cover");
  }
  for (int start : {0, 1, 3}) {
    for (bool available : {false, true}) {
      reset();
      core.settings.showImages = true;
      core.content.provider.sections = 4;
      ReaderState epub;
      epub.textStartIndex_ = start;
      epub.coverSucceeds = available;
      epub.currentSectionPage_ = -1;
      epub.render(core);
      if (available) {
        epub.parser_ = std::make_unique<Parser>();
        epub.parserSpineIndex_ = start;
        epub.navigateNext(core);
        check(epub.pageCache_ && epub.parser_, "keep the chapter prepared while showing the cover");
      }
      check(epub.currentSpineIndex_ == start && epub.currentSectionPage_ == 0,
            "cover artwork does not determine the first EPUB chapter");
      if (available) {
        epub.navigatePrev(core);
        check(epub.currentSpineIndex_ == 0 && epub.currentSectionPage_ == -1, "EPUB returns to its cover");
      }
    }
  }
  reset();
  saveAllowed = false;
  check(detectBootMode() == BootMode::UI, "failed boot guard write must not start reader");
  for (int storedPages : {-1, 5}) {
    reset();
    core.content.meta.type = ContentType::Epub;
    ReaderState requested;
    requested.pageCache_.reset();
    requested.currentSectionPage_ = 17;
    requested.storedChapterPages = storedPages;
    requested.storedChapterPartial = storedPages >= 0;
    requested.chapterPages = 23;
    requested.render(core);
    check(requested.hasRenderedPage_ && requested.lastRenderedSectionPage_ == 17,
          "distant saved page renders after repeated cache batches");
    check(requested.pageCache_ && requested.pageCache_->count == 20 && requested.pageCache_->partial,
          "distant saved page stops cache growth at the covering batch");
  }
  reset();
  ReaderState complete;
  complete.pageCache_.reset();
  complete.currentSectionPage_ = 17;
  complete.storedChapterPages = 12;
  complete.storedChapterPartial = false;
  complete.render(core);
  check(complete.hasRenderedPage_ && complete.lastRenderedSectionPage_ == 11,
        "only a complete cache clamps an excessive requested page");
  reset();
  ReaderState reflowed;
  reflowed.pageCache_->count = 6;
  reflowed.currentSectionPage_ = 9;
  reflowed.render(core);
  check(reflowed.hasRenderedPage_ && reflowed.lastRenderedSectionPage_ == 5,
        "a completed background reflow clamps the previously visible page");
  reset();
  ReaderState completedDuringGrowth;
  completedDuringGrowth.pageCache_.reset();
  completedDuringGrowth.currentSectionPage_ = 17;
  completedDuringGrowth.storedChapterPages = 5;
  completedDuringGrowth.storedChapterPartial = true;
  completedDuringGrowth.chapterPages = 12;
  completedDuringGrowth.render(core);
  check(completedDuringGrowth.hasRenderedPage_ && completedDuringGrowth.lastRenderedSectionPage_ == 11,
        "a cache that completes below the requested page renders its actual last page");
  for (bool failBuild : {false, true}) {
    reset();
    ReaderState failed;
    failed.pageCache_.reset();
    failed.currentSectionPage_ = 17;
    failed.storedChapterPages = 5;
    failed.storedChapterPartial = true;
    failed.chapterPages = -1;
    failed.failCacheBuild = failBuild;
    failed.hasRenderedPage_ = true;
    failed.lastRenderedSectionPage_ = 9;
    failed.render(core);
    check(failed.lastRenderedSectionPage_ == 9 && !failed.needsRender_,
          "failed cache growth preserves the last position and stops retrying");
    check(failed.cacheBuildCalls <= 2, "failed cache growth is bounded");
  }
  reset();
  ReaderState readAhead;
  readAhead.currentSectionPage_ = 4;
  readAhead.pageCache_->count = 5;
  readAhead.pageCache_->partial = true;
  readAhead.chapterPages = 10;
  readAhead.failCacheExtension = true;
  readAhead.render(core);
  check(readAhead.hasRenderedPage_ && readAhead.lastRenderedSectionPage_ == 4,
        "failed optional read-ahead keeps the cached page readable");
  check(readAhead.cacheBuildCalls == 1 && readAhead.pageCache_ && readAhead.pageCache_->count == 5 &&
            readAhead.pageCache_->partial,
        "failed optional read-ahead restores the committed cache state");
  reset();
  ReaderState initialRetry;
  initialRetry.initialImageRetryPending_ = true;
  initialRetry.pageCache_->retryImages = true;
  initialRetry.render(core);
  check(initialRetry.hasRenderedPage_ && initialRetry.backgroundStarts == 1,
        "the first rendered placeholder schedules the cancelled initial retry");
  reset();
  ReaderState freshRetry;
  freshRetry.initialImageRetryPending_ = true;
  freshRetry.pageCache_.reset();
  freshRetry.chapterPages = 1;
  freshRetry.freshRetryImages = true;
  freshRetry.render(core);
  check(freshRetry.hasRenderedPage_ && freshRetry.backgroundStarts == 0,
        "a newly created placeholder does not schedule a post-render retry");
  reset();
  ReaderState transientLoadFailure;
  transientLoadFailure.initialImageRetryPending_ = true;
  transientLoadFailure.pageCache_.reset();
  transientLoadFailure.loadMarkedCacheOnBuild = true;
  transientLoadFailure.render(core);
  check(transientLoadFailure.hasRenderedPage_ && transientLoadFailure.backgroundStarts == 1,
        "a marked cache recovered by the second load schedules the initial image retry");
  reset();
  ReaderState retryReadFailure;
  retryReadFailure.pageCache_->readable = false;
  retryReadFailure.pageCache_->retryImages = true;
  retryReadFailure.render(core);
  check(retryReadFailure.pageCache_ && retryReadFailure.pageCache_->retryImages &&
            retryReadFailure.cacheBuildCalls == 0,
        "a temporary read failure does not discard a retry-marked cache");
  reset();
  ReaderState recovered;
  recovered.pageCache_->readable = false;
  recovered.chapterPages = 1;
  recovered.render(core);
  check(recovered.hasRenderedPage_ && recovered.lastRenderedSectionPage_ == 0,
        "a corrupt page rebuilds and renders without another request");
  check(recovered.cacheBuildCalls == 1, "a corrupt page causes one rebuild");
  reset();
  ReaderState persistent;
  persistent.openingMessageVisible_ = true;
  persistent.pageCache_->readable = false;
  persistent.chapterPages = 1;
  persistent.rebuiltPageReadable = false;
  persistent.render(core);
  check(!persistent.hasRenderedPage_ && !persistent.needsRender_,
        "persistent page corruption shows a stable error");
  check(persistent.cacheBuildCalls == 1, "persistent page corruption permits one rebuild");
  check(persistent.pageCache_ != nullptr, "persistent page corruption retains the rebuilt cache");
  persistent.renderer_.frames.clear();
  persistent.beginCacheWait(core);
  check(persistent.renderer_.frames == "_", "show Indexing again after a failed first page");
  persistent.endCacheWait(core);
  check(ProgressManager::writes == 0 && RecentBooksStore::instance().adds == 0,
        "persistent page corruption does not save new progress or recents");
  puts("PASS: distant pages, bounded cache failures, and corrupt-page recovery preserve reading state");
  puts("PASS: reboot handoff preserves the previous book; successful pages record resume and recents;"
       " failed saves retry on later pages");
}
'''


def main():
    source_root = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT
    boot = (source_root / "src/core/BootMode.cpp").read_text()
    reader = (source_root / "src/states/ReaderState.cpp").read_text()
    boot_methods = ["BootMode detectBootMode(", "void saveTransition(", "void clearTransition(",
                    "const ModeTransition& getTransition("]
    reader_methods = ["void ReaderState::render(", "void ReaderState::renderCurrentPage(",
                      "void ReaderState::navigatePrev(", "void ReaderState::navigateNext(",
                      "void ReaderState::navigatePrevChapter(", "void ReaderState::navigateNextChapter(",
                      "void ReaderState::applyNavResult(", "bool ReaderState::canShowCover(", "bool ReaderState::tryRenderCover(",
                      "void ReaderState::renderCachedPage(", "void ReaderState::renderXtcPage(",
                      "bool ReaderState::ensurePageCached(", "void ReaderState::exit(", "void ReaderState::exitToUI(",
                      "void ReaderState::beginCacheWait(",
                      "void ReaderState::endCacheWait(", "StateTransition ReaderState::update(",
                      "void ReaderState::enterMenuMode(", "void ReaderState::exitMenuMode(",
                      "void ReaderState::restoreOverlayBackground(", "void ReaderState::showBookmarkNotification(",
                      "void ReaderState::handleMenuInput(", "void ReaderState::handleMenuAction(",
                      "void ReaderState::addBookmark(", "void ReaderState::jumpToBookmark(",
                      "bool ReaderState::saveBookmarks(", "void ReaderState::deleteBookmark(",
                      "void ReaderState::populateBookmarkView(",
                      "void ReaderState::enterBookStatsMode("]
    if "void ReaderState::onPageRendered(" in reader:
        reader_methods.append("void ReaderState::onPageRendered(")
    harness = HARNESS.replace("@BOOT@", "\n".join(block(boot, name) for name in boot_methods))
    bookmarks = (ROOT / "src/content/BookmarkManager.cpp").read_text()
    reader_methods_code = block(reader, "struct OpenInput {") + ";\n" + block(bookmarks, "int BookmarkManager::findAt(")
    harness = harness.replace("@READER@", reader_methods_code + "\n" + "\n".join(block(reader, name) for name in reader_methods))
    navigation = (ROOT / "src/content/ReaderNavigation.cpp").read_text()
    harness = harness.replace("@PAGE_TURNS@", "\n".join(block(navigation, "ReaderNavigation::NavResult ReaderNavigation::" + name)
                                                       for name in ("prev(", "next(")))
    harness = harness.replace("@SKIP_EMPTY@", block(navigation, "ReaderNavigation::NavResult ReaderNavigation::skipEmptySection("))
    views = (ROOT / "src/ui/views/ReaderViews.h").read_text()
    harness = harness.replace("@TAP_GUARD@", block(views, "class OverlayTapGuard"))
    harness = harness.replace("@MENU_VIEW@", block(views, "struct ReaderMenuView"))
    policy = (ROOT / "src/core/ExitToUiTransition.cpp").read_text()
    harness = harness.replace("@EXIT_POLICY@", block(policy, "ExitToUiPlan planExitToUi("))
    with tempfile.TemporaryDirectory(prefix="papyrix-reader-resume-") as directory:
        path = Path(directory)
        source = path / "resume.cpp"
        source.write_text(harness)
        binary = path / "resume"
        for target in ("X4PRO", "STICKY", "MURPHY_M4"):
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", f"-DPAPYRIX_TARGET_{target}=1",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "lib/BoardSupport/include"),
                            "-I", str(ROOT / "lib/EInkDisplay/include"),
                            "-I", str(ROOT / "lib/PageCache/src"),
                            str(source), str(ROOT / "src/core/ReaderButtonDispatcher.cpp"),
                            str(ROOT / "src/ui/TouchLayout.cpp"),
                            str(ROOT / "src/content/GlobalPageMetrics.cpp"),
                            "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()

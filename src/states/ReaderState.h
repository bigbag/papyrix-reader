#pragma once

#include <BackgroundTask.h>
#include <PageCache.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "../content/BookmarkManager.h"
#include "../content/GlobalPageMetrics.h"
#include "../content/ReaderNavigation.h"
#include "../content/ReadingSessionTracker.h"
#include "../content/ReadingStatsStore.h"
#include "../core/ReaderButtonDispatcher.h"
#include "../core/Types.h"
#include "../rendering/XtcPageRenderer.h"
#include "../ui/views/HomeView.h"
#include "../ui/views/ReaderViews.h"
#include "State.h"

class ContentParser;
class GfxRenderer;
class Page;
struct RenderConfig;
struct Theme;

namespace papyrix {

// Forward declarations
class Core;
struct Event;

// ReaderState - unified reader for all content types
// Uses ContentHandle to abstract Epub/Xtc/Txt/Markdown differences
// Uses PageCache for all formats with partial caching support
// Delegates to: XtcPageRenderer (binary rendering), ProgressManager (persistence),
//               ReaderNavigation (page traversal)
class ReaderState : public State {
 public:
  explicit ReaderState(GfxRenderer& renderer);
  ~ReaderState() override;

  void enter(Core& core) override;
  void exit(Core& core) override;
  StateTransition update(Core& core) override;
  void render(Core& core) override;
  StateId id() const override { return StateId::Reader; }

  // Set content path before entering state
  void setContentPath(const char* path);

  // Reading position
  uint32_t currentPage() const { return currentPage_; }
  void setCurrentPage(uint32_t page) { currentPage_ = page; }

 private:
  GfxRenderer& renderer_;
  XtcPageRenderer xtcRenderer_;
  char contentPath_[BufferSize::FilePath];
  uint32_t sourceFingerprint_ = 0;
  uint32_t currentPage_;
  bool needsRender_;
  bool suppressRender_ = false;
  bool cacheWaitActive_ = false;
  bool openingMessageVisible_ = false;
  bool contentLoaded_;
  bool loadFailed_ = false;  // Track if content loading failed (for error state transition)

  // Reading position (maps to ReaderNavigation::Position)
  int currentSpineIndex_;
  int currentSectionPage_;

  // Last successfully rendered position (for accurate progress saving)
  int lastRenderedSpineIndex_ = 0;
  int lastRenderedSectionPage_ = 0;
  uint32_t lastRenderedPage_ = 0;
  uint32_t lastRenderedGeneration_ = 0;
  PageCache::Snapshot displayedCache_;
  ui::ReaderStatusBarData displayedStatus_{};
  bool lastRenderedAtSectionEnd_ = false;
  int emptyTailStart_ = -1;
  bool hasRenderedPage_ = false;
  bool progressLoaded_ = false;
  bool initialImageRetryPending_ = true;
  bool resumeRegistered_ = false;

  // Whether book has a valid cover image
  bool hasCover_ = false;

  // First text content spine index (from EPUB guide, 0 if not specified)
  int textStartIndex_ = 0;

  // Unified page cache for all content types
  // Ownership model: main thread owns pageCache_/parser_ when !cacheTask_.isRunning()
  //                  background task owns pageCache_/parser_ when cacheTask_.isRunning()
  // Navigation ALWAYS stops task first, then accesses cache/parser
  std::unique_ptr<PageCache> pageCache_;

  // Persistent parser for incremental (hot) extends — kept alive between extend calls
  // so the parser can resume from where it left off instead of re-parsing from byte 0
  std::unique_ptr<ContentParser> parser_;
  int parserSpineIndex_ = -1;
  uint8_t pagesUntilFullRefresh_;
  bool forceDoubleRefresh_ = false;

  // Background caching (uses BackgroundTask for proper lifecycle management)
  BackgroundTask cacheTask_;
  Core* coreForCacheTask_ = nullptr;
  bool thumbnailDone_ = false;
  bool coverDone_ = false;
  void startBackgroundCaching(Core& core);
  bool stopBackgroundCaching(bool waitForever = false);

  // Navigation helpers (delegates to ReaderNavigation)
  void navigateNext(Core& core);
  void navigatePrev(Core& core);
  void navigateNextChapter(Core& core);
  void navigatePrevChapter(Core& core);
  void applyNavResult(const ReaderNavigation::NavResult& result, Core& core);

  // Decision-only input dispatchers (own hold tracking and power-press timing)
  ReaderButtonDispatcher readerButtons_;
  TocInputDispatcher tocInput_;

  // Bookmark notification auto-dismiss timer
  uint32_t bookmarkNotifyMs_ = 0;
  void showBookmarkNotification(Core& core, const char* message);

  // Rendering
  void renderCurrentPage(Core& core);
  void renderCachedPage(Core& core, bool fromCover);
  void renderXtcPage(Core& core);
  bool renderCoverPage(Core& core, bool present = true);
  void restoreOverlayBackground(Core& core);
  bool canShowCover(Core& core) const;
  bool tryRenderCover(Core& core);
  void onPageRendered(Core& core);

  // Helpers
  void renderPageContents(Core& core, Page& page, int marginTop, int marginRight, int marginBottom, int marginLeft);
  void renderStatusBar(Core& core, int marginRight, int marginBottom, int marginLeft);

  // Global page metrics — whole-book page counting for EPUB/FB2
  using GlobalPageMetrics = page_metrics::Display;
  using SectionPageMetric = page_metrics::Section;
  void invalidateGlobalPageMetrics();
  bool applyLivePageCounts(int firstEmpty, int emptyCount);
  void initializeGlobalPageMetrics(Core& core, int firstEmpty, int emptyCount);
  void updateGlobalPageMetrics(Core& core, int firstEmpty = 0, int emptyCount = 0);
  GlobalPageMetrics resolveGlobalPageMetrics(Core& core);
  bool saveMetricsIndex(const std::string& sectionsDir, const RenderConfig& config);
  bool loadMetricsIndex(const std::string& sectionsDir, const RenderConfig& config, int spineCount);
  void deleteMetricsIndex(Core& core);

  std::vector<SectionPageMetric> globalSectionPageMetrics_;
  bool globalSectionPageMetricsInitialized_ = false;

  ReadingSessionTracker readingSession_;
  void recordReadingActivityIfMoved(int oldSpine, int oldSection, uint32_t oldPage);
  void updateReadingProgress(const GlobalPageMetrics& metrics);
  void refreshReadingProgress(Core& core);
  void flushReadingSession(Core& core);

  // Cache management
  bool ensurePageCached(Core& core, uint32_t pageNum);
  void loadCacheFromDisk(Core& core);
  void createOrExtendCache(Core& core, bool required = false);
  void beginCacheWait(Core& core);
  void endCacheWait(Core& core);

  void createOrExtendCacheImpl(ContentParser& parser, const std::string& cachePath, const RenderConfig& config,
                               bool required);
  void backgroundCacheImpl(ContentParser& parser, const std::string& cachePath, const RenderConfig& config,
                           uint32_t currentPage, bool deferImageRetry);

  // Display helpers
  void displayWithRefresh(Core& core);
  void displayGrayscaleBase(const Core& core);

  // Viewport calculation
  struct Viewport {
    int marginTop;
    int marginRight;
    int marginBottom;
    int marginLeft;
    int width;
    int height;
  };
  Viewport getReaderViewport(bool showStatusBar) const;
  RenderConfig makeRenderConfig(Core& core, const Theme& theme, const Viewport& viewport) const;

  // Anchor-to-page persistence for intra-spine TOC navigation
  static void saveAnchorMap(const ContentParser& parser, const PageCache& cache,
                            const std::function<bool()>& shouldAbort = nullptr);
  static bool anchorMapCurrent(const PageCache& cache, const std::function<bool()>& shouldAbort = nullptr);
  static int loadAnchorPage(const std::string& cachePath, const std::string& anchor, const RenderConfig& config);
  static std::vector<std::pair<std::string, uint32_t>> loadAnchorMap(const std::string& cachePath,
                                                                     const RenderConfig& config);

  // Source state (where reader was opened from)
  StateId sourceState_ = StateId::Home;

  // Cached chapter title for StatusChapter mode (avoids SD I/O on every render).
  // Valid while currentSpineIndex_ == cachedChapterSpine_ and
  // cachedChapterStartPage_ <= currentSectionPage_ < cachedChapterEndPage_.
  char cachedChapterTitle_[64] = "";
  int cachedChapterSpine_ = -1;
  int cachedChapterStartPage_ = 0;
  int cachedChapterEndPage_ = 0;

  // TOC overlay mode
  bool tocMode_ = false;
  ui::ChapterListView tocView_;

  void enterTocMode(Core& core);
  void exitTocMode();
  void handleTocInput(Core& core, const Event& e);
  void renderTocOverlay(Core& core);
  int tocVisibleCount() const;
  bool resolveFb2Chapters(Core& core);
  void populateTocView(Core& core);
  int findCurrentTocEntry(Core& core, int* outRangeStart = nullptr, int* outRangeEnd = nullptr,
                          ui::ChapterListView* view = nullptr);
  void jumpToTocEntry(Core& core, int tocIndex);

  // Menu overlay mode
  bool menuMode_ = false;
  ui::ReaderMenuView menuView_;
  ui::OverlayTapGuard overlayTapGuard_;
  void enterMenuMode(Core& core);
  void exitMenuMode();
  void handleMenuInput(Core& core, const Event& e);
  void handleMenuAction(Core& core, ui::ReaderMenuView::Item action);

  // Book statistics overlay mode
  bool bookStatsMode_ = false;
  ui::BookStatsView bookStatsView_;
  void enterBookStatsMode(Core& core);
  void exitBookStatsMode(Core& core);
  void handleBookStatsInput(Core& core, const Event& e);
  void populateBookStatsView(Core& core);

  // Bookmark overlay mode
  Bookmark bookmarks_[BookmarkManager::MAX_BOOKMARKS];
  int bookmarkCount_ = 0;
  bool bookmarksLoaded_ = false;
  bool bookmarksDirty_ = false;
  bool bookmarkMode_ = false;
  ui::BookmarkListView bookmarkView_;
  void enterBookmarkMode(Core& core);
  void exitBookmarkMode();
  void handleBookmarkInput(Core& core, const Event& e);
  void renderBookmarkOverlay(Core& core);
  void addBookmark(Core& core);
  void deleteBookmark(Core& core, int index);
  void jumpToBookmark(Core& core, int index);
  bool saveBookmarks(Core& core);
  void populateBookmarkView();
  int bookmarkVisibleCount() const;

  // Boot mode transition - exit to UI via restart
  void exitToUI(Core& core);

  // Full book pre-processing
  bool indexingInProgress_ = false;
  bool indexingCancelled_ = false;
  bool indexingFailed_ = false;
  int indexingSpine_ = 0;
  int indexingTotalSpines_ = 0;
  std::unique_ptr<PageCache> indexingCache_;
  std::unique_ptr<ContentParser> indexingParser_;
  uint32_t indexingLastRenderMs_ = 0;

  void startFullBookIndexing(Core& core);
  void processIndexingChunk(Core& core);
  void renderIndexingScreen(Core& core);
  bool isFullyIndexed(Core& core);
};

}  // namespace papyrix

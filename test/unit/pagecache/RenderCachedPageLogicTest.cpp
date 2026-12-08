#include "test_utils.h"

#include <climits>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// Redefine AbortCallback matching lib/PageCache/ContentParser.h
using AbortCallback = std::function<bool()>;

// Minimal Page stub
class Page {
 public:
  int id;
  explicit Page(int id) : id(id) {}
};

// Mock ContentParser (same as ContentParserAbortTest)
class MockContentParser {
 public:
  MockContentParser(int totalPages) : totalPages_(totalPages) {}

  bool parsePages(const std::function<void(std::unique_ptr<Page>)>& onPageComplete, uint16_t maxPages = 0,
                  const AbortCallback& shouldAbort = nullptr) {
    aborted_ = false;
    uint16_t pagesCreated = 0;
    bool hitMaxPages = false;

    for (int i = currentPage_; i < totalPages_; i++) {
      if (shouldAbort && shouldAbort()) {
        aborted_ = true;
        break;
      }
      if (hitMaxPages) break;

      onPageComplete(std::make_unique<Page>(i));
      pagesCreated++;
      currentPage_ = i + 1;

      if (maxPages > 0 && pagesCreated >= maxPages) {
        hitMaxPages = true;
      }
    }

    bool success = !aborted_;
    bool reachedEnd = (currentPage_ >= totalPages_);
    hasMore_ = (!reachedEnd && hitMaxPages) || aborted_ || (!reachedEnd && !success && pagesCreated > 0);

    return success;
  }

  bool hasMoreContent() const { return hasMore_; }
  bool canResume() const { return currentPage_ > 0 && hasMore_; }

  void reset() {
    currentPage_ = 0;
    hasMore_ = true;
    aborted_ = false;
  }

  int currentPage() const { return currentPage_; }

 private:
  int totalPages_;
  int currentPage_ = 0;
  bool hasMore_ = true;
  bool aborted_ = false;
};

// Simplified PageCache (same as ContentParserAbortTest)
class MockPageCache {
 public:
  bool create(MockContentParser& parser, uint16_t maxPages = 0, const AbortCallback& shouldAbort = nullptr) {
    pageCount_ = 0;
    isPartial_ = false;

    bool success = parser.parsePages([this](std::unique_ptr<Page>) { pageCount_++; }, maxPages, shouldAbort);

    if (shouldAbort && shouldAbort()) {
      return false;
    }
    if (!success && pageCount_ == 0) {
      return false;
    }

    isPartial_ = parser.hasMoreContent();
    return true;
  }

  bool extend(MockContentParser& parser, uint16_t additionalPages, const AbortCallback& shouldAbort = nullptr) {
    if (!isPartial_) return true;

    const uint16_t currentPages = pageCount_;

    if (parser.canResume()) {
      const uint16_t pagesBefore = pageCount_;
      bool parseOk = parser.parsePages([this](std::unique_ptr<Page>) { pageCount_++; }, additionalPages, shouldAbort);

      isPartial_ = parser.hasMoreContent();
      if (!parseOk && pageCount_ == pagesBefore) {
        return false;
      }
      return true;
    }

    // Cold path
    uint16_t targetPages = pageCount_ + additionalPages;
    parser.reset();
    bool result = create(parser, targetPages, shouldAbort);

    if (result && pageCount_ <= currentPages && !parser.hasMoreContent()) {
      isPartial_ = false;
    }

    return result;
  }

  bool loadFromDisk(uint16_t diskPages) {
    if (diskPages == 0) return false;
    pageCount_ = diskPages;
    isPartial_ = true;
    return true;
  }

  uint16_t pageCount() const { return pageCount_; }
  bool isPartial() const { return isPartial_; }

  static constexpr uint16_t EXTEND_THRESHOLD = 3;

  bool needsExtension(uint16_t currentPage) const {
    if (!isPartial_) return false;
    if (pageCount_ == 0) return true;
    return currentPage + EXTEND_THRESHOLD >= pageCount_;
  }

 private:
  uint16_t pageCount_ = 0;
  bool isPartial_ = false;
};

// ============================================================================
// Simulates two key logic patterns from ReaderState::renderCachedPage():
//   1. Parser reset when background task left parser in inconsistent state
//   2. Backward navigation: loop createOrExtendCache until chapter is fully cached
// ============================================================================

static constexpr uint16_t CACHE_CHUNK = 10;

// Simulates createOrExtendCache() from ReaderState
// Creates parser if needed (or spine changed), then creates/extends cache.
struct ReaderCacheState {
  std::unique_ptr<MockPageCache> pageCache;
  std::unique_ptr<MockContentParser> parser;
  int parserSpineIndex = -1;
  int currentSpineIndex = 0;
  int currentSectionPage = 0;

  int totalPagesForChapter = 25;  // Configurable chapter size
  uint16_t diskCachePages = 0;    // Simulates pages saved on disk before failure
  bool failBuild = false;         // Simulates an SD write error / parser OOM

  void createOrExtendCache() {
    // Create parser if we don't have one (or if spine changed)
    if (!parser || parserSpineIndex != currentSpineIndex) {
      parser.reset(new MockContentParser(totalPagesForChapter));
      parserSpineIndex = currentSpineIndex;
    }

    const AbortCallback abort = failBuild ? AbortCallback([] { return true; }) : nullptr;

    // Create or extend the cache
    if (!pageCache) {
      pageCache.reset(new MockPageCache());
      if (!pageCache->create(*parser, CACHE_CHUNK, abort)) handleCacheFailure(false);
    } else if (pageCache->isPartial()) {
      if (!pageCache->extend(*parser, CACHE_CHUNK, abort)) handleCacheFailure(true);
    }
  }

  // Mirrors the guard in ReaderState::updateGlobalPageMetrics(): a live cache is
  // folded into the persisted metrics as exact whenever it reports "not partial".
  bool metricsWouldRecordExact(uint16_t& pages) const {
    if (!pageCache || pageCache->isPartial()) return false;
    pages = pageCache->pageCount();
    return true;
  }

  // Mirrors the empty-section skip loop in ReaderState::renderCachedPage().
  bool wouldSkipAsEmptySection() const {
    return pageCache && !pageCache->isPartial() && pageCache->pageCount() == 0;
  }

  // Simulates the parser reset logic in ReaderState::renderCachedPage().
  void resetParserIfInconsistent() {
    if (!pageCache && parser && parserSpineIndex == currentSpineIndex) {
      parser.reset();
      parserSpineIndex = -1;
    }
  }

  // Simulates ensurePageCached() from ReaderState.
  bool ensurePageCached(uint16_t pageNum) {
    if (!pageCache) return false;

    uint16_t pageCount = pageCache->pageCount();
    bool needsExtension = pageCache->needsExtension(pageNum);
    bool isPartial = pageCache->isPartial();

    if (pageNum < pageCount) {
      if (needsExtension) {
        createOrExtendCache();
      }
      return pageCache && pageNum < pageCache->pageCount();
    }

    if (!isPartial) return false;

    while (pageCache && pageCache->isPartial() && pageNum >= pageCache->pageCount()) {
      const uint16_t previousCount = pageCache->pageCount();
      createOrExtendCache();
      if (!pageCache || pageCache->pageCount() <= previousCount) break;
    }

    if (pageCache && !pageCache->isPartial() && pageNum >= pageCache->pageCount()) {
      const uint16_t completedPages = pageCache->pageCount();
      currentSectionPage = completedPages > 0 ? static_cast<int>(completedPages - 1) : 0;
      return currentSectionPage >= 0 && static_cast<uint32_t>(currentSectionPage) < pageCache->pageCount();
    }

    return pageCache && pageNum < pageCache->pageCount();
  }

  // Simulates backgroundCacheImpl failure recovery.
  void handleCacheFailure(bool needsExtend) {
    if (needsExtend) {
      pageCache.reset(new MockPageCache());
      if (!pageCache->loadFromDisk(diskCachePages)) {
        pageCache.reset();
      }
    } else {
      pageCache.reset();
    }
  }

  // Simulates the backward navigation loop in ReaderState::renderCachedPage().
  void cacheEntireChapterForBackwardNav() {
    if (currentSectionPage == INT16_MAX) {
      while (pageCache && pageCache->isPartial()) {
        const size_t pagesBefore = pageCache->pageCount();
        createOrExtendCache();
        if (pageCache && pageCache->pageCount() <= pagesBefore) {
          break;  // No progress - avoid infinite loop
        }
      }
    }
  }
};

int main() {
  TestUtils::TestRunner runner("RenderCachedPage Logic");

  // ============================================
  // Parser reset on inconsistent state
  // ============================================

  // Test 1: Parser reset when pageCache is null but parser exists for same spine
  {
    ReaderCacheState state;
    state.currentSpineIndex = 3;

    // Simulate: background task created a parser for spine 3 but cache was lost
    state.parser.reset(new MockContentParser(20));
    state.parserSpineIndex = 3;
    state.pageCache.reset();  // Cache was lost/nulled

    state.resetParserIfInconsistent();

    runner.expectTrue(state.parser == nullptr, "reset_inconsistent_parser_nulled");
    runner.expectEq(-1, state.parserSpineIndex, "reset_inconsistent_spine_index_reset");
  }

  // Test 2: Parser NOT reset when pageCache exists (consistent state)
  {
    ReaderCacheState state;
    state.currentSpineIndex = 2;

    // Parser and cache both exist for same spine - consistent
    state.parser.reset(new MockContentParser(20));
    state.parserSpineIndex = 2;
    state.pageCache.reset(new MockPageCache());

    state.resetParserIfInconsistent();

    runner.expectTrue(state.parser != nullptr, "consistent_parser_kept");
    runner.expectEq(2, state.parserSpineIndex, "consistent_spine_index_kept");
  }

  // Test 3: Parser NOT reset when parserSpineIndex differs from currentSpineIndex
  // (parser is for a different chapter, so it's not inconsistent for the current one)
  {
    ReaderCacheState state;
    state.currentSpineIndex = 5;

    state.parser.reset(new MockContentParser(20));
    state.parserSpineIndex = 3;  // Different from currentSpineIndex
    state.pageCache.reset();

    state.resetParserIfInconsistent();

    // Parser for a different spine is NOT reset - createOrExtendCache will replace it
    runner.expectTrue(state.parser != nullptr, "diff_spine_parser_not_reset");
    runner.expectEq(3, state.parserSpineIndex, "diff_spine_index_unchanged");
  }

  // Test 4: No crash when parser is already null
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.parser.reset();
    state.parserSpineIndex = -1;
    state.pageCache.reset();

    state.resetParserIfInconsistent();

    runner.expectTrue(state.parser == nullptr, "null_parser_no_crash");
    runner.expectEq(-1, state.parserSpineIndex, "null_parser_spine_unchanged");
  }

  // Test 5: After reset, createOrExtendCache creates fresh parser and cache
  {
    ReaderCacheState state;
    state.currentSpineIndex = 1;
    state.totalPagesForChapter = 15;

    // Simulate inconsistent state
    state.parser.reset(new MockContentParser(99));  // Stale parser with wrong page count
    state.parserSpineIndex = 1;
    state.pageCache.reset();

    state.resetParserIfInconsistent();
    runner.expectTrue(state.parser == nullptr, "fresh_after_reset_parser_null");

    // Now createOrExtendCache should create a fresh parser
    state.createOrExtendCache();
    runner.expectTrue(state.parser != nullptr, "fresh_after_reset_new_parser");
    runner.expectEq(1, state.parserSpineIndex, "fresh_after_reset_spine_matches");
    runner.expectTrue(state.pageCache != nullptr, "fresh_after_reset_cache_created");
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(),
                    "fresh_after_reset_first_chunk");  // CACHE_CHUNK=10
  }

  // ============================================
  // Backward navigation: cache entire chapter
  // ============================================

  // Test 6: Backward nav (INT16_MAX) caches entire chapter via loop
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.currentSectionPage = INT16_MAX;
    state.totalPagesForChapter = 25;

    // First createOrExtendCache creates initial chunk (10 pages)
    state.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "backward_initial_chunk");
    runner.expectTrue(state.pageCache->isPartial(), "backward_initial_partial");

    // Loop should cache the rest
    state.cacheEntireChapterForBackwardNav();

    runner.expectEq(static_cast<uint16_t>(25), state.pageCache->pageCount(), "backward_all_pages_cached");
    runner.expectFalse(state.pageCache->isPartial(), "backward_not_partial");
  }

  // Test 7: Backward nav with exact multiple of chunk size
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.currentSectionPage = INT16_MAX;
    state.totalPagesForChapter = 30;  // Exact 3x CACHE_CHUNK

    state.createOrExtendCache();
    state.cacheEntireChapterForBackwardNav();

    runner.expectEq(static_cast<uint16_t>(30), state.pageCache->pageCount(), "backward_exact_multiple");
    runner.expectFalse(state.pageCache->isPartial(), "backward_exact_multiple_complete");
  }

  // Test 8: Backward nav with small chapter (fits in single chunk)
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.currentSectionPage = INT16_MAX;
    state.totalPagesForChapter = 5;  // Less than CACHE_CHUNK

    state.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(5), state.pageCache->pageCount(), "backward_small_initial");
    runner.expectFalse(state.pageCache->isPartial(), "backward_small_not_partial");

    // Loop should be a no-op (already complete)
    state.cacheEntireChapterForBackwardNav();
    runner.expectEq(static_cast<uint16_t>(5), state.pageCache->pageCount(), "backward_small_unchanged");
  }

  // Test 9: Non-backward nav (normal page) does NOT trigger full caching
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.currentSectionPage = 3;  // Normal page, not INT16_MAX
    state.totalPagesForChapter = 50;

    state.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "normal_nav_first_chunk");
    runner.expectTrue(state.pageCache->isPartial(), "normal_nav_partial");

    // Should NOT cache more since currentSectionPage != INT16_MAX
    state.cacheEntireChapterForBackwardNav();
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "normal_nav_not_extended");
    runner.expectTrue(state.pageCache->isPartial(), "normal_nav_still_partial");
  }

  // Test 10: Backward nav safety guard - no infinite loop on stuck extend
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.currentSectionPage = INT16_MAX;
    state.totalPagesForChapter = 25;

    state.createOrExtendCache();

    // Force isPartial to stay true by replacing parser with one that produces no more pages
    // This simulates a pathological case where extend makes no progress
    state.parser.reset(new MockContentParser(0));  // No pages left
    state.parser->parsePages([](std::unique_ptr<Page>) {}, 0);  // Exhaust it
    // But cache still thinks it's partial
    // (In reality this shouldn't happen, but the guard protects against it)

    // We need to test the guard indirectly: create a scenario where
    // pageCount doesn't increase but isPartial is still true
    // The mock's isPartial is set internally, so let's test via the real logic path.

    // Better test: create cache, then make parser produce 0 new pages on extend
    ReaderCacheState state2;
    state2.currentSpineIndex = 0;
    state2.currentSectionPage = INT16_MAX;
    state2.totalPagesForChapter = 10;

    state2.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(10), state2.pageCache->pageCount(), "guard_initial_count");
    runner.expectFalse(state2.pageCache->isPartial(), "guard_already_complete");

    // Loop should exit immediately since not partial
    state2.cacheEntireChapterForBackwardNav();
    runner.expectEq(static_cast<uint16_t>(10), state2.pageCache->pageCount(), "guard_no_change");
  }

  // Test 11: Backward nav with large chapter (100+ pages, multiple chunks)
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.currentSectionPage = INT16_MAX;
    state.totalPagesForChapter = 107;

    state.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "large_initial_chunk");

    state.cacheEntireChapterForBackwardNav();
    runner.expectEq(static_cast<uint16_t>(107), state.pageCache->pageCount(), "large_all_cached");
    runner.expectFalse(state.pageCache->isPartial(), "large_complete");
  }

  // ============================================
  // Combined scenarios
  // ============================================

  // Test 12: Parser reset + backward nav in sequence
  // Simulates: background task stopped, parser inconsistent, then user navigates backward
  {
    ReaderCacheState state;
    state.currentSpineIndex = 2;
    state.currentSectionPage = INT16_MAX;
    state.totalPagesForChapter = 35;

    // Background task left parser in inconsistent state
    state.parser.reset(new MockContentParser(99));
    state.parserSpineIndex = 2;
    state.pageCache.reset();

    // Step 1: Reset inconsistent parser
    state.resetParserIfInconsistent();
    runner.expectTrue(state.parser == nullptr, "combined_parser_reset");

    // Step 2: Create initial cache chunk
    state.createOrExtendCache();
    runner.expectTrue(state.pageCache != nullptr, "combined_cache_created");
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "combined_first_chunk");

    // Step 3: Backward nav caches the rest
    state.cacheEntireChapterForBackwardNav();
    runner.expectEq(static_cast<uint16_t>(35), state.pageCache->pageCount(), "combined_all_cached");
    runner.expectFalse(state.pageCache->isPartial(), "combined_complete");
  }

  // Test 13: Spine change during backward nav
  // Simulates navigating backward into a different chapter
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 20;

    // First, cache chapter 0 partially
    state.currentSpineIndex = 0;
    state.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "spine_change_ch0_initial");

    // Now navigate backward to chapter 1
    state.currentSpineIndex = 1;
    state.currentSectionPage = INT16_MAX;
    state.pageCache.reset();  // New chapter, cache invalidated

    // Parser for chapter 0 should be reset via inconsistency check
    // (parserSpineIndex=0 != currentSpineIndex=1, so the check won't trigger)
    // But createOrExtendCache will create new parser for chapter 1
    state.createOrExtendCache();
    runner.expectEq(1, state.parserSpineIndex, "spine_change_new_parser");
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "spine_change_ch1_initial");

    state.cacheEntireChapterForBackwardNav();
    runner.expectEq(static_cast<uint16_t>(20), state.pageCache->pageCount(), "spine_change_ch1_complete");
  }

  // Test 14: Backward nav with single-page chapter
  {
    ReaderCacheState state;
    state.currentSpineIndex = 0;
    state.currentSectionPage = INT16_MAX;
    state.totalPagesForChapter = 1;

    state.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(1), state.pageCache->pageCount(), "single_page_count");
    runner.expectFalse(state.pageCache->isPartial(), "single_page_not_partial");

    state.cacheEntireChapterForBackwardNav();
    runner.expectEq(static_cast<uint16_t>(1), state.pageCache->pageCount(), "single_page_unchanged");
  }

  // ============================================
  // ensurePageCached logic
  // ============================================

  // Test 15: ensurePageCached returns false when no cache exists
  {
    ReaderCacheState state;
    runner.expectFalse(state.ensurePageCached(0), "ensure_no_cache_returns_false");
  }

  // Test 16: Page well within cache range - no extension triggered
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 25;
    state.createOrExtendCache();  // Creates 10 pages (CACHE_CHUNK)

    // Page 3: 3+3=6 < 10, no extension needed
    runner.expectTrue(state.ensurePageCached(3), "ensure_cached_no_extend_available");
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "ensure_cached_no_extend_count");
  }

  // Test 17: Page cached but near end of partial cache - pre-extends
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 25;
    state.createOrExtendCache();  // 10 pages, partial

    // Page 8: 8+3=11 >= 10 and isPartial, triggers pre-extend
    runner.expectTrue(state.ensurePageCached(8), "ensure_near_end_available");
    runner.expectEq(static_cast<uint16_t>(20), state.pageCache->pageCount(), "ensure_near_end_extended");
  }

  // Test 18: Page beyond complete cache - returns false
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 10;  // Exactly CACHE_CHUNK, cache will be complete
    state.createOrExtendCache();

    runner.expectFalse(state.pageCache->isPartial(), "ensure_complete_not_partial");
    runner.expectFalse(state.ensurePageCached(15), "ensure_beyond_complete_false");
  }

  // Test 19: Page beyond partial cache - extends to reach it
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 25;
    state.createOrExtendCache();  // 10 pages, partial

    // Page 12 not in cache (12 >= 10), but cache is partial -> extend to 20
    runner.expectTrue(state.ensurePageCached(12), "ensure_extend_reaches_page");
    runner.expectEq(static_cast<uint16_t>(20), state.pageCache->pageCount(), "ensure_extend_new_count");
  }

  // Test 20: A distant page requires repeated extension until it is cached.
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 25;
    state.createOrExtendCache();

    runner.expectTrue(state.ensurePageCached(22), "ensure_distant_page_reaches_page");
    runner.expectEq(static_cast<uint16_t>(25), state.pageCache->pageCount(), "ensure_distant_page_complete");
  }

  // Test 20b: Completion below the target clamps to the actual last page.
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 15;
    state.createOrExtendCache();

    runner.expectTrue(state.ensurePageCached(22), "ensure_completed_below_target_uses_last_page");
    runner.expectEq(static_cast<uint16_t>(15), state.pageCache->pageCount(), "ensure_completed_below_target_count");
    runner.expectEq(14, state.currentSectionPage, "ensure_completed_below_target_clamps");
  }

  // Test 21: First page of cache always available
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 25;
    state.createOrExtendCache();

    runner.expectTrue(state.ensurePageCached(0), "ensure_first_page");
  }

  // ============================================
  // Extend failure recovery (backgroundCacheImpl)
  // ============================================

  // Test 22: Extend failure reloads partial cache from disk
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 30;
    state.createOrExtendCache();
    uint16_t cachedBefore = state.pageCache->pageCount();
    runner.expectEq(static_cast<uint16_t>(10), cachedBefore, "extend_fail_initial_chunk");

    state.diskCachePages = cachedBefore;
    state.pageCache.reset();
    state.handleCacheFailure(true);

    runner.expectTrue(state.pageCache != nullptr, "extend_fail_cache_reloaded");
    runner.expectEq(cachedBefore, state.pageCache->pageCount(), "extend_fail_pages_preserved");
    runner.expectTrue(state.pageCache->isPartial(), "extend_fail_still_partial");
  }

  // Test 23: Extend failure with no disk cache → pageCache null
  {
    ReaderCacheState state;
    state.diskCachePages = 0;
    state.handleCacheFailure(true);

    runner.expectTrue(state.pageCache == nullptr, "extend_fail_no_disk_null");
  }

  // Test 24: Fresh create failure → pageCache destroyed (never reloads)
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 30;
    state.createOrExtendCache();
    state.diskCachePages = state.pageCache->pageCount();

    state.handleCacheFailure(false);

    runner.expectTrue(state.pageCache == nullptr, "create_fail_cache_destroyed");
  }

  // Test 25: Extend failure → reload succeeds with different page count
  {
    ReaderCacheState state;
    state.diskCachePages = 7;
    state.handleCacheFailure(true);

    runner.expectTrue(state.pageCache != nullptr, "extend_fail_reload_7_pages");
    runner.expectEq(static_cast<uint16_t>(7), state.pageCache->pageCount(), "extend_fail_reload_count");
  }

  // ============================================
  // Regression: a failed build must not look like a complete empty section.
  // PageCache::create() resets to (0 pages, not partial) when it bails out, which
  // is byte-identical to a legitimately empty section. Keeping that object made
  // the reader persist "exact, 0 pages" into metrics.bin and skip the chapter.
  // ============================================

  // Test 26: fresh create fails -> no cache survives
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 30;
    state.failBuild = true;

    state.createOrExtendCache();

    runner.expectTrue(state.pageCache == nullptr, "failed_create_drops_cache");
    runner.expectFalse(state.wouldSkipAsEmptySection(), "failed_create_not_skipped_as_empty");
    uint16_t pages = 0;
    runner.expectFalse(state.metricsWouldRecordExact(pages), "failed_create_not_recorded_exact");
  }

  // Test 27: the same chapter builds normally once the failure clears
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 30;
    state.failBuild = true;
    state.createOrExtendCache();
    runner.expectTrue(state.pageCache == nullptr, "retry_after_failure_starts_clean");

    state.failBuild = false;
    state.resetParserIfInconsistent();
    state.createOrExtendCache();

    runner.expectTrue(state.pageCache != nullptr, "retry_after_failure_builds");
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "retry_after_failure_first_chunk");
    runner.expectTrue(state.pageCache->isPartial(), "retry_after_failure_partial");
  }

  // Test 28: extend fails -> falls back to the pages already committed to disk
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 30;
    state.createOrExtendCache();
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "failed_extend_initial_chunk");

    state.diskCachePages = state.pageCache->pageCount();
    state.failBuild = true;
    state.createOrExtendCache();

    runner.expectTrue(state.pageCache != nullptr, "failed_extend_keeps_disk_cache");
    runner.expectEq(static_cast<uint16_t>(10), state.pageCache->pageCount(), "failed_extend_disk_page_count");
    runner.expectFalse(state.wouldSkipAsEmptySection(), "failed_extend_not_skipped_as_empty");
  }

  // Test 29: a genuinely empty section is still reported as exact (Issue #136)
  {
    ReaderCacheState state;
    state.totalPagesForChapter = 0;

    state.createOrExtendCache();

    runner.expectTrue(state.pageCache != nullptr, "empty_section_cache_kept");
    runner.expectEq(static_cast<uint16_t>(0), state.pageCache->pageCount(), "empty_section_zero_pages");
    runner.expectFalse(state.pageCache->isPartial(), "empty_section_complete");
    runner.expectTrue(state.wouldSkipAsEmptySection(), "empty_section_is_skipped");
    uint16_t pages = 1;
    runner.expectTrue(state.metricsWouldRecordExact(pages), "empty_section_recorded_exact");
    runner.expectEq(static_cast<uint16_t>(0), pages, "empty_section_recorded_zero_pages");
  }

  return runner.allPassed() ? 0 : 1;
}

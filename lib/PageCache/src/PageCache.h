#pragma once

#include <RenderConfig.h>
#include <SdFat.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ContentParser.h"  // For AbortCallback
#include "PageCachePolicy.h"

class ContentParser;
class GfxRenderer;
class Page;

/**
 * Unified page cache for all content types (EPUB, TXT, Markdown).
 * Supports partial caching - only caches N pages at a time.
 */
class PageCache {
 public:
  // Default number of pages to cache initially
  static constexpr uint16_t DEFAULT_CACHE_CHUNK = 5;
  // Extend cache when within this many pages of the end
  static constexpr uint16_t EXTEND_THRESHOLD = page_cache::EXTEND_THRESHOLD;

 private:
  std::string cachePath_;
  std::string storagePath_;
  uint32_t generation_ = 0;
  bool hasGeneration_ = false;
  FsFile file_;
  uint32_t pageCount_ = 0;
  bool isPartial_ = false;
  RenderConfig config_;
  uint32_t lutOffset_ = 0;  // Cached LUT offset for extend operations
  uint32_t previousLutOffset_ = 0;
  // Last sample of parser progress, used to extrapolate the total page count
  // while the cache is partial (see estimatedTotalPages()). Persisted in the
  // cache header so cold-loaded partial caches can show an estimate without
  // waiting for the next extend.
  uint32_t bytesConsumed_ = 0;
  uint32_t totalBytes_ = 0;
  bool imageRetryRequired_ = false;

  bool writeHeader(bool isPartial);
  bool writeMutableHeader(uint32_t pageCount, bool isPartial, uint32_t lutOffset, uint32_t bytesConsumed,
                          uint32_t totalBytes, bool imageRetryRequired, bool allowInjectedFailure = true);
  bool writeLut(const uint32_t* lut, size_t count, bool imageRetryRequired);
  struct Reflow {
    uint32_t boundary = 0;
    uint32_t nextPage = 0;
  };
  bool createInternal(ContentParser& parser, const RenderConfig& config, uint32_t maxPages, uint32_t skipPages,
                      const AbortCallback& shouldAbort, bool requireCompleteParse, bool* replayChanged = nullptr,
                      Reflow* reflow = nullptr);

 public:
  explicit PageCache(std::string cachePath);
  ~PageCache() = default;

  /**
   * Try to load existing cache from disk.
   * @param config Render config to validate against
   * @param missing True only if the cache and its backup are absent.
   * @return true if valid cache exists and was loaded
   */
  bool load(const RenderConfig& config, const AbortCallback& shouldAbort = nullptr, bool* missing = nullptr);

  /**
   * Load cache header without config validation (for dump/debug tools).
   * @return true if valid cache exists and header was read
   */
  bool loadRaw();

  struct PageTurn {
    uint32_t generation = 0;
    int page = -1;

    int resolve(const PageCache& cache, int requested) const {
      return page >= 0 && cache.hasGeneration_ && generation == cache.generation_ ? page : requested;
    }
  };

  /**
   * Create cache by parsing content.
   * @param parser Content parser to use
   * @param config Render config
   * @param maxPages Maximum pages to cache (0 = unlimited)
   * @param skipPages Skip serializing first N pages (for extend)
   * @param shouldAbort Optional callback to check for cancellation
   * @param requireImageRecovery Keep the committed layout if an image still needs a retry.
   * @param turn Resolve the page after the caller selects the committed generation.
   * @return true on success
   */
  bool create(ContentParser& parser, const RenderConfig& config, uint32_t maxPages = DEFAULT_CACHE_CHUNK,
              uint32_t skipPages = 0, const AbortCallback& shouldAbort = nullptr, bool requireImageRecovery = false,
              PageTurn* turn = nullptr);

  /**
   * Extend cache with more pages.
   * Re-parses content but skips already-cached pages, then appends new pages.
   * @param parser Content parser (will be reset)
   * @param additionalPages Number of additional pages to cache
   * @param shouldAbort Optional callback to check for cancellation
   * @param required Allow a new layout when the requested page is not cached.
   * @param turn Resolve the page after the caller selects the committed generation.
   * @return true on success
   */
  bool extend(ContentParser& parser, uint16_t additionalPages = DEFAULT_CACHE_CHUNK,
              const AbortCallback& shouldAbort = nullptr, bool required = true, PageTurn* turn = nullptr);

  /**
   * Load a specific page from cache.
   * @param pageNum Page number (0-indexed)
   * @return Page object or nullptr on error
   */
  std::unique_ptr<Page> loadPage(uint32_t pageNum);

  // Keep the displayed page readable when a background rebuild replaces its layout.
  class Snapshot {
    std::string path_;
    uint32_t count_ = 0;
    uint32_t lut_ = 0;
    bool partial_ = false;

   public:
    void capture(const PageCache& cache);
    std::unique_ptr<Page> loadPage(uint32_t pageNum) const;
  };

  /**
   * Clear cache from disk.
   * @return true on success
   */
  bool clear() const;

  struct ProbeResult {
    bool valid = false;
    bool partial = false;
    uint32_t pageCount = 0;
    bool imageRetry = false;
    bool lookupFailed = false;
  };
  static ProbeResult probe(const std::string& cachePath, const RenderConfig& config,
                           const AbortCallback& shouldAbort = nullptr);

  // Accessors
  uint32_t pageCount() const { return pageCount_; }
  uint32_t generation() const { return hasGeneration_ ? generation_ : UINT32_MAX; }
  uint32_t lutOffset() const { return lutOffset_; }
  uint32_t previousLutOffset() const { return previousLutOffset_; }
  bool isPartial() const { return isPartial_; }
  bool requiresImageRebuild() const { return imageRetryRequired_; }
  bool needsExtension(uint32_t currentPage) const {
    return page_cache::needsExtension(pageCount_, isPartial_, currentPage);
  }
  const std::string& path() const { return cachePath_; }
  const std::string& storagePath() const { return storagePath_; }

#ifndef ARDUINO
  static uint16_t failSerializeInterval_;
  static uint16_t failSerializeCounter_;
  static bool failHeaderCommitOnce_;
  static void setFailSerializeInterval(uint16_t n) { failSerializeInterval_ = n; }
  static void setFailHeaderCommitOnce(bool fail) { failHeaderCommitOnce_ = fail; }
#endif

  // Suppress the worst early-skew sample (description page + first chunk).
  // 3 cached pages is enough that the body/metadata ratio has stabilized.
  static constexpr uint16_t kMinPagesForEstimate = 3;

  /**
   * Extrapolate the total page count from the parser's source-byte progress
   * captured during the last create()/extend(). Returns 0 when no sample is
   * available yet (e.g. EpubChapterParser, or fewer than kMinPagesForEstimate
   * cached pages). Caller falls back to pageCount() in that case.
   * Thread-safety: shares the same access pattern as pageCount_/isPartial_;
   * ReaderState's ownership model (stopBackgroundCaching before render)
   * already serializes background-task writes against main-thread reads.
   */
  uint32_t estimatedTotalPages() const {
    if (pageCount_ < kMinPagesForEstimate) return 0;
    if (bytesConsumed_ == 0 || totalBytes_ == 0) return 0;
    if (bytesConsumed_ >= totalBytes_) return pageCount_;
    return static_cast<uint32_t>(static_cast<uint64_t>(totalBytes_) * pageCount_ / bytesConsumed_);
  }
};

#include "ReaderState.h"

#include <Arduino.h>
#if PAPYRIX_TARGET_X4PRO || PAPYRIX_TARGET_X4CLASSIC || PAPYRIX_TARGET_STICKY || PAPYRIX_TARGET_MURPHY_M4
#include <BitmapTurnCache.h>
#endif
#include <ContentParser.h>
#include <CoverHelpers.h>
#include <Epub/HtmlLayoutFingerprint.h>
#include <EpubChapterParser.h>
#include <Fb2.h>
#include <Fb2Parser.h>
#include <FileFingerprint.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HomeThumbnail.h>
#include <HtmlParser.h>
#include <I18n.h>
#include <InputManager.h>
#include <Logging.h>
#include <MarkdownParser.h>
#include <Page.h>
#include <PageCache.h>
#include <PlainTextParser.h>
#include <SDCardManager.h>
#include <Serialization.h>
#include <TargetConfig.h>
#include <TouchTransform.h>
#include <esp_heap_caps.h>
#include <esp_system.h>

#include <algorithm>
#include <climits>
#include <cstring>
#include <new>

#include "../FontManager.h"
#include "../config.h"
#include "../content/BookmarkManager.h"
#include "../content/ProgressManager.h"
#include "../content/ReaderNavigation.h"
#include "../content/ReadingStatsStore.h"
#include "../content/RecentBooksStore.h"
#include "../core/BootMode.h"
#include "../core/Core.h"
#include "../core/EmergencyBootTransition.h"
#include "../core/ExitToUiTransition.h"
#include "../core/StorageLimits.h"
#include "../ui/Elements.h"
#include "../ui/TouchLayout.h"
#include "../ui/views/ReaderViews.h"
#include "ThemeManager.h"

#define TAG "READER"

extern InputManager inputManager;

namespace papyrix {

static constexpr int kCacheTaskStackSize =
    (PAPYRIX_TARGET_X4PRO || PAPYRIX_TARGET_X4CLASSIC || PAPYRIX_TARGET_STICKY || PAPYRIX_TARGET_MURPHY_M4) ? 20480
                                                                                                            : 12288;
static constexpr int kCacheTaskStopTimeoutMs = 10000;  // 10s - generous for slow SD operations

namespace {
constexpr int horizontalPadding = 5;
constexpr int statusBarMargin = 23;
constexpr uint8_t kMetricsIndexVersion = 10;
constexpr const char* kMetricsIndexFilename = "metrics.bin";
constexpr uint32_t kAnchorMapMagic = 0x48434E41;  // "ANCH" in little-endian files
constexpr uint8_t kAnchorMapVersion = 9;
constexpr size_t kColdMinFreeHeap = 28 * 1024;
constexpr size_t kColdMinLargestBlock = 10 * 1024;
constexpr size_t kHotMinFreeHeap = 15 * 1024;
constexpr size_t kHotMinLargestBlock = 6 * 1024;

// Cache path helpers
inline std::string epubSectionCachePath(const std::string& epubCachePath, int spineIndex) {
  return epubCachePath + "/sections/" + std::to_string(spineIndex) + ".bin";
}

inline std::string contentCachePath(const char* cacheDir, int fontId) {
  return std::string(cacheDir) + "/pages_" + std::to_string(fontId) + ".bin";
}

bool readMetricsIndexFile(const std::string& sectionsDir, const RenderConfig& config, int spineCount,
                          std::vector<page_metrics::Section>& out) {
  const std::string path = sectionsDir + "/" + kMetricsIndexFilename;
  FsFile file;
  if (!SdMan.openFileForRead("MIDX", path, file)) return false;

  uint8_t version;
  if (!serialization::readPodChecked(file, version) || version != kMetricsIndexVersion) {
    file.close();
    return false;
  }

  RenderConfig fileConfig;
  const bool configRead = serialization::readPodChecked(file, fileConfig.fontId) &&
                          serialization::readPodChecked(file, fileConfig.lineCompression) &&
                          serialization::readPodChecked(file, fileConfig.indentLevel) &&
                          serialization::readPodChecked(file, fileConfig.spacingLevel) &&
                          serialization::readPodChecked(file, fileConfig.paragraphAlignment) &&
                          serialization::readPodChecked(file, fileConfig.hyphenation) &&
                          serialization::readPodChecked(file, fileConfig.showImages) &&
                          serialization::readPodChecked(file, fileConfig.viewportWidth) &&
                          serialization::readPodChecked(file, fileConfig.viewportHeight) &&
                          serialization::readPodChecked(file, fileConfig.sourceFingerprint) &&
                          serialization::readPodChecked(file, fileConfig.fontFingerprint);
  if (!configRead || config != fileConfig) {
    file.close();
    return false;
  }

  uint16_t entryCount;
  if (!serialization::readPodChecked(file, entryCount) || entryCount != static_cast<uint16_t>(spineCount)) {
    file.close();
    return false;
  }

  // Keep the caller's previous counts if allocation or decoding fails.
  if (spineCount <= 0 || heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) <
                             sizeof(page_metrics::Section) * static_cast<size_t>(spineCount)) {
    file.close();
    return false;
  }
  std::vector<page_metrics::Section> decoded(static_cast<size_t>(spineCount));
  for (int i = 0; i < spineCount; ++i) {
    uint32_t pages;
    uint8_t flags;
    uint32_t byteSize;
    if (!serialization::readPodChecked(file, pages) || !serialization::readPodChecked(file, flags) ||
        !serialization::readPodChecked(file, byteSize)) {
      file.close();
      return false;
    }
    decoded[static_cast<size_t>(i)] = page_metrics::Section{pages, (flags & 1) != 0, byteSize};
  }

  file.close();
  out.swap(decoded);
  return true;
}
}  // namespace

bool ReaderState::saveMetricsIndex(const std::string& sectionsDir, const RenderConfig& config) {
  if (globalSectionPageMetrics_.empty()) return false;

  const std::string path = sectionsDir + "/" + kMetricsIndexFilename;
  FsFile file;
  if (!SdMan.openFileForWrite("MIDX", path, file)) return false;

  if (globalSectionPageMetrics_.size() > UINT16_MAX) {
    file.close();
    SdMan.remove(path.c_str());
    return false;
  }
  const uint16_t entryCount = static_cast<uint16_t>(globalSectionPageMetrics_.size());
  bool writeOk = serialization::writePodChecked(file, kMetricsIndexVersion) &&
                 serialization::writePodChecked(file, config.fontId) &&
                 serialization::writePodChecked(file, config.lineCompression) &&
                 serialization::writePodChecked(file, config.indentLevel) &&
                 serialization::writePodChecked(file, config.spacingLevel) &&
                 serialization::writePodChecked(file, config.paragraphAlignment) &&
                 serialization::writePodChecked(file, config.hyphenation) &&
                 serialization::writePodChecked(file, config.showImages) &&
                 serialization::writePodChecked(file, config.viewportWidth) &&
                 serialization::writePodChecked(file, config.viewportHeight) &&
                 serialization::writePodChecked(file, config.sourceFingerprint) &&
                 serialization::writePodChecked(file, config.fontFingerprint) &&
                 serialization::writePodChecked(file, entryCount);

  for (const auto& m : globalSectionPageMetrics_) {
    const uint8_t flags = m.exact ? 1 : 0;
    writeOk = writeOk && serialization::writePodChecked(file, m.pages) && serialization::writePodChecked(file, flags) &&
              serialization::writePodChecked(file, m.byteSize);
  }
  writeOk = writeOk && file.sync();
  file.close();
  if (!writeOk) {
    SdMan.remove(path.c_str());
    return false;
  }
  LOG_DBG(TAG, "Saved metrics index: %u entries", entryCount);
  return true;
}

bool ReaderState::loadMetricsIndex(const std::string& sectionsDir, const RenderConfig& config, int spineCount) {
  if (!readMetricsIndexFile(sectionsDir, config, spineCount, globalSectionPageMetrics_)) return false;
  LOG_DBG(TAG, "Loaded metrics index: %d entries", spineCount);
  return true;
}

void ReaderState::deleteMetricsIndex(Core& core) {
  const ContentType type = core.content.metadata().type;
  std::string sectionsDir;
  if (type == ContentType::Epub) {
    sectionsDir = std::string(core.content.cacheDir()) + "/sections";
  } else if (type == ContentType::Fb2) {
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) return;
    sectionsDir = fb2Provider->getFb2()->getCachePath();
  } else {
    return;
  }
  const std::string path = sectionsDir + "/" + kMetricsIndexFilename;
  if (SdMan.exists(path.c_str())) {
    SdMan.remove(path.c_str());
  }

  // Sweep the obsolete ".indexed" marker left by 1.24.0-dev builds. That marker could
  // not represent a skipped/partial spine, so it pinned such books to an approximate
  // total; completeness is now derived from metrics.bin / section probes instead.
  const std::string marker = sectionsDir + "/.indexed";
  if (SdMan.exists(marker.c_str())) {
    SdMan.remove(marker.c_str());
  }
}

static bool anchorMapValid(const std::string& path, uint32_t expectedLut,
                           const std::function<bool()>& shouldAbort = nullptr,
                           std::vector<std::pair<std::string, uint32_t>>* anchors = nullptr,
                           const std::string* target = nullptr, int* targetPage = nullptr) {
  if (!SdMan.exists(path.c_str())) return false;
  FsFile file;
  if (!SdMan.openFileForRead("RDR", path, file)) return false;
  uint32_t magic, lutOffset;
  uint8_t version;
  uint16_t count;
  bool valid = serialization::readPodChecked(file, magic) && magic == kAnchorMapMagic &&
               serialization::readPodChecked(file, version) && version == kAnchorMapVersion &&
               serialization::readPodChecked(file, lutOffset) && lutOffset == expectedLut &&
               serialization::readPodChecked(file, count);
  int found = -1;
  for (uint16_t i = 0; valid && i < count; ++i) {
    uint32_t page;
    std::string id;
    valid = (!shouldAbort || !shouldAbort()) &&
            ((anchors || target) ? serialization::readString(file, id) : serialization::skipString(file)) &&
            serialization::readPodChecked(file, page);
    if (valid && anchors)
      anchors->emplace_back(std::move(id), page);
    else if (valid && target && id == *target && found < 0 && page <= static_cast<uint32_t>(INT_MAX))
      found = static_cast<int>(page);
  }
  valid = valid && file.position() == file.size() && (!shouldAbort || !shouldAbort());
  file.close();
  if (!valid && anchors) anchors->clear();
  if (valid && targetPage) *targetPage = found;
  return valid;
}

void ReaderState::saveAnchorMap(const ContentParser& parser, const PageCache& cache,
                                const std::function<bool()>& shouldAbort) {
  const auto& anchors = parser.getAnchorMap();
  bool aborted = false;
  const auto cancelled = [&]() { return aborted || (shouldAbort && (aborted = shouldAbort())); };

  const std::string anchorPath = cache.storagePath() + ".anchors";
  const std::string backupPath = anchorPath + ".bak";
  const std::string tempPath = anchorPath + ".tmp";
  FsFile file;
  if (!SdMan.openFileForWrite("RDR", tempPath, file)) return;

  bool writeOk = serialization::writePodChecked(file, kAnchorMapMagic) &&
                 serialization::writePodChecked(file, kAnchorMapVersion) &&
                 serialization::writePodChecked(file, cache.lutOffset());
  if (anchors.size() > UINT16_MAX) {
    const uint16_t zero = 0;
    writeOk = writeOk && serialization::writePodChecked(file, zero);
  } else {
    const uint16_t count = static_cast<uint16_t>(anchors.size());
    writeOk = writeOk && serialization::writePodChecked(file, count);
    for (const auto& entry : anchors) {
      if (!writeOk || cancelled()) {
        writeOk = false;
        break;
      }
      writeOk =
          serialization::writeStringChecked(file, entry.first) && serialization::writePodChecked(file, entry.second);
    }
  }
  writeOk = writeOk && !cancelled() && file.sync();
  const bool closed = file.close();
  if (!writeOk || !closed) {
    SdMan.remove(tempPath.c_str());
    return;
  }
  const bool hasPrimary = SdMan.exists(anchorPath.c_str());
  bool rotatePrimary = false;
  if (hasPrimary && cache.previousLutOffset()) {
    rotatePrimary = anchorMapValid(anchorPath, cache.previousLutOffset(), cancelled);
    if (!rotatePrimary && !cancelled() && !anchorMapValid(backupPath, cache.previousLutOffset(), cancelled)) {
      SdMan.remove(tempPath.c_str());
      return;
    }
  }
  if (cancelled()) {
    SdMan.remove(tempPath.c_str());
    return;
  }
  if (hasPrimary) {
    if (rotatePrimary) {
      writeOk = (!SdMan.exists(backupPath.c_str()) || SdMan.remove(backupPath.c_str())) &&
                SdMan.rename(anchorPath.c_str(), backupPath.c_str());
    } else {
      writeOk = SdMan.remove(anchorPath.c_str());
    }
  }
  if (!writeOk || !SdMan.rename(tempPath.c_str(), anchorPath.c_str())) SdMan.remove(tempPath.c_str());
}

int ReaderState::loadAnchorPage(const std::string& cachePath, const std::string& anchor, const RenderConfig& config) {
  PageCache cache(cachePath);
  if (!cache.load(config)) return -1;
  const std::string anchorPath = cache.storagePath() + ".anchors";
  int page = -1;
  if (!anchorMapValid(anchorPath, cache.lutOffset(), nullptr, nullptr, &anchor, &page))
    anchorMapValid(anchorPath + ".bak", cache.lutOffset(), nullptr, nullptr, &anchor, &page);
  return page;
}

std::vector<std::pair<std::string, uint32_t>> ReaderState::loadAnchorMap(const std::string& cachePath,
                                                                         const RenderConfig& config) {
  std::vector<std::pair<std::string, uint32_t>> anchors;
  PageCache cache(cachePath);
  if (!cache.load(config)) return anchors;
  const std::string anchorPath = cache.storagePath() + ".anchors";
  if (!anchorMapValid(anchorPath, cache.lutOffset(), nullptr, &anchors))
    anchorMapValid(anchorPath + ".bak", cache.lutOffset(), nullptr, &anchors);
  return anchors;
}

bool ReaderState::anchorMapCurrent(const PageCache& cache, const std::function<bool()>& shouldAbort) {
  const std::string anchorPath = cache.storagePath() + ".anchors";
  return anchorMapValid(anchorPath, cache.lutOffset(), shouldAbort) ||
         anchorMapValid(anchorPath + ".bak", cache.lutOffset(), shouldAbort);
}

// --- Global page metrics (whole-book page counting for EPUB/FB2) ---

void ReaderState::invalidateGlobalPageMetrics() {
  globalSectionPageMetrics_.clear();
  globalSectionPageMetrics_.shrink_to_fit();
  globalSectionPageMetricsInitialized_ = false;
}

bool ReaderState::applyLivePageCounts(int firstEmpty, int emptyCount) {
  bool changed = false;
  const auto markEmpty = [&](int begin, int end) {
    for (int i = begin; i < end; ++i) {
      auto& metric = globalSectionPageMetrics_[static_cast<size_t>(i)];
      if (page_metrics::applyCache(metric, 0, false).changed) changed = true;
    }
  };
  markEmpty(firstEmpty, firstEmpty + emptyCount);
  if (!globalSectionPageMetricsInitialized_ && emptyTailStart_ >= 0)
    markEmpty(emptyTailStart_, static_cast<int>(globalSectionPageMetrics_.size()));
  if (pageCache_ && currentSpineIndex_ >= 0 &&
      currentSpineIndex_ < static_cast<int>(globalSectionPageMetrics_.size())) {
    auto& metric = globalSectionPageMetrics_[static_cast<size_t>(currentSpineIndex_)];
    const bool retry = pageCache_->requiresImageRebuild();
    if (retry && metric.exact) {
      metric.exact = false;
      changed = true;
    }
    const auto cacheUpdate =
        page_metrics::applyCache(metric, pageCache_->pageCount(), pageCache_->isPartial() || retry);
    if (cacheUpdate.changed && (metric.exact || !globalSectionPageMetricsInitialized_)) changed = true;
  }
  return changed;
}

void ReaderState::initializeGlobalPageMetrics(Core& core, int firstEmpty, int emptyCount) {
  invalidateGlobalPageMetrics();

  const ContentType type = core.content.metadata().type;
  const Theme& theme = THEME_MANAGER.current();
  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  const auto config = makeRenderConfig(core, theme, vp);

  int spineCount = 0;
  std::string sectionsDir;
  const char* filePrefix = "";  // EPUB: "N.bin", FB2: "pages_N.bin"

  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) return;
    spineCount = provider->getEpub()->getSpineItemsCount();
    sectionsDir = std::string(core.content.cacheDir()) + "/sections";
  } else if (type == ContentType::Fb2) {
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) return;
    spineCount = fb2Provider->getSectionCount();
    sectionsDir = fb2Provider->getFb2()->getCachePath();
    filePrefix = "pages_";
  } else {
    return;
  }
  if (spineCount <= 0) return;

  if (loadMetricsIndex(sectionsDir, config, spineCount)) {
    if (applyLivePageCounts(firstEmpty, emptyCount)) saveMetricsIndex(sectionsDir, config);
    globalSectionPageMetricsInitialized_ = true;
    return;
  }

  const size_t metricsBytes = (sizeof(SectionPageMetric) + sizeof(size_t)) * static_cast<size_t>(spineCount);
  if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < metricsBytes) return;
  globalSectionPageMetrics_.resize(static_cast<size_t>(spineCount));

  // Slow path: collect spine byte sizes for calibration/estimation
  std::vector<size_t> itemSizes(static_cast<size_t>(spineCount), 0);

  if (type == ContentType::Epub) {
    core.content.asEpub()->getEpub()->getSpineItemSizes(itemSizes);
  } else {
    const auto* fb2 = core.content.asFb2()->getFb2();
    for (size_t i = 0; i < itemSizes.size(); ++i) itemSizes[i] = fb2->sectionBytes(i);
  }

  for (int i = 0; i < spineCount; ++i) {
    globalSectionPageMetrics_[static_cast<size_t>(i)].byteSize =
        static_cast<uint32_t>(itemSizes[static_cast<size_t>(i)]);
  }

  // Scan sections directory to find which caches exist on disk
  const size_t prefixLen = strlen(filePrefix);
  FsFile dir;
  if (dir.open(sectionsDir.c_str(), O_RDONLY)) {
    FsFile entry;
    char name[24];
    while ((entry = dir.openNextFile(O_RDONLY))) {
      entry.getName(name, sizeof(name));
      entry.close();

      if (prefixLen > 0 && strncmp(name, filePrefix, prefixLen) != 0) continue;
      if (strcmp(name, kMetricsIndexFilename) == 0) continue;
      char* dot = strrchr(name + prefixLen, '.');
      if (!dot || strcmp(dot, ".bin") != 0) continue;
      *dot = '\0';
      const int idx = atoi(name + prefixLen);
      if (idx < 0 || idx >= spineCount) continue;
      if (idx == currentSpineIndex_ && pageCache_) continue;

      const std::string cachePath = (type == ContentType::Epub) ? epubSectionCachePath(core.content.cacheDir(), idx)
                                                                : core.content.asFb2()->getSectionCachePath(idx);
      const auto probe = PageCache::probe(cachePath, config);
      // Accept pageCount==0: complete empty sections are exact (not missing).
      if (probe.valid) {
        auto& metric = globalSectionPageMetrics_[static_cast<size_t>(idx)];
        page_metrics::applyCache(metric, probe.pageCount, probe.partial || probe.imageRetry);
      }
    }
    dir.close();
  }

  applyLivePageCounts(firstEmpty, emptyCount);

  uint64_t calibrationBytes = 0;
  uint32_t calibrationPages = 0;
  for (const auto& metric : globalSectionPageMetrics_) {
    if (metric.exact && metric.byteSize > 0 && metric.pages > 0) {
      calibrationBytes += metric.byteSize;
      calibrationPages += metric.pages;
    }
  }

  const size_t bytesPerPage = calibrationPages > 0
                                  ? static_cast<size_t>(std::max<uint64_t>(256, calibrationBytes / calibrationPages))
                                  : page_metrics::kEstimatedBytesPerPage;
  page_metrics::fillEstimates(globalSectionPageMetrics_, bytesPerPage);

  globalSectionPageMetricsInitialized_ = true;

  saveMetricsIndex(sectionsDir, config);
}

void ReaderState::updateGlobalPageMetrics(Core& core, int firstEmpty, int emptyCount) {
  const ContentType type = core.content.metadata().type;
  if (type != ContentType::Epub && type != ContentType::Fb2) return;

  if (emptyTailStart_ >= 0 && currentSpineIndex_ >= emptyTailStart_ && pageCache_ && pageCache_->pageCount() > 0)
    emptyTailStart_ = -1;
  if (!globalSectionPageMetricsInitialized_) {
    initializeGlobalPageMetrics(core, firstEmpty, emptyCount);
    return;
  }

  if (applyLivePageCounts(firstEmpty, emptyCount)) {
    page_metrics::recalibrate(globalSectionPageMetrics_);
    // Persist updated metrics to skip directory scan on next book open
    std::string sectionsDir;
    if (type == ContentType::Epub) {
      sectionsDir = std::string(core.content.cacheDir()) + "/sections";
    } else {
      sectionsDir = core.content.asFb2()->getFb2()->getCachePath();
    }
    const Theme& theme = THEME_MANAGER.current();
    const auto vp = getReaderViewport(core.settings.statusBar != 0);
    saveMetricsIndex(sectionsDir, makeRenderConfig(core, theme, vp));
  }
}

ReaderState::GlobalPageMetrics ReaderState::resolveGlobalPageMetrics(Core& core) {
  GlobalPageMetrics metrics;
  const ContentType type = core.content.metadata().type;

  if (type == ContentType::Xtc) {
    metrics.currentPage = static_cast<int>(currentPage_) + 1;
    metrics.totalPages = static_cast<int>(core.content.pageCount());
    metrics.atEnd = metrics.currentPage == metrics.totalPages;
    return metrics;
  }

  if (type == ContentType::Epub || type == ContentType::Fb2) {
    updateGlobalPageMetrics(core);
    if (globalSectionPageMetricsInitialized_ && !globalSectionPageMetrics_.empty()) {
      const int textStart = type == ContentType::Epub ? textStartIndex_ : 0;
      metrics = page_metrics::resolve(globalSectionPageMetrics_, currentSpineIndex_, currentSectionPage_, textStart);
      if (!pageCache_ || pageCache_->isPartial() || pageCache_->requiresImageRebuild()) metrics.atEnd = false;
      return metrics;
    }
  }

  // Fallback: single-section formats (TXT, Markdown, HTML) or uninitialized metrics
  if (pageCache_) {
    metrics.currentPage = currentSectionPage_ + 1;
    if (pageCache_->isPartial() || pageCache_->requiresImageRebuild()) {
      const uint32_t est = pageCache_->estimatedTotalPages();
      metrics.totalPages = est > 0 ? static_cast<int>(est) : static_cast<int>(pageCache_->pageCount());
      metrics.totalIsExact = false;
    } else {
      metrics.totalPages = pageCache_->pageCount();
      metrics.totalIsExact = type != ContentType::Epub && type != ContentType::Fb2;
      if (metrics.currentPage == metrics.totalPages) {
        if (type == ContentType::Epub) {
          const auto* provider = core.content.asEpub();
          metrics.atEnd = provider && provider->getEpub() && currentSpineIndex_ >= textStartIndex_ &&
                          (currentSpineIndex_ + 1 == emptyTailStart_ ||
                           currentSpineIndex_ + 1 == static_cast<int>(provider->getEpub()->getSpineItemsCount()));
        } else if (type == ContentType::Fb2) {
          const auto* provider = core.content.asFb2();
          metrics.atEnd = provider && (currentSpineIndex_ + 1 == emptyTailStart_ ||
                                       currentSpineIndex_ + 1 == static_cast<int>(provider->getSectionCount()));
        } else {
          metrics.atEnd = true;
        }
      }
    }
  } else {
    metrics.currentPage = currentSectionPage_ + 1;
    metrics.totalPages = static_cast<int>(core.content.pageCount());
    metrics.totalIsExact = false;
  }
  return metrics;
}

// Cache creation/extension implementation
// Called from main thread when background task is NOT running (ownership model)
// No mutex needed - main thread owns pageCache_/parser_ when task is stopped
void ReaderState::createOrExtendCacheImpl(ContentParser& parser, const std::string& cachePath,
                                          const RenderConfig& config, bool required) {
  bool needsExtend = false;
  bool fresh = pageCache_ && !pageCache_->lutOffset();

  if (!pageCache_) {
    pageCache_.reset(new PageCache(cachePath));
    fresh = !pageCache_->load(config);
  }
  bool needsCreate = fresh;
  if (!needsCreate) {
    const bool deferRetry = !required && pageCache_->requiresImageRebuild() && hasRenderedPage_ &&
                            lastRenderedSpineIndex_ == currentSpineIndex_ && lastRenderedSectionPage_ >= 0;
    needsCreate = !deferRetry && !anchorMapCurrent(*pageCache_);
    needsExtend = !needsCreate && pageCache_->isPartial();
  }
  if (needsExtend && !required && !parser.canResume() && pageCache_->requiresImageRebuild()) return;

  uint32_t rebuildPages = PageCache::DEFAULT_CACHE_CHUNK;
  if (needsCreate && pageCache_->pageCount() > 0) {
    rebuildPages = pageCache_->isPartial()
                       ? pageCache_->pageCount() +
                             page_cache::extensionChunk(pageCache_->pageCount(), PageCache::DEFAULT_CACHE_CHUNK)
                       : 0;
  }
  if (needsExtend && required && !parser.canResume() && pageCache_->requiresImageRebuild()) {
    const uint32_t count = pageCache_->pageCount();
    const uint16_t chunk = page_cache::extensionChunk(count, PageCache::DEFAULT_CACHE_CHUNK);
    if (chunk == 0) return;
    rebuildPages = count + chunk;
    needsExtend = false;
    needsCreate = true;
  }

  if (!needsCreate && !needsExtend) return;
  const bool turningPage = required && hasRenderedPage_ && lastRenderedSpineIndex_ == currentSpineIndex_ &&
                           lastRenderedSectionPage_ >= 0 && currentSectionPage_ > 0 &&
                           lastRenderedSectionPage_ == currentSectionPage_ - 1 &&
                           static_cast<uint32_t>(currentSectionPage_) == pageCache_->pageCount();
  PageCache::PageTurn turn;
  bool success;
  if (needsExtend) {
    success =
        pageCache_->extend(parser, PageCache::DEFAULT_CACHE_CHUNK, nullptr, required, turningPage ? &turn : nullptr);
  } else {
    parser.reset();
    const bool preserveLayout = !required && pageCache_->pageCount() > 0;
    success =
        pageCache_->create(parser, config, rebuildPages, 0, nullptr, preserveLayout, turningPage ? &turn : nullptr);
  }
  if (!success) {
    LOG_ERR(TAG, "Cache %s failed", needsExtend ? "extend" : "create");
    // Retry a failed recovery read before discarding an ambiguous page turn.
    if (!pageCache_->load(config) && (turn.page < 0 || !pageCache_->load(config))) {
      pageCache_.reset();
      return;
    }
  } else {
    if (fresh) initialImageRetryPending_ = false;
    saveAnchorMap(parser, *pageCache_);
  }
  cachedChapterSpine_ = -1;
  currentSectionPage_ = turn.resolve(*pageCache_, currentSectionPage_);
}

// Background caching implementation (handles stop request checks)
// Called from background task - uses BackgroundTask's shouldStop()
// Ownership: background task owns pageCache_/parser_ while running
void ReaderState::backgroundCacheImpl(ContentParser& parser, const std::string& cachePath, const RenderConfig& config,
                                      uint32_t currentPage, bool deferImageRetry) {
  // Check for early abort before doing anything
  if (cacheTask_.shouldStop()) {
    LOG_DBG(TAG, "Background cache aborted before start");
    return;
  }

  // Create/load cache (we own pageCache_ while task is running)
  const bool hadSnapshot = pageCache_ && pageCache_->path() == cachePath;
  if (!hadSnapshot) pageCache_.reset(new PageCache(cachePath));
  const std::string previousStorage = hadSnapshot ? pageCache_->storagePath() : std::string();
  const uint32_t previousLut = hadSnapshot ? pageCache_->lutOffset() : 0;
  const auto stopRequested = cacheTask_.getAbortCallback();
  const bool loaded = pageCache_->load(config, stopRequested);
  if (!loaded && hadSnapshot && stopRequested()) return;
  if (loaded && hadSnapshot && (pageCache_->storagePath() != previousStorage || pageCache_->lutOffset() != previousLut))
    parser.reset();
  const bool anchorsCurrent = loaded && anchorMapCurrent(*pageCache_, stopRequested);
  const bool retryImages = loaded && pageCache_->requiresImageRebuild() && !deferImageRetry && !parser.canResume();
  const bool needsCreate = !loaded || retryImages || (!anchorsCurrent && !pageCache_->requiresImageRebuild());
  const bool needsExtend = !needsCreate &&
                           page_cache::backgroundShouldExtend(loaded, pageCache_->isPartial(), parser.canResume(),
                                                              pageCache_->pageCount(), currentPage) &&
                           (parser.canResume() || !pageCache_->requiresImageRebuild());

  // Check for abort after setup
  if (cacheTask_.shouldStop()) {
    if (!loaded) pageCache_.reset();
    LOG_DBG(TAG, "Background cache aborted after setup");
    return;
  }

  // A second replacement would delete the layout under the visible page.
  if (needsCreate && hasRenderedPage_ && lastRenderedSectionPage_ >= 0 &&
      currentSpineIndex_ == lastRenderedSpineIndex_ &&
      (!loaded || pageCache_->generation() != lastRenderedGeneration_)) {
    if (!loaded && !hadSnapshot) pageCache_.reset();
    return;
  }

  if (needsCreate || needsExtend) {
    // Heap-aware abort callback: stop if user cancels OR heap drops so low
    // that even a minimal Page allocation would fail.
    auto shouldAbort = [this]() {
      if (cacheTask_.shouldStop()) return true;
      if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < 4 * 1024) return true;
      return false;
    };

    bool success;
    if (needsExtend) {
      // Hot extend's transient working set is small (~5-10 KB).  A gentler
      // gate prevents false-positive aborts on a fragmented-but-workable heap.
      size_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_8BIT);
      size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
      if (freeHeap < kHotMinFreeHeap || largestBlock < kHotMinLargestBlock) {
        LOG_WRN(TAG, "Skip hot extend: heap tight (free=%zu largest=%zu)", freeHeap, largestBlock);
        if (!loaded) pageCache_.reset();
        return;
      }
      success = pageCache_->extend(parser, PageCache::DEFAULT_CACHE_CHUNK, shouldAbort, false);
    } else {
      // Cold rebuild needs more headroom for full parser + allocations.
      size_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_8BIT);
      size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
      if (freeHeap < kColdMinFreeHeap || largestBlock < kColdMinLargestBlock) {
        LOG_WRN(TAG, "Skip cold create: heap critical (free=%zu largest=%zu)", freeHeap, largestBlock);
        if (!loaded) pageCache_.reset();
        if (retryImages) initialImageRetryPending_ = false;
        parser.reset();
        return;
      }
      parser.reset();  // Ensure clean state for fresh cache creation
      uint32_t rebuildPages = PageCache::DEFAULT_CACHE_CHUNK;
      if (loaded) {
        rebuildPages = pageCache_->isPartial()
                           ? pageCache_->pageCount() +
                                 page_cache::extensionChunk(pageCache_->pageCount(), PageCache::DEFAULT_CACHE_CHUNK)
                           : 0;
      }
      success = pageCache_->create(parser, config, rebuildPages, 0, shouldAbort, loaded);
      if (success && !loaded) initialImageRetryPending_ = false;
    }

    if (success) {
      cachedChapterSpine_ = -1;
      saveAnchorMap(parser, *pageCache_, shouldAbort);
    }
    if (retryImages && (success || !cacheTask_.shouldStop())) initialImageRetryPending_ = false;

    if (!success) {
      if (loaded && cacheTask_.shouldStop()) return;
      if (!loaded) {
        pageCache_.reset();
      } else if (!pageCache_->load(config, stopRequested) && !stopRequested()) {
        pageCache_.reset();
      }
    }
  }
}

struct OpenInput {
  EventQueue deferred;
  bool repeated = false;

  bool drain(EventQueue& events, const GfxRenderer& renderer) {
    Event event;
    while (events.pop(event)) {
      if (event.type == EventType::ButtonPress && event.button == Button::Back) return true;
      if (event.type == EventType::Tap &&
          ui::touch::readerRegionAt({event.touch.x, event.touch.y}, renderer.getScreenWidth(),
                                    renderer.getScreenHeight()) == ui::touch::ReaderRegion::Back) {
        return true;
      }
      // Keep the first repeat for chapter navigation.
      if (event.type == EventType::ButtonRepeat) {
        if (repeated) continue;
        repeated = true;
      } else if (event.type == EventType::ButtonRelease || event.type == EventType::ButtonCancel) {
        repeated = false;
      }
      deferred.push(event);
    }
    return false;
  }

  void restore(EventQueue& events) {
    Event event;
    while (deferred.pop(event)) events.push(event);
  }
};

ReaderState::ReaderState(GfxRenderer& renderer)
    : renderer_(renderer),
      xtcRenderer_(renderer),
      currentPage_(0),
      needsRender_(true),
      contentLoaded_(false),
      currentSpineIndex_(0),
      currentSectionPage_(0),
      pagesUntilFullRefresh_(1),
      tocView_{} {
  contentPath_[0] = '\0';
}

ReaderState::~ReaderState() { stopBackgroundCaching(true); }

void ReaderState::setContentPath(const char* path) {
  if (path) {
    strncpy(contentPath_, path, sizeof(contentPath_) - 1);
    contentPath_[sizeof(contentPath_) - 1] = '\0';
  } else {
    contentPath_[0] = '\0';
  }
}

void ReaderState::enter(Core& core) {
  // Free memory from other states before loading book
  THEME_MANAGER.clearCache();
  renderer_.clearWidthCache();

  contentLoaded_ = false;
  bookmarksDirty_ = false;
  bookmarkNotifyMs_ = 0;
  loadFailed_ = false;
  hasRenderedPage_ = false;
  emptyTailStart_ = -1;
  resumeRegistered_ = false;
  needsRender_ = true;
  readerButtons_ = {};
  indexingInProgress_ = false;
  indexingCancelled_ = false;
  indexingFailed_ = false;
  indexingCache_.reset();
  indexingParser_.reset();
  stopBackgroundCaching(true);  // Ensure any previous task is stopped
  initialImageRetryPending_ = true;
  invalidateGlobalPageMetrics();
  parser_.reset();  // Safe - task is stopped
  parserSpineIndex_ = -1;
  pageCache_.reset();
  currentSpineIndex_ = 0;
  currentSectionPage_ = 0;  // Will be set to -1 after progress load if at start
  tocView_.clear();
  cachedChapterSpine_ = -1;

  // Read path from shared buffer if not already set
  if (contentPath_[0] == '\0' && core.buf.path[0] != '\0') {
    strncpy(contentPath_, core.buf.path, sizeof(contentPath_) - 1);
    contentPath_[sizeof(contentPath_) - 1] = '\0';
    core.buf.path[0] = '\0';
  }

  // Determine source state from boot transition
  const auto& transition = getTransition();
  sourceState_ =
      (transition.isValid() && transition.returnTo == ReturnTo::FILE_MANAGER) ? StateId::FileList : StateId::Home;

  // FB2 archives remove interrupted extractions before checking the same reserve.
  if (!FsHelpers::isZippedFb2File(contentPath_) && !openBookAllowed(SdMan.freeBytes(kMinOpenBookFreeBytes))) {
    LOG_ERR(TAG, "Refuse book open: low SD space");
    snprintf(core.buf.text, sizeof(core.buf.text), "%s", tr(LOW_SPACE_WARNING));
    loadFailed_ = true;
    return;
  }

  LOG_INF(TAG, "Entering with path: %s", contentPath_);

  if (contentPath_[0] == '\0') {
    LOG_ERR(TAG, "No content path set");
    return;
  }

  // Apply orientation setting to renderer
  switch (core.settings.orientation) {
    case Settings::Portrait:
      renderer_.setOrientation(GfxRenderer::Orientation::Portrait);
      break;
    case Settings::LandscapeCW:
      renderer_.setOrientation(GfxRenderer::Orientation::LandscapeClockwise);
      break;
    case Settings::Inverted:
      renderer_.setOrientation(GfxRenderer::Orientation::PortraitInverted);
      break;
    case Settings::LandscapeCCW:
      renderer_.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
      break;
    default:
      renderer_.setOrientation(GfxRenderer::Orientation::Portrait);
      break;
  }

  OpenInput openInput;
  uint32_t lastInputPoll = millis() - 20;
  auto result = core.content.open(contentPath_, core.device.renderCacheDir(), [&]() {
    const uint32_t now = millis();
    if (now - lastInputPoll < 20) return false;
    lastInputPoll = now;
    if (openInput.drain(core.events, renderer_)) return true;
    inputManager.update();
    core.input.poll();
    return openInput.drain(core.events, renderer_);
  });
  if (result.err == Error::Cancelled) {
    exitToUI(core);
    return;
  }
  openInput.restore(core.events);
  if (!result.ok()) {
    LOG_ERR(TAG, "Failed to open content: %s", errorToString(result.err));
    if (result.err == Error::CacheFull) {
      snprintf(core.buf.text, sizeof(core.buf.text), "%s", tr(LOW_SPACE_WARNING));
    } else {
      snprintf(core.buf.text, sizeof(core.buf.text), "Cannot open file:\n%s", errorToString(result.err));
    }
    loadFailed_ = true;
    return;
  }

  contentLoaded_ = true;
  const auto* epubProvider = core.content.asEpub();
  const auto* fb2Provider = core.content.asFb2();
  if (epubProvider) {
    sourceFingerprint_ = epubProvider->getEpub()->sourceFingerprint();
  } else if (fb2Provider) {
    sourceFingerprint_ = fb2Provider->getFb2()->layoutFingerprint();
  } else {
    sourceFingerprint_ = fileFingerprint(contentPath_);
  }
  if (epubProvider || core.content.metadata().type == ContentType::Html) {
    sourceFingerprint_ = chapter_html::layoutFingerprint(sourceFingerprint_);
  }
  if (sourceFingerprint_ == 0) {
    sourceFingerprint_ = fingerprintOrSession(sourceFingerprint_);
    LOG_WRN(TAG, "Content fingerprint unavailable; using session cache ID for %s", contentPath_);
  }

  // Setup cache directories for all content types
  // Reset state for new book
  textStartIndex_ = 0;
  hasCover_ = false;
  thumbnailDone_ = false;
  coverDone_ = false;
  switch (core.content.metadata().type) {
    case ContentType::Epub: {
      auto* provider = core.content.asEpub();
      if (provider && provider->getEpub()) {
        const auto* epub = provider->getEpub();
        epub->setupCacheDir();
        // Get the spine index for the first text content (from <guide> element)
        textStartIndex_ = epub->getSpineIndexForTextReference();
        LOG_DBG(TAG, "Text starts at spine index %d", textStartIndex_);
      }
      break;
    }
    case ContentType::Txt: {
      auto* provider = core.content.asTxt();
      if (provider && provider->getTxt()) {
        provider->getTxt()->setupCacheDir();
      }
      break;
    }
    case ContentType::Markdown: {
      auto* provider = core.content.asMarkdown();
      if (provider && provider->getMarkdown()) {
        provider->getMarkdown()->setupCacheDir();
      }
      break;
    }
    case ContentType::Fb2: {
      auto* provider = core.content.asFb2();
      if (provider && provider->getFb2()) {
        provider->getFb2()->setupCacheDir();
      }
      break;
    }
    case ContentType::Html: {
      auto* provider = core.content.asHtml();
      if (provider && provider->getHtml()) {
        provider->getHtml()->setupCacheDir();
      }
      break;
    }
    default:
      break;
  }

  const char* cacheDir = core.content.cacheDir();
  const bool hasCacheDir = cacheDir && cacheDir[0] != '\0';
  if (hasCacheDir) {
    for (const char* name : {"/cover.bmp.part", "/.cover-source.tmp", "/thumb.bmp.tmp", "/thumb.bmp.tmp.part"}) {
      SdMan.remove((std::string(cacheDir) + name).c_str());
    }
  }

  const std::string thumbnailPath = core.content.getThumbnailPath();
  const bool thumbnailValid = !thumbnailPath.empty() && home_thumbnail::validate(thumbnailPath);
  const std::string thumbnailMarker = hasCacheDir ? std::string(cacheDir) + "/.thumb.failed" : "";
  if (thumbnailValid && !thumbnailMarker.empty()) SdMan.remove(thumbnailMarker.c_str());
  const bool thumbnailFailed = !thumbnailMarker.empty() && SdMan.exists(thumbnailMarker.c_str());
  thumbnailDone_ = core.settings.showImages == 0 || thumbnailValid || thumbnailFailed;

  const std::string coverPath = core.content.getCoverPath();
  const bool coverValid = !coverPath.empty() && home_thumbnail::validateCover(coverPath);
  const std::string coverMarker = hasCacheDir ? std::string(cacheDir) + "/.cover.failed" : "";
  if (coverValid && !coverMarker.empty()) SdMan.remove(coverMarker.c_str());
  const bool coverFailed = !coverMarker.empty() && SdMan.exists(coverMarker.c_str());
  coverDone_ = core.settings.showImages == 0 || coverValid || coverFailed;

  // Load saved progress
  ContentType type = core.content.metadata().type;
  ProgressManager::Progress progress;
  progressLoaded_ = ProgressManager::load(core, core.content.cacheDir(), type, progress);
  progress = ProgressManager::validate(core, type, progress);
  currentSpineIndex_ = progress.spineIndex;
  currentSectionPage_ = progress.sectionPage;
  currentPage_ = progress.flatPage;

  bookmarkCount_ =
      BookmarkManager::load(core.storage, core.content.cacheDir(), bookmarks_, BookmarkManager::MAX_BOOKMARKS);
  bookmarksLoaded_ = bookmarkCount_ >= 0;
  if (!bookmarksLoaded_) bookmarkCount_ = 0;

  // If at start of book and showImages enabled, begin at cover
  // Skip for XTC — uses flat page indexing, no cover page concept in reader
  if (type != ContentType::Xtc && currentSpineIndex_ == 0 && currentSectionPage_ == 0 && core.settings.showImages) {
    currentSectionPage_ = -1;  // Cover page
  }

  READING_STATS.load();
  readingSession_.begin(contentPath_, millis());

  // Initialize last rendered to loaded position (until first render)
  lastRenderedSpineIndex_ = currentSpineIndex_;
  lastRenderedSectionPage_ = currentSectionPage_;

  LOG_INF(TAG, "Loaded: %s", core.content.metadata().title);

  // Full book pre-processing: index all pages before reading
  ContentType entryType = core.content.metadata().type;
  if (core.settings.fullBookProcess && entryType != ContentType::Xtc && !isFullyIndexed(core)) {
    startFullBookIndexing(core);
    return;
  }

  openingMessageVisible_ = transition.openingBook;

  // Start background caching, cover generation, and thumbnail generation.
  // This runs once per book open regardless of starting position.
  startBackgroundCaching(core);
}

void ReaderState::exit(Core& core) {
  LOG_INF(TAG, "Exiting");
  endCacheWait(core);

  // Stop background caching task first - BackgroundTask::stop() waits properly
  stopBackgroundCaching(true);
  flushReadingSession(core);
  indexingInProgress_ = false;
  indexingCache_.reset();
  indexingParser_.reset();
  invalidateGlobalPageMetrics();

  if (contentLoaded_) {
    if (hasRenderedPage_ && progressLoaded_) {
      ProgressManager::Progress progress;
      progress.spineIndex = (lastRenderedSectionPage_ == -1) ? 0 : lastRenderedSpineIndex_;
      progress.sectionPage = (lastRenderedSectionPage_ == -1) ? 0 : lastRenderedSectionPage_;
      progress.flatPage = lastRenderedPage_;
      ProgressManager::save(core, core.content.cacheDir(), core.content.metadata().type, progress);
    }
    core.bookmarkSaveFailed = !saveBookmarks(core);

    // Safe to reset - task is stopped, we own pageCache_/parser_
    parser_.reset();
    parserSpineIndex_ = -1;
    pageCache_.reset();
    core.content.close();
  }

  // Unload custom reader fonts to free memory
  // Note: device may restart after this (dual-boot system), but explicit cleanup
  // ensures predictable memory behavior and better logging
  FONT_MANAGER.unloadReaderFonts();

  contentLoaded_ = false;
  contentPath_[0] = '\0';

  // Reset orientation to Portrait for UI
  renderer_.setOrientation(GfxRenderer::Orientation::Portrait);
}

void ReaderState::recordReadingActivityIfMoved(int oldSpine, int oldSection, uint32_t oldPage) {
  if (oldSpine != currentSpineIndex_ || oldSection != currentSectionPage_ || oldPage != currentPage_) {
    readingSession_.onActivity(millis());
  }
}

void ReaderState::updateReadingProgress(const GlobalPageMetrics& metrics) {
  if (metrics.totalPages <= 0) return;
  readingSession_.updateProgress(static_cast<uint8_t>(metrics.progressPercent()));
}

void ReaderState::refreshReadingProgress(Core& core) {
  if (!hasRenderedPage_ || !pageCache_ || lastRenderedSectionPage_ < 0 || currentSpineIndex_ != lastRenderedSpineIndex_)
    return;

  // An extension keeps the displayed pages. An image retry can replace them.
  if (lastRenderedGeneration_ != pageCache_->generation()) {
    lastRenderedAtSectionEnd_ = false;
    readingSession_.invalidateCompletion();
    updateGlobalPageMetrics(core);
    return;
  }
  if (currentSectionPage_ != lastRenderedSectionPage_) return;
  lastRenderedAtSectionEnd_ = !pageCache_->isPartial() && !pageCache_->requiresImageRebuild() &&
                              static_cast<uint32_t>(lastRenderedSectionPage_) + 1 == pageCache_->pageCount();
  if (lastRenderedAtSectionEnd_) updateReadingProgress(resolveGlobalPageMetrics(core));
}

void ReaderState::flushReadingSession(Core& core) {
  refreshReadingProgress(core);
  const auto result = readingSession_.end(millis());
  if (!result.active) return;
  if (READING_STATS.recordSession(result.path, result.seconds, result.hasProgress, result.progressPercent) &&
      !READING_STATS.save()) {
    LOG_ERR(TAG, "Failed to save reading statistics");
  }
}

StateTransition ReaderState::update(Core& core) {
  // Auto-dismiss bookmark notification after ~1s
  if (bookmarkNotifyMs_ != 0 && millis() - bookmarkNotifyMs_ >= 1000) {
    bookmarkNotifyMs_ = 0;
    needsRender_ = true;
  }

  // Handle load failure - transition to error state or back to file list
  if (loadFailed_ || !contentLoaded_) {
    // If error message was set, show ErrorState; otherwise just go back to FileList
    if (core.buf.text[0] != '\0') {
      return StateTransition::to(StateId::Error);
    }
    return StateTransition::to(StateId::FileList);
  }

  // Full book pre-processing: process one chunk per frame
  if (indexingInProgress_) {
    Event ie;
    while (core.events.pop(ie)) {
      if (ie.type == EventType::ButtonPress && ie.button == Button::Back) {
        indexingInProgress_ = false;
        indexingCache_.reset();
        indexingParser_.reset();
        exitToUI(core);
        return StateTransition::stay(StateId::Reader);
      }
    }
    const uint32_t kIndexingBatchMs = 3000;
    uint32_t batchStart = millis();
    suppressRender_ = true;

    while (indexingInProgress_) {
      processIndexingChunk(core);

      if (millis() - batchStart >= kIndexingBatchMs) break;
      if (!indexingInProgress_ || indexingCancelled_ || indexingFailed_) break;
    }

    suppressRender_ = false;
    uint32_t now = millis();
    if (!indexingInProgress_ || now - indexingLastRenderMs_ >= 10000) {
      needsRender_ = true;
      indexingLastRenderMs_ = now;
    }

    if (indexingCancelled_) {
      indexingCancelled_ = false;
      exitToUI(core);
      return StateTransition::stay(StateId::Reader);
    }
    if (indexingFailed_) {
      indexingFailed_ = false;
      startBackgroundCaching(core);
    }
    if (!indexingInProgress_) {
      needsRender_ = true;
    }
    return StateTransition::stay(StateId::Reader);
  }

  Event e;
  while (core.events.pop(e)) {
    if (e.type == EventType::ButtonCancel) {
      readerButtons_.processEvent(e, 0, {});
      continue;
    }
    if (bookStatsMode_) {
      handleBookStatsInput(core, e);
      continue;
    }
    if (menuMode_) {
      handleMenuInput(core, e);
      continue;
    }
    if (bookmarkMode_) {
      handleBookmarkInput(core, e);
      continue;
    }
    if (tocMode_) {
      handleTocInput(core, e);
      continue;
    }
    if (e.type == EventType::Tap && overlayTapGuard_.suppressPageTap(millis())) {
      continue;
    }

    ReaderButtonConfig buttonConfig{core.settings.shortPwrBtn == Settings::PowerPageTurn,
                                    core.settings.shortPwrBtn == Settings::PowerBookmark,
                                    core.settings.getPowerButtonDuration()};
    buttonConfig.touchPageTurns = core.settings.touchPageTurns != 0;
    buttonConfig.holdChapterSwitch = core.settings.holdChapterSwitch != 0;
    buttonConfig.reversePageZones = core.settings.sideButtonLayout == Settings::NextPrev;
    buttonConfig.logicalWidth = static_cast<int16_t>(renderer_.getScreenWidth());
    buttonConfig.logicalHeight = static_cast<int16_t>(renderer_.getScreenHeight());
    switch (readerButtons_.processEvent(e, millis(), buttonConfig)) {
      case ReaderButtonAction::Menu:
        enterMenuMode(core);
        break;
      case ReaderButtonAction::Exit:
        exitToUI(core);
        // Won't reach here after restart
        return StateTransition::stay(StateId::Reader);
      case ReaderButtonAction::Next:
        navigateNext(core);
        break;
      case ReaderButtonAction::Prev:
        navigatePrev(core);
        break;
      case ReaderButtonAction::NextChapter:
        navigateNextChapter(core);
        break;
      case ReaderButtonAction::PrevChapter:
        navigatePrevChapter(core);
        break;
      case ReaderButtonAction::ShortPowerPageTurn:
        navigateNext(core);
        break;
      case ReaderButtonAction::ShortPowerBookmark:
        addBookmark(core);
        break;
      case ReaderButtonAction::None:
        break;
    }
  }

  return StateTransition::stay(StateId::Reader);
}

void ReaderState::render(Core& core) {
  if (!needsRender_ || !contentLoaded_) {
    return;
  }

  if (indexingInProgress_) {
    renderIndexingScreen(core);
    needsRender_ = false;
    return;
  }

  if (bookStatsMode_) {
    ui::render(renderer_, THEME_MANAGER.current(), bookStatsView_);
    bookStatsView_.needsRender = false;
  } else if (menuMode_) {
    const Theme& theme = THEME_MANAGER.current();
    ui::render(renderer_, theme, menuView_);
  } else if (bookmarkMode_) {
    renderBookmarkOverlay(core);
  } else if (tocMode_) {
    renderTocOverlay(core);
  } else {
    renderCurrentPage(core);
  }
  openingMessageVisible_ = false;
  endCacheWait(core);

  needsRender_ = false;
}

void ReaderState::onPageRendered(Core& core) {
  const auto type = core.content.metadata().type;
  if (pageCache_ && currentSectionPage_ >= 0 && (type == ContentType::Fb2 || type == ContentType::Epub))
    displayedCache_.capture(*pageCache_);
  lastRenderedSpineIndex_ = currentSpineIndex_;
  lastRenderedSectionPage_ = currentSectionPage_;
  lastRenderedPage_ = currentPage_;
  lastRenderedGeneration_ = pageCache_ ? pageCache_->generation() : 0;
  lastRenderedAtSectionEnd_ = false;
  hasRenderedPage_ = true;
  if (resumeRegistered_) return;

  strncpy(core.settings.lastBookPath, contentPath_, sizeof(core.settings.lastBookPath) - 1);
  core.settings.lastBookPath[sizeof(core.settings.lastBookPath) - 1] = '\0';
  core.settings.pendingTransition = 0;
  core.settings.transitionReturnTo = 0;
  core.settings.pendingBookPath[0] = '\0';
  if (!core.settings.save(core.storage).ok()) {
    // The next successful render retries the save.
    LOG_ERR(TAG, "Failed to save the resume target");
    return;
  }
  resumeRegistered_ = true;
  const auto& meta = core.content.metadata();
  RecentBooksStore::instance().add(contentPath_, meta.title, meta.author);
}

void ReaderState::navigateNext(Core& core) {
  // Stop background task before accessing pageCache_ (ownership model)
  if (!stopBackgroundCaching()) return;

  ContentType type = core.content.metadata().type;

  // XTC uses flatPage navigation, not spine/section - skip to navigation logic
  if (type == ContentType::Xtc) {
    ReaderNavigation::Position pos;
    pos.flatPage = currentPage_;
    auto result = ReaderNavigation::next(type, pos, nullptr, core.content.pageCount());
    applyNavResult(result, core);
    return;
  }

  // Spine/section logic for EPUB, TXT, Markdown
  // From cover (-1) -> first text content page
  if (ReaderNavigation::isCoverPosition(currentSpineIndex_, currentSectionPage_)) {
    const int oldSpine = currentSpineIndex_;
    const int oldSection = currentSectionPage_;
    const uint32_t oldPage = currentPage_;
    currentSpineIndex_ = textStartIndex_;
    currentSectionPage_ = 0;
    needsRender_ = true;
    recordReadingActivityIfMoved(oldSpine, oldSection, oldPage);
    return;
  }

  refreshReadingProgress(core);
  ReaderNavigation::Position pos;
  pos.spineIndex = currentSpineIndex_;
  pos.sectionPage = currentSectionPage_;
  pos.flatPage = currentPage_;
  auto result = ReaderNavigation::next(type, pos, pageCache_.get(), core.content.pageCount());
  if (!result.needsRender && !pageCache_) {
    result.needsRender = true;
  }
  applyNavResult(result, core);
}

void ReaderState::navigatePrev(Core& core) {
  // Stop background task before accessing pageCache_ (ownership model)
  if (!stopBackgroundCaching()) return;
  refreshReadingProgress(core);

  ContentType type = core.content.metadata().type;

  // XTC uses flatPage navigation, not spine/section - skip to navigation logic
  if (type == ContentType::Xtc) {
    ReaderNavigation::Position pos;
    pos.flatPage = currentPage_;
    auto result = ReaderNavigation::prev(type, pos, nullptr);
    applyNavResult(result, core);
    return;
  }

  // At first page of text content
  if (currentSpineIndex_ == textStartIndex_ && currentSectionPage_ == 0) {
    if (canShowCover(core)) {
      const int oldSpine = currentSpineIndex_;
      const int oldSection = currentSectionPage_;
      const uint32_t oldPage = currentPage_;
      currentSpineIndex_ = 0;
      currentSectionPage_ = -1;
      parser_.reset();
      parserSpineIndex_ = -1;
      pageCache_.reset();  // Don't need cache for cover
      needsRender_ = true;
      recordReadingActivityIfMoved(oldSpine, oldSection, oldPage);
    }
    if (!needsRender_) {
      startBackgroundCaching(core);
    }
    return;  // At start of book either way
  }

  // Prevent going back from cover
  if (ReaderNavigation::isCoverPosition(currentSpineIndex_, currentSectionPage_)) {
    startBackgroundCaching(core);  // Resume task before returning
    return;                        // Already at cover
  }

  ReaderNavigation::Position pos;
  pos.spineIndex = currentSpineIndex_;
  pos.sectionPage = currentSectionPage_;
  pos.flatPage = currentPage_;
  auto result = ReaderNavigation::prev(type, pos, pageCache_.get());
  if (!result.needsRender && !pageCache_) {
    result.needsRender = true;
  }
  applyNavResult(result, core);
}

void ReaderState::applyNavResult(const ReaderNavigation::NavResult& result, Core& core) {
  const int oldSpine = currentSpineIndex_;
  const int oldSection = currentSectionPage_;
  const uint32_t oldPage = currentPage_;
  currentSpineIndex_ = result.position.spineIndex;
  currentSectionPage_ = result.position.sectionPage;
  currentPage_ = result.position.flatPage;
  needsRender_ = result.needsRender;
  if (result.needsCacheReset) {
    parser_.reset();  // Safe - task already stopped by caller
    parserSpineIndex_ = -1;
    pageCache_.reset();
  }
  recordReadingActivityIfMoved(oldSpine, oldSection, oldPage);
  if (!needsRender_) {
    startBackgroundCaching(core);
  }
}

void ReaderState::navigateNextChapter(Core& core) {
  ContentType type = core.content.metadata().type;

  if (type == ContentType::Xtc) {
    const uint16_t count = core.content.tocCount();
    if (count == 0) return;

    // Find current chapter
    int currentChapter = -1;
    for (uint16_t i = 0; i < count; i++) {
      auto result = core.content.getTocEntry(i);
      if (result.ok() && result.value.pageIndex <= currentPage_) {
        currentChapter = i;
      }
    }

    if (currentChapter + 1 >= static_cast<int>(count)) return;

    auto next = core.content.getTocEntry(currentChapter + 1);
    if (!next.ok()) return;

    const uint32_t oldPage = currentPage_;
    currentPage_ = next.value.pageIndex;
    needsRender_ = true;
    recordReadingActivityIfMoved(currentSpineIndex_, currentSectionPage_, oldPage);
    return;
  }

  if (type != ContentType::Epub && type != ContentType::Fb2) return;
  if (ReaderNavigation::isCoverPosition(currentSpineIndex_, currentSectionPage_)) {
    navigateNext(core);
    return;
  }

  size_t spineCount = 1;
  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) return;
    spineCount = provider->getEpub()->getSpineItemsCount();
  } else {  // Fb2
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) return;
    spineCount = fb2Provider->getSectionCount();
  }

  if (currentSpineIndex_ + 1 >= static_cast<int>(spineCount)) return;

  if (!stopBackgroundCaching()) return;
  refreshReadingProgress(core);
  const int oldSpine = currentSpineIndex_;
  const int oldSection = currentSectionPage_;
  const uint32_t oldPage = currentPage_;
  currentSpineIndex_++;
  currentSectionPage_ = 0;
  parser_.reset();
  parserSpineIndex_ = -1;
  pageCache_.reset();
  needsRender_ = true;
  recordReadingActivityIfMoved(oldSpine, oldSection, oldPage);
}

void ReaderState::navigatePrevChapter(Core& core) {
  ContentType type = core.content.metadata().type;

  if (type == ContentType::Xtc) {
    const uint16_t count = core.content.tocCount();
    if (count == 0) return;

    // Find current chapter
    int currentChapter = -1;
    uint32_t currentChapterStart = 0;
    for (uint16_t i = 0; i < count; i++) {
      auto result = core.content.getTocEntry(i);
      if (result.ok() && result.value.pageIndex <= currentPage_) {
        currentChapter = i;
        currentChapterStart = result.value.pageIndex;
      }
    }

    if (currentChapter < 0) return;

    const uint32_t oldPage = currentPage_;
    if (currentPage_ > currentChapterStart) {
      // Mid-chapter: go to start of current chapter
      currentPage_ = currentChapterStart;
    } else if (currentChapter > 0) {
      // At start of chapter: go to previous chapter
      auto prev = core.content.getTocEntry(currentChapter - 1);
      if (!prev.ok()) return;
      currentPage_ = prev.value.pageIndex;
    } else {
      return;
    }

    needsRender_ = true;
    recordReadingActivityIfMoved(currentSpineIndex_, currentSectionPage_, oldPage);
    return;
  }

  if (type != ContentType::Epub && type != ContentType::Fb2) return;

  if (!stopBackgroundCaching()) return;
  refreshReadingProgress(core);
  const int oldSpine = currentSpineIndex_;
  const int oldSection = currentSectionPage_;
  const uint32_t oldPage = currentPage_;

  if (currentSectionPage_ > 0) {
    // Go to beginning of current chapter
    currentSectionPage_ = 0;
  } else {
    // Go to previous chapter
    if (currentSpineIndex_ <= textStartIndex_) {
      startBackgroundCaching(core);
      return;
    }
    currentSpineIndex_--;
    currentSectionPage_ = 0;
    parser_.reset();
    parserSpineIndex_ = -1;
    pageCache_.reset();
  }

  needsRender_ = true;
  recordReadingActivityIfMoved(oldSpine, oldSection, oldPage);
}

bool ReaderState::canShowCover(Core& core) const {
  if (!core.settings.showImages) return false;
  if (hasCover_) return true;
  const auto type = core.content.metadata().type;
  return (type == ContentType::Fb2 || type == ContentType::Epub) &&
         (!coverDone_ || SdMan.exists(core.content.getCoverPath().c_str()));
}

bool ReaderState::tryRenderCover(Core& core) {
  if (!core.settings.showImages) return false;
  hasCover_ = renderCoverPage(core);
  if (!hasCover_) return false;
  currentSpineIndex_ = 0;
  currentSectionPage_ = -1;
  readingSession_.updateProgress(0);
  onPageRendered(core);
  return true;
}

void ReaderState::renderCurrentPage(Core& core) {
  ContentType type = core.content.metadata().type;
  const Theme& theme = THEME_MANAGER.current();

  // Rendering and cache building share the framebuffer. Stop the background
  // owner before the first clear or draw.
  if (!stopBackgroundCaching()) {
    endCacheWait(core);
    return;
  }

  // Always clear screen first (prevents previous content from showing through)
  renderer_.clearScreen(theme.backgroundColor);

  // Cover page: spineIndex=0, sectionPage=-1 (only when showImages enabled)
  const bool fromCover = ReaderNavigation::isCoverPosition(currentSpineIndex_, currentSectionPage_);
  if (fromCover) {
    if (tryRenderCover(core)) {
      endCacheWait(core);
      startBackgroundCaching(core);
      return;
    }
    currentSpineIndex_ = textStartIndex_;
    currentSectionPage_ = 0;
  }

  if (forceDoubleRefresh_) {
    const bool turnOffScreen = core.settings.sunlightFadingFix != 0;
    renderer_.clearScreen(~theme.backgroundColor);
    renderer_.displayBuffer(papyrix::hal::Display::FAST_REFRESH, turnOffScreen);
    forceDoubleRefresh_ = false;
  }

  switch (type) {
    case ContentType::Epub:
    case ContentType::Txt:
    case ContentType::Markdown:
    case ContentType::Fb2:
    case ContentType::Html:
      renderCachedPage(core, fromCover);
      break;
    case ContentType::Xtc:
      renderXtcPage(core);
      break;
    default:
      break;
  }
  endCacheWait(core);

  const bool cacheLoaded = pageCache_ != nullptr;
  const bool cachePartial = cacheLoaded && pageCache_->isPartial();
  const bool parserCanResume = parser_ && parser_->canResume();
  const uint32_t cachedPages = cacheLoaded ? pageCache_->pageCount() : 0;
  const uint32_t currentCachePage = currentSectionPage_ > 0 ? static_cast<uint32_t>(currentSectionPage_) : 0;
  const bool cacheRequired = type != ContentType::Xtc;
  if (hasRenderedPage_ && currentSectionPage_ >= 0 && cacheLoaded && !pageCache_->requiresImageRebuild()) {
    initialImageRetryPending_ = false;
  }
  const bool retryInitialImages =
      initialImageRetryPending_ && cacheLoaded && pageCache_->requiresImageRebuild() && !parserCanResume;
  if (!cacheTask_.isRunning() &&
      (retryInitialImages ||
       page_cache::backgroundWorkPending(cacheLoaded, cachePartial, thumbnailDone_, coverDone_, parserCanResume,
                                         cachedPages, currentCachePage, cacheRequired))) {
    startBackgroundCaching(core);
  }
}

void ReaderState::renderCachedPage(Core& core, bool fromCover) {
  Theme& theme = THEME_MANAGER.mutableCurrent();
  ContentType type = core.content.metadata().type;
  const auto vp = getReaderViewport(core.settings.statusBar != 0);

  // Handle EPUB/FB2 bounds
  size_t spineCount = 0;
  if (type == ContentType::Epub || type == ContentType::Fb2) {
    if (type == ContentType::Epub) {
      auto* provider = core.content.asEpub();
      if (!provider || !provider->getEpub()) return;
      spineCount = provider->getEpub()->getSpineItemsCount();
    } else {  // Fb2
      auto* fb2Provider = core.content.asFb2();
      if (!fb2Provider || !fb2Provider->getFb2()) return;
      spineCount = fb2Provider->getSectionCount();
    }
    if (currentSpineIndex_ < 0) currentSpineIndex_ = 0;
    if (currentSpineIndex_ >= static_cast<int>(spineCount)) {
      renderer_.drawCenteredText(core.settings.getReaderFontId(theme), 300, tr(END_OF_BOOK), theme.primaryTextBlack,
                                 BOLD);
      renderer_.displayBuffer();
      return;
    }
  }

  // Background task may have left parser in inconsistent state
  if (!pageCache_ && parser_ && parserSpineIndex_ == currentSpineIndex_) {
    parser_.reset();
    parserSpineIndex_ = -1;
  }

  auto ensureSectionCacheLoaded = [&]() {
    if (pageCache_) return;

    // Try to load existing cache silently first
    loadCacheFromDisk(core);

    const bool pageIsCached =
        pageCache_ && pageCache_->lutOffset() &&
        (!pageCache_->isPartial() ||
         (currentSectionPage_ >= 0 && currentSectionPage_ < static_cast<int>(pageCache_->pageCount())));

    if (!pageIsCached) {
      createOrExtendCache(core, true);

      // Backward navigation: cache entire chapter to find actual last page
      if (currentSectionPage_ == INT16_MAX) {
        while (pageCache_ && pageCache_->isPartial()) {
          const size_t pagesBefore = pageCache_->pageCount();
          createOrExtendCache(core, true);
          if (pageCache_ && pageCache_->pageCount() <= pagesBefore) {
            break;  // No progress - avoid infinite loop
          }
        }
      }

      // Clear overlay
      renderer_.clearScreen(theme.backgroundColor);
    }

    // Clamp page number (handle negative values and out-of-bounds)
    if (pageCache_) {
      const int cachedPages = static_cast<int>(pageCache_->pageCount());
      if (currentSectionPage_ < 0) {
        currentSectionPage_ = 0;
      } else if (!pageCache_->isPartial() && currentSectionPage_ >= cachedPages) {
        currentSectionPage_ = cachedPages > 0 ? cachedPages - 1 : 0;
      }
    }
  };

  const bool previousPage = currentSectionPage_ == INT16_MAX;
  ensureSectionCacheLoaded();
  if (type == ContentType::Html && pageCache_ && pageCache_->lutOffset() && !pageCache_->isPartial() &&
      pageCache_->pageCount() == 0) {
    renderer_.drawCenteredText(core.settings.getReaderFontId(theme), 300, tr(END_OF_BOOK), theme.primaryTextBlack,
                               BOLD);
    renderer_.displayBuffer();
    return;
  }

  // Skip complete empty sections in-place (e.g. image-only FB2). Must not rely on
  // a deferred re-render: render() always clears needsRender_ after this returns.
  if (type == ContentType::Epub || type == ContentType::Fb2) {
    // On first open lastRenderedSpineIndex_ equals currentSpineIndex_, so leading
    // empty sections are skipped forward. Previous-page navigation prefers back.
    const bool preferBack = !fromCover && lastRenderedSpineIndex_ > currentSpineIndex_;
    const int startSpine = currentSpineIndex_;
    bool reachedEnd = false;
    int guard = 0;
    while (pageCache_ && !pageCache_->isPartial() && pageCache_->pageCount() == 0 &&
           guard < static_cast<int>(spineCount)) {
      ++guard;
      ReaderNavigation::Position position;
      position.spineIndex = currentSpineIndex_;
      position.sectionPage = currentSectionPage_;
      const auto skip = ReaderNavigation::skipEmptySection(position, static_cast<int>(spineCount), preferBack);

      pageCache_.reset();
      parser_.reset();
      parserSpineIndex_ = -1;

      if (!skip.needsRender || (preferBack && currentSpineIndex_ == textStartIndex_)) {
        if (preferBack) {
          if (previousPage && canShowCover(core) && tryRenderCover(core)) {
            updateGlobalPageMetrics(core, startSpine - guard + 1, guard);
            return;
          }
          currentSpineIndex_ = lastRenderedSpineIndex_;
          currentSectionPage_ = lastRenderedSectionPage_;
          ensureSectionCacheLoaded();
        } else {
          reachedEnd = true;
        }
        break;
      }

      currentSpineIndex_ = skip.position.spineIndex;
      currentSectionPage_ = skip.position.sectionPage;
      ensureSectionCacheLoaded();
    }
    if (reachedEnd && (emptyTailStart_ < 0 || startSpine < emptyTailStart_)) emptyTailStart_ = startSpine;
    if (guard > 0) updateGlobalPageMetrics(core, preferBack ? startSpine - guard + 1 : startSpine, guard);
    if (reachedEnd) {
      const int textStart = type == ContentType::Epub ? textStartIndex_ : 0;
      if (hasRenderedPage_ && lastRenderedAtSectionEnd_ && lastRenderedSpineIndex_ >= textStart &&
          (emptyTailStart_ == lastRenderedSpineIndex_ + 1 ||
           page_metrics::resolve(globalSectionPageMetrics_, lastRenderedSpineIndex_, lastRenderedSectionPage_,
                                 textStart)
               .atEnd))
        readingSession_.updateProgress(100);
      renderer_.drawCenteredText(core.settings.getReaderFontId(theme), 300, tr(END_OF_BOOK), theme.primaryTextBlack,
                                 BOLD);
      renderer_.displayBuffer();
      return;
    }
  }

  std::unique_ptr<Page> page;
  uint32_t pageCount = 0;
  bool cacheRecoveryAttempted = false;
  while (true) {
    if (currentSectionPage_ < 0 || !ensurePageCached(core, static_cast<uint32_t>(currentSectionPage_))) break;

    // Cache growth may use the frame buffer as a ZIP decompression dictionary.
    renderer_.clearScreen(theme.backgroundColor);

    pageCount = pageCache_ ? pageCache_->pageCount() : 0;
    page = pageCache_ ? pageCache_->loadPage(static_cast<uint32_t>(currentSectionPage_)) : nullptr;
    if (page) break;

    if (cacheRecoveryAttempted || (pageCache_ && pageCache_->requiresImageRebuild())) break;
    LOG_ERR(TAG, "Failed to load page, clearing cache");
    if (pageCache_) {
      pageCache_->clear();
      pageCache_.reset();
    }
    parser_.reset();
    parserSpineIndex_ = -1;
    cacheRecoveryAttempted = true;
    ensureSectionCacheLoaded();
  }

  if (!page) {
    renderer_.drawCenteredText(core.settings.getReaderFontId(theme), 300, tr(FAILED_TO_LOAD_PAGE),
                               theme.primaryTextBlack, BOLD);
    renderer_.displayBuffer();
    needsRender_ = false;
    return;
  }

  const int fontId = core.settings.getReaderFontId(theme);

  const bool aaEnabled =
      core.settings.textAntiAliasing && renderer_.supportsGrayscale() && renderer_.fontSupportsGrayscale(fontId);
  if (cacheWaitActive_ && !openingMessageVisible_ && !aaEnabled && page->hasImages() &&
      (pagesUntilFullRefresh_ > 1 || core.settings.getPagesPerRefreshValue() == 0)) {
    // Clear the Indexing message before a differential image update.
    renderer_.displayBuffer(papyrix::hal::Display::FAST_REFRESH, core.settings.sunlightFadingFix != 0);
#ifndef EINK_DISPLAY_SINGLE_BUFFER_MODE
    renderer_.clearScreen(theme.backgroundColor);
#endif
  }

  page->warmGlyphs(renderer_, fontId);
#if PAPYRIX_TARGET_X4PRO || PAPYRIX_TARGET_X4CLASSIC || PAPYRIX_TARGET_STICKY || PAPYRIX_TARGET_MURPHY_M4
  BitmapTurnCache bitmapCache(renderer_);
#endif

  renderPageContents(core, *page, vp.marginTop, vp.marginRight, vp.marginBottom, vp.marginLeft);
  renderStatusBar(core, vp.marginRight, vp.marginBottom, vp.marginLeft);
  if (PAPYRIX_CAP_TOUCH) ui::readerTouchHints(renderer_, theme.primaryTextBlack);

  const bool imagePageWithAA = aaEnabled && page->hasImages();

  if (imagePageWithAA) {
    // Double FAST_REFRESH with selective image blanking:
    // HALF_REFRESH sets e-ink particles too firmly for the grayscale LUT to adjust.
    // Instead, blank only the image area and do two fast refreshes (~1200ms total
    // vs ~1720ms for HALF_REFRESH) with better visual quality.
    const bool turnOffScreen = core.settings.sunlightFadingFix != 0;
    int16_t imgX, imgY, imgW, imgH;
    if (page->getImageBoundingBox(imgX, imgY, imgW, imgH)) {
      // Step 1: Display page with image area blanked (text appears, image area white)
      renderer_.fillRect(imgX + vp.marginLeft, imgY + vp.marginTop, imgW, imgH, !theme.primaryTextBlack);
      if (PAPYRIX_CAP_TOUCH) ui::readerTouchHints(renderer_, theme.primaryTextBlack);
      renderer_.displayBuffer(papyrix::hal::Display::FAST_REFRESH, turnOffScreen);

      // Step 2: Re-render with images and display again (images appear clean)
      renderPageContents(core, *page, vp.marginTop, vp.marginRight, vp.marginBottom, vp.marginLeft);
      ui::readerStatusBar(renderer_, theme, vp.marginLeft, vp.marginRight, vp.marginBottom, displayedStatus_);
      if (PAPYRIX_CAP_TOUCH) ui::readerTouchHints(renderer_, theme.primaryTextBlack);
      renderer_.displayBuffer(papyrix::hal::Display::FAST_REFRESH, turnOffScreen);
    } else {
      renderer_.displayBuffer(papyrix::hal::Display::HALF_REFRESH, turnOffScreen);
    }
    // Double FAST_REFRESH handles ghosting; don't count toward full refresh cadence
  } else {
    displayWithRefresh(core);
  }

  // Grayscale text rendering (anti-aliasing)
  if (aaEnabled) {
    renderer_.clearScreen(0x00);
    renderer_.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
    page->render(renderer_, fontId, vp.marginLeft, vp.marginTop, theme.primaryTextBlack);
    ui::readerStatusBar(renderer_, theme, vp.marginLeft, vp.marginRight, vp.marginBottom, displayedStatus_);
    if (PAPYRIX_CAP_TOUCH) ui::readerTouchHints(renderer_, true);
    renderer_.copyGrayscaleLsbBuffers();

    renderer_.clearScreen(0x00);
    renderer_.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
    page->render(renderer_, fontId, vp.marginLeft, vp.marginTop, theme.primaryTextBlack);
    ui::readerStatusBar(renderer_, theme, vp.marginLeft, vp.marginRight, vp.marginBottom, displayedStatus_);
    if (PAPYRIX_CAP_TOUCH) ui::readerTouchHints(renderer_, true);
    renderer_.copyGrayscaleMsbBuffers();

    const bool turnOffScreen = core.settings.sunlightFadingFix != 0;
    renderer_.displayGrayBuffer(turnOffScreen);
    renderer_.setRenderMode(GfxRenderer::BW);

    // Re-render BW instead of restoring from backup (saves 48KB peak allocation)
    renderer_.clearScreen(theme.backgroundColor);
    renderPageContents(core, *page, vp.marginTop, vp.marginRight, vp.marginBottom, vp.marginLeft);
    ui::readerStatusBar(renderer_, theme, vp.marginLeft, vp.marginRight, vp.marginBottom, displayedStatus_);
    if (PAPYRIX_CAP_TOUCH) ui::readerTouchHints(renderer_, theme.primaryTextBlack);
    renderer_.cleanupGrayscaleWithFrameBuffer();
  }

  LOG_DBG(TAG, "Rendered page %d/%u", currentSectionPage_ + 1, pageCount);
  onPageRendered(core);
}

void ReaderState::beginCacheWait(Core& core) {
  if (cacheWaitActive_) return;
  cacheWaitActive_ = true;
  core.input.setPageButtonsBlocked(true);
  if (openingMessageVisible_) return;
  const Theme& theme = THEME_MANAGER.current();
  ui::centeredMessage(renderer_, theme, core.settings.getReaderFontId(theme), tr(INDEXING));
}

void ReaderState::endCacheWait(Core& core) {
  if (!cacheWaitActive_) return;
  core.input.setPageButtonsBlocked(false);
  cacheWaitActive_ = false;
}

bool ReaderState::ensurePageCached(Core& core, uint32_t pageNum) {
  // Caller must have stopped background task (we own pageCache_)
  if (!pageCache_) {
    return false;
  }

  // If page is already cached, we're good
  uint32_t pageCount = pageCache_->pageCount();
  bool needsExtension = pageCache_->needsExtension(pageNum);

  if (pageNum < pageCount) {
    if (needsExtension) {
      LOG_DBG(TAG, "Pre-extending cache at page %u", pageNum);
      createOrExtendCache(core);
    }
    if (!pageCache_) return false;
    if (pageNum < pageCache_->pageCount()) return true;
  }

  // Page not cached yet - need to extend
  LOG_DBG(TAG, "Extending cache for page %u", pageNum);

  while (pageCache_ && pageCache_->isPartial() && pageNum >= pageCache_->pageCount()) {
    const uint32_t previousCount = pageCache_->pageCount();
    const int requested = currentSectionPage_;
    createOrExtendCache(core, true);
    if (currentSectionPage_ != requested) pageNum = static_cast<uint32_t>(currentSectionPage_);
    if (!pageCache_ || pageCache_->pageCount() <= previousCount) break;
  }

  if (pageCache_ && !pageCache_->isPartial() && pageNum >= pageCache_->pageCount()) {
    const uint32_t completedPages = pageCache_->pageCount();
    currentSectionPage_ = completedPages > 0 ? static_cast<int>(completedPages - 1) : 0;
    return currentSectionPage_ >= 0 && static_cast<uint32_t>(currentSectionPage_) < pageCache_->pageCount();
  }

  return pageCache_ && pageNum < pageCache_->pageCount();
}

void ReaderState::loadCacheFromDisk(Core& core) {
  const Theme& theme = THEME_MANAGER.current();
  ContentType type = core.content.metadata().type;

  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  const auto config = makeRenderConfig(core, theme, vp);

  std::string cachePath;
  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) {
      LOG_ERR(TAG, "loadCacheFromDisk: no epub provider");
      return;
    }
    cachePath = epubSectionCachePath(provider->getEpub()->getCachePath(), currentSpineIndex_);
  } else if (type == ContentType::Fb2) {
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) {
      LOG_ERR(TAG, "loadCacheFromDisk: no fb2 provider");
      return;
    }
    cachePath = fb2Provider->getSectionCachePath(currentSpineIndex_);
  } else if (type == ContentType::Markdown || type == ContentType::Txt || type == ContentType::Html) {
    cachePath = contentCachePath(core.content.cacheDir(), config.fontId);
  } else {
    LOG_ERR(TAG, "loadCacheFromDisk: unsupported content type %d", static_cast<int>(type));
    return;
  }

  // Caller must have stopped background task (we own pageCache_)
  if (!pageCache_) {
    pageCache_.reset(new PageCache(cachePath));
    bool missing = false;
    if (!pageCache_->load(config, nullptr, &missing) && !missing) {
      pageCache_.reset();
    }
  }
}

void ReaderState::createOrExtendCache(Core& core, bool required) {
  beginCacheWait(core);
  const Theme& theme = THEME_MANAGER.current();
  ContentType type = core.content.metadata().type;

  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  const auto config = makeRenderConfig(core, theme, vp);

  std::string cachePath;
  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) return;
    auto epub = provider->getEpubShared();
    cachePath = epubSectionCachePath(epub->getCachePath(), currentSpineIndex_);

    // Create parser if we don't have one (or if spine changed)
    if (!parser_ || parserSpineIndex_ != currentSpineIndex_) {
      std::string imageCachePath = core.settings.showImages ? (epub->getCachePath() + "/images") : "";
      parser_.reset(new EpubChapterParser(epub, currentSpineIndex_, renderer_, config, imageCachePath));
      parserSpineIndex_ = currentSpineIndex_;
    }
  } else if (type == ContentType::Markdown) {
    cachePath = contentCachePath(core.content.cacheDir(), config.fontId);
    if (!parser_) {
      parser_.reset(new MarkdownParser(contentPath_, renderer_, config));
      parserSpineIndex_ = 0;
    }
  } else if (type == ContentType::Fb2) {
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) return;
    cachePath = fb2Provider->getSectionCachePath(currentSpineIndex_);

    if (!parser_ || parserSpineIndex_ != currentSpineIndex_) {
      parser_.reset(new Fb2Parser(*fb2Provider->getFb2(), currentSpineIndex_, renderer_, config));
      parserSpineIndex_ = currentSpineIndex_;
    }
  } else if (type == ContentType::Html) {
    cachePath = contentCachePath(core.content.cacheDir(), config.fontId);
    if (!parser_) {
      parser_.reset(new HtmlParser(contentPath_, core.content.cacheDir(), renderer_, config));
      parserSpineIndex_ = 0;
    }
  } else {
    cachePath = contentCachePath(core.content.cacheDir(), config.fontId);
    if (!parser_) {
      parser_.reset(new PlainTextParser(contentPath_, renderer_, config));
      parserSpineIndex_ = 0;
    }
  }

  createOrExtendCacheImpl(*parser_, cachePath, config, required);
}

void ReaderState::renderPageContents(Core& core, Page& page, int marginTop, int marginRight, int marginBottom,
                                     int marginLeft) {
  (void)marginRight;
  (void)marginBottom;

  const Theme& theme = THEME_MANAGER.current();
  const int fontId = core.settings.getReaderFontId(theme);
  page.render(renderer_, fontId, marginLeft, marginTop, theme.primaryTextBlack);
}

void ReaderState::renderStatusBar(Core& core, int marginRight, int marginBottom, int marginLeft) {
  const Theme& theme = THEME_MANAGER.current();
  ContentType type = core.content.metadata().type;

  // Build status bar data
  auto& data = displayedStatus_;
  data.mode = core.settings.statusBar;
  data.title = core.content.metadata().title;
  if (data.mode == Settings::StatusFilename) {
    const char* filename = strrchr(contentPath_, '/');
    data.title = filename ? filename + 1 : contentPath_;
  }

  // Resolve chapter title if in Chapter mode (cached to avoid SD I/O on every render).
  // EPUB resolution opens an .anchors file on SD, so we cache the page range over
  // which the resolved title is valid and only re-resolve when crossing a boundary.
  if (data.mode == Settings::StatusChapter && core.content.tocCount() > 0) {
    if (type == ContentType::Fb2) {
      resolveFb2Chapters(core);
    } else if (currentSpineIndex_ != cachedChapterSpine_ || currentSectionPage_ < cachedChapterStartPage_ ||
               currentSectionPage_ >= cachedChapterEndPage_) {
      cachedChapterTitle_[0] = '\0';
      int rangeStart = INT_MIN;
      int rangeEnd = INT_MAX;
      int tocIndex = findCurrentTocEntry(core, &rangeStart, &rangeEnd);
      if (tocIndex >= 0 && !cachedChapterTitle_[0]) {
        auto result = core.content.getTocEntry(tocIndex);
        if (result.ok()) {
          strncpy(cachedChapterTitle_, result.value.title, sizeof(cachedChapterTitle_) - 1);
          cachedChapterTitle_[sizeof(cachedChapterTitle_) - 1] = '\0';
        }
      }
      cachedChapterSpine_ = currentSpineIndex_;
      cachedChapterStartPage_ = rangeStart;
      cachedChapterEndPage_ = rangeEnd;
    }
    if (cachedChapterTitle_[0] != '\0') {
      data.title = cachedChapterTitle_;
    }
  }

  const auto batteryStatus = core.battery.readStatus();
  data.batteryPercent = batteryStatus.percentageKnown ? static_cast<int>(batteryStatus.percentage) : -1;

  // Resolve whole-book page information from the current cache snapshot.
  const GlobalPageMetrics metrics = resolveGlobalPageMetrics(core);
  updateReadingProgress(metrics);
  data.currentPage = metrics.currentPage;
  data.totalPages = metrics.totalPages;
  data.isPartial = data.totalPages <= 0 || !metrics.totalIsExact;

  ui::readerStatusBar(renderer_, theme, marginLeft, marginRight, marginBottom, data);
}

void ReaderState::renderXtcPage(Core& core) {
  auto* provider = core.content.asXtc();
  if (!provider) {
    return;
  }

  const Theme& theme = THEME_MANAGER.current();

  auto result = xtcRenderer_.render(
      provider->getParser(), currentPage_,
      [this, &core](XtcPageRenderer::RefreshRequest request) {
        if (request == XtcPageRenderer::RefreshRequest::GrayscaleBase) {
          displayGrayscaleBase(core);
        } else {
          displayWithRefresh(core);
        }
      },
      PAPYRIX_CAP_TOUCH ? ui::readerTouchHints : nullptr);

  switch (result) {
    case XtcPageRenderer::RenderResult::Success: {
      updateReadingProgress(resolveGlobalPageMetrics(core));
      onPageRendered(core);
      break;
    }
    case XtcPageRenderer::RenderResult::EndOfBook:
      ui::centeredMessage(renderer_, theme, theme.uiFontId, tr(END_OF_BOOK));
      break;
    case XtcPageRenderer::RenderResult::InvalidDimensions:
      ui::centeredMessage(renderer_, theme, theme.uiFontId, tr(INVALID_FILE));
      break;
    case XtcPageRenderer::RenderResult::AllocationFailed:
      ui::centeredMessage(renderer_, theme, theme.uiFontId, tr(MEMORY_ERROR));
      break;
    case XtcPageRenderer::RenderResult::PageLoadFailed:
      ui::centeredMessage(renderer_, theme, theme.uiFontId, tr(PAGE_LOAD_ERROR));
      break;
  }
}

void ReaderState::displayGrayscaleBase(const Core& core) {
  renderer_.displayBuffer(papyrix::hal::Display::HALF_REFRESH, core.settings.sunlightFadingFix != 0);
}

void ReaderState::displayWithRefresh(Core& core) {
  const bool turnOffScreen = core.settings.sunlightFadingFix != 0;
  const int pagesPerRefreshValue = core.settings.getPagesPerRefreshValue();
  if (pagesPerRefreshValue == 0) {
    renderer_.displayBuffer(papyrix::hal::Display::FAST_REFRESH, turnOffScreen);
  } else if (pagesUntilFullRefresh_ <= 1) {
    renderer_.displayBuffer(papyrix::hal::Display::HALF_REFRESH, turnOffScreen);
    pagesUntilFullRefresh_ = pagesPerRefreshValue;
  } else {
    renderer_.displayBuffer(papyrix::hal::Display::FAST_REFRESH, turnOffScreen);
    pagesUntilFullRefresh_--;
  }
}

ReaderState::Viewport ReaderState::getReaderViewport(bool showStatusBar) const {
  Viewport vp{};
  renderer_.getOrientedViewableTRBL(&vp.marginTop, &vp.marginRight, &vp.marginBottom, &vp.marginLeft);
  vp.marginLeft += horizontalPadding;
  vp.marginRight += horizontalPadding;
  if (showStatusBar) {
    vp.marginBottom += statusBarMargin;
  }
  vp.width = renderer_.getScreenWidth() - vp.marginLeft - vp.marginRight;
  vp.height = renderer_.getScreenHeight() - vp.marginTop - vp.marginBottom;
  return vp;
}

RenderConfig ReaderState::makeRenderConfig(Core& core, const Theme& theme, const Viewport& viewport) const {
  RenderConfig config = core.settings.getRenderConfig(theme, viewport.width, viewport.height);
  config.sourceFingerprint = sourceFingerprint_;
  return config;
}

bool ReaderState::renderCoverPage(Core& core, bool present) {
  const std::string coverPath = present ? core.content.generateCover(true) : core.content.getCoverPath();
  if (coverPath.empty()) {
    LOG_DBG(TAG, "No cover available, skipping cover page");
    return false;
  }

  LOG_DBG(TAG, "Rendering cover page from: %s", coverPath.c_str());
  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  int pagesUntilRefresh = pagesUntilFullRefresh_;
  const bool turnOffScreen = core.settings.sunlightFadingFix != 0;

  bool rendered =
      CoverHelpers::renderCoverFromBmp(renderer_, coverPath, vp.marginTop, vp.marginRight, vp.marginBottom,
                                       vp.marginLeft, pagesUntilRefresh, core.settings.getPagesPerRefreshValue(),
                                       turnOffScreen, PAPYRIX_CAP_TOUCH ? ui::readerTouchHints : nullptr, present);

  if (present) forceDoubleRefresh_ = true;
  return rendered;
}

void ReaderState::startBackgroundCaching(Core& core) {
  const auto type = core.content.metadata().type;
  if (type == ContentType::Xtc && thumbnailDone_ && coverDone_) return;
  if (type == ContentType::Epub || type == ContentType::Fb2) {
    if (currentSpineIndex_ < 0) return;
    if (type == ContentType::Epub) {
      const auto* provider = core.content.asEpub();
      if (!provider || !provider->getEpub() ||
          currentSpineIndex_ >= static_cast<int>(provider->getEpub()->getSpineItemsCount()))
        return;
    } else {
      const auto* provider = core.content.asFb2();
      if (!provider || currentSpineIndex_ >= static_cast<int>(provider->getSectionCount())) return;
    }
  }

  if (!stopBackgroundCaching()) return;

  LOG_INF(TAG, "Starting background page cache task");
  coreForCacheTask_ = &core;

  // Snapshot state for the background task
  const int sectionPage = currentSectionPage_;
  const int targetSpine = sectionPage == -1 ? textStartIndex_ : currentSpineIndex_;
  const bool deferImageRetry = !initialImageRetryPending_ && hasRenderedPage_ && lastRenderedSectionPage_ >= 0 &&
                               lastRenderedSpineIndex_ == targetSpine;
  if (hasRenderedPage_ && lastRenderedSectionPage_ >= 0 && lastRenderedSpineIndex_ == targetSpine) {
    initialImageRetryPending_ = false;
  }

  const bool started = cacheTask_.start(
      "PageCache", kCacheTaskStackSize,
      [this, sectionPage, targetSpine, deferImageRetry]() {
        const Theme& theme = THEME_MANAGER.current();
        LOG_INF(TAG, "Background cache task started");

        if (cacheTask_.shouldStop()) {
          LOG_DBG(TAG, "Background cache task aborted (stop requested)");
          return;
        }

        Core* corePtr = coreForCacheTask_;
        if (!corePtr) {
          LOG_ERR(TAG, "Background cache task aborted (no core)");
          return;
        }

        Core& coreRef = *corePtr;
        hal::Cpu::PerformanceLock performanceLock(coreRef.cpu);
        ContentType type = coreRef.content.metadata().type;

        // Build a missing cache or extend the loaded partial cache.
        // XTC pages are pre-rendered and only need the cover stage below.
        if (!cacheTask_.shouldStop() && type != ContentType::Xtc) {
          const auto vp = getReaderViewport(coreRef.settings.statusBar != 0);
          const auto config = makeRenderConfig(coreRef, theme, vp);
          std::string cachePath;

          if (type == ContentType::Epub) {
            auto* provider = coreRef.content.asEpub();
            if (provider && provider->getEpub() && !cacheTask_.shouldStop()) {
              const auto* epub = provider->getEpub();
              std::string imageCachePath = coreRef.settings.showImages ? (epub->getCachePath() + "/images") : "";
              cachePath = epubSectionCachePath(epub->getCachePath(), targetSpine);

              if (!parser_ || parserSpineIndex_ != targetSpine) {
                parser_.reset(
                    new EpubChapterParser(provider->getEpubShared(), targetSpine, renderer_, config, imageCachePath));
                parserSpineIndex_ = targetSpine;
              }
            }
          } else if (type == ContentType::Markdown && !cacheTask_.shouldStop()) {
            cachePath = contentCachePath(coreRef.content.cacheDir(), config.fontId);
            if (!parser_) {
              parser_.reset(new MarkdownParser(contentPath_, renderer_, config));
              parserSpineIndex_ = 0;
            }
          } else if (type == ContentType::Fb2 && !cacheTask_.shouldStop()) {
            auto* fb2Provider = coreRef.content.asFb2();
            if (fb2Provider && fb2Provider->getFb2()) {
              cachePath = fb2Provider->getSectionCachePath(targetSpine);
              if (!parser_ || parserSpineIndex_ != targetSpine) {
                parser_.reset(new Fb2Parser(*fb2Provider->getFb2(), targetSpine, renderer_, config));
                parserSpineIndex_ = targetSpine;
              }
            }
          } else if (type == ContentType::Html && !cacheTask_.shouldStop()) {
            cachePath = contentCachePath(coreRef.content.cacheDir(), config.fontId);
            if (!parser_) {
              parser_.reset(new HtmlParser(contentPath_, coreRef.content.cacheDir(), renderer_, config));
              parserSpineIndex_ = 0;
            }
          } else if (type == ContentType::Txt && !cacheTask_.shouldStop()) {
            cachePath = contentCachePath(coreRef.content.cacheDir(), config.fontId);
            if (!parser_) {
              parser_.reset(new PlainTextParser(contentPath_, renderer_, config));
              parserSpineIndex_ = 0;
            }
          }

          if (parser_ && !cachePath.empty() && !cacheTask_.shouldStop()) {
            const uint32_t cachePage = sectionPage > 0 ? static_cast<uint32_t>(sectionPage) : 0;
            backgroundCacheImpl(*parser_, cachePath, config, cachePage, deferImageRetry);
          }
        }

        const auto shouldAbort = cacheTask_.getAbortCallback();
        if (!coverDone_ && !shouldAbort()) {
          coreRef.content.generateCover(true, shouldAbort);
          if (shouldAbort()) return;
          coverDone_ = true;
        }

        if (!thumbnailDone_ && !shouldAbort()) {
          const auto result = coreRef.content.generateThumbnail(shouldAbort);
          if (result == home_thumbnail::Result::Cancelled) return;
          thumbnailDone_ = true;
        }

        if (!cacheTask_.shouldStop()) {
          LOG_INF(TAG, "Background cache task completed");
        } else {
          LOG_DBG(TAG, "Background cache task stopped");
        }
      },
      0);  // priority 0 (idle)
  if (!started) {
    LOG_ERR(TAG, "Failed to start background page cache task");
    coreForCacheTask_ = nullptr;
    initialImageRetryPending_ = false;
  }
}

bool ReaderState::stopBackgroundCaching(const bool waitForever) {
  const auto state = cacheTask_.getState();
  if (state == BackgroundTask::State::IDLE || state == BackgroundTask::State::ERROR) return true;

  // BackgroundTask::stop() uses event-based waiting (no polling)
  // and NEVER force-deletes the task.
  const uint32_t timeoutMs = waitForever ? 0 : kCacheTaskStopTimeoutMs;
  if (!cacheTask_.stop(timeoutMs)) {
    LOG_ERR(TAG, "Cache task did not stop within timeout");
    LOG_ERR(TAG, "Task may be blocked on SD card I/O; ownership not transferred");
    return false;
  }

  return true;
}

// ============================================================================
// Full Book Pre-Processing
// ============================================================================

bool ReaderState::isFullyIndexed(Core& core) {
  const ContentType type = core.content.metadata().type;
  const Theme& theme = THEME_MANAGER.current();
  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  const auto config = makeRenderConfig(core, theme, vp);

  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) return true;
    const int spineCount = provider->getEpub()->getSpineItemsCount();

    const std::string sectionsDir = provider->getEpub()->getCachePath() + "/sections";
    std::vector<SectionPageMetric> entries;
    return readMetricsIndexFile(sectionsDir, config, spineCount, entries) &&
           std::all_of(entries.begin(), entries.end(), [](const SectionPageMetric& e) { return e.exact; });
  }

  if (type == ContentType::Fb2) {
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) return true;
    const int sectionCount = fb2Provider->getSectionCount();

    const std::string sectionsDir = fb2Provider->getFb2()->getCachePath();
    std::vector<SectionPageMetric> entries;
    return readMetricsIndexFile(sectionsDir, config, sectionCount, entries) &&
           std::all_of(entries.begin(), entries.end(), [](const SectionPageMetric& e) { return e.exact; });
  }

  return false;
}

void ReaderState::startFullBookIndexing(Core& core) {
  const ContentType type = core.content.metadata().type;
  const Theme& theme = THEME_MANAGER.current();
  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  const auto config = makeRenderConfig(core, theme, vp);
  // Retained counts let a completed run publish metrics without a rescan.
  // The array stays empty when the heap cannot hold it as one block; the
  // completion path then falls back to the existing scan.
  auto allocateIndexingMetrics = [this]() {
    globalSectionPageMetrics_.clear();
    globalSectionPageMetricsInitialized_ = false;
    if (indexingTotalSpines_ <= 0) return;
    const size_t bytes = sizeof(SectionPageMetric) * static_cast<size_t>(indexingTotalSpines_);
    if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < bytes) return;
    globalSectionPageMetrics_.assign(static_cast<size_t>(indexingTotalSpines_), SectionPageMetric{});
  };

  indexingInProgress_ = true;
  indexingSpine_ = 0;

  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    indexingTotalSpines_ = (provider && provider->getEpub()) ? provider->getEpub()->getSpineItemsCount() : 0;
    bool skippedViaIndex = false;
    if (provider && provider->getEpub() && indexingTotalSpines_ > 0) {
      const std::string sectionsDir = provider->getEpub()->getCachePath() + "/sections";
      if (loadMetricsIndex(sectionsDir, config, indexingTotalSpines_)) {
        while (indexingSpine_ < indexingTotalSpines_ &&
               globalSectionPageMetrics_[static_cast<size_t>(indexingSpine_)].exact) {
          indexingSpine_++;
        }
        for (int i = indexingSpine_; i < indexingTotalSpines_; ++i) {
          globalSectionPageMetrics_[static_cast<size_t>(i)].exact = false;
        }
        skippedViaIndex = true;
      }
    }
    if (!skippedViaIndex) allocateIndexingMetrics();
  } else if (type == ContentType::Fb2) {
    auto* fb2Provider = core.content.asFb2();
    indexingTotalSpines_ = (fb2Provider && fb2Provider->getFb2()) ? fb2Provider->getSectionCount() : 0;
    bool skippedViaIndex = false;
    if (fb2Provider && fb2Provider->getFb2() && indexingTotalSpines_ > 0) {
      const std::string sectionsDir = fb2Provider->getFb2()->getCachePath();
      if (loadMetricsIndex(sectionsDir, config, indexingTotalSpines_)) {
        while (indexingSpine_ < indexingTotalSpines_ &&
               globalSectionPageMetrics_[static_cast<size_t>(indexingSpine_)].exact) {
          indexingSpine_++;
        }
        for (int i = indexingSpine_; i < indexingTotalSpines_; ++i) {
          globalSectionPageMetrics_[static_cast<size_t>(i)].exact = false;
        }
        skippedViaIndex = true;
      }
    }
    if (!skippedViaIndex) allocateIndexingMetrics();
  } else {
    indexingTotalSpines_ = 1;
  }

  indexingLastRenderMs_ = 0;
  needsRender_ = true;
  LOG_INF(TAG, "Starting full book indexing: %d/%d spines", indexingSpine_, indexingTotalSpines_);
}

static constexpr uint16_t kIndexingChunk = 50;

void ReaderState::processIndexingChunk(Core& core) {
  core.input.resetIdleTimer();
  core.cpu.unthrottle();

  const ContentType type = core.content.metadata().type;
  const Theme& theme = THEME_MANAGER.current();
  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  const auto config = makeRenderConfig(core, theme, vp);

  auto noteCurrentExact = [this](uint32_t pages) {
    if (indexingCache_ && indexingCache_->requiresImageRebuild()) return;
    if (indexingSpine_ < 0 || indexingSpine_ >= static_cast<int>(globalSectionPageMetrics_.size())) return;
    page_metrics::applyCache(globalSectionPageMetrics_[static_cast<size_t>(indexingSpine_)], pages, false);
  };
  // Publish only when this run verified every section. A skipped, failed, or
  // deferred section keeps the old behaviour: drop the index and let the
  // first page rebuild it from the caches on disk.
  auto publishIndexingMetrics = [this, &core, type, &config]() {
    const bool complete = (type == ContentType::Epub || type == ContentType::Fb2) && indexingTotalSpines_ > 0 &&
                          globalSectionPageMetrics_.size() == static_cast<size_t>(indexingTotalSpines_) &&
                          std::all_of(globalSectionPageMetrics_.begin(), globalSectionPageMetrics_.end(),
                                      [](const SectionPageMetric& metric) { return metric.exact; });
    if (!complete) {
      deleteMetricsIndex(core);
      invalidateGlobalPageMetrics();
      return;
    }
    globalSectionPageMetricsInitialized_ = true;
    std::string sectionsDir;
    if (type == ContentType::Epub) {
      sectionsDir = std::string(core.content.cacheDir()) + "/sections";
    } else {
      auto* fb2Provider = core.content.asFb2();
      if (!fb2Provider || !fb2Provider->getFb2()) return;
      sectionsDir = fb2Provider->getFb2()->getCachePath();
    }
    if (!saveMetricsIndex(sectionsDir, config)) {
      deleteMetricsIndex(core);
      LOG_WRN(TAG, "Indexing: metrics save failed; the next open will rebuild metrics");
    }
  };

  uint32_t lastInputPoll = millis() - 20;
  auto shouldAbort = [this, &core, &lastInputPoll]() -> bool {
    if (indexingCancelled_) return true;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < 4 * 1024) return true;
    const uint32_t now = millis();
    if (now - lastInputPoll >= 20) {
      lastInputPoll = now;
      inputManager.update();
      core.input.poll();
    }
    Event ae;
    while (core.events.pop(ae)) {
      if (ae.type == EventType::ButtonPress && ae.button == Button::Back) {
        indexingCancelled_ = true;
        return true;
      }
    }
    return false;
  };

  auto stopIndexing = [this, &theme]() {
    indexingInProgress_ = false;
    indexingFailed_ = true;
    indexingCache_.reset();
    indexingParser_.reset();
    renderer_.clearWidthCache();
    renderer_.clearScreen(theme.backgroundColor);
    renderer_.displayBuffer(papyrix::hal::Display::HALF_REFRESH);
    LOG_WRN(TAG, "Full book indexing failed, falling back to page-by-page caching");
  };
  auto stopIfAborted = [this, &shouldAbort, &stopIndexing]() {
    if (!shouldAbort()) return false;
    if (indexingCancelled_) {
      indexingInProgress_ = false;
      indexingCache_.reset();
      indexingParser_.reset();
    } else {
      stopIndexing();
    }
    needsRender_ = true;
    return true;
  };
  auto skipCurrentSpine = [this]() {
    if (indexingSpine_ >= 0 && indexingSpine_ < static_cast<int>(globalSectionPageMetrics_.size())) {
      auto& metric = globalSectionPageMetrics_[static_cast<size_t>(indexingSpine_)];
      metric.exact = false;
      if (indexingCache_) metric.pages = indexingCache_->pageCount();
    }
    indexingCache_.reset();
    indexingParser_.reset();
    renderer_.clearWidthCache();
    indexingSpine_++;
  };

  if (indexingSpine_ >= indexingTotalSpines_) {
    indexingInProgress_ = false;
    indexingCache_.reset();
    indexingParser_.reset();
    LOG_INF(TAG, "Full book indexing complete");
    publishIndexingMetrics();
    startBackgroundCaching(core);
    renderer_.clearScreen(theme.backgroundColor);
    renderer_.displayBuffer(papyrix::hal::Display::HALF_REFRESH);
    needsRender_ = true;
    return;
  }

  // --- EXTEND PATH: continue caching current spine ---
  if (indexingCache_) {
    size_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    const bool hotExtend = indexingParser_->canResume();
    const size_t minFreeHeap = hotExtend ? kHotMinFreeHeap : kColdMinFreeHeap;
    const size_t minLargestBlock = hotExtend ? kHotMinLargestBlock : kColdMinLargestBlock;
    if (freeHeap < minFreeHeap || largestBlock < minLargestBlock) {
      LOG_WRN(TAG, "Indexing: heap too low for partial spine %d (free=%zu largest=%zu), skipping", indexingSpine_,
              freeHeap, largestBlock);
      skipCurrentSpine();
      needsRender_ = true;
      return;
    }

    if (!indexingCache_->extend(*indexingParser_, kIndexingChunk, shouldAbort, false)) {
      if (indexingCancelled_) {
        indexingInProgress_ = false;
        indexingCache_.reset();
        indexingParser_.reset();
        LOG_INF(TAG, "Indexing cancelled by user at spine %d", indexingSpine_);
      } else {
        LOG_WRN(TAG, "Indexing: extend failed for partial spine %d, skipping", indexingSpine_);
        skipCurrentSpine();
      }
      needsRender_ = true;
      return;
    }

    if (!indexingCache_->isPartial()) {
      if (type == ContentType::Epub || type == ContentType::Fb2) {
        saveAnchorMap(*indexingParser_, *indexingCache_, shouldAbort);
        if (stopIfAborted()) return;
      }
      LOG_DBG(TAG, "Indexing: spine %d complete (%d pages)", indexingSpine_, indexingCache_->pageCount());
      noteCurrentExact(indexingCache_->pageCount());
      indexingCache_.reset();
      indexingParser_.reset();
      renderer_.clearWidthCache();
      indexingSpine_++;
    }

    if (!suppressRender_) {
      needsRender_ = true;
    }
    return;
  }

  // --- CREATE PATH: start a new spine ---

  // Skip already-complete spines
  bool loadExistingCache = true;
  while (indexingSpine_ < indexingTotalSpines_) {
    std::string probePath;
    if (type == ContentType::Epub) {
      auto* provider = core.content.asEpub();
      if (provider && provider->getEpub())
        probePath = epubSectionCachePath(provider->getEpub()->getCachePath(), indexingSpine_);
    } else if (type == ContentType::Fb2) {
      const auto* fb2 = core.content.asFb2();
      if (fb2) probePath = fb2->getSectionCachePath(indexingSpine_);
    } else if (type == ContentType::Txt || type == ContentType::Html || type == ContentType::Markdown) {
      probePath = contentCachePath(core.content.cacheDir(), config.fontId);
    }
    if (probePath.empty()) break;
    const auto probe = PageCache::probe(probePath, config, shouldAbort);
    if (stopIfAborted()) return;
    if (!probe.valid || probe.partial || probe.imageRetry) {
      loadExistingCache = probe.valid || probe.lookupFailed;
      break;
    }
    noteCurrentExact(probe.pageCount);
    indexingSpine_++;
  }

  if (indexingSpine_ >= indexingTotalSpines_) {
    indexingInProgress_ = false;
    indexingCache_.reset();
    indexingParser_.reset();
    LOG_INF(TAG, "Full book indexing complete");
    publishIndexingMetrics();
    startBackgroundCaching(core);
    needsRender_ = true;
    return;
  }

  // Heap gate before allocating parser + cache
  size_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_8BIT);
  size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (freeHeap < kColdMinFreeHeap || largestBlock < kColdMinLargestBlock) {
    LOG_ERR(TAG, "Indexing: heap too low for spine %d (free=%zu largest=%zu)", indexingSpine_, freeHeap, largestBlock);
    stopIndexing();
    needsRender_ = true;
    return;
  }

  std::string cachePath;

  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) {
      stopIndexing();
      needsRender_ = true;
      return;
    }
    const auto* epub = provider->getEpub();
    cachePath = epubSectionCachePath(epub->getCachePath(), indexingSpine_);
    std::string imageCachePath = core.settings.showImages ? (epub->getCachePath() + "/images") : "";
    auto* p = new (std::nothrow)
        EpubChapterParser(provider->getEpubShared(), indexingSpine_, renderer_, config, imageCachePath);
    if (!p) {
      LOG_ERR(TAG, "Indexing: alloc failed for parser at spine %d", indexingSpine_);
      stopIndexing();
      needsRender_ = true;
      return;
    }
    indexingParser_.reset(p);
  } else if (type == ContentType::Fb2) {
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) {
      stopIndexing();
      needsRender_ = true;
      return;
    }
    cachePath = fb2Provider->getSectionCachePath(indexingSpine_);
    auto* p = new (std::nothrow) Fb2Parser(*fb2Provider->getFb2(), indexingSpine_, renderer_, config);
    if (!p) {
      LOG_ERR(TAG, "Indexing: alloc failed for parser at spine %d", indexingSpine_);
      stopIndexing();
      needsRender_ = true;
      return;
    }
    indexingParser_.reset(p);
  } else if (type == ContentType::Markdown) {
    cachePath = contentCachePath(core.content.cacheDir(), config.fontId);
    auto* p = new (std::nothrow) MarkdownParser(contentPath_, renderer_, config);
    if (!p) {
      LOG_ERR(TAG, "Indexing: alloc failed for parser at spine %d", indexingSpine_);
      stopIndexing();
      needsRender_ = true;
      return;
    }
    indexingParser_.reset(p);
  } else if (type == ContentType::Html) {
    cachePath = contentCachePath(core.content.cacheDir(), config.fontId);
    auto* p = new (std::nothrow) HtmlParser(contentPath_, core.content.cacheDir(), renderer_, config);
    if (!p) {
      LOG_ERR(TAG, "Indexing: alloc failed for parser at spine %d", indexingSpine_);
      stopIndexing();
      needsRender_ = true;
      return;
    }
    indexingParser_.reset(p);
  } else {
    cachePath = contentCachePath(core.content.cacheDir(), config.fontId);
    auto* p = new (std::nothrow) PlainTextParser(contentPath_, renderer_, config);
    if (!p) {
      LOG_ERR(TAG, "Indexing: alloc failed for parser at spine %d", indexingSpine_);
      stopIndexing();
      needsRender_ = true;
      return;
    }
    indexingParser_.reset(p);
  }

  auto* c = new (std::nothrow) PageCache(cachePath);
  if (!c) {
    LOG_ERR(TAG, "Indexing: alloc failed for cache at spine %d", indexingSpine_);
    stopIndexing();
    needsRender_ = true;
    return;
  }
  indexingCache_.reset(c);

  const bool cacheLoaded = loadExistingCache && indexingCache_->load(config, shouldAbort);
  if (stopIfAborted()) return;
  if (loadExistingCache && !cacheLoaded) {
    skipCurrentSpine();
    needsRender_ = true;
    return;
  }
  const bool retryImages = cacheLoaded && indexingCache_->requiresImageRebuild();
  const auto cacheAction = page_cache::fullIndexCacheAction(cacheLoaded && !retryImages, indexingCache_->isPartial());
  if (cacheAction == page_cache::FullIndexCacheAction::Skip) {
    noteCurrentExact(indexingCache_->pageCount());
    indexingCache_.reset();
    indexingParser_.reset();
    indexingSpine_++;
    needsRender_ = true;
    return;
  }
  if (cacheAction == page_cache::FullIndexCacheAction::Extend) {
    if (!page_cache::proactiveExtensionAllowed(indexingParser_->canResume(), indexingCache_->pageCount())) {
      LOG_INF(TAG, "Indexing: deferring cold extend for partial spine %d at %u pages", indexingSpine_,
              indexingCache_->pageCount());
      skipCurrentSpine();
    }
    needsRender_ = true;
    return;
  }

  uint16_t maxPages = kIndexingChunk;
  size_t indexingItemBytes = 0;

  if (type == ContentType::Fb2) {
    const auto* fb2Provider = core.content.asFb2();
    if (fb2Provider && fb2Provider->getFb2()) {
      indexingItemBytes = fb2Provider->getFb2()->sectionBytes(indexingSpine_);
      if (!config.showImages && page_metrics::estimatePagesForBytes(indexingItemBytes) < 30) maxPages = 0;
    }
  }

  if (indexingItemBytes > 0 && indexingSpine_ >= 0 &&
      indexingSpine_ < static_cast<int>(globalSectionPageMetrics_.size())) {
    globalSectionPageMetrics_[static_cast<size_t>(indexingSpine_)].byteSize = static_cast<uint32_t>(indexingItemBytes);
  }
  // A retry must reach the failed image before it replaces the committed layout.
  if (retryImages) maxPages = 0;
  indexingParser_->reset();
  if (!indexingCache_->create(*indexingParser_, config, maxPages, 0, shouldAbort, retryImages)) {
    if (indexingCancelled_) {
      indexingInProgress_ = false;
      indexingCache_.reset();
      indexingParser_.reset();
      LOG_INF(TAG, "Indexing cancelled by user at spine %d", indexingSpine_);
    } else if (retryImages) {
      skipCurrentSpine();
    } else {
      stopIndexing();
    }
    needsRender_ = true;
    return;
  }

  if (!indexingCache_->isPartial()) {
    if (type == ContentType::Epub || type == ContentType::Fb2) {
      saveAnchorMap(*indexingParser_, *indexingCache_, shouldAbort);
      if (stopIfAborted()) return;
    }
    LOG_DBG(TAG, "Indexing: spine %d complete (%d pages)", indexingSpine_, indexingCache_->pageCount());
    noteCurrentExact(indexingCache_->pageCount());
    indexingCache_.reset();
    indexingParser_.reset();
    renderer_.clearWidthCache();
    indexingSpine_++;
  }

  if (!suppressRender_) {
    needsRender_ = true;
  }
}

void ReaderState::renderIndexingScreen(Core& core) {
  const Theme& theme = THEME_MANAGER.current();
  const int fontId = core.settings.getReaderFontId(theme);
  const int screenHeight = renderer_.getScreenHeight();
  const int centerY = screenHeight / 2;

  renderer_.clearScreen(theme.backgroundColor);
  renderer_.drawCenteredText(fontId, centerY - 40, tr(INDEXING), theme.primaryTextBlack, BOLD);

  if (indexingTotalSpines_ > 0) {
    ui::progress(renderer_, theme, centerY + 10, indexingSpine_, indexingTotalSpines_);
  }

  ui::buttonBar(renderer_, theme, ui::ButtonBar(tr(BACK), "", "", ""));
  renderer_.displayBuffer(papyrix::hal::Display::FAST_REFRESH, false);
}

// ============================================================================
// TOC Overlay Mode
// ============================================================================

void ReaderState::enterTocMode(Core& core) {
  if (core.content.tocCount() == 0) {
    return;
  }

  // Stop background task before TOC overlay — cache/cover SD I/O and e-ink
  // display updates share the same SPI bus.
  if (!stopBackgroundCaching()) return;
  refreshReadingProgress(core);

  if (core.content.metadata().type == ContentType::Fb2) {
    if (!resolveFb2Chapters(core)) return;
    const uint16_t current = tocView_.currentChapter;
    tocView_.selected = current < tocView_.chapterCount ? current : 0;
    tocView_.scrollOffset = tocView_.selected;
  } else {
    tocView_.clear();
    tocView_.currentChapter = UINT16_MAX;
    if (core.content.metadata().type != ContentType::Epub) populateTocView(core);
    const int currentIdx = findCurrentTocEntry(core, nullptr, nullptr, &tocView_);
    if (currentIdx >= 0 && currentIdx < tocView_.chapterCount)
      tocView_.setCurrentChapter(static_cast<uint16_t>(currentIdx));
  }

  tocView_.buttons = ui::ButtonBar(tr(BACK), tr(GO), "<<", ">>");
  tocMode_ = true;
  needsRender_ = true;
  LOG_DBG(TAG, "Entered TOC mode");
}

void ReaderState::exitTocMode() {
  tocMode_ = false;
  needsRender_ = true;
  LOG_DBG(TAG, "Exited TOC mode");
}

void ReaderState::handleTocInput(Core& core, const Event& e) {
  if (e.type == EventType::Tap) {
    const int visibleCount = tocVisibleCount();
    const ui::TocHit hit =
        ui::tocHitTest({e.touch.x, e.touch.y}, renderer_.getScreenWidth(), renderer_.getScreenHeight(),
                       THEME_MANAGER.current().itemHeight + THEME_MANAGER.current().itemSpacing, tocView_.scrollOffset,
                       visibleCount, tocView_.chapterCount, core.settings.frontButtonLayout == Settings::FrontLRBC);
    if (hit.type == ui::TocHit::Type::Item) {
      tocView_.selected = static_cast<uint16_t>(hit.index);
      jumpToTocEntry(core, hit.index);
      exitTocMode();
      overlayTapGuard_.closedAt(millis());
    } else if (hit.type == ui::TocHit::Type::Go && tocView_.chapterCount > 0) {
      jumpToTocEntry(core, tocView_.selected);
      exitTocMode();
      overlayTapGuard_.closedAt(millis());
    } else if (hit.type == ui::TocHit::Type::Back) {
      exitTocMode();
      overlayTapGuard_.closedAt(millis());
    } else if (hit.type == ui::TocHit::Type::PageUp) {
      tocView_.movePageUp(visibleCount);
      needsRender_ = true;
    } else if (hit.type == ui::TocHit::Type::PageDown) {
      tocView_.movePageDown(visibleCount);
      needsRender_ = true;
    }
    return;
  }
  const ReaderButtonConfig buttonConfig{core.settings.shortPwrBtn == Settings::PowerPageTurn,
                                        core.settings.shortPwrBtn == Settings::PowerBookmark,
                                        core.settings.getPowerButtonDuration()};
  uint32_t powerPressStartedMs = readerButtons_.powerPressStartedMs();
  const TocInputAction action = tocInput_.processEvent(e, millis(), buttonConfig, powerPressStartedMs);
  readerButtons_.setPowerPressStartedMs(powerPressStartedMs);

  switch (action) {
    case TocInputAction::MoveUp:
      tocView_.moveUp();
      needsRender_ = true;
      break;

    case TocInputAction::MoveDown:
      tocView_.moveDown();
      needsRender_ = true;
      break;

    case TocInputAction::PageUp:
      tocView_.movePageUp(tocVisibleCount());
      needsRender_ = true;
      break;

    case TocInputAction::PageDown:
      tocView_.movePageDown(tocVisibleCount());
      needsRender_ = true;
      break;

    case TocInputAction::Select:
      jumpToTocEntry(core, tocView_.selected);
      exitTocMode();
      break;

    case TocInputAction::Exit:
      exitTocMode();
      break;

    case TocInputAction::None:
      break;
  }
}

bool ReaderState::resolveFb2Chapters(Core& core) {
  if (cachedChapterSpine_ == currentSpineIndex_ && tocView_.chapterCount) return true;
  cachedChapterTitle_[0] = '\0';
  tocView_.currentChapter = UINT16_MAX;
  if (tocView_.chapterCount == core.content.tocCount()) {
    for (uint16_t i = 0; i < tocView_.chapterCount; ++i) {
      if (tocView_.chapters[i].pageNum <= currentSpineIndex_) tocView_.currentChapter = i;
    }
    if (tocView_.currentChapter != UINT16_MAX) {
      utf8SafeCopy(cachedChapterTitle_, sizeof(cachedChapterTitle_), tocView_.chapters[tocView_.currentChapter].title);
    }
  } else {
    auto* provider = core.content.asFb2();
    auto* book = provider ? provider->getFb2() : nullptr;
    tocView_.clear();
    uint16_t index = 0;
    if (!book || !book->readToc([&](const char* title, uint16_t section) {
          tocView_.addChapter(title, section);
          if (section <= currentSpineIndex_) {
            tocView_.currentChapter = index;
            utf8SafeCopy(cachedChapterTitle_, sizeof(cachedChapterTitle_), title);
          }
          ++index;
        })) {
      tocView_.clear();
      cachedChapterTitle_[0] = '\0';
      return false;
    }
  }
  cachedChapterSpine_ = currentSpineIndex_;
  return true;
}

void ReaderState::populateTocView(Core& core) {
  const uint16_t count = core.content.tocCount();
  for (uint16_t i = 0; i < count && i < ui::ChapterListView::MAX_CHAPTERS; i++) {
    auto result = core.content.getTocEntry(i);
    if (result.ok()) {
      const TocEntry& entry = result.value;
      tocView_.addChapter(entry.title, static_cast<uint16_t>(entry.pageIndex), entry.depth);
    }
  }
}

int ReaderState::findCurrentTocEntry(Core& core, int* outRangeStart, int* outRangeEnd, ui::ChapterListView* view) {
  ContentType type = core.content.metadata().type;

  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) return -1;
    auto epub = provider->getEpubShared();

    int bestMatch = -1;
    int bestMatchPage = -1;
    int nextEntryPage = INT_MAX;  // smallest entryPage > currentSectionPage_ in this spine
    bool hasUnresolvedAnchor = false;

    std::vector<std::pair<std::string, uint32_t>> anchors;
    bool anchorsLoaded = false;
    int next = 0;
    auto visit = [&](const BookMetadataCache::TocEntry& tocItem) {
      const int i = next++;
      if (view) {
        view->addChapter(tocItem.title.c_str(), tocItem.spineIndex >= 0 ? tocItem.spineIndex : 0, tocItem.level);
      }
      if (tocItem.spineIndex != currentSpineIndex_) return;

      int entryPage = 0;  // No anchor = start of spine
      if (!tocItem.anchor.empty()) {
        if (!anchorsLoaded) {
          const auto vp = getReaderViewport(core.settings.statusBar != 0);
          const auto config = makeRenderConfig(core, THEME_MANAGER.current(), vp);
          anchors = loadAnchorMap(epubSectionCachePath(epub->getCachePath(), currentSpineIndex_), config);
          anchorsLoaded = true;
        }
        int anchorPage = -1;
        for (const auto& a : anchors) {
          if (a.first == tocItem.anchor) {
            anchorPage = a.second;
            break;
          }
        }
        if (anchorPage < 0) {
          hasUnresolvedAnchor = true;
          return;
        }
        entryPage = anchorPage;
      }

      if (entryPage <= currentSectionPage_ && entryPage >= bestMatchPage) {
        bestMatch = i;
        bestMatchPage = entryPage;
        if (!view) utf8SafeCopy(cachedChapterTitle_, sizeof(cachedChapterTitle_), tocItem.title.c_str());
      } else if (entryPage > currentSectionPage_ && entryPage < nextEntryPage) {
        nextEntryPage = entryPage;
      }
    };
    if (!epub->readToc(visit)) {
      // A bad starting offset can shift every row in a partial scan.
      if (view)
        view->clear();
      else
        cachedChapterTitle_[0] = '\0';
      next = 0;
      bestMatch = bestMatchPage = -1;
      nextEntryPage = INT_MAX;
      hasUnresolvedAnchor = false;
      const int count = epub->getTocItemsCount();
      while (next < count) visit(epub->getTocItem(next));
    }
    if (bestMatch < 0) bestMatch = epub->getTocIndexForSpineIndex(currentSpineIndex_);

    if (outRangeStart) *outRangeStart = (bestMatchPage >= 0) ? bestMatchPage : INT_MIN;
    // Unresolved anchors mean an unknown chapter boundary may exist above currentSectionPage_;
    // narrow the cache to the current page so we re-check once pre-render fills the anchor in.
    if (outRangeEnd) *outRangeEnd = hasUnresolvedAnchor ? (currentSectionPage_ + 1) : nextEntryPage;
    return bestMatch;
  } else if (type == ContentType::Xtc) {
    // For XTC, find chapter containing current page
    const uint16_t count = core.content.tocCount();
    int lastMatch = -1;
    int lastStart = INT_MIN;
    int nextStart = INT_MAX;
    for (uint16_t i = 0; i < count; i++) {
      auto result = core.content.getTocEntry(i);
      if (!result.ok()) continue;
      const uint32_t p = result.value.pageIndex;
      if (p <= currentPage_) {
        lastMatch = i;
        lastStart = static_cast<int>(p);
      } else if (p < static_cast<uint32_t>(nextStart)) {
        nextStart = static_cast<int>(p);
      }
    }
    if (outRangeStart) *outRangeStart = lastStart;
    if (outRangeEnd) *outRangeEnd = nextStart;
    return lastMatch;
  } else if (type == ContentType::Markdown || type == ContentType::Txt || type == ContentType::Html) {
    // For flat-page formats, find chapter whose pageIndex <= current section page
    const uint16_t count = core.content.tocCount();
    int lastMatch = -1;
    int lastStart = INT_MIN;
    int nextStart = INT_MAX;
    for (uint16_t i = 0; i < count; i++) {
      auto result = core.content.getTocEntry(i);
      if (!result.ok()) continue;
      const int p = static_cast<int>(result.value.pageIndex);
      if (p <= currentSectionPage_) {
        lastMatch = i;
        lastStart = p;
      } else if (p < nextStart) {
        nextStart = p;
      }
    }
    if (outRangeStart) *outRangeStart = lastStart;
    if (outRangeEnd) *outRangeEnd = nextStart;
    return lastMatch;
  }

  return -1;
}

void ReaderState::jumpToTocEntry(Core& core, int tocIndex) {
  if (tocIndex < 0 || tocIndex >= tocView_.chapterCount) {
    return;
  }

  const int oldSpine = currentSpineIndex_;
  const int oldSection = currentSectionPage_;
  const uint32_t oldPage = currentPage_;
  const auto& chapter = tocView_.chapters[tocIndex];
  ContentType type = core.content.metadata().type;

  if (type == ContentType::Epub) {
    auto* provider = core.content.asEpub();
    if (!provider || !provider->getEpub()) return;
    auto epub = provider->getEpubShared();

    const int cachedSpine = currentSectionPage_ == -1 ? textStartIndex_ : currentSpineIndex_;
    if (static_cast<int>(chapter.pageNum) != cachedSpine) {
      // Different spine — full reset
      // Task already stopped by enterTocMode(); caller restarts after exitTocMode()
      parser_.reset();
      parserSpineIndex_ = -1;
      pageCache_.reset();
    }
    if (currentSpineIndex_ != static_cast<int>(chapter.pageNum) || currentSectionPage_ == -1) {
      currentSpineIndex_ = chapter.pageNum;
      currentSectionPage_ = 0;
    }

    // Try anchor-based navigation for precise positioning
    auto tocItem = epub->getTocItem(tocIndex);
    if (!tocItem.anchor.empty()) {
      std::string cachePath = epubSectionCachePath(epub->getCachePath(), chapter.pageNum);
      const auto vp = getReaderViewport(core.settings.statusBar != 0);
      const auto config = makeRenderConfig(core, THEME_MANAGER.current(), vp);
      int page = loadAnchorPage(cachePath, tocItem.anchor, config);

      // Anchor not resolved — build cache until found or chapter fully parsed
      while (page < 0) {
        const uint32_t pagesBefore = pageCache_ ? pageCache_->pageCount() : 0;
        createOrExtendCache(core, true);
        page = loadAnchorPage(cachePath, tocItem.anchor, config);
        if (!pageCache_ || !pageCache_->isPartial() || pageCache_->pageCount() <= pagesBefore) break;
      }

      if (page >= 0) {
        currentSectionPage_ = page;
      } else if (pageCache_ && !pageCache_->isPartial() && anchorMapCurrent(*pageCache_)) {
        currentSectionPage_ = 0;
      }
    } else {
      currentSectionPage_ = 0;
    }
  } else if (type == ContentType::Xtc) {
    // For XTC, pageNum is page index
    currentPage_ = chapter.pageNum;
  } else if (type == ContentType::Fb2) {
    // For FB2, pageNum is the section index — treat like EPUB spine switch
    auto* fb2Provider = core.content.asFb2();
    if (!fb2Provider || !fb2Provider->getFb2()) return;

    if (static_cast<int>(chapter.pageNum) != currentSpineIndex_) {
      currentSpineIndex_ = chapter.pageNum;
      parser_.reset();
      parserSpineIndex_ = -1;
      pageCache_.reset();
    }
    currentSectionPage_ = 0;
  } else if (type == ContentType::Markdown || type == ContentType::Txt || type == ContentType::Html) {
    // For flat-page formats, pageNum is the section page index
    currentSectionPage_ = chapter.pageNum;
  }

  needsRender_ = true;
  recordReadingActivityIfMoved(oldSpine, oldSection, oldPage);
  LOG_DBG(TAG, "Jumped to TOC entry %d (spine/page %d)", tocIndex, chapter.pageNum);
}

int ReaderState::tocVisibleCount() const {
  constexpr int startY = 60;
  constexpr int bottomMargin = 70;
  const Theme& theme = THEME_MANAGER.current();
  const int itemHeight = theme.itemHeight + theme.itemSpacing;
  return (renderer_.getScreenHeight() - startY - bottomMargin) / itemHeight;
}

void ReaderState::renderTocOverlay(Core& core) {
  const Theme& theme = THEME_MANAGER.current();
  constexpr int startY = 60;
  const int visibleCount = tocVisibleCount();

  // Adjust scroll to keep selection visible
  tocView_.ensureVisible(visibleCount);

  renderer_.clearScreen(theme.backgroundColor);
  renderer_.drawCenteredText(theme.uiFontId, 15, tr(CHAPTERS), theme.primaryTextBlack, BOLD);

  // Use reader font only when external font is selected (for VN/Thai/CJK support),
  // otherwise use smaller UI font for better chapter list readability
  const ContentType type = core.content.metadata().type;
  const bool hasExternalFont = core.settings.hasExternalReaderFont(theme);
  const int tocFontId =
      (type == ContentType::Xtc || !hasExternalFont) ? theme.uiFontId : core.settings.getReaderFontId(theme);

  const int itemHeight = theme.itemHeight + theme.itemSpacing;
  const int end = std::min(tocView_.scrollOffset + visibleCount, static_cast<int>(tocView_.chapterCount));
  for (int i = tocView_.scrollOffset; i < end; i++) {
    const int y = startY + (i - tocView_.scrollOffset) * itemHeight;
    ui::chapterItem(renderer_, theme, tocFontId, y, tocView_.chapters[i].title, tocView_.chapters[i].depth,
                    i == tocView_.selected, i == tocView_.currentChapter);
  }

  ui::buttonBar(renderer_, theme, tocView_.buttons);
  renderer_.displayBuffer();
}

void ReaderState::exitToUI(Core& core) {
  LOG_INF(TAG, "Exiting to UI mode via restart");

  // Determine return destination from cached transition or fall back to sourceState_
  const auto& transition = getTransition();
  const ExitToUiPlan plan = planExitToUi(stopBackgroundCaching(), transition.isValid(), transition.returnTo,
                                         sourceState_ == StateId::FileList);

  if (plan.mode == ExitToUiMode::Emergency) {
    LOG_ERR(TAG, "Cache task stop timed out; restarting to UI without SD writes");
    saveEmergencyUiTransition(plan.returnTo);
    ESP.restart();
    return;
  }
  flushReadingSession(core);

  // Save progress at last rendered position
  if (contentLoaded_ && hasRenderedPage_ && progressLoaded_) {
    ProgressManager::Progress progress;
    progress.spineIndex = (lastRenderedSectionPage_ == -1) ? 0 : lastRenderedSpineIndex_;
    progress.sectionPage = (lastRenderedSectionPage_ == -1) ? 0 : lastRenderedSectionPage_;
    progress.flatPage = lastRenderedPage_;
    ProgressManager::save(core, core.content.cacheDir(), core.content.metadata().type, progress);
    // Skip pageCache_.reset() and content.close() — ESP.restart() follows,
    // and if stopBackgroundCaching() timed out the task still uses them.
  }
  const bool saved = !contentLoaded_ || saveBookmarks(core);
  showTransitionNotification(saved ? tr(RETURNING_TO_LIBRARY) : tr(BOOKMARKS_UNSAVED));
  saveTransition(BootMode::UI, nullptr, plan.returnTo);

  vTaskDelay((saved ? 50 : 1500) / portTICK_PERIOD_MS);
  ESP.restart();
}

// ============================================================================
// Menu Overlay Mode
// ============================================================================

void ReaderState::restoreOverlayBackground(Core& core) {
  if (!renderer_.frameBufferBorrowed()) return;

  const Theme& theme = THEME_MANAGER.current();
  renderer_.clearScreen(theme.backgroundColor);
  if (!hasRenderedPage_) return;
  if (ReaderNavigation::isCoverPosition(lastRenderedSpineIndex_, lastRenderedSectionPage_)) {
    renderCoverPage(core, false);
    return;
  }
  auto page = displayedCache_.loadPage(lastRenderedSectionPage_);
  if (!page) return;
  const auto vp = getReaderViewport(core.settings.statusBar != 0);
  renderPageContents(core, *page, vp.marginTop, vp.marginRight, vp.marginBottom, vp.marginLeft);
  ui::readerStatusBar(renderer_, theme, vp.marginLeft, vp.marginRight, vp.marginBottom, displayedStatus_);
  if (PAPYRIX_CAP_TOUCH) ui::readerTouchHints(renderer_, theme.primaryTextBlack);
}

void ReaderState::enterMenuMode(Core& core) {
  if (!stopBackgroundCaching()) return;
  restoreOverlayBackground(core);
  menuView_.hasTouch = PAPYRIX_CAP_TOUCH != 0;
  menuView_.showBack = PAPYRIX_CAP_TOUCH == 0;
  menuView_.hasFrontLight = core.frontLight.isAvailable();
  menuView_.brightness = core.frontLight.brightness();
  menuView_.warmth = core.frontLight.warmth();
  menuView_.show();
  menuMode_ = true;
  needsRender_ = true;
  LOG_DBG(TAG, "Entered menu mode");
}

void ReaderState::exitMenuMode() {
  menuView_.hide();
  overlayTapGuard_.closedAt(millis());
  menuMode_ = false;
  needsRender_ = true;
  LOG_DBG(TAG, "Exited menu mode");
}

void ReaderState::handleMenuInput(Core& core, const Event& e) {
  if (e.type == EventType::Tap) {
    const auto hit = menuView_.hitTest({e.touch.x, e.touch.y}, renderer_.getScreenWidth(), renderer_.getScreenHeight(),
                                       THEME_MANAGER.current().itemHeight);
    using HitType = ui::ReaderMenuView::Hit::Type;
    bool saved = true;
    switch (hit.type) {
      case HitType::Item:
        menuView_.selected = static_cast<int8_t>(hit.index);
        handleMenuAction(core, menuView_.selectedItem());
        return;
      case HitType::Confirm:
        handleMenuAction(core, menuView_.selectedItem());
        return;
      case HitType::Dismiss:
        exitMenuMode();
        startBackgroundCaching(core);
        return;
      case HitType::Brightness:
        if (hit.value == core.frontLight.brightness()) return;
        saved = core.frontLight.setBrightness(static_cast<uint8_t>(hit.value));
        break;
      case HitType::Warmth:
        if (hit.value == core.frontLight.warmth()) return;
        saved = core.frontLight.setWarmth(static_cast<uint8_t>(hit.value));
        break;
      case HitType::None:
        return;
    }
    menuView_.brightness = core.frontLight.brightness();
    menuView_.warmth = core.frontLight.warmth();
    if (!saved) LOG_ERR(TAG, "Could not save front light setting");
    needsRender_ = true;
    return;
  }
  if (e.type != EventType::ButtonPress) return;

  switch (e.button) {
    case Button::Up:
      menuView_.moveUp();
      needsRender_ = true;
      break;
    case Button::Down:
      menuView_.moveDown();
      needsRender_ = true;
      break;
    case Button::Center:
      handleMenuAction(core, menuView_.selectedItem());
      break;
    case Button::Back:
      exitMenuMode();
      startBackgroundCaching(core);
      break;
    default:
      break;
  }
}

void ReaderState::handleMenuAction(Core& core, ui::ReaderMenuView::Item action) {
  exitMenuMode();
  switch (action) {
    case ui::ReaderMenuView::Item::Chapters:
      if (core.content.tocCount() > 0) {
        enterTocMode(core);
      } else {
        const Theme& theme = THEME_MANAGER.current();
        renderer_.clearScreen(theme.backgroundColor);
        ui::overlayBox(renderer_, theme, core.settings.getReaderFontId(theme), renderer_.getScreenHeight() / 2 - 20,
                       "Chapters unavailable");
        renderer_.displayBuffer();
        startBackgroundCaching(core);
      }
      break;
    case ui::ReaderMenuView::Item::Bookmarks:
      enterBookmarkMode(core);
      break;
    case ui::ReaderMenuView::Item::BookStats:
      enterBookStatsMode(core);
      break;
    case ui::ReaderMenuView::Item::Back:
      exitToUI(core);
      break;
    case ui::ReaderMenuView::Item::Count:
      break;
  }
}

// ============================================================================
// Book Statistics Overlay Mode
// ============================================================================

void ReaderState::enterBookStatsMode(Core& core) {
  if (!stopBackgroundCaching()) return;
  READING_STATS.load();
  populateBookStatsView(core);
  bookStatsMode_ = true;
  needsRender_ = true;
  LOG_DBG(TAG, "Entered book statistics mode");
}

void ReaderState::exitBookStatsMode(Core& core) {
  bookStatsMode_ = false;
  needsRender_ = true;
  startBackgroundCaching(core);
  LOG_DBG(TAG, "Exited book statistics mode");
}

void ReaderState::handleBookStatsInput(Core& core, const Event& e) {
  if (e.type == EventType::Tap) {
    const auto hit =
        bookStatsView_.hitTest({e.touch.x, e.touch.y}, renderer_.getScreenWidth(), renderer_.getScreenHeight(),
                               core.settings.frontButtonLayout == Settings::FrontLRBC);
    if (hit == ui::BookStatsView::Hit::Back) {
      exitBookStatsMode(core);
      overlayTapGuard_.closedAt(millis());
    }
    return;
  }
  if (e.type == EventType::ButtonPress && e.button == Button::Back) {
    exitBookStatsMode(core);
  }
}

void ReaderState::populateBookStatsView(Core& core) {
  refreshReadingProgress(core);
  const auto& meta = core.content.metadata();
  bookStatsView_.setBook(meta.title, meta.author);

  const ReadingStatsRecord* saved = READING_STATS.find(contentPath_);
  const auto live = readingSession_.snapshot(millis());
  const uint32_t savedSeconds = saved ? saved->totalSeconds : 0;
  const uint32_t savedSessions = saved ? saved->sessionCount : 0;
  const auto saturatingAdd = [](uint32_t a, uint32_t b) { return UINT32_MAX - a < b ? UINT32_MAX : a + b; };
  const uint32_t totalSeconds = saturatingAdd(savedSeconds, live.seconds);
  const uint32_t totalSessions = saturatingAdd(savedSessions, live.seconds > 0 ? 1U : 0U);
  const bool hasProgress = live.hasProgress || (saved && saved->hasProgress);
  const uint8_t progress = live.hasProgress ? live.progressPercent : (saved ? saved->progressPercent : 0);
  bookStatsView_.setStats(hasProgress, progress, totalSeconds, totalSessions);
}

// ============================================================================
// Bookmark Overlay Mode
// ============================================================================

void ReaderState::enterBookmarkMode(Core& core) {
  if (!stopBackgroundCaching()) return;
  if (!bookmarksLoaded_) {
    showBookmarkNotification(core, tr(BOOKMARKS_UNAVAILABLE));
    return;
  }
  refreshReadingProgress(core);
  populateBookmarkView();
  bookmarkView_.buttons = ui::ButtonBar(tr(BACK), tr(GO), tr(ADD), tr(DELETE_BTN));
  bookmarkMode_ = true;
  needsRender_ = true;
  LOG_DBG(TAG, "Entered bookmark mode (%d bookmarks)", bookmarkCount_);
}

void ReaderState::exitBookmarkMode() {
  bookmarkMode_ = false;
  needsRender_ = true;
  LOG_DBG(TAG, "Exited bookmark mode");
}

void ReaderState::handleBookmarkInput(Core& core, const Event& e) {
  if (e.type == EventType::Tap) {
    const auto hit =
        bookmarkView_.hitTest({e.touch.x, e.touch.y}, renderer_.getScreenWidth(), renderer_.getScreenHeight(),
                              THEME_MANAGER.current().itemHeight + THEME_MANAGER.current().itemSpacing,
                              bookmarkVisibleCount(), core.settings.frontButtonLayout == Settings::FrontLRBC);
    if (hit.type == ui::BookmarkListView::Hit::Type::Item) {
      bookmarkView_.selected = static_cast<int16_t>(hit.index);
      jumpToBookmark(core, hit.index);
      exitBookmarkMode();
      startBackgroundCaching(core);
      overlayTapGuard_.closedAt(millis());
    } else if (hit.type == ui::BookmarkListView::Hit::Type::Go && bookmarkCount_ > 0) {
      jumpToBookmark(core, bookmarkView_.selected);
      exitBookmarkMode();
      startBackgroundCaching(core);
      overlayTapGuard_.closedAt(millis());
    } else if (hit.type == ui::BookmarkListView::Hit::Type::Add) {
      addBookmark(core);
    } else if (hit.type == ui::BookmarkListView::Hit::Type::Delete && bookmarkCount_ > 0) {
      deleteBookmark(core, bookmarkView_.selected);
    } else if (hit.type == ui::BookmarkListView::Hit::Type::Back) {
      exitBookmarkMode();
      startBackgroundCaching(core);
      overlayTapGuard_.closedAt(millis());
    }
    return;
  }
  if (e.type != EventType::ButtonPress && e.type != EventType::ButtonRepeat) return;

  switch (e.button) {
    case Button::Up:
      bookmarkView_.moveUp();
      needsRender_ = true;
      break;
    case Button::Down:
      bookmarkView_.moveDown();
      needsRender_ = true;
      break;
    case Button::Center:
      if (bookmarkCount_ > 0) {
        jumpToBookmark(core, bookmarkView_.selected);
        exitBookmarkMode();
        startBackgroundCaching(core);
      }
      break;
    case Button::Left:
      addBookmark(core);
      break;
    case Button::Right:
      if (bookmarkCount_ > 0) {
        deleteBookmark(core, bookmarkView_.selected);
      }
      break;
    case Button::Back:
      exitBookmarkMode();
      startBackgroundCaching(core);
      break;
    default:
      break;
  }
}

void ReaderState::renderBookmarkOverlay(Core& core) {
  ui::render(renderer_, THEME_MANAGER.current(), bookmarkView_, bookmarks_, bookmarkVisibleCount());
  renderer_.displayBuffer();
}

void ReaderState::addBookmark(Core& core) {
  if (!stopBackgroundCaching()) return;
  if (!bookmarksLoaded_) {
    showBookmarkNotification(core, tr(BOOKMARKS_UNAVAILABLE));
    return;
  }

  ContentType type = core.content.metadata().type;

  int existing = BookmarkManager::findAt(bookmarks_, bookmarkCount_, type, lastRenderedSpineIndex_,
                                         lastRenderedSectionPage_, currentPage_);
  if (existing >= 0) {
    showBookmarkNotification(core, tr(BOOKMARK_EXISTS));
    return;
  }
  if (bookmarkCount_ >= BookmarkManager::MAX_BOOKMARKS) {
    showBookmarkNotification(core, tr(BOOKMARKS_FULL));
    return;
  }

  Bookmark bm;
  memset(&bm, 0, sizeof(bm));
  bm.spineIndex = static_cast<int16_t>(lastRenderedSpineIndex_);
  bm.sectionPage = static_cast<int16_t>(lastRenderedSectionPage_);
  bm.flatPage = currentPage_;

  if (cachedChapterTitle_[0] != '\0' && (type != ContentType::Fb2 || cachedChapterSpine_ == lastRenderedSpineIndex_)) {
    if (type == ContentType::Xtc) {
      snprintf(bm.label, sizeof(bm.label), "%s, p.%u", cachedChapterTitle_, static_cast<unsigned>(currentPage_ + 1));
    } else {
      snprintf(bm.label, sizeof(bm.label), "%s, p.%d", cachedChapterTitle_, lastRenderedSectionPage_ + 1);
    }
  } else {
    if (type == ContentType::Xtc) {
      snprintf(bm.label, sizeof(bm.label), "Page %u", static_cast<unsigned>(currentPage_ + 1));
    } else {
      snprintf(bm.label, sizeof(bm.label), "Page %d", lastRenderedSectionPage_ + 1);
    }
  }

  int insertPos = bookmarkCount_;
  for (int i = 0; i < bookmarkCount_; i++) {
    bool insertHere = false;
    if (type == ContentType::Epub || type == ContentType::Fb2) {
      if (bm.spineIndex < bookmarks_[i].spineIndex ||
          (bm.spineIndex == bookmarks_[i].spineIndex && bm.sectionPage < bookmarks_[i].sectionPage)) {
        insertHere = true;
      }
    } else if (type == ContentType::Xtc) {
      if (bm.flatPage < bookmarks_[i].flatPage) {
        insertHere = true;
      }
    } else {
      if (bm.sectionPage < bookmarks_[i].sectionPage) {
        insertHere = true;
      }
    }
    if (insertHere) {
      insertPos = i;
      break;
    }
  }

  for (int i = bookmarkCount_; i > insertPos; i--) {
    bookmarks_[i] = bookmarks_[i - 1];
  }
  bookmarks_[insertPos] = bm;
  bookmarkCount_++;

  bookmarksDirty_ = true;
  saveBookmarks(core);
  populateBookmarkView();
  if (bookmarkMode_) {
    needsRender_ = true;
  } else {
    showBookmarkNotification(core, tr(BOOKMARK_ADDED));
  }
}

void ReaderState::showBookmarkNotification(Core& core, const char* message) {
  if (bookmarksDirty_) message = tr(BOOKMARKS_UNSAVED);
  if (bookmarkMode_) {
    bookmarkView_.notice = message;
    needsRender_ = true;
    return;
  }
  restoreOverlayBackground(core);
  const Theme& theme = THEME_MANAGER.current();
  ui::overlayBox(renderer_, theme, theme.uiFontId, renderer_.getScreenHeight() / 2 - 20, message);
  renderer_.displayBuffer();
  bookmarkNotifyMs_ = millis();
  needsRender_ = false;
}

void ReaderState::deleteBookmark(Core& core, int index) {
  if (index < 0 || index >= bookmarkCount_) return;

  for (int i = index; i < bookmarkCount_ - 1; i++) {
    bookmarks_[i] = bookmarks_[i + 1];
  }
  bookmarkCount_--;

  bookmarksDirty_ = true;
  saveBookmarks(core);
  populateBookmarkView();

  if (bookmarkView_.selected >= bookmarkView_.itemCount && bookmarkView_.itemCount > 0) {
    bookmarkView_.selected = bookmarkView_.itemCount - 1;
  }

  needsRender_ = true;
  LOG_DBG(TAG, "Deleted bookmark at index %d, %d remaining", index, bookmarkCount_);
}

void ReaderState::jumpToBookmark(Core& core, int index) {
  if (index < 0 || index >= bookmarkCount_) return;

  const int oldSpine = currentSpineIndex_;
  const int oldSection = currentSectionPage_;
  const uint32_t oldPage = currentPage_;
  const Bookmark& bm = bookmarks_[index];
  ContentType type = core.content.metadata().type;

  if (type == ContentType::Epub || type == ContentType::Fb2) {
    const int sections = type == ContentType::Fb2 ? core.content.asFb2()->getSectionCount()
                                                  : core.content.asEpub()->getEpub()->getSpineItemsCount();
    if (bm.spineIndex < 0 || bm.spineIndex >= sections) return;
    if (bm.sectionPage < 0 && !ReaderNavigation::isCoverPosition(bm.spineIndex, bm.sectionPage)) return;
    const int oldTarget = currentSectionPage_ == -1 ? textStartIndex_ : currentSpineIndex_;
    const int newTarget = bm.sectionPage == -1 ? textStartIndex_ : bm.spineIndex;
    if (newTarget != oldTarget) {
      parser_.reset();
      parserSpineIndex_ = -1;
      pageCache_.reset();
    }
    currentSpineIndex_ = bm.spineIndex;
    currentSectionPage_ = bm.sectionPage;
  } else if (type == ContentType::Xtc) {
    currentPage_ = bm.flatPage;
  } else {
    currentSectionPage_ = bm.sectionPage;
  }

  needsRender_ = true;
  recordReadingActivityIfMoved(oldSpine, oldSection, oldPage);
  LOG_DBG(TAG, "Jumped to bookmark %d", index);
}

bool ReaderState::saveBookmarks(Core& core) {
  if (!bookmarksDirty_) return true;
  if (!BookmarkManager::save(core.storage, core.content.cacheDir(), core.content.metadata().type, bookmarks_,
                             bookmarkCount_)) {
    return false;
  }
  bookmarksDirty_ = false;
  return true;
}

void ReaderState::populateBookmarkView() {
  bookmarkView_.clear();
  bookmarkView_.notice = bookmarksDirty_ ? tr(BOOKMARKS_UNSAVED) : nullptr;
  bookmarkView_.setItemCount(static_cast<int16_t>(bookmarkCount_));
}

int ReaderState::bookmarkVisibleCount() const {
  constexpr int startY = 60;
  constexpr int bottomMargin = 70;
  const Theme& theme = THEME_MANAGER.current();
  const int itemHeight = theme.itemHeight + theme.itemSpacing;
  return (renderer_.getScreenHeight() - startY - bottomMargin) / itemHeight;
}

}  // namespace papyrix

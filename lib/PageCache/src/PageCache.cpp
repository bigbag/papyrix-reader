#include "PageCache.h"

#include <Logging.h>

#include <cstdint>
#include <cstring>
#include <new>

#ifdef ARDUINO
#include <esp_heap_caps.h>
#include <esp_task_wdt.h>
#endif

#define TAG "CACHE"

#include <Page.h>
#include <SDCardManager.h>
#include <Serialization.h>

#include "ContentParser.h"

#ifndef ARDUINO
uint16_t PageCache::failSerializeInterval_ = 0;
uint16_t PageCache::failSerializeCounter_ = 0;
bool PageCache::failHeaderCommitOnce_ = false;
#endif

namespace {
constexpr uint8_t CACHE_FILE_VERSION = 30;

constexpr bool hasLegacyHeader(uint8_t version) { return version >= 27 && version <= 29; }

AbortCallback trackCancellation(const AbortCallback& shouldAbort, bool& cancelled) {
  if (!shouldAbort) return {};
  return [&] {
    if (!cancelled) cancelled = shouldAbort();
    return cancelled;
  };
}

// Header layout (offsets are absolute from start of file):
// - version (1 byte)        @ 0
// - fontId (4 bytes)        @ 1
// - lineCompression (4)     @ 5
// - indentLevel (1)         @ 9
// - spacingLevel (1)        @ 10
// - paragraphAlignment (1)  @ 11
// - hyphenation (1)         @ 12
// - showImages (1)          @ 13
// - viewportWidth (2)       @ 14
// - viewportHeight (2)      @ 16
// - pageCount (4)           @ 18
// - isPartial (1)           @ 22
// - lutOffset (4)           @ 23
// - bytesConsumed (4)       @ 27
// - totalBytes (4)          @ 31
// - sourceFingerprint (4)   @ 35
// - fontFingerprint (4)   @ 39
// - imageRetry (1)        @ 43: transient image failure requires full rebuild
constexpr uint32_t kPageCountOffset = 18;
constexpr uint32_t kImageRetryOffset = 43;
constexpr uint32_t kHeaderSize = 44;

struct CacheHeader {
  uint8_t version = 0;
  RenderConfig config{};
  uint32_t pageCount = 0;
  uint8_t partial = 0;
  uint32_t lutOffset = 0;
  uint32_t bytesConsumed = 0;
  uint32_t totalBytes = 0;
  uint8_t imageRetry = 0;
};

bool readCacheHeader(FsFile& file, CacheHeader& header) {
  return file.seek(0) && serialization::readPodChecked(file, header.version) &&
         serialization::readPodChecked(file, header.config.fontId) &&
         serialization::readPodChecked(file, header.config.lineCompression) &&
         serialization::readPodChecked(file, header.config.indentLevel) &&
         serialization::readPodChecked(file, header.config.spacingLevel) &&
         serialization::readPodChecked(file, header.config.paragraphAlignment) &&
         serialization::readPodChecked(file, header.config.hyphenation) &&
         serialization::readPodChecked(file, header.config.showImages) &&
         serialization::readPodChecked(file, header.config.viewportWidth) &&
         serialization::readPodChecked(file, header.config.viewportHeight) &&
         serialization::readPodChecked(file, header.pageCount) && serialization::readPodChecked(file, header.partial) &&
         serialization::readPodChecked(file, header.lutOffset) &&
         serialization::readPodChecked(file, header.bytesConsumed) &&
         serialization::readPodChecked(file, header.totalBytes) &&
         serialization::readPodChecked(file, header.config.sourceFingerprint) &&
         serialization::readPodChecked(file, header.config.fontFingerprint) &&
         (hasLegacyHeader(header.version) ||
          (serialization::readPodChecked(file, header.imageRetry) && header.imageRetry <= 1));
}

bool hasValidLutSpan(const CacheHeader& header, size_t fileSize) {
  const uint32_t headerSize = hasLegacyHeader(header.version) ? kImageRetryOffset : kHeaderSize;
  if (header.partial > 1 || header.lutOffset < headerSize || header.lutOffset > fileSize) return false;
  return page_cache::lutFitsFile(header.pageCount, fileSize - header.lutOffset);
}

constexpr uint32_t kLogMagic = 0x474c4350;
constexpr uint32_t kLogPending = 0x10001;
constexpr uint32_t kLogCommit = 0x10002;
constexpr uint32_t kLogClear = 0x10003;

struct LogRecord {
  uint32_t magic;
  uint32_t generation;
  uint32_t type;
  uint32_t pageCount;
  uint32_t lutOffset;
  uint32_t bytesConsumed;
  uint32_t totalBytes;
  uint32_t flags;
  uint32_t checksum;
};
static_assert(sizeof(LogRecord) == 36, "publication record layout changed");

uint32_t recordChecksum(const LogRecord& record) {
  uint32_t hash = 2166136261u;
  const auto* bytes = reinterpret_cast<const uint8_t*>(&record);
  for (size_t i = 0; i < sizeof(record) - sizeof(record.checksum); ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}

std::string generationPath(const std::string& path, uint32_t offset) { return path + ".g" + std::to_string(offset); }

FsFile openWriteRetry(const std::string& path, int flags) {
  for (int attempt = 0; attempt < 3; ++attempt) {
    if (attempt) delay(50);
    FsFile file = SdMan.open(path.c_str(), flags);
    if (file) return file;
  }
  return FsFile();
}

FsFile openOptionalRead(const std::string& path, bool* failed = nullptr) {
  FsFile file = SdMan.open(path.c_str(), O_RDONLY);
  if (!file && !SdMan.isMissing(path.c_str())) {
    SdMan.openFileForRead("CACHE", path, file);
    if (failed) *failed = !file;
  }
  return file;
}

bool appendRecord(const std::string& path, uint32_t type, uint32_t& generation, const CacheHeader* header = nullptr) {
  FsFile file = openWriteRetry(path, O_RDWR | O_CREAT);
  if (!file || !file.seekEnd()) return false;
  const size_t size = file.size();
  const size_t padding = (sizeof(LogRecord) - size % sizeof(LogRecord)) % sizeof(LogRecord);
  if (size > UINT32_MAX - padding - sizeof(LogRecord)) return false;
  const uint8_t zeros[sizeof(LogRecord)] = {};
  if (padding && file.write(zeros, padding) != padding) return false;
  const uint32_t offset = static_cast<uint32_t>(size + padding);
  if (type == kLogPending) generation = offset;
  LogRecord record{};
  record.magic = kLogMagic;
  record.generation = generation;
  record.type = type;
  if (header) {
    record.pageCount = header->pageCount;
    record.lutOffset = header->lutOffset;
    record.bytesConsumed = header->bytesConsumed;
    record.totalBytes = header->totalBytes;
    record.flags = header->partial | (static_cast<uint32_t>(header->imageRetry) << 1);
  }
  record.checksum = recordChecksum(record);
  const bool written = file.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record)) == sizeof(record);
  const bool synced = written && file.sync();
  const bool closed = file.close();
  return synced && closed;
}

bool findPublication(FsFile& file, size_t end, LogRecord& result, const AbortCallback& shouldAbort,
                     bool* legacy = nullptr) {
  size_t offset = end - end % sizeof(LogRecord);
  bool checkedPrefix = false;
  while (offset >= sizeof(LogRecord)) {
    offset -= sizeof(LogRecord);
    LogRecord record{};
    if (!file.seek(offset) || file.read(&record, sizeof(record)) != sizeof(record)) return false;
    if (record.magic == kLogMagic && record.checksum == recordChecksum(record)) {
      if (record.type == kLogClear || (record.type == kLogCommit && record.flags <= 3 &&
                                       record.generation % sizeof(LogRecord) == 0 && record.generation < offset)) {
        result = record;
        break;
      }
    } else if (!checkedPrefix && end >= kImageRetryOffset) {
      // A torn record plus alignment padding can look like the last LUT entry.
      // Only fast-path a standalone payload. Scan ambiguous tails for an earlier commit.
      checkedPrefix = true;
      CacheHeader header;
      const bool read = readCacheHeader(file, header);
      if (!read && end >= kHeaderSize && file.position() < kHeaderSize) return false;
      if (read && (hasLegacyHeader(header.version) || header.version == CACHE_FILE_VERSION) &&
          hasValidLutSpan(header, end)) {
        const size_t span = header.lutOffset + header.pageCount * sizeof(uint32_t);
        uint32_t last = 0;
        if (header.pageCount && (!file.seek(span - sizeof(last)) || !serialization::readPodChecked(file, last))) {
          return false;
        }
        if (!header.pageCount || (last >= kImageRetryOffset && last < header.lutOffset)) {
          if (legacy) *legacy = header.version == CACHE_FILE_VERSION;
          if (span == end && end == file.size() && record.magic != kLogMagic && record.type != kLogCommit &&
              record.type != kLogClear && record.type != kLogPending) {
            break;
          }
        }
      }
    }
    if (shouldAbort && shouldAbort()) return false;
  }
  return true;
}

// A successful lookup with no selected path means there is no committed cache.
bool resolveCachePath(const std::string& path, std::string& selected, LogRecord& committed,
                      const AbortCallback& shouldAbort = nullptr, bool* missing = nullptr) {
  if (missing) *missing = false;
  bool failed = false;
  FsFile file = openOptionalRead(path, &failed);
  if (failed) return false;
  if (file) {
    bool legacy = false;
    if (!findPublication(file, file.size(), committed, shouldAbort, &legacy)) return false;
    if (committed.type == kLogClear) return true;
    if (committed.type == kLogCommit) {
      selected = generationPath(path, committed.generation);
      return true;
    }
    if (legacy) {
      selected = path;
      return true;
    }
  }
  const std::string backupPath = path + ".bak";
  FsFile backup = openOptionalRead(backupPath, &failed);
  if (failed) return false;
  if (missing) *missing = !file && !backup;
  CacheHeader header;
  const bool read = backup && readCacheHeader(backup, header);
  if (backup && !read && backup.size() >= kHeaderSize && backup.position() < kHeaderSize) return false;
  if (read && header.version == CACHE_FILE_VERSION && hasValidLutSpan(header, backup.size())) {
    selected = backupPath;
  }
  return true;
}

void applyRecord(const LogRecord& record, CacheHeader& header) {
  if (record.type != kLogCommit) return;
  header.pageCount = record.pageCount;
  header.lutOffset = record.lutOffset;
  header.bytesConsumed = record.bytesConsumed;
  header.totalBytes = record.totalBytes;
  header.partial = record.flags & 1;
  header.imageRetry = (record.flags >> 1) & 1;
}
}  // namespace

PageCache::PageCache(std::string cachePath) : cachePath_(std::move(cachePath)), storagePath_(cachePath_) {}

bool PageCache::writeHeader(bool isPartial) {
  const uint8_t partial = isPartial ? 1 : 0;
  const uint32_t lutOffset = 0;
  return file_.seek(0) && serialization::writePodChecked(file_, CACHE_FILE_VERSION) &&
         serialization::writePodChecked(file_, config_.fontId) &&
         serialization::writePodChecked(file_, config_.lineCompression) &&
         serialization::writePodChecked(file_, config_.indentLevel) &&
         serialization::writePodChecked(file_, config_.spacingLevel) &&
         serialization::writePodChecked(file_, config_.paragraphAlignment) &&
         serialization::writePodChecked(file_, config_.hyphenation) &&
         serialization::writePodChecked(file_, config_.showImages) &&
         serialization::writePodChecked(file_, config_.viewportWidth) &&
         serialization::writePodChecked(file_, config_.viewportHeight) &&
         serialization::writePodChecked(file_, pageCount_) && serialization::writePodChecked(file_, partial) &&
         serialization::writePodChecked(file_, lutOffset) && serialization::writePodChecked(file_, bytesConsumed_) &&
         serialization::writePodChecked(file_, totalBytes_) &&
         serialization::writePodChecked(file_, config_.sourceFingerprint) &&
         serialization::writePodChecked(file_, config_.fontFingerprint) &&
         serialization::writePodChecked(file_, uint8_t{0});
}

bool PageCache::writeMutableHeader(uint32_t pageCount, bool isPartial, uint32_t lutOffset, uint32_t bytesConsumed,
                                   uint32_t totalBytes, bool imageRetryRequired, bool allowInjectedFailure) {
  const uint8_t partial = isPartial ? 1 : 0;
  if (!file_.seek(kPageCountOffset) || !serialization::writePodChecked(file_, pageCount)) return false;
#ifndef ARDUINO
  if (allowInjectedFailure && failHeaderCommitOnce_) {
    failHeaderCommitOnce_ = false;
    return false;
  }
#endif
  const bool mutableFieldsWritten =
      serialization::writePodChecked(file_, partial) && serialization::writePodChecked(file_, lutOffset) &&
      serialization::writePodChecked(file_, bytesConsumed) && serialization::writePodChecked(file_, totalBytes);
  return mutableFieldsWritten && file_.seek(kImageRetryOffset) &&
         serialization::writePodChecked(file_, static_cast<uint8_t>(imageRetryRequired ? 1 : 0));
}

bool PageCache::writeLut(const uint32_t* lut, size_t count, bool imageRetryRequired) {
  if (count != pageCount_) {
    LOG_ERR(TAG, "LUT size mismatch: %zu entries vs %u pages", count, pageCount_);
    return false;
  }

  const uint32_t lutOffset = file_.position();

  for (size_t i = 0; i < count; ++i) {
    const uint32_t pos = lut[i];
    if (pos == 0) {
      LOG_ERR(TAG, "Invalid page position in LUT");
      return false;
    }
    if (!serialization::writePodChecked(file_, pos)) return false;
  }

  const bool written =
      writeMutableHeader(pageCount_, isPartial_, lutOffset, bytesConsumed_, totalBytes_, imageRetryRequired);
  if (written) lutOffset_ = lutOffset;
  return written;
}

bool PageCache::loadRaw() {
  std::string selected;
  LogRecord committed{};
  if (!resolveCachePath(cachePath_, selected, committed) || selected.empty() ||
      !SdMan.openFileForRead("CACHE", selected, file_)) {
    return false;
  }

  const size_t fileSize = file_.size();
  CacheHeader header;
  const bool read = readCacheHeader(file_, header);
  applyRecord(committed, header);
  if (!read || header.version != CACHE_FILE_VERSION || !hasValidLutSpan(header, fileSize)) {
    file_.close();
    LOG_ERR(TAG, "Invalid cache header");
    return false;
  }

  pageCount_ = header.pageCount;
  isPartial_ = header.partial != 0;
  lutOffset_ = header.lutOffset;
  previousLutOffset_ = 0;
  bytesConsumed_ = header.bytesConsumed;
  totalBytes_ = header.totalBytes;
  imageRetryRequired_ = header.imageRetry != 0;
  storagePath_ = std::move(selected);
  hasGeneration_ = committed.type == kLogCommit;
  generation_ = committed.generation;

  file_.close();
  return true;
}

bool PageCache::load(const RenderConfig& config, const AbortCallback& shouldAbort, bool* missing) {
  std::string selected;
  LogRecord committed{};
  if (!resolveCachePath(cachePath_, selected, committed, shouldAbort, missing) || selected.empty() ||
      !SdMan.openFileForRead("CACHE", selected, file_)) {
    return false;
  }

  // Read and validate header
  const size_t fileSize = file_.size();
  CacheHeader header;
  const bool read = readCacheHeader(file_, header);
  applyRecord(committed, header);
  if (!read || header.version != CACHE_FILE_VERSION || !hasValidLutSpan(header, fileSize)) {
    file_.close();
    LOG_ERR(TAG, "Invalid cache header");
    return false;
  }

  if (config != header.config) {
    file_.close();
    LOG_INF(TAG, "Config mismatch, invalidating cache");
    return false;
  }

  pageCount_ = header.pageCount;
  isPartial_ = header.partial != 0;
  lutOffset_ = header.lutOffset;
  previousLutOffset_ = 0;
  bytesConsumed_ = header.bytesConsumed;
  totalBytes_ = header.totalBytes;
  imageRetryRequired_ = header.imageRetry != 0;
  config_ = config;
  storagePath_ = std::move(selected);
  hasGeneration_ = committed.type == kLogCommit;
  generation_ = committed.generation;

  file_.close();
  LOG_INF(TAG, "Loaded: %u pages, partial=%d", pageCount_, isPartial_);
  return true;
}

bool PageCache::create(ContentParser& parser, const RenderConfig& config, uint32_t maxPages, uint32_t skipPages,
                       const AbortCallback& shouldAbort, bool requireImageRecovery, PageTurn* turn) {
  if (skipPages > 0) {
    if (hasGeneration_ && !imageRetryRequired_) {
      bool replayChanged = false;
      if (createInternal(parser, config, maxPages, skipPages, shouldAbort, false, &replayChanged)) return true;
      if (!replayChanged || requireImageRecovery) return false;
    }
    parser.reset();
  }

  std::string previous;
  LogRecord current{};
  if (!resolveCachePath(cachePath_, previous, current, shouldAbort)) return false;
  LogRecord obsolete{};
  if (current.type == kLogCommit && current.generation > 0) {
    FsFile log = openOptionalRead(cachePath_);
    if (!log || !findPublication(log, current.generation, obsolete, shouldAbort)) return false;
  }
  Reflow reflow;
  if (turn && !totalBytes_ && bytesConsumed_) {
    reflow.boundary = bytesConsumed_;
  } else {
    turn = nullptr;
  }
  uint32_t generation = 0;
  if (!appendRecord(cachePath_, kLogPending, generation)) return false;
  const std::string payload = generationPath(cachePath_, generation);
  PageCache replacement(payload);
  if (!replacement.createInternal(parser, config, maxPages, 0, shouldAbort, !previous.empty() || pageCount_ != 0,
                                  nullptr, turn ? &reflow : nullptr)) {
    parser.reset();
    return false;
  }
  if ((requireImageRecovery && replacement.imageRetryRequired_) || (shouldAbort && shouldAbort())) {
    parser.reset();
    SdMan.remove(payload.c_str());
    return false;
  }
  CacheHeader committed;
  committed.pageCount = replacement.pageCount_;
  committed.lutOffset = replacement.lutOffset_;
  committed.bytesConsumed = replacement.bytesConsumed_;
  committed.totalBytes = replacement.totalBytes_;
  committed.partial = replacement.isPartial_;
  committed.imageRetry = replacement.imageRetryRequired_;
  // A failed sync or close can still publish this generation.
  if (turn) *turn = {generation, static_cast<int>(reflow.nextPage)};
  if (!appendRecord(cachePath_, kLogCommit, generation, &committed)) {
    parser.reset();
    return false;
  }
  pageCount_ = replacement.pageCount_;
  isPartial_ = replacement.isPartial_;
  lutOffset_ = replacement.lutOffset_;
  previousLutOffset_ = 0;
  bytesConsumed_ = replacement.bytesConsumed_;
  totalBytes_ = replacement.totalBytes_;
  imageRetryRequired_ = replacement.imageRetryRequired_;
  config_ = config;
  storagePath_ = payload;
  generation_ = generation;
  hasGeneration_ = true;
  if (obsolete.type == kLogCommit) {
    const std::string expired = generationPath(cachePath_, obsolete.generation);
    SdMan.remove((expired + ".anchors").c_str());
    SdMan.remove((expired + ".anchors.bak").c_str());
    SdMan.remove((expired + ".anchors.tmp").c_str());
    SdMan.remove(expired.c_str());
  }
  return true;
}

bool PageCache::createInternal(ContentParser& parser, const RenderConfig& config, uint32_t maxPages, uint32_t skipPages,
                               const AbortCallback& shouldAbort, bool requireCompleteParse, bool* replayChanged,
                               Reflow* reflow) {
  const unsigned long startMs = millis();

  // For extends with existing pages, track the committed header so any failed
  // append can leave the previous cache readable.
  CacheHeader oldHeader;
  uint32_t oldLutOffset = 0;
  uint32_t oldPageCount = 0;
  std::unique_ptr<uint32_t[]> lut;
  size_t lutSize = 0;
  size_t lutCapacity = 0;
  size_t appendStart = 0;

  if (skipPages > 0) {
    // Read LUT position from header (no vector allocation)
    {
      FsFile hdr;
      if (!SdMan.openFileForRead("CACHE", storagePath_, hdr)) {
        LOG_ERR(TAG, "Failed to read header for extend");
        return false;
      }
      const bool read = readCacheHeader(hdr, oldHeader);
      if (hasGeneration_) {
        oldHeader.pageCount = pageCount_;
        oldHeader.partial = isPartial_;
        oldHeader.lutOffset = lutOffset_;
        oldHeader.bytesConsumed = bytesConsumed_;
        oldHeader.totalBytes = totalBytes_;
        oldHeader.imageRetry = imageRetryRequired_;
      }
      const bool validHeader = read && oldHeader.version == CACHE_FILE_VERSION &&
                               hasValidLutSpan(oldHeader, hdr.size()) && oldHeader.pageCount == skipPages;
      hdr.close();
      if (!validHeader) {
        LOG_ERR(TAG, "Invalid header for extend");
        return false;
      }
      oldLutOffset = oldHeader.lutOffset;
      oldPageCount = oldHeader.pageCount;
    }

    file_ = openWriteRetry(storagePath_, O_RDWR);
    if (!file_) {
      LOG_ERR(TAG, "Failed to open cache file for append");
      return false;
    }
    if (!file_.seekEnd()) {
      file_.close();
      return false;
    }
    appendStart = file_.position();
  } else {
    // Fresh create
    file_ = openWriteRetry(storagePath_, O_WRONLY | O_CREAT | O_EXCL);
    if (!file_) {
      LOG_ERR(TAG, "Failed to open cache file for writing");
      return false;
    }

    config_ = config;
    pageCount_ = 0;
    isPartial_ = false;
    imageRetryRequired_ = false;

    // Write placeholder header
    if (!writeHeader(false)) {
      file_.close();
      SdMan.remove(storagePath_.c_str());
      return false;
    }
  }

  // Check for abort before starting expensive parsing
  if (shouldAbort && shouldAbort()) {
    file_.close();
    if (skipPages == 0) SdMan.remove(storagePath_.c_str());
    LOG_INF(TAG, "Aborted before parsing");
    return false;
  }

  uint32_t parsedPages = 0;
  bool hitMaxPages = false;
  bool aborted = false;
  bool serializeFailed = false;

  const std::function<void(std::unique_ptr<Page>)> emit = [this, &lut, &lutSize, &lutCapacity, &hitMaxPages,
                                                           &serializeFailed, &parsedPages, &maxPages, skipPages, reflow,
                                                           replayChanged, &parser](std::unique_ptr<Page> page) {
    if (hitMaxPages) return;

    parsedPages++;

    if (replayChanged && parser.requiresImageRebuild()) *replayChanged = true;
    if (parsedPages <= skipPages || (replayChanged && *replayChanged)) {
      return;
    }

    if (reflow && reflow->boundary) {
      if (page->sourceEnd <= reflow->boundary) ++reflow->nextPage;
      if (page->sourceEnd >= reflow->boundary) reflow->boundary = 0;
    }

    // Serialize new page
    const uint32_t position = file_.position();
#ifndef ARDUINO
    if (failSerializeInterval_ > 0 && ++failSerializeCounter_ % failSerializeInterval_ == 0) {
      LOG_ERR(TAG, "Simulated serialize failure (page %u)", pageCount_);
      serializeFailed = true;
      hitMaxPages = true;
      return;
    }
#endif
    if (!page->serialize(file_)) {
      LOG_ERR(TAG, "Failed to serialize page %u, stopping", pageCount_);
      serializeFailed = true;
      hitMaxPages = true;
      return;
    }

    if (lutSize == lutCapacity) {
      const size_t next = lutCapacity ? lutCapacity * 2 : 64;
      if (next < lutCapacity || next > SIZE_MAX / sizeof(uint32_t)
#ifdef ARDUINO
          || next * sizeof(uint32_t) > heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)
#endif
      ) {
        serializeFailed = hitMaxPages = true;
        return;
      }
      std::unique_ptr<uint32_t[]> grown(new (std::nothrow) uint32_t[next]);
      if (!grown) {
        serializeFailed = hitMaxPages = true;
        return;
      }
      if (lutSize) std::memcpy(grown.get(), lut.get(), lutSize * sizeof(uint32_t));
      lut = std::move(grown);
      lutCapacity = next;
    }
    lut[lutSize++] = position;
    pageCount_++;
    LOG_DBG(TAG, "Page %u cached", pageCount_ - 1);

#ifdef ARDUINO
    if (pageCount_ % 10 == 0 && esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
#endif

    if (maxPages > 0 && pageCount_ >= maxPages) {
      hitMaxPages = true;
    }
  };
  const auto abort = trackCancellation(shouldAbort, aborted);
  bool success = parser.parsePages(emit, maxPages, abort);
  while (success && !aborted && reflow && reflow->boundary && hitMaxPages && !serializeFailed &&
         parser.hasMoreContent()) {
    const uint16_t chunk = page_cache::extensionChunk(pageCount_, DEFAULT_CACHE_CHUNK);
    if (!chunk) break;
    maxPages = pageCount_ + chunk;
    hitMaxPages = false;
    if (parser.canResume()) {
      success = parser.parsePages(emit, chunk, abort);
    } else {
      // Rebuild the unpublished generation when the parser cannot retain the next window.
      parser.reset();
      if (!file_.seek(lut[0]) || !file_.truncate(lut[0])) {
        success = false;
        break;
      }
      lutSize = 0;
      parsedPages = 0;
      pageCount_ = 0;
      reflow->nextPage = 0;
      success = parser.parsePages(emit, maxPages, abort);
    }
  }

  if (success && !serializeFailed && abort) abort();

  // A placeholder can move text across the boundary of the cached prefix.
  if (replayChanged) {
    *replayChanged = success && !aborted && !serializeFailed && (*replayChanged || parser.requiresImageRebuild());
  }
  const bool incomplete = parser.hasMoreContent() && !hitMaxPages;
  if (serializeFailed || !success || aborted || (replayChanged && *replayChanged) ||
      (incomplete && (requireCompleteParse || pageCount_ == skipPages)) ||
      (reflow && reflow->boundary && parser.hasMoreContent())) {
    if (skipPages && file_.position() > appendStart && !file_.truncate(appendStart)) {
      LOG_ERR(TAG, "Failed to remove uncommitted page data");
    }
    file_.close();
    parser.reset();
    if (skipPages == 0) {
      pageCount_ = 0;
      isPartial_ = false;
      bytesConsumed_ = 0;
      totalBytes_ = 0;
      SdMan.remove(storagePath_.c_str());
    } else {
      pageCount_ = oldHeader.pageCount;
      isPartial_ = oldHeader.partial != 0;
      lutOffset_ = oldHeader.lutOffset;
      bytesConsumed_ = oldHeader.bytesConsumed;
      totalBytes_ = oldHeader.totalBytes;
    }
    if (aborted && !serializeFailed) {
      LOG_INF(TAG, "Aborted during parsing");
    } else {
      LOG_ERR(TAG, "Parsing failed with %u pages (extend=%d)", pageCount_, skipPages > 0);
    }
    return false;
  }

  isPartial_ = parser.hasMoreContent();
  bytesConsumed_ = parser.bytesConsumed();
  totalBytes_ = parser.totalBytes();
  const bool imageRetryRequired = parser.requiresImageRebuild();

  if (skipPages > 0 && oldPageCount > 0) {
    // Disk-to-disk LUT copy for cold extend: copy old entries then append new
    const uint32_t newLutOffset = file_.position();
    constexpr size_t kCopyBuf = 256;
    uint8_t copyBuf[kCopyBuf];
    uint32_t remaining = oldPageCount * static_cast<uint32_t>(sizeof(uint32_t));
    uint32_t srcPos = oldLutOffset;
    uint32_t dstPos = newLutOffset;
    bool copyOk = true;
    while (remaining > 0) {
      uint32_t toRead = remaining < kCopyBuf ? remaining : kCopyBuf;
      if (!file_.seek(srcPos) || file_.read(copyBuf, toRead) != toRead || !file_.seek(dstPos) ||
          file_.write(copyBuf, toRead) != toRead) {
        copyOk = false;
        break;
      }
      srcPos += toRead;
      dstPos += toRead;
      remaining -= toRead;
    }
    if (!copyOk) {
      file_.close();
      parser.reset();
      pageCount_ = oldHeader.pageCount;
      isPartial_ = oldHeader.partial != 0;
      lutOffset_ = oldHeader.lutOffset;
      bytesConsumed_ = oldHeader.bytesConsumed;
      totalBytes_ = oldHeader.totalBytes;
      return false;
    }
    // Append new entries and update header
    bool writeOk = true;
    for (size_t i = 0; i < lutSize; ++i) {
      writeOk = writeOk && serialization::writePodChecked(file_, lut[i]);
    }
    writeOk = writeOk && file_.sync();
    const bool closed = file_.close();
    writeOk = writeOk && closed;
    CacheHeader committed;
    committed.pageCount = pageCount_;
    committed.partial = isPartial_;
    committed.lutOffset = newLutOffset;
    committed.bytesConsumed = bytesConsumed_;
    committed.totalBytes = totalBytes_;
    committed.imageRetry = imageRetryRequired;
#ifndef ARDUINO
    if (failHeaderCommitOnce_) {
      failHeaderCommitOnce_ = false;
      writeOk = false;
    }
#endif
    writeOk = writeOk && appendRecord(cachePath_, kLogCommit, generation_, &committed);
    if (!writeOk) {
      parser.reset();
      pageCount_ = oldHeader.pageCount;
      isPartial_ = oldHeader.partial != 0;
      lutOffset_ = oldHeader.lutOffset;
      bytesConsumed_ = oldHeader.bytesConsumed;
      totalBytes_ = oldHeader.totalBytes;
      imageRetryRequired_ = oldHeader.imageRetry != 0;
      return false;
    }
    previousLutOffset_ = oldLutOffset;
    lutOffset_ = newLutOffset;
    imageRetryRequired_ = imageRetryRequired;
    file_.close();
    LOG_INF(TAG, "Created in %lu ms: %u pages, partial=%d", millis() - startMs, pageCount_, isPartial_);
    return true;
  } else if (!writeLut(lut.get(), lutSize, imageRetryRequired)) {
    file_.close();
    parser.reset();
    if (skipPages == 0) {
      pageCount_ = 0;
      isPartial_ = false;
      bytesConsumed_ = 0;
      totalBytes_ = 0;
    } else {
      pageCount_ = skipPages;
    }
    if (skipPages == 0) SdMan.remove(storagePath_.c_str());
    return false;
  }

  const bool synced = file_.sync();
  const bool closed = file_.close();
  if (!synced || !closed) {
    parser.reset();
    SdMan.remove(storagePath_.c_str());
    return false;
  }
  imageRetryRequired_ = imageRetryRequired;
  LOG_INF(TAG, "Created in %lu ms: %u pages, partial=%d", millis() - startMs, pageCount_, isPartial_);
  return true;
}

bool PageCache::extend(ContentParser& parser, uint16_t additionalPages, const AbortCallback& shouldAbort, bool required,
                       PageTurn* turn) {
  if (!isPartial_) {
    LOG_INF(TAG, "Cache is complete, nothing to extend");
    return true;
  }

  const uint16_t chunk = page_cache::extensionChunk(pageCount_, additionalPages);
  const uint32_t currentPages = pageCount_;
  if (chunk == 0) {
    LOG_ERR(TAG, "Cache reached the page-count limit (%u)", pageCount_);
    return false;
  }

  if (!hasGeneration_) {
    parser.reset();
    return create(parser, config_, pageCount_ + chunk, 0, shouldAbort, !required, turn);
  }

  if (parser.canResume()) {
    // HOT PATH: Parser has live session from previous extend, just append new pages.
    // No re-parsing — O(chunk) work instead of O(totalPages).
    // Uses disk-to-disk LUT copy with small buffer to avoid large heap allocations
    // that fragment memory on spines with thousands of pages.
    LOG_INF(TAG, "Hot extend from %u pages (+%u)", currentPages, static_cast<unsigned>(chunk));

    bool opened = false;
    for (int attempt = 0; attempt < 3; attempt++) {
      if (attempt > 0) delay(50);
      file_ = SdMan.open(storagePath_.c_str(), O_RDWR);
      if (file_) {
        opened = true;
        break;
      }
    }
    if (!opened) {
      LOG_ERR(TAG, "Failed to open cache file for hot extend");
      return false;
    }

    // Read current LUT position from header
    CacheHeader header;
    const bool read = readCacheHeader(file_, header);
    header.pageCount = pageCount_;
    header.partial = isPartial_;
    header.lutOffset = lutOffset_;
    header.bytesConsumed = bytesConsumed_;
    header.totalBytes = totalBytes_;
    header.imageRetry = imageRetryRequired_;
    if (!read || header.version != CACHE_FILE_VERSION || !hasValidLutSpan(header, file_.size())) {
      LOG_ERR(TAG, "Invalid header for hot extend");
      file_.close();
      return false;
    }
    const uint32_t oldLutOffset = header.lutOffset;
    const auto restoreCommittedState = [this, &header]() {
      pageCount_ = header.pageCount;
      isPartial_ = header.partial != 0;
      lutOffset_ = header.lutOffset;
      bytesConsumed_ = header.bytesConsumed;
      totalBytes_ = header.totalBytes;
      imageRetryRequired_ = header.imageRetry != 0;
    };

    if (!file_.seekEnd()) {
      file_.close();
      return false;
    }

    const uint32_t pagesBefore = pageCount_;
    const uint32_t oldPageCount = pageCount_;
    uint32_t newOffsets[50];
    uint16_t newCount = 0;
    bool hitMaxPages = false;
    bool serializeFailed = false;
    bool cancelled = false;
    const auto abort = trackCancellation(shouldAbort, cancelled);
    bool parseOk = parser.parsePages(
        [this, &newOffsets, &newCount, &hitMaxPages, &serializeFailed](std::unique_ptr<Page> page) {
          if (hitMaxPages || newCount >= 50) return;
          const uint32_t position = file_.position();
#ifndef ARDUINO
          if (failSerializeInterval_ > 0 && ++failSerializeCounter_ % failSerializeInterval_ == 0) {
            LOG_ERR(TAG, "Simulated serialize failure (page %u)", pageCount_);
            serializeFailed = true;
            hitMaxPages = true;
            return;
          }
#endif
          if (!page->serialize(file_)) {
            LOG_ERR(TAG, "Failed to serialize page %u, stopping", pageCount_);
            serializeFailed = true;
            hitMaxPages = true;
            return;
          }
          newOffsets[newCount++] = position;
          pageCount_++;
        },
        chunk, abort);

    if (abort && abort()) {
      parser.reset();
      file_.close();
      restoreCommittedState();
      return false;
    }

    if (serializeFailed) {
      parser.reset();
      file_.close();
      restoreCommittedState();
      LOG_ERR(TAG, "Page serialization failed; previous cache state preserved");
      return false;
    }

    if (!page_cache::hotExtendShouldCommit(parseOk, pageCount_ != pagesBefore) ||
        (pageCount_ == pagesBefore && parser.hasMoreContent())) {
      parser.reset();
      file_.close();
      LOG_ERR(TAG, "Hot extend failed with no new pages");
      return false;
    }

    isPartial_ = page_cache::hotExtendIsPartial(parseOk, parser.hasMoreContent());
    bytesConsumed_ = parser.bytesConsumed();
    totalBytes_ = parser.totalBytes();
    const bool imageRetryRequired = imageRetryRequired_ || parser.requiresImageRebuild();

    // Copy old LUT entries to after the new pages using a small buffer (no heap alloc)
    const uint32_t newLutOffset = file_.position();
    {
      constexpr size_t kCopyBuf = 256;
      uint8_t buf[kCopyBuf];
      uint32_t remaining = oldPageCount * static_cast<uint32_t>(sizeof(uint32_t));
      uint32_t srcPos = oldLutOffset;
      uint32_t dstPos = newLutOffset;
      while (remaining > 0) {
        uint32_t toRead = remaining < kCopyBuf ? remaining : kCopyBuf;
        if (!file_.seek(srcPos)) {
          parser.reset();
          LOG_ERR(TAG, "LUT copy seek failed at %u", srcPos);
          file_.close();
          restoreCommittedState();
          return false;
        }
        const size_t n = file_.read(buf, toRead);
        if (n != toRead || !file_.seek(dstPos) || file_.write(buf, n) != n) {
          parser.reset();
          LOG_ERR(TAG, "LUT copy failed at %u", srcPos);
          file_.close();
          restoreCommittedState();
          return false;
        }
        srcPos += static_cast<uint32_t>(n);
        dstPos += static_cast<uint32_t>(n);
        remaining -= static_cast<uint32_t>(n);
      }
    }

    // Append new LUT entries and update header
    bool writeOk = file_.seek(newLutOffset + oldPageCount * static_cast<uint32_t>(sizeof(uint32_t)));
    for (uint16_t i = 0; i < newCount; i++) {
      writeOk = writeOk && serialization::writePodChecked(file_, newOffsets[i]);
    }

    writeOk = writeOk && file_.sync();
    const bool closed = file_.close();
    writeOk = writeOk && closed;
    CacheHeader committed;
    committed.pageCount = pageCount_;
    committed.partial = isPartial_;
    committed.lutOffset = newLutOffset;
    committed.bytesConsumed = bytesConsumed_;
    committed.totalBytes = totalBytes_;
    committed.imageRetry = imageRetryRequired;
#ifndef ARDUINO
    if (failHeaderCommitOnce_) {
      failHeaderCommitOnce_ = false;
      writeOk = false;
    }
#endif
    writeOk = writeOk && appendRecord(cachePath_, kLogCommit, generation_, &committed);
    if (!writeOk) {
      parser.reset();
      restoreCommittedState();
      return false;
    }
    previousLutOffset_ = oldLutOffset;
    lutOffset_ = newLutOffset;
    imageRetryRequired_ = imageRetryRequired;
    file_.close();
    LOG_INF(TAG, "Hot extend done: %u pages, partial=%d", pageCount_, isPartial_);
    return true;
  }

  if (imageRetryRequired_) {
    LOG_INF(TAG, "Cold image retry deferred to the next ordinary cache load");
    return false;
  }

  // COLD PATH: Fresh parser (after exit/reboot) — re-parse from start, skip
  // cached pages, then append the next chunk. This is slower than hot resume,
  // but it must remain correct for interrupted large books.
  const uint32_t targetPages = pageCount_ + chunk;
  LOG_INF(TAG, "Cold extend from %u to %u pages", currentPages, targetPages);

  parser.reset();
  const bool result = create(parser, config_, targetPages, currentPages, shouldAbort, !required, turn);

  // No forward progress AND parser has no more content → content is truly finished.
  // Without the hasMoreContent() check, an aborted extend (timeout/memory pressure)
  // would permanently mark the chapter as complete, truncating it.
  if (result && pageCount_ <= currentPages && !parser.hasMoreContent()) {
    LOG_INF(TAG, "No progress during extend (%u pages), marking complete", pageCount_);
    isPartial_ = false;
  }

  return result;
}

static std::unique_ptr<Page> readCachedPage(FsFile& file_, const std::string& path, uint32_t count,
                                            uint32_t committedLut, bool partial, uint32_t pageNum) {
  if (pageNum >= count) {
    LOG_ERR(TAG, "Page %u out of range (max %u)", pageNum, count);
    return nullptr;
  }

  for (int attempt = 0; attempt < 3; attempt++) {
    if (attempt > 0) delay(50);

    if (!SdMan.openFileForRead("CACHE", path, file_)) {
      continue;
    }

    const size_t fileSize = file_.size();

    CacheHeader header;
    const bool read = readCacheHeader(file_, header);
    if (committedLut) {
      header.pageCount = count;
      header.lutOffset = committedLut;
      header.partial = partial;
    }
    if (!read || header.version != CACHE_FILE_VERSION || pageNum >= header.pageCount ||
        !hasValidLutSpan(header, fileSize)) {
      LOG_ERR(TAG, "Invalid cache header while loading page");
      file_.close();
      continue;
    }
    const uint32_t lutOffset = header.lutOffset;

    // Validate LUT offset and requested LUT entry
    const size_t lutEntryEnd = static_cast<size_t>(lutOffset) + (static_cast<size_t>(pageNum) + 1) * sizeof(uint32_t);
    if (lutEntryEnd > fileSize) {
      LOG_ERR(TAG, "Invalid LUT offset: %u (file size: %zu)", lutOffset, fileSize);
      file_.close();
      continue;
    }

    // Read this page's start and the following page's start. The next LUT
    // entry (or LUT start for the final page) is the exact record boundary.
    if (!file_.seek(lutOffset + static_cast<size_t>(pageNum) * sizeof(uint32_t))) {
      file_.close();
      continue;
    }
    uint32_t pagePos = 0;
    if (!serialization::readPodChecked(file_, pagePos)) {
      file_.close();
      continue;
    }
    uint32_t pageEnd = lutOffset;
    if (pageNum + 1 < header.pageCount && !serialization::readPodChecked(file_, pageEnd)) {
      file_.close();
      continue;
    }

    if (pagePos < kHeaderSize || pagePos >= pageEnd || pageEnd > lutOffset) {
      LOG_ERR(TAG, "Invalid page span: %u..%u (LUT offset: %u)", pagePos, pageEnd, lutOffset);
      file_.close();
      continue;
    }

    if (!file_.seek(pagePos)) {
      file_.close();
      continue;
    }
    auto page = Page::deserialize(file_);
    const uint32_t recordEnd = file_.position();
    file_.close();

    if (page && recordEnd <= pageEnd) return page;
    if (page) {
      LOG_ERR(TAG, "Page %u record overruns boundary: ended at %u, boundary %u", pageNum, recordEnd, pageEnd);
    }
  }

  return nullptr;
}

std::unique_ptr<Page> PageCache::loadPage(uint32_t pageNum) {
  return readCachedPage(file_, storagePath_, pageCount_, hasGeneration_ ? lutOffset_ : 0, isPartial_, pageNum);
}

void PageCache::Snapshot::capture(const PageCache& cache) {
  if (path_ != cache.storagePath_) path_ = cache.storagePath_;
  count_ = cache.pageCount_;
  lut_ = cache.hasGeneration_ ? cache.lutOffset_ : 0;
  partial_ = cache.isPartial_;
}

std::unique_ptr<Page> PageCache::Snapshot::loadPage(uint32_t pageNum) const {
  FsFile file;
  return readCachedPage(file, path_, count_, lut_, partial_, pageNum);
}

PageCache::ProbeResult PageCache::probe(const std::string& cachePath, const RenderConfig& config,
                                        const AbortCallback& shouldAbort) {
  ProbeResult result;

  FsFile file;
  std::string selected;
  LogRecord committed{};
  result.lookupFailed = !resolveCachePath(cachePath, selected, committed, shouldAbort);
  if (result.lookupFailed || selected.empty()) return result;
  if (!SdMan.openFileForRead("PROBE", selected, file)) {
    result.lookupFailed = !SdMan.isMissing(selected.c_str());
    result.imageRetry = result.lookupFailed && (committed.flags & 2);
    return result;
  }

  const size_t fileSize = file.size();
  if (fileSize < kHeaderSize) {
    file.close();
    return result;
  }

  CacheHeader header;
  const bool read = readCacheHeader(file, header);
  applyRecord(committed, header);
  if (!read || header.version != CACHE_FILE_VERSION || config != header.config || !hasValidLutSpan(header, fileSize)) {
    result.lookupFailed = !read && file.position() < kHeaderSize;
    result.imageRetry = result.lookupFailed && header.imageRetry != 0;
    file.close();
    return result;
  }

  result.pageCount = header.pageCount;
  result.partial = header.partial != 0;
  result.imageRetry = header.imageRetry != 0;

  file.close();
  result.valid = true;
  return result;
}

bool PageCache::clear() const {
  uint32_t generation = 0;
  return appendRecord(cachePath_, kLogClear, generation);
}

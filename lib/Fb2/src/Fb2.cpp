/**
 * Fb2.cpp
 *
 * FictionBook 2.0 XML e-book handler implementation for PapyriX Reader
 */

#include "Fb2.h"

#include <Bitmap.h>
#include <BookCacheFiles.h>
#include <CoverHelpers.h>
#include <EncodingDetector.h>
#include <ExpatEncodingHandler.h>
#include <FileFingerprint.h>
#include <FsHelpers.h>
#include <ImageConverter.h>
#include <Logging.h>
#include <RenderConfig.h>
#include <Utf8.h>
#include <ZipFile.h>
#include <blocks/ImageBlock.h>
#include <esp_heap_caps.h>
#include <uzlib.h>

#include <algorithm>

#include "Base64Decoder.h"

#define TAG "FB2"
#include <SDCardManager.h>
#include <Serialization.h>

#include <cstring>
#include <string_view>

namespace {
constexpr uint8_t kMetaCacheVersion = 11;
constexpr char kMetaCacheFile[] = "/meta.bin";
constexpr char kImageIndex[] = "/images.idx";
constexpr size_t kImageBuckets = 64;
constexpr size_t kImageHeaderSize = (2 + kImageBuckets) * sizeof(uint32_t);
// Limit a single expanded FB2 to 64 MiB.
constexpr size_t kMaxExpandedFb2Bytes = 64 * 1024 * 1024;

uint32_t bookFingerprint(const std::string& path) {
  const uint32_t fingerprint = papyrix::fileFingerprint(path.c_str());
  return fingerprint ? papyrix::fingerprintOrSession(fingerprint ^ 0x46423203u) : 0;
}

uint32_t identifyArchive(ZipFile::Entry& entry, const std::string& path, size_t& expandedSize,
                         const std::function<bool()>& shouldAbort) {
  if (!entry.openUniqueSuffix(".fb2", expandedSize, shouldAbort)) return 0;
  if (!expandedSize || expandedSize > kMaxExpandedFb2Bytes) {
    LOG_ERR(TAG, "Invalid expanded FB2 size: %zu bytes", expandedSize);
    return 0;
  }
  const uint32_t archiveFingerprint = papyrix::fileFingerprint(path.c_str());
  if (!archiveFingerprint) return 0;
  using papyrix::file_fingerprint_detail::updateFnv1aValue;
  const uint32_t fingerprint =
      updateFnv1aValue(updateFnv1aValue(archiveFingerprint, entry.checksum()), static_cast<uint32_t>(expandedSize));
  return fingerprint ? fingerprint : 1;
}

std::string archiveCopyPath(const std::string& cache, uint32_t fingerprint) {
  return cache + "/" + papyrix::kFb2ArchiveCopyPrefix + std::to_string(fingerprint) + ".fb2";
}

StreamReadResult verifyCopy(FsFile& file, size_t remaining, uint32_t expected,
                            const std::function<bool()>& shouldAbort) {
  if (file.size() != remaining) return StreamReadResult::SizeMismatch;
  uint32_t crc = UINT32_MAX;
  uint8_t buffer[1024];
  unsigned chunks = 0;
  while (remaining) {
    if (shouldAbort && shouldAbort()) return StreamReadResult::Aborted;
    const size_t count = std::min(remaining, sizeof(buffer));
    if (file.read(buffer, count) != static_cast<int>(count)) return StreamReadResult::ReadError;
    crc = uzlib_crc32(buffer, count, crc);
    remaining -= count;
    if (++chunks % 16 == 0) delay(1);
  }
  return ~crc == expected ? StreamReadResult::Success : StreamReadResult::ChecksumMismatch;
}

size_t imageBucket(std::string_view id) { return std::hash<std::string_view>{}(id) % kImageBuckets; }

bool readImageIndexHeader(FsFile& file, uint32_t& fingerprint) {
  uint32_t size;
  return file && serialization::readPodChecked(file, fingerprint) && serialization::readPodChecked(file, size) &&
         size >= kImageHeaderSize && size == file.size();
}

std::string bookStem(const std::string& path, size_t slash) {
  const auto start = slash == std::string::npos ? 0 : slash + 1;
  const char* extension = FsHelpers::filenameExtension(path);
  const auto dot = extension ? static_cast<size_t>(extension - path.c_str()) : std::string::npos;
  return path.substr(start, dot != std::string::npos && dot > start ? dot - start : std::string::npos);
}
}  // namespace

std::string Fb2::metaCachePath() const { return cachePath + kMetaCacheFile; }

Fb2::Fb2(std::string filepath, const std::string& cacheDir)
    : filepath(std::move(filepath)), fileSize(0), loaded(false) {
  // Create cache key based on filepath (same as Epub/Xtc/Txt)
  cachePath = cacheDir + "/fb2_" + std::to_string(std::hash<std::string>{}(this->filepath));

  title = bookStem(this->filepath, this->filepath.rfind('/'));
}

struct Fb2::Scan {
  Fb2* book = nullptr;  // Index repair does not change the open book.
  XML_Parser parser = nullptr;
  int depth = 0;
  int binaryDepth = 0;
  size_t bomSkip = 0;
  uint32_t introStart = 0;
  static constexpr size_t kAuthorBytes = 128;
  struct NamePart {
    std::string text;
    bool truncated = false;
  };
  NamePart first, middle, last, nickname;
  NamePart* namePart = nullptr;
  bool authorsFull = false;
  bool legacyDeclaration = false;
  bool useDeclaration = false;
  FsFile index;
  uint32_t buckets[kImageBuckets] = {};
  bool metadataOnly = false;
  bool indexed = false;
};

bool Fb2::prepareArchive(const std::function<bool()>& shouldAbort, uint32_t reserveBytes) {
  const auto pending = cachePath + papyrix::kFb2ArchiveTemp;
  if (!papyrix::removeCacheFile(pending) || CoverHelpers::isAbortRequested(shouldAbort)) return false;

  ZipFile::Entry entry(filepath);
  size_t expandedSize;
  sourceFingerprint_ = identifyArchive(entry, filepath, expandedSize, shouldAbort);
  if (!sourceFingerprint_) return false;
  auto path = archiveCopyPath(cachePath, sourceFingerprint_);
  if (CoverHelpers::isAbortRequested(shouldAbort)) return false;
  FsFile cached = SdMan.open(path.c_str());
  const bool hadCache = !!cached;
  bool reusable = false;
  if (hadCache) {
    const auto result = verifyCopy(cached, expandedSize, entry.checksum(), shouldAbort);
    if (!cached.close() || result == StreamReadResult::Aborted || result == StreamReadResult::ReadError) return false;
    reusable = result == StreamReadResult::Success;
  } else if (!SdMan.isMissing(path.c_str())) {
    return false;
  }
  if (!reusable) {
    if ((hadCache && !papyrix::removeCacheFile(path)) ||
        !SdMan.removeMatchingFiles(cachePath.c_str(), papyrix::isFb2ArchiveCopy)) {
      return false;
    }
    setupCacheDir();
  }
  const uint64_t needed = static_cast<uint64_t>(reserveBytes) + (reusable ? 0 : expandedSize);
  if (needed && SdMan.freeBytes(needed) < needed) {
    cacheFull_ = true;
    LOG_ERR(TAG, "Not enough free SD space for FB2 archive");
    return false;
  }
  if (CoverHelpers::isAbortRequested(shouldAbort)) return false;
  if (!reusable) {
    FsFile output;
    const bool complete = SdMan.openFileForWrite(TAG, pending, output) &&
                          entry.read(output, 2048, nullptr, nullptr, shouldAbort) && output.sync();
    const bool closed = output && output.close();
    if (!complete || !closed || CoverHelpers::isAbortRequested(shouldAbort) ||
        !SdMan.rename(pending.c_str(), path.c_str())) {
      if (!papyrix::removeCacheFile(pending)) LOG_ERR(TAG, "Cannot remove incomplete FB2 copy");
      return false;
    }
  }
  extractedPath_ = std::move(path);
  return true;
}

bool Fb2::load(const std::function<bool()>& shouldAbort, uint32_t reserveBytes) {
  LOG_INF(TAG, "Loading FB2: %s", filepath.c_str());

  loaded = false;
  cacheFull_ = false;
  if (FsHelpers::isZippedFb2File(filepath.c_str())) {
    if (!prepareArchive(shouldAbort, reserveBytes)) return false;
  } else {
    if (!SdMan.exists(filepath.c_str())) return false;
    sourceFingerprint_ = papyrix::fingerprintOrSession(bookFingerprint(filepath));
  }
  const auto indexPath = cachePath + kImageIndex;
  FsFile index = SdMan.open(indexPath.c_str());
  uint32_t saved = 0;
  const bool matches = readImageIndexHeader(index, saved) && saved == sourceFingerprint_;
  index.close();
  bool sameSource = false;
  if (loadMetaCache(!matches, sameSource) && matches && !sectionOffsets_.empty()) {
    loaded = true;
    return true;
  }

  const auto removeOldLayout = [&]() {
    if (!saved || saved == sourceFingerprint_) return true;
    if (!papyrix::removeBookLayout(cachePath, true)) return false;
    const auto images = cachePath + "/images";
    const auto prefix = std::to_string(saved) + "_";
    return SdMan.removeMatchingFiles(images.c_str(), [&](std::string_view name) {
      if (name == "source.tmp") return true;
      if (name.substr(0, prefix.size()) != prefix) return false;
      if (name.size() >= 5 && name.substr(name.size() - 5) == ".part") name.remove_suffix(5);
      return name.size() >= 4 && name.substr(name.size() - 4) == ".bmp";
    });
  };
  const bool newCache = SdMan.isMissing(cachePath.c_str());
  if (newCache) setupCacheDir();

  const auto pending = indexPath + ".tmp";
  bool indexed = false;
  if (!parseXmlStream(&indexed, shouldAbort)) {
    SdMan.remove(pending.c_str());
    if (!CoverHelpers::isAbortRequested(shouldAbort)) LOG_ERR(TAG, "Failed to parse XML");
    return false;
  }
  if (!newCache && (!removeOldLayout() || (!sameSource && !papyrix::clearBookArtwork(cachePath)) ||
                    !papyrix::removeCacheFile(indexPath) || !papyrix::removeCacheFile(metaCachePath()))) {
    SdMan.remove(pending.c_str());
    return false;
  }

  filterNestedSections();

  const bool metaSaved = saveMetaCache();
  if (!metaSaved || !indexed || !SdMan.commitFile(pending.c_str(), indexPath.c_str())) {
    SdMan.remove(pending.c_str());
    LOG_ERR(TAG, "Failed to cache image offsets");
  } else if (!SdMan.removeMatchingFiles(cachePath.c_str(), papyrix::isFb2SectionCopy)) {
    LOG_ERR(TAG, "Failed to remove old section copies");
  }

  if (metaSaved) {
    std::vector<TocItem>().swap(tocItems_);
  } else {
    if (!papyrix::removeCacheFile(metaCachePath())) return false;
    tocItemCount_ = static_cast<uint16_t>(tocItems_.size());
  }

  loaded = true;
  LOG_INF(TAG, "Loaded FB2: %s (title: '%s', author: '%s', sections: %u)", filepath.c_str(), title.c_str(),
          author.c_str(), static_cast<unsigned int>(sectionOffsets_.size()));
  return true;
}

bool Fb2::loadMetadataOnly(const std::function<bool()>& shouldAbort) {
  LOG_INF(TAG, "Loading metadata only: %s", filepath.c_str());

  bool sameSource = false;
  if (FsHelpers::isZippedFb2File(filepath.c_str())) {
    if (!SdMan.isMissing(metaCachePath().c_str())) {
      ZipFile::Entry entry(filepath);
      size_t expandedSize;
      sourceFingerprint_ = identifyArchive(entry, filepath, expandedSize, shouldAbort);
      if (sourceFingerprint_ && loadMetaCache(true, sameSource)) {
        extractedPath_ = archiveCopyPath(cachePath, sourceFingerprint_);
        return true;
      }
    }
    title = bookStem(filepath, filepath.rfind('/'));
    author.clear();
    return false;
  }
  sourceFingerprint_ = bookFingerprint(filepath);
  if (!sourceFingerprint_) return false;
  if (loadMetaCache(true, sameSource)) return true;
  if (!parseXmlStream(nullptr, shouldAbort)) return false;
  if (!sameSource && !SdMan.isMissing(cachePath.c_str()) && !papyrix::clearBookArtwork(cachePath)) return false;

  saveMetaCache();
  return true;
}

void XMLCALL Fb2::startElement(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto& scan = *static_cast<Scan*>(userData);
  auto* self = scan.book;
  if (++scan.depth >= 100 || scan.binaryDepth) return;
  if (self && scan.depth == 1)
    self->prologBytes_ = static_cast<uint32_t>(XML_GetCurrentByteIndex(scan.parser)) + scan.bomSkip;

  // FB2 uses namespaces, strip prefix if present
  const char* tag = strrchr(name, ':');
  if (tag) {
    tag++;
  } else {
    tag = name;
  }

  // Skip binary content (base64-encoded images), but capture cover content-type
  if (strcmp(tag, "binary") == 0) {
    scan.binaryDepth = scan.depth;
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "id") != 0) continue;
      const auto start = XML_GetCurrentByteIndex(scan.parser);
      const auto length = strlen(atts[i + 1]);
      if (scan.indexed && start >= 0 && length && length <= UINT8_MAX &&
          static_cast<uint64_t>(start) + scan.bomSkip <= UINT32_MAX) {
        auto& head = scan.buckets[imageBucket({atts[i + 1], length})];
        const uint32_t pos = scan.index.position();
        scan.indexed = serialization::writePodChecked(scan.index, head) &&
                       serialization::writePodChecked(scan.index, static_cast<uint32_t>(start + scan.bomSkip)) &&
                       serialization::writePodChecked(scan.index, static_cast<uint8_t>(length)) &&
                       scan.index.write(atts[i + 1], length) == length;
        head = pos;
      }
      if (self && !self->coverRef.empty() && self->coverRef == atts[i + 1]) {
        self->coverBinaryOffset_ = start;
        for (int j = 0; atts[j]; j += 2) {
          if (strcmp(atts[j], "content-type") == 0) {
            self->coverContentType = atts[j + 1];
            break;
          }
        }
      }
      break;
    }
    return;
  }
  if (!self) return;

  if (self->inBody && !scan.introStart && strcmp(tag, "section") != 0) {
    const auto start = XML_GetCurrentByteIndex(scan.parser);
    if (start < 0 || static_cast<uint64_t>(start) + scan.bomSkip > UINT32_MAX) {
      XML_StopParser(scan.parser, XML_FALSE);
      return;
    }
    scan.introStart = static_cast<uint32_t>(start + scan.bomSkip);
  }

  // Track <title-info> to only collect metadata from it (not <document-info>)
  if (strcmp(tag, "title-info") == 0) {
    self->inTitleInfo = true;
  }

  // Description / Metadata (only from <title-info>)
  if (strcmp(tag, "book-title") == 0 && self->inTitleInfo) {
    self->inBookTitle = true;
    self->title.clear();
  } else if (strcmp(tag, "author") == 0 && self->inTitleInfo && !scan.authorsFull) {
    self->inAuthor = true;
    for (auto* part : {&scan.first, &scan.middle, &scan.last, &scan.nickname}) {
      part->text.clear();
      part->truncated = false;
    }
  } else if (self->inAuthor) {
    if (strcmp(tag, "first-name") == 0) scan.namePart = &scan.first;
    if (strcmp(tag, "middle-name") == 0) scan.namePart = &scan.middle;
    if (strcmp(tag, "last-name") == 0) scan.namePart = &scan.last;
    if (strcmp(tag, "nickname") == 0) scan.namePart = &scan.nickname;
  } else if (strcmp(tag, "lang") == 0 && self->inTitleInfo) {
    self->inLang = true;
    self->language.clear();
  } else if (strcmp(tag, "coverpage") == 0) {
    self->inCoverPage = true;
  } else if (strcmp(tag, "image") == 0 && self->inCoverPage) {
    // Look for l:href or href attribute
    if (atts) {
      for (int i = 0; atts[i]; i += 2) {
        const char* attrName = atts[i];
        const char* attrValue = atts[i + 1];

        // Handle both l:href and href
        const char* attr = strrchr(attrName, ':');
        if (attr)
          attr++;
        else
          attr = attrName;

        if ((strcmp(attr, "href") == 0 || strcmp(attrName, "l:href") == 0) && attrValue) {
          // Store the reference (remove # prefix)
          if (attrValue[0] == '#') {
            self->coverRef = attrValue + 1;
          } else {
            self->coverRef = attrValue;
          }
          LOG_INF(TAG, "Found cover reference: %s", self->coverRef.c_str());
          break;
        }
      }
    }
  } else if (strcmp(tag, "body") == 0) {
    self->bodyCount_++;
    self->inBody = !scan.metadataOnly && self->bodyCount_ == 1;
  } else if (strcmp(tag, "section") == 0 && self->inBody) {
    const auto start = XML_GetCurrentByteIndex(scan.parser);
    if (self->sectionCounter_ >= kMaxSections || start < 0 ||
        static_cast<uint64_t>(start) + scan.bomSkip > UINT32_MAX) {
      XML_StopParser(scan.parser, XML_FALSE);
      return;
    }
    const auto offset = static_cast<uint32_t>(start + scan.bomSkip);
    if (self->lastSectionDepth_) self->parentSections_.set(self->sectionCounter_ - 1);
    // Only a child section needs a separate range for the preceding text and images.
    if (scan.introStart && scan.introStart < offset) {
      auto& ranges = self->introductions_;
      if (ranges.size() == ranges.capacity() && heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) <
                                                    std::max<size_t>(1, ranges.size() * 2) * sizeof(SectionOffset)) {
        XML_StopParser(scan.parser, XML_FALSE);
        return;
      }
      ranges.push_back({scan.introStart, offset});
    }
    scan.introStart = 0;
    self->lastSectionDepth_ = scan.depth;
    self->sectionCounter_++;
    const bool shared = !self->sectionOffsets_.empty() && self->sectionOffsets_.back().startOffset == offset;
    const uint8_t omitted = shared ? self->omittedDepths_.back() : static_cast<uint8_t>(scan.depth - 3);
    self->omittedDepths_.push_back(omitted);
    self->sectionOffsets_.push_back({offset, 0});
  } else if (strcmp(tag, "title") == 0 && self->inBody && self->lastSectionDepth_ &&
             scan.depth == self->lastSectionDepth_ + 1 &&
             (self->tocItems_.empty() || self->tocItems_.back().sectionIndex != self->sectionCounter_ - 1)) {
    self->inSectionTitle_ = true;
    self->sectionTitleDepth_ = scan.depth;
    self->currentSectionTitle_.clear();
  }
}

void XMLCALL Fb2::endElement(void* userData, const XML_Char* name) {
  auto& scan = *static_cast<Scan*>(userData);
  auto* self = scan.book;
  const int depth = scan.depth--;
  if (depth == scan.binaryDepth) scan.binaryDepth = 0;
  if (!self || depth >= 100 || scan.binaryDepth) return;

  // FB2 uses namespaces, strip prefix if present
  const char* tag = strrchr(name, ':');
  if (tag) {
    tag++;
  } else {
    tag = name;
  }
  if (self->inBody && strcmp(tag, "section") == 0) {
    scan.introStart = 0;
    if (depth != self->lastSectionDepth_) return;
    const auto end = XML_GetCurrentByteIndex(scan.parser);
    const int count = XML_GetCurrentByteCount(scan.parser);
    if (end < 0 || count < 0 || static_cast<uint64_t>(end) + count + scan.bomSkip > UINT32_MAX) {
      XML_StopParser(scan.parser, XML_FALSE);
      return;
    }
    self->sectionOffsets_.back().endOffset = static_cast<uint32_t>(static_cast<uint64_t>(end) + count + scan.bomSkip);
    self->lastSectionDepth_ = 0;
    return;
  }

  if (strcmp(tag, "title-info") == 0) {
    self->inTitleInfo = false;
    if (scan.metadataOnly) {
      XML_StopParser(scan.parser, XML_FALSE);
      return;
    }
  }

  if (strcmp(tag, "book-title") == 0) {
    self->inBookTitle = false;
  } else if (scan.namePart) {
    auto& part = scan.namePart->text;
    part.erase(part.find_last_not_of(" \r\n\t") + 1);
    scan.namePart = nullptr;
  } else if (strcmp(tag, "author") == 0 && self->inAuthor) {
    auto& authors = self->author;
    const bool named = !scan.first.text.empty() || !scan.middle.text.empty() || !scan.last.text.empty();
    const char* separator = authors.empty() ? "" : ", ";
    for (const auto* part : {&scan.first, &scan.middle, &scan.last, &scan.nickname}) {
      const auto& text = part->text;
      if (text.empty() || (named && part == &scan.nickname)) continue;
      const auto available = Scan::kAuthorBytes - authors.size();
      const size_t space = strlen(separator);
      size_t n = available > space ? std::min(available - space, text.size()) : 0;
      while (n && n < text.size() && (static_cast<unsigned char>(text[n]) & 0xc0) == 0x80) --n;
      scan.authorsFull = part->truncated || n < text.size();
      while (n && isspace(static_cast<unsigned char>(text[n - 1]))) --n;
      if (!n) break;
      authors += separator;
      authors.append(text, 0, n);
      if (scan.authorsFull) break;
      separator = " ";
    }
    self->inAuthor = false;
  } else if (strcmp(tag, "lang") == 0 && self->inLang) {
    self->inLang = false;
  } else if (strcmp(tag, "coverpage") == 0) {
    self->inCoverPage = false;
  } else if (strcmp(tag, "body") == 0) {
    self->inBody = false;
  } else if (strcmp(tag, "title") == 0 && self->inSectionTitle_ && depth == self->sectionTitleDepth_) {
    self->inSectionTitle_ = false;

    // Trim whitespace and replace newlines with spaces
    std::string& t = self->currentSectionTitle_;
    if (t.size() > 256) utf8RemoveLastChar(t);
    for (size_t i = 0; i < t.size(); i++) {
      if (t[i] == '\n' || t[i] == '\r') {
        t[i] = ' ';
      }
    }
    // Trim leading whitespace
    size_t start = 0;
    while (start < t.size() && isspace(static_cast<unsigned char>(t[start]))) {
      start++;
    }
    // Trim trailing whitespace
    size_t end = t.size();
    while (end > start && isspace(static_cast<unsigned char>(t[end - 1]))) {
      end--;
    }
    if (start > 0 || end < t.size()) {
      t = t.substr(start, end - start);
    }

    if (!t.empty()) {
      self->tocItems_.push_back({t, self->sectionCounter_ - 1});
    }
  }
}

void XMLCALL Fb2::characterData(void* userData, const XML_Char* s, int len) {
  auto& scan = *static_cast<Scan*>(userData);
  if (scan.binaryDepth) return;
  auto* self = scan.book;

  // Collect section title text for TOC
  if (self->inSectionTitle_ && self->currentSectionTitle_.size() <= 256) {
    self->currentSectionTitle_.append(s, std::min<size_t>(len, 257 - self->currentSectionTitle_.size()));
  }

  // Extract metadata based on current context
  if (self->inBookTitle) {
    self->title.append(s, len);
  } else if (self->inLang) {
    self->language.append(s, len);
  } else if (scan.namePart && !scan.namePart->truncated) {
    auto& part = scan.namePart->text;
    std::string_view text(s, len);
    if (part.empty()) {
      const auto start = text.find_first_not_of(" \r\n\t");
      if (start == std::string_view::npos) return;
      text.remove_prefix(start);
    }
    const auto count = std::min(text.size(), Scan::kAuthorBytes + 1 - part.size());
    part.append(text.data(), count);
    scan.namePart->truncated = text.find_first_not_of(" \r\n\t", count) != std::string_view::npos;
  }
}

bool Fb2::parseXmlStream(bool* indexed, const std::function<bool()>& shouldAbort) {
  LOG_INF(TAG, "Starting streaming XML parse");

  parentSections_.reset();
  uint8_t buffer[4096];
  bool useDeclaration = false;
  for (;;) {
    sectionCounter_ = 0;
    sectionOffsets_.clear();
    omittedDepths_.clear();
    introductions_.clear();
    lastSectionDepth_ = 0;
    tocItems_.clear();
    tocLut_.clear();
    tocItemCount_ = 0;
    bodyCount_ = 0;
    inBody = inSectionTitle_ = false;
    inTitleInfo = inBookTitle = inLang = inCoverPage = false;
    inAuthor = false;
    currentSectionTitle_.clear();
    sectionTitleDepth_ = 0;
    prologBytes_ = 0;
    coverBinaryOffset_ = -1;
    coverRef.clear();
    coverContentType.clear();
    title.clear();
    author.clear();
    language.clear();

    Scan scan;
    scan.book = this;
    scan.metadataOnly = !indexed;
    scan.useDeclaration = useDeclaration;
    if (!scanBook(scan, buffer, sizeof(buffer), shouldAbort)) {
      if (useDeclaration || !scan.useDeclaration) return false;
      useDeclaration = true;
      parentSections_.reset();
      continue;
    }
    if (indexed) *indexed = scan.indexed;
    break;
  }
  if (coverBinaryOffset_ >= 0) coverBinaryOffset_ += static_cast<int64_t>(bomSkip_);
  postProcessMetadata();
  return true;
}

bool Fb2::scanBook(Scan& scan, uint8_t* buffer, size_t chunkSize, const std::function<bool()>& shouldAbort) const {
  FsFile file;
  if (!SdMan.openFileForRead(TAG, getSourcePath(), file)) return false;
  int peekBytes = 0;
  if (scan.book) {
    scan.book->fileSize = file.size();
    peekBytes = file.read(buffer, chunkSize);
    if (peekBytes <= 0) {
      file.close();
      return false;
    }
    // Some UTF-8 books declare a legacy encoding.
    const auto encoding = detectEncoding(buffer, peekBytes, scan.book->bomSkip_);
    scan.book->explicitEncoding_ = !scan.useDeclaration && encoding == Encoding::Utf8 ? "UTF-8" : nullptr;
  } else if (bomSkip_ && !file.seek(bomSkip_)) {
    file.close();
    return false;
  }
  scan.bomSkip = bomSkip_;
  scan.parser = XML_ParserCreate(explicitEncoding_);
  if (!scan.parser) {
    file.close();
    return false;
  }
  if (!scan.metadataOnly) {
    scan.indexed =
        SdMan.openFileForWrite(TAG, cachePath + kImageIndex + ".tmp", scan.index) &&
        serialization::writePodChecked(scan.index, sourceFingerprint_) &&
        serialization::writePodChecked(scan.index, uint32_t{0}) &&
        scan.index.write(reinterpret_cast<const uint8_t*>(scan.buckets), sizeof(scan.buckets)) == sizeof(scan.buckets);
  }
  XML_SetUserData(scan.parser, &scan);
  if (scan.book && explicitEncoding_ && !bomSkip_) {
    XML_SetXmlDeclHandler(scan.parser, [](void* data, const char*, const char* encoding, int) {
      static_cast<Scan*>(data)->legacyDeclaration = encoding && !encodingNameEquals(encoding, "utf-8");
    });
  }
  XML_SetUnknownEncodingHandler(scan.parser, expatUnknownEncodingHandler, nullptr);
  XML_SetElementHandler(scan.parser, startElement, endElement);
  if (scan.book) XML_SetCharacterDataHandler(scan.parser, characterData);
  const auto parser = scan.parser;
  bool success = true;
  while (peekBytes || file.available() > 0) {
    if (CoverHelpers::isAbortRequested(shouldAbort)) {
      success = false;
      break;
    }
    const int skip = peekBytes ? static_cast<int>(bomSkip_) : 0;
    const int bytesRead = peekBytes ? peekBytes - skip : file.read(buffer, chunkSize);
    peekBytes = 0;
    if (bytesRead <= 0) {
      success = false;
      break;
    }
    const int done = (file.available() == 0) ? 1 : 0;
    if (XML_Parse(parser, reinterpret_cast<const char*>(buffer + skip), bytesRead, done) == XML_STATUS_ERROR) {
      if (scan.metadataOnly && XML_GetErrorCode(parser) == XML_ERROR_ABORTED) break;
      // A long ASCII prefix can hide the declared encoding from the probe.
      if (scan.legacyDeclaration && XML_GetErrorCode(parser) == XML_ERROR_INVALID_TOKEN) {
        scan.useDeclaration = true;
        success = false;
        break;
      }
      LOG_ERR(TAG, "XML parse error: %s", XML_ErrorString(XML_GetErrorCode(parser)));
      success = false;
      break;
    }
  }

  file.close();
  XML_ParserFree(parser);
  if (success && scan.indexed) {
    const uint32_t size = scan.index.position();
    scan.indexed = scan.index.seek(sizeof(sourceFingerprint_)) && serialization::writePodChecked(scan.index, size) &&
                   scan.index.write(reinterpret_cast<const uint8_t*>(scan.buckets), sizeof(scan.buckets)) ==
                       sizeof(scan.buckets) &&
                   scan.index.sync();
  }
  if (scan.index && !scan.index.close()) scan.indexed = false;
  return success;
}

void Fb2::filterNestedSections() {
  if (parentSections_.none()) return;
  // A parent and its first leaf have the same position after compaction.
  size_t leaf = 0;
  size_t toc = 0;
  for (size_t i = 0; i < sectionOffsets_.size(); ++i) {
    while (toc < tocItems_.size() && tocItems_[toc].sectionIndex == static_cast<int>(i))
      tocItems_[toc++].sectionIndex = static_cast<int>(leaf);
    if (!parentSections_[i]) {
      omittedDepths_[leaf] = omittedDepths_[i];
      sectionOffsets_[leaf++] = sectionOffsets_[i];
    }
  }
  sectionOffsets_.resize(leaf);
  omittedDepths_.resize(leaf);
}

size_t Fb2::sectionBytes(size_t section, size_t* firstIntro) const {
  const auto& leaf = sectionOffsets_[section];
  const auto previousStart = section ? sectionOffsets_[section - 1].startOffset : 0;
  auto it = std::lower_bound(introductions_.begin(), introductions_.end(), previousStart,
                             [](const SectionOffset& range, uint32_t start) { return range.startOffset < start; });
  if (firstIntro) *firstIntro = static_cast<size_t>(it - introductions_.begin());
  size_t bytes = leaf.endOffset - leaf.startOffset;
  for (; it != introductions_.end() && it->endOffset <= leaf.startOffset; ++it)
    bytes += it->endOffset - it->startOffset;
  return bytes;
}

int Fb2::getSectionForTocEntry(int tocIndex) const {
  TocItem item = getTocItem(static_cast<uint16_t>(tocIndex));
  return item.sectionIndex;
}

void Fb2::postProcessMetadata() {
  // Clean up title (remove newlines and extra whitespace)
  while (!title.empty() && isspace(static_cast<unsigned char>(title.back()))) {
    title.pop_back();
  }
  while (!title.empty() && isspace(static_cast<unsigned char>(title.front()))) {
    title.erase(title.begin());
  }

  // Replace newlines in title with spaces
  for (size_t i = 0; i < title.size(); i++) {
    if (title[i] == '\n' || title[i] == '\r') {
      title[i] = ' ';
    }
  }

  // Trim language whitespace
  while (!language.empty() && isspace(static_cast<unsigned char>(language.back()))) {
    language.pop_back();
  }
  while (!language.empty() && isspace(static_cast<unsigned char>(language.front()))) {
    language.erase(language.begin());
  }

  LOG_INF(TAG, "XML parsing complete: title='%s', author='%s', lang='%s'", title.c_str(), author.c_str(),
          language.c_str());
}

bool Fb2::clearCache() const {
  if (!SdMan.exists(cachePath.c_str())) {
    LOG_INF(TAG, "Cache does not exist, no action needed");
    return true;
  }

  if (!SdMan.removeDir(cachePath.c_str())) {
    LOG_ERR(TAG, "Failed to clear cache");
    return false;
  }

  LOG_INF(TAG, "Cache cleared successfully");
  return true;
}

void Fb2::setupCacheDir() const {
  if (SdMan.exists(cachePath.c_str())) {
    return;
  }

  // Create directories recursively
  for (size_t i = 1; i < cachePath.length(); i++) {
    if (cachePath[i] == '/') {
      SdMan.mkdir(cachePath.substr(0, i).c_str());
    }
  }
  SdMan.mkdir(cachePath.c_str());
}

std::string Fb2::getCoverBmpPath() const { return cachePath + "/cover.bmp"; }

std::string Fb2::findCoverImage(const std::function<bool()>& shouldAbort,
                                const std::function<bool(const std::string&)>& accept) const {
  const auto slash = filepath.rfind('/');
  const auto directory = slash == std::string::npos ? std::string{} : filepath.substr(0, slash);
  return CoverHelpers::findCoverImage(directory, bookStem(filepath, slash), shouldAbort, accept);
}

namespace {
bool decodeBinary(FsFile& fb2File, uint32_t offset, const std::string& outputPath,
                  const std::function<bool()>& shouldAbort, uint32_t prologBytes, const char* encoding,
                  bool inlineImage, bool& retry) {
  FsFile outFile;
  if (!SdMan.openFileForWrite(TAG, outputPath, outFile)) {
    retry = true;
    return false;
  }
  // Parse the internal entity declarations with the fragment. Do not load external resources.
  XML_Parser parser = XML_ParserCreate(prologBytes ? encoding : "ISO-8859-1");
  if (!parser || (!prologBytes && !fb2File.seek(offset))) retry = true;
  size_t written = 0;
  const Base64Decoder::WriteCallback write = [&](const uint8_t* data, size_t size) {
    if (inlineImage && size > 512 * 1024 - written) return false;
    // pngle allocates its 32 KiB dictionary and inflater in one block.
    if (inlineImage && !written && size >= 3 && !memcmp(data, "\x89PN", 3) &&
        heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < 43 * 1024) {
      retry = true;
      return false;
    }
    if (outFile.write(data, size) != size) {
      retry = true;
      return false;
    }
    written += size;
    return true;
  };
  struct Payload {
    Base64Decoder decoder;
    const Base64Decoder::WriteCallback& write;
    XML_Parser parser;
  } payload{{}, write, parser};
  if (parser) {
    XML_SetUserData(parser, &payload);
    XML_SetUnknownEncodingHandler(parser, expatUnknownEncodingHandler, nullptr);
    XML_SetCharacterDataHandler(parser, [](void* user, const XML_Char* data, int n) {
      auto& p = *static_cast<Payload*>(user);
      p.decoder.feed(data, n, p.write);
    });
    XML_SetEndElementHandler(
        parser, [](void* user, const XML_Char*) { XML_StopParser(static_cast<Payload*>(user)->parser, XML_TRUE); });
  }
  bool success = false;
  while (!retry && !CoverHelpers::isAbortRequested(shouldAbort)) {
    const int chunk = prologBytes ? static_cast<int>(std::min<uint32_t>(prologBytes, 256)) : 256;
    auto* buf = static_cast<uint8_t*>(XML_GetBuffer(parser, chunk));
    if (!buf) {
      retry = true;
      break;
    }
    const int n = fb2File.read(buf, chunk);
    if (n <= 0) {
      if (n < 0 || fb2File.available()) retry = true;
      break;
    }
    const auto status = XML_ParseBuffer(parser, n, !prologBytes && !fb2File.available());
    if (status == XML_STATUS_ERROR) {
      if (XML_GetErrorCode(parser) == XML_ERROR_NO_MEMORY) retry = true;
      break;
    }
    if (prologBytes) {
      prologBytes -= static_cast<uint32_t>(n);
      if (!prologBytes && !fb2File.seek(offset)) retry = true;
      continue;
    }
    if (payload.decoder.failed()) break;
    if (status == XML_STATUS_SUSPENDED) {
      success = payload.decoder.finish(write) && written > 0;
      if (success && !outFile.sync()) {
        retry = true;
        success = false;
      }
      break;
    }
  }
  if (parser) XML_ParserFree(parser);
  if (!outFile.close()) {
    retry = true;
    success = false;
  }
  if (!success) SdMan.remove(outputPath.c_str());
  return success;
}
}  // namespace

uint32_t Fb2::imageOffset(const std::string& id, const std::function<bool()>& shouldAbort, bool repair,
                          bool& retry) const {
  const auto path = cachePath + kImageIndex;
  FsFile index;
  if (!SdMan.openFileForRead(TAG, path, index) && repair && SdMan.isMissing(path.c_str())) {
    const auto pending = path + ".tmp";
    Scan scan;
    uint8_t buffer[1024];
    if (scanBook(scan, buffer, sizeof(buffer), shouldAbort) && scan.indexed &&
        SdMan.commitFile(pending.c_str(), path.c_str())) {
      SdMan.openFileForRead(TAG, path, index);
    } else {
      SdMan.remove(pending.c_str());
    }
  }
  bool corrupt = false;
  const auto lookup = [&]() -> uint32_t {
    const size_t bucket = imageBucket(id);
    uint32_t saved, pos;
    retry = true;
    if (!readImageIndexHeader(index, saved) || saved != sourceFingerprint_ ||
        !index.seek((2 + bucket) * sizeof(uint32_t)) || !serialization::readPodChecked(index, pos))
      return 0;
    while (pos && !CoverHelpers::isAbortRequested(shouldAbort)) {
      uint32_t previous, offset;
      uint8_t length;
      char name[UINT8_MAX];
      if (pos < kImageHeaderSize || pos >= index.size() || index.size() - pos < 2 * sizeof(uint32_t) + 1) {
        corrupt = true;
        return 0;
      }
      if (!index.seek(pos) || !serialization::readPodChecked(index, previous) ||
          !serialization::readPodChecked(index, offset) || !serialization::readPodChecked(index, length))
        return 0;
      if (previous >= pos || !length || !offset || offset >= fileSize || length > index.size() - index.position()) {
        corrupt = true;
        return 0;
      }
      if (index.read(name, length) != length) return 0;
      if (imageBucket({name, length}) != bucket) {
        corrupt = true;
        return 0;
      }
      if (length == id.size() && memcmp(name, id.data(), length) == 0) {
        retry = false;
        return offset;
      }
      pos = previous;
    }
    retry = false;
    return 0;
  };
  const uint32_t offset = lookup();
  index.close();
  if (corrupt) SdMan.remove(path.c_str());
  return offset;
}

std::shared_ptr<ImageBlock> Fb2::loadImage(const std::string& id, const RenderConfig& config,
                                           const std::function<bool()>& shouldAbort, bool repair, bool& retry) const {
  const uint32_t offset = imageOffset(id, shouldAbort, repair, retry);
  if (!offset) return nullptr;
  const auto dir = cachePath + "/images";
  const auto path = dir + "/" + std::to_string(sourceFingerprint_) + "_" + std::to_string(offset) + "_" +
                    std::to_string(config.viewportWidth) + "x" + std::to_string(config.viewportHeight) + ".bmp";
  if (!SdMan.exists(path.c_str())) {
    FsFile source;
    if (!SdMan.ensureDirectoryExists(dir.c_str()) || !SdMan.openFileForRead(TAG, getSourcePath(), source)) {
      retry = true;
      return nullptr;
    }
    const auto temp = dir + "/source.tmp";
    const bool decoded = decodeBinary(source, offset, temp, shouldAbort, prologBytes_, explicitEncoding_, true, retry);
    source.close();
    if (!decoded) return nullptr;
    bool transient = false;
    ImageConvertConfig convert;
    convert.maxWidth = config.viewportWidth;
    convert.maxHeight = config.viewportHeight;
    convert.logTag = TAG;
    convert.shouldAbort = shouldAbort;
    convert.transientFailure = &transient;
    const bool converted = ImageConverterFactory::convertToBmp(temp, path, convert);
    SdMan.remove(temp.c_str());
    if (!converted) {
      if (transient) retry = true;
      return nullptr;
    }
  }
  FsFile file;
  if (!SdMan.openFileForRead(TAG, path, file)) {
    retry = true;
    return nullptr;
  }
  Bitmap bitmap(file, false);
  const auto status = bitmap.parseHeaders();
  const bool valid = status == BmpReaderError::Ok && bitmap.hasCompletePixelData() &&
                     bitmap.getWidth() <= config.viewportWidth && bitmap.getHeight() <= config.viewportHeight;
  file.close();
  if (!valid) {
    if (!Bitmap::isTransientError(status)) SdMan.remove(path.c_str());
    retry = true;
    return nullptr;
  }
  if (bitmap.getWidth() < 20 || bitmap.getHeight() < 20) return nullptr;
  return std::make_shared<ImageBlock>(path, bitmap.getWidth(), bitmap.getHeight());
}

bool Fb2::extractEmbeddedCover(const std::string& outputPath, const std::function<bool()>& shouldAbort,
                               bool* transientFailure) const {
  if (transientFailure) *transientFailure = false;
  if (CoverHelpers::isAbortRequested(shouldAbort) || coverRef.empty() || coverBinaryOffset_ < 0) return false;

  FsFile fb2File;
  if (!SdMan.openFileForRead("FB2", getSourcePath(), fb2File)) {
    if (transientFailure) *transientFailure = true;
    return false;
  }

  bool retry = false;
  const bool success = decodeBinary(fb2File, static_cast<uint32_t>(coverBinaryOffset_), outputPath, shouldAbort,
                                    prologBytes_, explicitEncoding_, false, retry);
  fb2File.close();
  if (transientFailure) *transientFailure = retry;
  return success;
}

bool Fb2::generateCoverBmp(const bool use1BitDithering, const std::function<bool()>& shouldAbort) const {
  const std::string coverBmpPath = getCoverBmpPath();
  const std::string failedMarkerPath = cachePath + "/.cover.failed";
  bool cancelled = false;
  const auto stop = [&]() {
    if (!cancelled && shouldAbort && shouldAbort()) cancelled = true;
    return cancelled;
  };
  if (stop()) return false;
  if (home_thumbnail::validateCover(coverBmpPath)) {
    SdMan.remove(failedMarkerPath.c_str());
    return true;
  }
  if (SdMan.exists(coverBmpPath.c_str())) SdMan.remove(coverBmpPath.c_str());
  if (SdMan.exists(failedMarkerPath.c_str())) return false;

  bool retry = false;
  bool external = false;
  const auto convert = [&](const std::string& path) {
    return CoverHelpers::convertImageToBmp(path, coverBmpPath, TAG, use1BitDithering, stop, &retry);
  };
  const auto source = findCoverImage([&]() { return retry || stop(); },
                                     [&](const std::string& path) {
                                       external = true;
                                       return convert(path);
                                     });
  const auto failed = [&]() {
    if (!external && !retry && !stop()) {
      FsFile marker;
      if (SdMan.openFileForWrite(TAG, failedMarkerPath, marker)) marker.close();
    }
    return false;
  };
  if (source.empty()) {
    if (retry || stop()) return false;
    setupCacheDir();
    const auto temp = cachePath + "/.cover-source.tmp";
    if (!extractEmbeddedCover(temp, stop, &retry)) return failed();
    const bool converted = convert(temp);
    SdMan.remove(temp.c_str());
    if (!converted) return failed();
  }
  if (stop()) {
    SdMan.remove(coverBmpPath.c_str());
    return false;
  }
  return home_thumbnail::validateCover(coverBmpPath);
}

uint32_t Fb2::rangeChecksum() const {
  using namespace papyrix::file_fingerprint_detail;
  uint32_t hash = updateFnv1aValue(kFnvBasis, prologBytes_);
  hash = updateFnv1aValue(hash, static_cast<uint32_t>(sectionOffsets_.size()));
  for (const auto& range : sectionOffsets_) hash = updateFnv1aValue(hash, range);
  for (const auto depth : omittedDepths_) hash = updateFnv1aValue(hash, depth);
  for (const auto& range : introductions_) hash = updateFnv1aValue(hash, range);
  return hash;
}

bool Fb2::loadMetaCache(bool metadataOnly, bool& sameSource) {
  const auto path = metaCachePath();
  FsFile file = SdMan.open(path.c_str());
  if (!file && (SdMan.isMissing(path.c_str()) || !SdMan.openFileForRead(TAG, path, file))) return false;

  uint8_t version;
  if (!serialization::readPodChecked(file, version) || version != kMetaCacheVersion) {
    LOG_ERR(TAG, "Meta cache version mismatch");
    file.close();
    return false;
  }
  uint32_t saved;
  if (!serialization::readPodChecked(file, saved) || saved != sourceFingerprint_) {
    file.close();
    return false;
  }
  sameSource = true;

  if (!serialization::readString(file, title) || !serialization::readString(file, author) ||
      !serialization::readString(file, coverRef) || !serialization::readString(file, language) ||
      !serialization::readString(file, coverContentType)) {
    LOG_ERR(TAG, "Failed to read meta cache strings");
    file.close();
    return false;
  }

  int64_t cachedOffset;
  if (!serialization::readPodChecked(file, cachedOffset)) {
    file.close();
    return false;
  }
  coverBinaryOffset_ = cachedOffset;

  uint32_t cachedFileSize;
  if (!serialization::readPodChecked(file, cachedFileSize)) {
    file.close();
    return false;
  }
  fileSize = cachedFileSize;
  if (metadataOnly) {
    file.close();
    return true;
  }

  uint16_t sectionCount;
  if (!serialization::readPodChecked(file, sectionCount) || sectionCount > kMaxSections) {
    file.close();
    return false;
  }
  sectionCounter_ = sectionCount;

  uint16_t tocItemCount;
  if (!serialization::readPodChecked(file, tocItemCount) || tocItemCount > kMaxSections ||
      heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < tocItemCount * sizeof(uint32_t)) {
    file.close();
    return false;
  }

  // Build compact LUT: record file offset for each TOC entry, skip the actual data
  tocItemCount_ = tocItemCount;
  // Release old capacity before reserving new (swap idiom clears capacity from previous load)
  std::vector<uint32_t>().swap(tocLut_);
  tocLut_.reserve(tocItemCount);
  for (uint16_t i = 0; i < tocItemCount; i++) {
    tocLut_.push_back(static_cast<uint32_t>(file.position()));
    int16_t dummyIdx;
    if (!serialization::skipString(file) || !serialization::readPodChecked(file, dummyIdx)) {
      tocLut_.clear();
      tocItemCount_ = 0;
      file.close();
      return false;
    }
  }

  auto readRanges = [&](std::vector<SectionOffset>& ranges, uint32_t count) {
    ranges.clear();
    if (count > (file.size() - file.position()) / sizeof(SectionOffset) ||
        count > heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / sizeof(SectionOffset))
      return false;
    ranges.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
      SectionOffset range;
      if (!serialization::readPodChecked(file, range) || range.startOffset >= range.endOffset ||
          range.endOffset > fileSize)
        return false;
      // Sections in one entity share the same source range.
      if (i && range.startOffset < ranges.back().endOffset &&
          (range.startOffset != ranges.back().startOffset || range.endOffset != ranges.back().endOffset))
        return false;
      ranges.push_back(range);
    }
    return true;
  };
  uint16_t sectionOffsetCount;
  uint32_t leadingCount, checksum;
  uint8_t forceUtf8;
  if (!serialization::readPodChecked(file, sectionOffsetCount) || sectionOffsetCount > sectionCount ||
      !readRanges(sectionOffsets_, sectionOffsetCount)) {
    file.close();
    return false;
  }
  omittedDepths_.resize(sectionOffsetCount);
  if ((sectionOffsetCount && file.read(omittedDepths_.data(), sectionOffsetCount) != sectionOffsetCount) ||
      !serialization::readPodChecked(file, prologBytes_) || prologBytes_ > fileSize ||
      !serialization::readPodChecked(file, forceUtf8) || forceUtf8 > 1 ||
      !serialization::readPodChecked(file, leadingCount) || !readRanges(introductions_, leadingCount) ||
      !serialization::readPodChecked(file, checksum) || checksum != rangeChecksum()) {
    file.close();
    return false;
  }
  explicitEncoding_ = forceUtf8 ? "UTF-8" : nullptr;

  file.close();
  return true;
}

bool Fb2::saveMetaCache() {
  setupCacheDir();

  FsFile file;
  if (!SdMan.openFileForWrite("FB2", metaCachePath(), file)) {
    LOG_ERR(TAG, "Failed to create meta cache");
    return false;
  }

  const uint16_t tocItemCount = static_cast<uint16_t>(tocItems_.size());
  bool ok = serialization::writePodChecked(file, kMetaCacheVersion) &&
            serialization::writePodChecked(file, sourceFingerprint_) &&
            serialization::writeStringChecked(file, title) && serialization::writeStringChecked(file, author) &&
            serialization::writeStringChecked(file, coverRef) && serialization::writeStringChecked(file, language) &&
            serialization::writeStringChecked(file, coverContentType) &&
            serialization::writePodChecked(file, coverBinaryOffset_) &&
            serialization::writePodChecked(file, static_cast<uint32_t>(fileSize)) &&
            serialization::writePodChecked(file, static_cast<uint16_t>(sectionCounter_)) &&
            serialization::writePodChecked(file, tocItemCount);
  tocLut_.clear();
  if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < tocItemCount * sizeof(uint32_t)) ok = false;
  if (ok) tocLut_.reserve(tocItemCount);

  for (const auto& item : tocItems_) {
    if (!ok) break;
    tocLut_.push_back(static_cast<uint32_t>(file.position()));
    ok = serialization::writeStringChecked(file, item.title) &&
         serialization::writePodChecked(file, static_cast<int16_t>(item.sectionIndex));
  }

  static_assert(sizeof(SectionOffset) == 2 * sizeof(uint32_t));
  const uint16_t sectionOffsetCount = static_cast<uint16_t>(sectionOffsets_.size());
  ok = ok && serialization::writePodChecked(file, sectionOffsetCount);
  for (const auto& off : sectionOffsets_) ok = ok && serialization::writePodChecked(file, off);
  if (ok && sectionOffsetCount) ok = file.write(omittedDepths_.data(), sectionOffsetCount) == sectionOffsetCount;
  ok = ok && serialization::writePodChecked(file, prologBytes_) &&
       serialization::writePodChecked(file, static_cast<uint8_t>(explicitEncoding_ != nullptr)) &&
       serialization::writePodChecked(file, static_cast<uint32_t>(introductions_.size()));
  for (const auto& off : introductions_) ok = ok && serialization::writePodChecked(file, off);
  ok = ok && serialization::writePodChecked(file, rangeChecksum()) && file.sync();
  if (!file.close() || !ok) return false;
  tocItemCount_ = tocItemCount;
  LOG_INF(TAG, "Saved meta cache (%u TOC items, %u sections)", tocItemCount, sectionOffsetCount);
  return true;
}

bool Fb2::readToc(const std::function<void(const char*, uint16_t)>& visit) const {
  if (!tocItemCount_) return true;
  if (!tocItems_.empty()) {
    for (const auto& item : tocItems_) visit(item.title.c_str(), static_cast<uint16_t>(item.sectionIndex));
    return true;
  }

  FsFile file;
  if (!SdMan.openFileForRead(TAG, metaCachePath(), file)) return false;
  bool ok = file.seek(tocLut_.front());
  char titlePrefix[257];
  for (uint16_t i = 0; ok && i < tocItemCount_; ++i) {
    uint32_t length;
    if (!serialization::readPodChecked(file, length) || length > 65536) {
      ok = false;
      break;
    }
    const size_t n = std::min<size_t>(length, sizeof(titlePrefix) - 1);
    int16_t section;
    ok = (!n || file.read(titlePrefix, n) == static_cast<int>(n)) && (length == n || file.seekCur(length - n)) &&
         serialization::readPodChecked(file, section) && section >= 0 && section < getSectionCount();
    if (ok) {
      titlePrefix[n] = '\0';
      visit(titlePrefix, static_cast<uint16_t>(section));
    }
  }
  return file.close() && ok;
}

Fb2::TocItem Fb2::getTocItem(uint16_t index) const {
  TocItem item;
  if (index >= tocItemCount_) return item;
  if (index < tocItems_.size()) return tocItems_[index];

  FsFile file;
  if (!SdMan.openFileForRead("FB2", metaCachePath(), file)) return item;

  file.seek(tocLut_[index]);
  serialization::readString(file, item.title);
  int16_t idx;
  if (serialization::readPodChecked(file, idx)) {
    item.sectionIndex = idx;
  }
  file.close();
  return item;
}

size_t Fb2::readContent(uint8_t* buffer, size_t offset, size_t length) const {
  if (!loaded) {
    return 0;
  }

  FsFile file;
  if (!SdMan.openFileForRead("FB2", getSourcePath(), file)) {
    return 0;
  }

  if (offset > 0) {
    file.seek(offset);
  }

  const size_t bytesRead = file.read(buffer, length);
  file.close();

  return bytesRead;
}

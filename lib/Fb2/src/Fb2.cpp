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
#include <blocks/ImageBlock.h>

#include "Base64Decoder.h"

#define TAG "FB2"
#include <SDCardManager.h>
#include <Serialization.h>

#include <cstring>

namespace {
constexpr uint8_t kMetaCacheVersion = 6;
constexpr char kMetaCacheFile[] = "/meta.bin";
constexpr char kSectionFilePrefix[] = "/section_";
constexpr char kSectionFileSuffix[] = ".fb2";
constexpr char kImageIndex[] = "/images.idx";

bool readImageIndexHeader(FsFile& file, uint32_t& fingerprint) {
  uint32_t size;
  return file && serialization::readPodChecked(file, fingerprint) && serialization::readPodChecked(file, size) &&
         size == file.size();
}
}  // namespace

std::string Fb2::metaCachePath() const { return cachePath + kMetaCacheFile; }

Fb2::Fb2(std::string filepath, const std::string& cacheDir)
    : filepath(std::move(filepath)), fileSize(0), loaded(false) {
  // Create cache key based on filepath (same as Epub/Xtc/Txt)
  cachePath = cacheDir + "/fb2_" + std::to_string(std::hash<std::string>{}(this->filepath));

  // Extract title from filename
  size_t lastSlash = this->filepath.find_last_of('/');
  size_t lastDot = this->filepath.find_last_of('.');

  if (lastSlash == std::string::npos) {
    lastSlash = 0;
  } else {
    lastSlash++;
  }

  if (lastDot == std::string::npos || lastDot <= lastSlash) {
    title = this->filepath.substr(lastSlash);
  } else {
    title = this->filepath.substr(lastSlash, lastDot - lastSlash);
  }
}

Fb2::~Fb2() {
  if (xmlParser_) {
    XML_ParserFree(xmlParser_);
    xmlParser_ = nullptr;
  }
}

bool Fb2::load() {
  LOG_INF(TAG, "Loading FB2: %s", filepath.c_str());

  if (!SdMan.exists(filepath.c_str())) {
    LOG_ERR(TAG, "File does not exist");
    return false;
  }

  // Invalidate page counts and text-only pages from the old FB2 layout.
  const uint32_t fingerprint = papyrix::fileFingerprint(filepath.c_str());
  sourceFingerprint_ = papyrix::fingerprintOrSession(fingerprint ? fingerprint ^ 0x46423202u : 0);
  const auto indexPath = cachePath + kImageIndex;
  FsFile index = SdMan.open(indexPath.c_str());
  uint32_t saved = 0;
  const bool matches = readImageIndexHeader(index, saved) && saved == sourceFingerprint_;
  index.close();
  const bool reuse = matches && loadMetaCache() && !sectionOffsets_.empty();
  if (reuse) {
    size_t i = 0;
    while (i < sectionOffsets_.size() && SdMan.exists(sectionFilePath(static_cast<int>(i)).c_str())) ++i;
    if (i == sectionOffsets_.size()) {
      loaded = true;
      return true;
    }
  }

  const auto images = cachePath + "/images";
  if (!papyrix::removeCacheFile(indexPath)) return false;
  if (saved && saved != sourceFingerprint_ && !SdMan.isMissing(images.c_str()) && !SdMan.removeDir(images.c_str()))
    return false;
  setupCacheDir();

  FsFile file;
  if (!SdMan.openFileForRead("FB2", filepath, file)) {
    LOG_ERR(TAG, "Failed to open file");
    return false;
  }

  fileSize = file.size();
  file.close();

  // Rescan missing sections. Cached offsets are not safe copy boundaries.
  sectionCounter_ = 0;
  bodyCount_ = 0;
  coverBinaryOffset_ = -1;
  author.clear();

  // Stream-parse in chunks (file may exceed available RAM)
  if (!parseXmlStream()) {
    LOG_ERR(TAG, "Failed to parse XML");
    return false;
  }

  const auto pending = indexPath + ".tmp";
  bool indexed = false;
  if (!scanSectionOffsets(indexed)) {
    SdMan.remove(pending.c_str());
    LOG_ERR(TAG, "Failed to scan section offsets");
    return false;
  }

  filterNestedSections();

  if (!generateSectionFiles(reuse)) {
    SdMan.remove(pending.c_str());
    return false;
  }
  if (!saveMetaCache() || !indexed || !SdMan.commitFile(pending.c_str(), indexPath.c_str())) {
    SdMan.remove(pending.c_str());
    LOG_ERR(TAG, "Failed to cache image offsets");
  }

  // Free TOC strings, rebuild as compact LUT from cache
  std::vector<TocItem>().swap(tocItems_);
  if (!loadMetaCache()) {
    LOG_ERR(TAG, "Failed to reload meta cache for LUT");
  }

  loaded = true;
  LOG_INF(TAG, "Loaded FB2: %s (title: '%s', author: '%s', sections: %u)", filepath.c_str(), title.c_str(),
          author.c_str(), static_cast<unsigned int>(sectionOffsets_.size()));
  return true;
}

bool Fb2::loadMetadataOnly() {
  LOG_INF(TAG, "Loading metadata only: %s", filepath.c_str());

  if (!SdMan.exists(filepath.c_str())) {
    LOG_ERR(TAG, "File does not exist");
    return false;
  }

  if (loadMetaCache()) {
    return true;
  }

  FsFile file;
  if (!SdMan.openFileForRead("FB2", filepath, file)) {
    LOG_ERR(TAG, "Failed to open file");
    return false;
  }
  fileSize = file.size();
  file.close();

  metadataOnly_ = true;
  bool ok = parseXmlStream();
  metadataOnly_ = false;

  if (!ok) {
    return false;
  }

  saveMetaCache();
  return true;
}

void XMLCALL Fb2::startElement(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto* self = static_cast<Fb2*>(userData);

  self->depth++;

  // Prevent stack overflow from deeply nested XML
  if (self->depth >= 100) {
    return;
  }

  // Skip content inside <binary> tags (embedded images)
  if (self->skipUntilDepth < self->depth) {
    return;
  }

  // FB2 uses namespaces, strip prefix if present
  const char* tag = strrchr(name, ':');
  if (tag) {
    tag++;
  } else {
    tag = name;
  }

  // Skip binary content (base64-encoded images), but capture cover content-type
  if (strcmp(tag, "binary") == 0) {
    if (!self->coverRef.empty() && atts) {
      bool isTargetBinary = false;
      for (int i = 0; atts[i]; i += 2) {
        if (strcmp(atts[i], "id") == 0 && atts[i + 1] && self->coverRef == atts[i + 1]) {
          isTargetBinary = true;
          break;
        }
      }
      if (isTargetBinary) {
        self->coverBinaryOffset_ = XML_GetCurrentByteIndex(self->xmlParser_);
        for (int i = 0; atts[i]; i += 2) {
          if (strcmp(atts[i], "content-type") == 0 && atts[i + 1]) {
            self->coverContentType = atts[i + 1];
            break;
          }
        }
      }
    }
    self->skipUntilDepth = self->depth - 1;
    return;
  }

  // Track <title-info> to only collect metadata from it (not <document-info>)
  if (strcmp(tag, "title-info") == 0) {
    self->inTitleInfo = true;
  }

  // Description / Metadata (only from <title-info>)
  if (strcmp(tag, "book-title") == 0 && self->inTitleInfo) {
    self->inBookTitle = true;
    self->title.clear();
  } else if (strcmp(tag, "author") == 0 && self->inTitleInfo) {
    self->inAuthor = true;
    self->currentAuthorFirst.clear();
    self->currentAuthorLast.clear();
  } else if (strcmp(tag, "first-name") == 0 && self->inAuthor) {
    self->inFirstName = true;
  } else if (strcmp(tag, "last-name") == 0 && self->inAuthor) {
    self->inLastName = true;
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
    self->inBody = (self->bodyCount_ == 1);
  } else if (strcmp(tag, "section") == 0 && self->inBody) {
    self->sectionCounter_++;
  } else if (strcmp(tag, "title") == 0 && self->inBody && self->sectionCounter_ > 0) {
    self->inSectionTitle_ = true;
    self->sectionTitleDepth_ = self->depth;
    self->currentSectionTitle_.clear();
  }
}

void XMLCALL Fb2::endElement(void* userData, const XML_Char* name) {
  auto* self = static_cast<Fb2*>(userData);

  // FB2 uses namespaces, strip prefix if present
  const char* tag = strrchr(name, ':');
  if (tag) {
    tag++;
  } else {
    tag = name;
  }

  if (strcmp(tag, "title-info") == 0) {
    self->inTitleInfo = false;
    if (self->metadataOnly_) {
      XML_StopParser(self->xmlParser_, XML_FALSE);
      return;
    }
  }

  if (strcmp(tag, "book-title") == 0) {
    self->inBookTitle = false;
  } else if (strcmp(tag, "first-name") == 0) {
    self->inFirstName = false;
  } else if (strcmp(tag, "last-name") == 0) {
    self->inLastName = false;
  } else if (strcmp(tag, "author") == 0 && self->inAuthor) {
    // Combine first and last name for author
    std::string fullAuthor;
    if (!self->currentAuthorFirst.empty()) {
      fullAuthor = self->currentAuthorFirst;
      if (!self->currentAuthorLast.empty()) {
        fullAuthor += " ";
      }
    }
    fullAuthor += self->currentAuthorLast;

    if (!fullAuthor.empty()) {
      if (!self->author.empty()) {
        self->author += ", ";
      }
      self->author += fullAuthor;
    }

    self->inAuthor = false;
    self->currentAuthorFirst.clear();
    self->currentAuthorLast.clear();
  } else if (strcmp(tag, "lang") == 0 && self->inLang) {
    self->inLang = false;
  } else if (strcmp(tag, "coverpage") == 0) {
    self->inCoverPage = false;
  } else if (strcmp(tag, "binary") == 0) {
    // Exit binary tag - stop skipping
    self->skipUntilDepth = INT_MAX;
  } else if (strcmp(tag, "body") == 0) {
    self->inBody = false;
  } else if (strcmp(tag, "title") == 0 && self->inSectionTitle_ && self->depth == self->sectionTitleDepth_) {
    self->inSectionTitle_ = false;

    // Trim whitespace and replace newlines with spaces
    std::string& t = self->currentSectionTitle_;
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

  self->depth--;
}

void XMLCALL Fb2::characterData(void* userData, const XML_Char* s, int len) {
  auto* self = static_cast<Fb2*>(userData);

  // Skip if inside binary tags
  if (self->skipUntilDepth < self->depth) {
    return;
  }

  // Collect section title text for TOC
  if (self->inSectionTitle_) {
    self->currentSectionTitle_.append(s, len);
  }

  // Extract metadata based on current context
  if (self->inBookTitle) {
    self->title.append(s, len);
  } else if (self->inLang) {
    self->language.append(s, len);
  } else if (self->inFirstName) {
    self->currentAuthorFirst.append(s, len);
  } else if (self->inLastName) {
    self->currentAuthorLast.append(s, len);
  }
}

bool Fb2::parseXmlStream() {
  LOG_INF(TAG, "Starting streaming XML parse");

  FsFile file;
  if (!SdMan.openFileForRead("FB2", filepath, file)) {
    return false;
  }

  constexpr size_t kChunkSize = 4096;
  uint8_t buffer[kChunkSize];

  // Peek first chunk for encoding detection. If bytes are actually UTF-8,
  // force Expat to UTF-8 even when the declaration says CP1251/KOI8-R
  // (mis-declared files). Genuine single-byte encodings fall through to the
  // expatUnknownEncodingHandler path below.
  const int peekBytes = file.read(buffer, kChunkSize);
  if (peekBytes <= 0) {
    file.close();
    return false;
  }
  explicitEncoding_ = detectEncoding(buffer, peekBytes, bomSkip_) == Encoding::Utf8 ? "UTF-8" : nullptr;
  if (!file.seek(bomSkip_)) {
    file.close();
    return false;
  }

  xmlParser_ = XML_ParserCreate(explicitEncoding_);
  if (!xmlParser_) {
    LOG_ERR(TAG, "Failed to create XML parser");
    file.close();
    return false;
  }

  XML_SetUserData(xmlParser_, this);
  XML_SetUnknownEncodingHandler(xmlParser_, expatUnknownEncodingHandler, nullptr);
  XML_SetElementHandler(xmlParser_, startElement, endElement);
  XML_SetCharacterDataHandler(xmlParser_, characterData);

  bool success = true;

  while (file.available() > 0) {
    const int bytesRead = file.read(buffer, kChunkSize);
    if (bytesRead <= 0) {
      success = false;
      break;
    }

    const int done = (file.available() == 0) ? 1 : 0;
    if (XML_Parse(xmlParser_, reinterpret_cast<const char*>(buffer), static_cast<int>(bytesRead), done) ==
        XML_STATUS_ERROR) {
      if (metadataOnly_ && XML_GetErrorCode(xmlParser_) == XML_ERROR_ABORTED) {
        break;
      }
      LOG_ERR(TAG, "XML parse error: %s", XML_ErrorString(XML_GetErrorCode(xmlParser_)));
      success = false;
      break;
    }
  }

  file.close();

  if (success) {
    if (coverBinaryOffset_ >= 0) coverBinaryOffset_ += static_cast<int64_t>(bomSkip_);
    postProcessMetadata();
  }

  XML_ParserFree(xmlParser_);
  xmlParser_ = nullptr;
  return success;
}

bool Fb2::scanSectionOffsets(bool& indexed) {
  LOG_INF(TAG, "Scanning section offsets");

  FsFile file;
  if (!SdMan.openFileForRead("FB2", filepath, file)) {
    return false;
  }

  constexpr size_t kChunkSize = 1024;
  uint8_t buffer[kChunkSize];
  if (!file.seek(bomSkip_)) {
    file.close();
    return false;
  }

  struct SectionScanCtx {
    std::vector<SectionOffset>* offsets;
    FsFile index;
    bool indexOk = false;
    size_t bomSkip = 0;
    int depth = 0;
    int skipUntilDepth = INT_MAX;
    bool inBody = false;
    int bodyCount = 0;
    XML_Parser parser = nullptr;
    std::vector<int> sectionStack;  // Tracks open <section> → section index
  };

  SectionScanCtx ctx;
  ctx.offsets = &sectionOffsets_;
  sectionOffsets_.clear();

  XML_Parser parser = XML_ParserCreate(explicitEncoding_);
  if (!parser) {
    LOG_ERR(TAG, "Failed to create section scanner parser");
    file.close();
    return false;
  }
  ctx.parser = parser;
  ctx.bomSkip = bomSkip_;
  ctx.indexOk = SdMan.openFileForWrite(TAG, cachePath + kImageIndex + ".tmp", ctx.index) &&
                serialization::writePodChecked(ctx.index, sourceFingerprint_) &&
                serialization::writePodChecked(ctx.index, uint32_t{0});

  auto scanStart = [](void* userData, const XML_Char* name, const XML_Char** atts) {
    auto* c = static_cast<SectionScanCtx*>(userData);
    c->depth++;
    if (c->depth >= 100) return;
    if (c->skipUntilDepth < c->depth) return;

    const char* tag = strrchr(name, ':');
    if (tag)
      tag++;
    else
      tag = name;

    if (strcmp(tag, "binary") == 0) {
      for (int i = 0; c->indexOk && atts[i]; i += 2) {
        if (strcmp(atts[i], "id") != 0) continue;
        const size_t length = strlen(atts[i + 1]);
        const auto start = XML_GetCurrentByteIndex(c->parser);
        const int count = XML_GetCurrentByteCount(c->parser);
        if (start < 0 || count <= 0 || !length || length > UINT8_MAX) break;
        const uint64_t offset = static_cast<uint64_t>(start) + count + c->bomSkip;
        if (offset > UINT32_MAX) break;
        c->indexOk = serialization::writePodChecked(c->index, static_cast<uint32_t>(offset)) &&
                     serialization::writePodChecked(c->index, static_cast<uint8_t>(length)) &&
                     c->index.write(atts[i + 1], length) == length;
        break;
      }
      c->skipUntilDepth = c->depth - 1;
      return;
    }
    if (strcmp(tag, "body") == 0) {
      c->bodyCount++;
      c->inBody = (c->bodyCount == 1);
      return;
    }
    if (strcmp(tag, "section") == 0 && c->inBody) {
      const auto start = XML_GetCurrentByteIndex(c->parser);
      if (start < 0 || static_cast<uint64_t>(start) + c->bomSkip > UINT32_MAX) {
        XML_StopParser(c->parser, XML_FALSE);
        return;
      }
      c->offsets->push_back({static_cast<uint32_t>(start) + static_cast<uint32_t>(c->bomSkip), 0});
      c->sectionStack.push_back(static_cast<int>(c->offsets->size()) - 1);
    }
  };

  auto scanEnd = [](void* userData, const XML_Char* name) {
    auto* c = static_cast<SectionScanCtx*>(userData);
    if (c->depth >= 100 || c->skipUntilDepth < c->depth - 1) {
      c->depth--;
      return;
    }
    const char* tag = strrchr(name, ':');
    if (tag)
      tag++;
    else
      tag = name;

    if (strcmp(tag, "binary") == 0) {
      c->skipUntilDepth = INT_MAX;
    }
    if (strcmp(tag, "body") == 0) {
      c->inBody = false;
    }
    if (strcmp(tag, "section") == 0 && c->inBody && !c->sectionStack.empty()) {
      int sectionIdx = c->sectionStack.back();
      c->sectionStack.pop_back();
      // Expat reports zero bytes at the end of a self-closing tag.
      const auto end = XML_GetCurrentByteIndex(c->parser);
      const int count = XML_GetCurrentByteCount(c->parser);
      if (end < 0 || count < 0 || static_cast<uint64_t>(end) + count + c->bomSkip > UINT32_MAX) {
        XML_StopParser(c->parser, XML_FALSE);
        return;
      }
      (*c->offsets)[sectionIdx].endOffset = static_cast<uint32_t>(static_cast<uint64_t>(end) + count + c->bomSkip);
    }
    c->depth--;
  };

  XML_SetUserData(parser, &ctx);
  XML_SetUnknownEncodingHandler(parser, expatUnknownEncodingHandler, nullptr);
  XML_SetElementHandler(parser, scanStart, scanEnd);

  bool success = true;
  while (file.available() > 0) {
    const int bytesRead = file.read(buffer, kChunkSize);
    if (bytesRead <= 0) {
      success = false;
      break;
    }
    const int done = (file.available() == 0) ? 1 : 0;
    if (XML_Parse(parser, reinterpret_cast<const char*>(buffer), bytesRead, done) == XML_STATUS_ERROR) {
      success = false;
      break;
    }
  }

  file.close();
  XML_ParserFree(parser);
  if (success && ctx.indexOk) {
    const uint32_t size = ctx.index.position();
    indexed = ctx.index.seek(sizeof(sourceFingerprint_)) && serialization::writePodChecked(ctx.index, size) &&
              ctx.index.sync();
  }
  ctx.index.close();

  if (success) {
    LOG_INF(TAG, "Scanned %u section offsets", static_cast<unsigned int>(sectionOffsets_.size()));
  }
  return success;
}

void Fb2::filterNestedSections() {
  if (sectionOffsets_.size() <= 1) return;

  const size_t n = sectionOffsets_.size();

  std::vector<bool> isParent(n, false);
  for (size_t i = 0; i < n; i++) {
    for (size_t j = 0; j < n; j++) {
      if (i != j && sectionOffsets_[i].startOffset <= sectionOffsets_[j].startOffset &&
          sectionOffsets_[i].endOffset >= sectionOffsets_[j].endOffset &&
          (sectionOffsets_[i].startOffset != sectionOffsets_[j].startOffset ||
           sectionOffsets_[i].endOffset != sectionOffsets_[j].endOffset)) {
        isParent[i] = true;
        break;
      }
    }
  }

  size_t parentCount = 0;
  for (size_t i = 0; i < n; i++) {
    if (isParent[i]) parentCount++;
  }
  if (parentCount == 0) return;

  // Build remap: old index → new index for leaves
  std::vector<int> remap(n, -1);
  int newIndex = 0;
  for (size_t i = 0; i < n; i++) {
    if (!isParent[i]) {
      remap[i] = newIndex++;
    }
  }

  // Parent sections → first child leaf
  for (size_t i = 0; i < n; i++) {
    if (!isParent[i]) continue;
    for (size_t j = i + 1; j < n; j++) {
      if (!isParent[j] && sectionOffsets_[j].startOffset >= sectionOffsets_[i].startOffset &&
          sectionOffsets_[j].endOffset <= sectionOffsets_[i].endOffset) {
        remap[i] = remap[j];
        break;
      }
    }
  }

  for (auto& toc : tocItems_) {
    if (toc.sectionIndex >= 0 && toc.sectionIndex < static_cast<int>(n)) {
      toc.sectionIndex = remap[toc.sectionIndex];
    }
  }

  std::vector<SectionOffset> filtered;
  filtered.reserve(n - parentCount);
  for (size_t i = 0; i < n; i++) {
    if (!isParent[i]) {
      filtered.push_back(sectionOffsets_[i]);
    }
  }
  sectionOffsets_ = std::move(filtered);

  LOG_INF(TAG, "Filtered %u parent sections, %u leaf sections remain", static_cast<unsigned int>(parentCount),
          static_cast<unsigned int>(sectionOffsets_.size()));
}

bool Fb2::generateSectionFiles(bool reuse) {
  if (sectionOffsets_.empty()) {
    LOG_INF(TAG, "No sections to generate");
    return true;
  }

  setupCacheDir();

  std::string xmlDecl = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
  FsFile source;
  if (!SdMan.openFileForRead(TAG, filepath, source)) return false;
  char declBuf[256];
  const int declRead = source.read(declBuf, sizeof(declBuf));
  if (declRead <= 0) {
    source.close();
    return false;
  }
  for (int j = 0; j + 1 < declRead; j++) {
    if (declBuf[j] == '?' && declBuf[j + 1] == '>') {
      xmlDecl.assign(declBuf, j + 2);
      xmlDecl += "\n";
      break;
    }
  }

  const std::string wrapperStart =
      "<FictionBook xmlns=\"http://www.gribuser.ru/xml/fictionbook/2.0\" "
      "xmlns:l=\"http://www.w3.org/1999/xlink\">\n"
      "  <body>\n";
  const std::string wrapperEnd = "  </body>\n</FictionBook>\n";

  uint8_t buffer[1024];

  bool allOk = true;
  for (size_t i = 0; i < sectionOffsets_.size(); i++) {
    const std::string outPath = sectionFilePath(static_cast<int>(i));

    if (reuse && SdMan.exists(outPath.c_str())) {
      continue;
    }

    const auto& section = sectionOffsets_[i];
    if (section.startOffset >= section.endOffset || section.endOffset > source.size() ||
        !source.seek(section.startOffset)) {
      allOk = false;
      break;
    }

    FsFile outFile;
    if (!SdMan.openFileForWrite("FB2", outPath, outFile)) {
      LOG_ERR(TAG, "Failed to create section file: %s", outPath.c_str());
      allOk = false;
      continue;
    }

    const bool headerOk = outFile.write(xmlDecl.c_str(), xmlDecl.size()) == xmlDecl.size() &&
                          outFile.write(wrapperStart.c_str(), wrapperStart.size()) == wrapperStart.size();

    uint32_t remaining = section.endOffset - section.startOffset;
    while (headerOk && remaining) {
      const size_t chunk = std::min<size_t>(remaining, sizeof(buffer));
      const int n = source.read(buffer, chunk);
      if (n <= 0 || outFile.write(buffer, n) != static_cast<size_t>(n)) break;
      remaining -= static_cast<uint32_t>(n);
    }

    const bool complete =
        !remaining && outFile.write(wrapperEnd.c_str(), wrapperEnd.size()) == wrapperEnd.size() && outFile.sync();
    if (!outFile.close() || !complete) {
      SdMan.remove(outPath.c_str());
      allOk = false;
      continue;
    }
  }
  source.close();

  LOG_INF(TAG, "Generated %u section files (allOk=%d)", static_cast<unsigned int>(sectionOffsets_.size()),
          allOk ? 1 : 0);
  return allOk;
}

std::string Fb2::sectionFilePath(int sectionIndex) const {
  return cachePath + kSectionFilePrefix + std::to_string(sectionIndex) + kSectionFileSuffix;
}

std::string Fb2::getSectionPath(int sectionIndex) const {
  if (sectionIndex < 0 || sectionIndex >= static_cast<int>(sectionOffsets_.size())) {
    return filepath;  // Fallback to original file
  }
  return sectionFilePath(sectionIndex);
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

std::string Fb2::findCoverImage(const std::function<bool()>& shouldAbort) const {
  // Extract directory path
  size_t lastSlash = filepath.find_last_of('/');
  std::string dirPath = (lastSlash == std::string::npos) ? "/" : filepath.substr(0, lastSlash);
  if (dirPath.empty()) {
    dirPath = "/";
  }

  return CoverHelpers::findCoverImage(dirPath, title, shouldAbort);
}

namespace {
bool decodeBinary(FsFile& fb2File, const std::string& outputPath, const std::function<bool()>& shouldAbort,
                  size_t maxBytes, bool& retry) {
  FsFile outFile;
  if (!SdMan.openFileForWrite(TAG, outputPath, outFile)) {
    retry = true;
    return false;
  }
  Base64Decoder decoder;
  size_t written = 0;
  const Base64Decoder::WriteCallback write = [&](const uint8_t* data, size_t size) {
    if (size > maxBytes - written) return false;
    if (outFile.write(data, size) != size) {
      retry = true;
      return false;
    }
    written += size;
    return true;
  };
  bool success = false;
  while (!CoverHelpers::isAbortRequested(shouldAbort)) {
    uint8_t buf[256];
    const int n = fb2File.read(buf, sizeof(buf));
    if (n <= 0) {
      if (n < 0 || fb2File.available()) retry = true;
      break;
    }
    const auto* end = static_cast<const uint8_t*>(memchr(buf, '<', n));
    decoder.feed(reinterpret_cast<const char*>(buf), end ? static_cast<int>(end - buf) : n, write);
    if (decoder.failed()) break;
    if (end) {
      success = decoder.finish(write) && written > 0;
      if (success && !outFile.sync()) {
        retry = true;
        success = false;
      }
      break;
    }
  }
  if (!outFile.close()) {
    retry = true;
    success = false;
  }
  if (!success) SdMan.remove(outputPath.c_str());
  return success;
}
}  // namespace

uint32_t Fb2::imageOffset(const std::string& id, const std::function<bool()>& shouldAbort, bool& retry) const {
  FsFile index;
  uint32_t saved;
  if (!SdMan.openFileForRead(TAG, cachePath + kImageIndex, index) || !readImageIndexHeader(index, saved) ||
      saved != sourceFingerprint_) {
    index.close();
    retry = true;
    return 0;
  }
  uint32_t result = 0;
  while (index.available() && !CoverHelpers::isAbortRequested(shouldAbort)) {
    uint32_t offset;
    uint8_t length;
    char name[UINT8_MAX];
    if (!serialization::readPodChecked(index, offset) || !serialization::readPodChecked(index, length) || !length ||
        !offset || offset >= fileSize || index.read(name, length) != length) {
      index.close();
      SdMan.remove((cachePath + kImageIndex).c_str());
      retry = true;
      return 0;
    }
    if (length == id.size() && memcmp(name, id.data(), length) == 0) {
      result = offset;
      break;
    }
  }
  index.close();
  return result;
}

std::shared_ptr<ImageBlock> Fb2::loadImage(const std::string& id, const RenderConfig& config,
                                           const std::function<bool()>& shouldAbort, bool& retry) const {
  const uint32_t offset = imageOffset(id, shouldAbort, retry);
  if (!offset) return nullptr;
  const auto dir = cachePath + "/images";
  const auto path = dir + "/" + std::to_string(sourceFingerprint_) + "_" + std::to_string(offset) + "_" +
                    std::to_string(config.viewportWidth) + "x" + std::to_string(config.viewportHeight) + ".bmp";
  if (!SdMan.exists(path.c_str())) {
    FsFile source;
    if (!SdMan.ensureDirectoryExists(dir.c_str()) || !SdMan.openFileForRead(TAG, filepath, source) ||
        !source.seek(offset)) {
      source.close();
      retry = true;
      return nullptr;
    }
    const auto temp = dir + "/source.tmp";
    const bool decoded = decodeBinary(source, temp, shouldAbort, 512 * 1024, retry);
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

bool Fb2::extractEmbeddedCover(const std::string& outputPath, const std::function<bool()>& shouldAbort) const {
  if (CoverHelpers::isAbortRequested(shouldAbort) || coverRef.empty() || coverBinaryOffset_ < 0) return false;

  FsFile fb2File;
  if (!SdMan.openFileForRead("FB2", filepath, fb2File)) {
    return false;
  }

  if (!fb2File.seek(static_cast<uint32_t>(coverBinaryOffset_))) {
    fb2File.close();
    return false;
  }

  // Scan forward past '>' that closes the <binary ...> start tag.
  // FB2 <binary> attributes are only id and content-type (simple filenames/MIME types),
  // so '>' will not appear inside attribute values in well-formed FB2 files.
  constexpr size_t kBufSize = 256;
  uint8_t buf[kBufSize];
  bool foundTagEnd = false;
  int scanLimit = 512;

  while (!foundTagEnd && scanLimit > 0 && fb2File.available() > 0) {
    if (CoverHelpers::isAbortRequested(shouldAbort)) {
      fb2File.close();
      return false;
    }
    size_t toRead = static_cast<size_t>(scanLimit) < kBufSize ? static_cast<size_t>(scanLimit) : kBufSize;
    const int n = fb2File.read(buf, toRead);
    if (n <= 0) break;
    scanLimit -= n;

    for (int i = 0; i < n; i++) {
      if (buf[i] == '>') {
        // Seek back to just after '>'
        foundTagEnd = fb2File.seek(fb2File.position() - (n - i - 1));
        break;
      }
    }
  }

  if (!foundTagEnd) {
    fb2File.close();
    return false;
  }

  bool retry = false;
  const bool success = decodeBinary(fb2File, outputPath, shouldAbort, fileSize, retry);
  fb2File.close();
  return success;
}

home_thumbnail::Result Fb2::prepareCoverSource(std::string& sourcePath, bool& temporary,
                                               const std::function<bool()>& shouldAbort) const {
  temporary = false;
  sourcePath = findCoverImage(shouldAbort);
  if (CoverHelpers::isAbortRequested(shouldAbort)) return home_thumbnail::Result::Cancelled;
  if (!sourcePath.empty()) return home_thumbnail::Result::Ready;

  setupCacheDir();
  if (coverRef.empty()) return home_thumbnail::Result::Unavailable;

  sourcePath = cachePath + "/.cover-source.tmp";
  SdMan.remove(sourcePath.c_str());
  if (!extractEmbeddedCover(sourcePath, shouldAbort)) {
    if (CoverHelpers::isAbortRequested(shouldAbort)) return home_thumbnail::Result::Cancelled;
    return home_thumbnail::Result::Unavailable;
  }
  if (ImageConverterFactory::detectFormat(sourcePath) == ImageFormat::Unknown) {
    SdMan.remove(sourcePath.c_str());
    return home_thumbnail::Result::Unavailable;
  }

  temporary = true;
  return home_thumbnail::Result::Ready;
}

bool Fb2::generateCoverBmp(const bool use1BitDithering, const std::function<bool()>& shouldAbort) const {
  const std::string coverBmpPath = getCoverBmpPath();
  const std::string failedMarkerPath = cachePath + "/.cover.failed";
  if (home_thumbnail::validateCover(coverBmpPath)) {
    SdMan.remove(failedMarkerPath.c_str());
    return true;
  }
  if (SdMan.exists(coverBmpPath.c_str())) SdMan.remove(coverBmpPath.c_str());
  if (SdMan.exists(failedMarkerPath.c_str())) return false;

  std::string sourcePath;
  bool temporary = false;
  const auto sourceResult = prepareCoverSource(sourcePath, temporary, shouldAbort);
  if (sourceResult != home_thumbnail::Result::Ready) {
    if (sourceResult == home_thumbnail::Result::Unavailable) {
      FsFile marker;
      if (SdMan.openFileForWrite("FB2", failedMarkerPath, marker)) marker.close();
    }
    return false;
  }

  const bool converted =
      CoverHelpers::convertImageToBmp(sourcePath, coverBmpPath, "FB2", use1BitDithering, shouldAbort);
  if (temporary) SdMan.remove(sourcePath.c_str());

  const bool cancelled = CoverHelpers::isAbortRequested(shouldAbort);
  const bool success = converted && !cancelled && home_thumbnail::validateCover(coverBmpPath);
  if (cancelled) {
    SdMan.remove(coverBmpPath.c_str());
  } else if (!success) {
    FsFile marker;
    if (SdMan.openFileForWrite("FB2", failedMarkerPath, marker)) marker.close();
  } else {
    SdMan.remove(failedMarkerPath.c_str());
  }
  return success;
}

bool Fb2::loadMetaCache() {
  FsFile file;
  if (!SdMan.openFileForRead("FB2", metaCachePath(), file)) {
    return false;
  }

  uint8_t version;
  if (!serialization::readPodChecked(file, version) || version != kMetaCacheVersion) {
    LOG_ERR(TAG, "Meta cache version mismatch");
    file.close();
    return false;
  }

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

  uint16_t sectionCount;
  if (!serialization::readPodChecked(file, sectionCount)) {
    file.close();
    return false;
  }
  sectionCounter_ = sectionCount;

  uint16_t tocItemCount;
  if (!serialization::readPodChecked(file, tocItemCount)) {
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

  // Load section offsets (v5+)
  uint16_t sectionOffsetCount;
  if (serialization::readPodChecked(file, sectionOffsetCount)) {
    sectionOffsets_.clear();
    sectionOffsets_.reserve(sectionOffsetCount);
    for (uint16_t i = 0; i < sectionOffsetCount; i++) {
      SectionOffset off;
      if (!serialization::readPodChecked(file, off.startOffset) ||
          !serialization::readPodChecked(file, off.endOffset)) {
        sectionOffsets_.clear();
        break;
      }
      sectionOffsets_.push_back(off);
    }
  }

  file.close();
  return true;
}

bool Fb2::saveMetaCache() const {
  setupCacheDir();

  FsFile file;
  if (!SdMan.openFileForWrite("FB2", metaCachePath(), file)) {
    LOG_ERR(TAG, "Failed to create meta cache");
    return false;
  }

  serialization::writePod(file, kMetaCacheVersion);
  serialization::writeString(file, title);
  serialization::writeString(file, author);
  serialization::writeString(file, coverRef);
  serialization::writeString(file, language);
  serialization::writeString(file, coverContentType);
  serialization::writePod(file, coverBinaryOffset_);

  const uint32_t size32 = static_cast<uint32_t>(fileSize);
  serialization::writePod(file, size32);

  const uint16_t sectionCount = static_cast<uint16_t>(sectionCounter_);
  serialization::writePod(file, sectionCount);

  const uint16_t tocItemCount = static_cast<uint16_t>(tocItems_.size());
  serialization::writePod(file, tocItemCount);

  for (const auto& item : tocItems_) {
    serialization::writeString(file, item.title);
    const int16_t idx = static_cast<int16_t>(item.sectionIndex);
    serialization::writePod(file, idx);
  }

  // Save section offsets (v5+)
  const uint16_t sectionOffsetCount = static_cast<uint16_t>(sectionOffsets_.size());
  serialization::writePod(file, sectionOffsetCount);
  for (const auto& off : sectionOffsets_) {
    serialization::writePod(file, off.startOffset);
    serialization::writePod(file, off.endOffset);
  }

  file.sync();
  file.close();
  LOG_INF(TAG, "Saved meta cache (%u TOC items, %u sections)", tocItemCount, sectionOffsetCount);
  return true;
}

Fb2::TocItem Fb2::getTocItem(uint16_t index) const {
  TocItem item;
  if (index >= tocItemCount_) return item;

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
  if (!SdMan.openFileForRead("FB2", filepath, file)) {
    return 0;
  }

  if (offset > 0) {
    file.seek(offset);
  }

  const size_t bytesRead = file.read(buffer, length);
  file.close();

  return bytesRead;
}

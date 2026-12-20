#include "ContentOpfParser.h"

#include <ExpatEncodingHandler.h>
#include <Logging.h>
#include <Serialization.h>
#include <Utf8.h>

#include <string_view>

#include "../BookMetadataCache.h"
#include "ResourceHref.h"

#define TAG "OPF"

namespace {
constexpr char MEDIA_TYPE_NCX[] = "application/x-dtbncx+xml";
constexpr char itemCacheFile[] = "/.items.bin";

bool hasToken(std::string_view values, const std::string_view token) {
  while (!values.empty()) {
    const size_t start = values.find_first_not_of(" \t\r\n");
    if (start == std::string_view::npos) return false;
    values.remove_prefix(start);
    const size_t end = values.find_first_of(" \t\r\n");
    if (values.substr(0, end) == token) return true;
    if (end == std::string_view::npos) return false;
    values.remove_prefix(end);
  }
  return false;
}

// Find the last valid UTF-8 boundary within maxLen bytes
// Returns the safe length to use for truncation (may be less than maxLen)
size_t findUtf8Boundary(const char* s, size_t maxLen) {
  if (maxLen == 0) return 0;

  // Work backwards from maxLen to find a valid boundary
  size_t pos = maxLen;
  while (pos > 0) {
    const unsigned char c = static_cast<unsigned char>(s[pos - 1]);
    // If this byte is ASCII or a UTF-8 start byte, previous position is safe
    if (c < 0x80 || c >= 0xC0) {
      // Previous char ended cleanly at pos-1, so pos is a valid boundary
      // But we need to check if we're in the middle of a multi-byte sequence
      if (c < 0x80) {
        return pos;  // ASCII byte, safe to cut after it
      }
      // This is a UTF-8 start byte - don't cut before it completes
      // Check if the full character fits
      size_t charLen = 1;
      if ((c & 0xE0) == 0xC0)
        charLen = 2;
      else if ((c & 0xF0) == 0xE0)
        charLen = 3;
      else if ((c & 0xF8) == 0xF0)
        charLen = 4;

      if (pos - 1 + charLen <= maxLen) {
        return pos - 1 + charLen;  // Full character fits
      }
      // Character doesn't fit, try earlier
      pos--;
      continue;
    }
    // Continuation byte (0x80-0xBF), keep going back
    pos--;
  }
  return 0;
}
}  // namespace

bool ContentOpfParser::setup() {
  parser = XML_ParserCreate(nullptr);
  if (!parser) {
    LOG_ERR(TAG, "Couldn't allocate memory for parser");
    return false;
  }

  XML_SetUnknownEncodingHandler(parser, expatUnknownEncodingHandler, nullptr);
  XML_SetUserData(parser, this);
  XML_SetElementHandler(parser, startElement, endElement);
  XML_SetCharacterDataHandler(parser, characterData);
  return true;
}

ContentOpfParser::~ContentOpfParser() {
  if (parser) {
    XML_StopParser(parser, XML_FALSE);                // Stop any pending processing
    XML_SetElementHandler(parser, nullptr, nullptr);  // Clear callbacks
    XML_SetCharacterDataHandler(parser, nullptr);
    XML_ParserFree(parser);
    parser = nullptr;
  }
  if (tempItemStore) {
    tempItemStore.close();
  }
  const auto itemCachePath = cachePath + itemCacheFile;
  if (cache && SdMan.exists(itemCachePath.c_str())) {
    SdMan.remove(itemCachePath.c_str());
  }
}

size_t ContentOpfParser::write(const uint8_t data) { return write(&data, 1); }

size_t ContentOpfParser::write(const uint8_t* buffer, const size_t size) {
  if (!parser) return 0;

  const uint8_t* currentBufferPos = buffer;
  auto remainingInBuffer = size;

  while (remainingInBuffer > 0) {
    void* const buf = XML_GetBuffer(parser, 1024);

    if (!buf) {
      LOG_ERR(TAG, "Couldn't allocate memory for buffer");
      XML_StopParser(parser, XML_FALSE);                // Stop any pending processing
      XML_SetElementHandler(parser, nullptr, nullptr);  // Clear callbacks
      XML_SetCharacterDataHandler(parser, nullptr);
      XML_ParserFree(parser);
      parser = nullptr;
      return 0;
    }

    const auto toRead = remainingInBuffer < 1024 ? remainingInBuffer : 1024;
    memcpy(buf, currentBufferPos, toRead);

    if (XML_ParseBuffer(parser, static_cast<int>(toRead), remainingSize == toRead) == XML_STATUS_ERROR) {
      LOG_ERR(TAG, "Parse error at line %lu: %s", XML_GetCurrentLineNumber(parser),
              XML_ErrorString(XML_GetErrorCode(parser)));
      XML_StopParser(parser, XML_FALSE);                // Stop any pending processing
      XML_SetElementHandler(parser, nullptr, nullptr);  // Clear callbacks
      XML_SetCharacterDataHandler(parser, nullptr);
      XML_ParserFree(parser);
      parser = nullptr;
      return 0;
    }

    currentBufferPos += toRead;
    remainingInBuffer -= toRead;
    remainingSize -= toRead;
  }

  return size;
}

void XMLCALL ContentOpfParser::startElement(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto* self = static_cast<ContentOpfParser*>(userData);
  (void)atts;

  if (self->state == START && (strcmp(name, "package") == 0 || strcmp(name, "opf:package") == 0)) {
    self->state = IN_PACKAGE;
    return;
  }

  if (self->state == IN_PACKAGE && (strcmp(name, "metadata") == 0 || strcmp(name, "opf:metadata") == 0)) {
    self->state = IN_METADATA;
    return;
  }

  if (self->state == IN_METADATA && strcmp(name, "dc:title") == 0) {
    self->state = IN_BOOK_TITLE;
    return;
  }

  if (self->state == IN_METADATA && strcmp(name, "dc:creator") == 0) {
    if (!self->author.empty()) {
      self->author.append(", ");
    }
    self->state = IN_BOOK_AUTHOR;
    return;
  }

  if (self->state == IN_METADATA && strcmp(name, "dc:language") == 0) {
    self->state = IN_BOOK_LANGUAGE;
    return;
  }

  if (self->state == IN_PACKAGE && (strcmp(name, "manifest") == 0 || strcmp(name, "opf:manifest") == 0)) {
    self->state = IN_MANIFEST;
    if (self->cache) {
      if (!SdMan.openFileForWrite("COF", self->cachePath + itemCacheFile, self->tempItemStore)) {
        LOG_ERR(TAG, "Cannot open the manifest for writing");
        XML_StopParser(self->parser, XML_FALSE);
      }
    }
    return;
  }

  if (self->state == IN_PACKAGE && (strcmp(name, "spine") == 0 || strcmp(name, "opf:spine") == 0)) {
    self->state = IN_SPINE;
    if (self->cache) {
      if (!SdMan.openFileForRead("COF", self->cachePath + itemCacheFile, self->tempItemStore)) {
        LOG_ERR(TAG, "Cannot open the manifest for reading");
        XML_StopParser(self->parser, XML_FALSE);
      }
    }
    return;
  }

  if (self->state == IN_PACKAGE && (strcmp(name, "guide") == 0 || strcmp(name, "opf:guide") == 0)) {
    self->state = IN_GUIDE;
    return;
  }

  if (self->state == IN_METADATA && (strcmp(name, "meta") == 0 || strcmp(name, "opf:meta") == 0)) {
    bool isCover = false;
    std::string coverItemId;

    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "name") == 0 && strcmp(atts[i + 1], "cover") == 0) {
        isCover = true;
      } else if (strcmp(atts[i], "content") == 0) {
        coverItemId = atts[i + 1];
      }
    }

    if (isCover) {
      self->coverItemId = coverItemId;
    }
    return;
  }

  if (self->state == IN_MANIFEST && (strcmp(name, "item") == 0 || strcmp(name, "opf:item") == 0)) {
    std::string itemId;
    const char* reference = "";
    std::string mediaType;
    std::string properties;

    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "id") == 0) {
        itemId = atts[i + 1];
      } else if (strcmp(atts[i], "href") == 0) {
        reference = atts[i + 1];
      } else if (strcmp(atts[i], "media-type") == 0) {
        mediaType = atts[i + 1];
      } else if (strcmp(atts[i], "properties") == 0) {
        properties = atts[i + 1];
      }
    }
    if (!*reference) return;
    auto href = epub::resolveHref(self->baseContentPath, reference);
    const bool local = !href.empty();

    if (self->cache) {
      // Keep external items in the spine because saved positions use its indices.
      if (!local) href = reference;
      const uint32_t offset = static_cast<uint32_t>(self->tempItemStore.position());
      if (!serialization::writeStringChecked(self->tempItemStore, itemId) ||
          !serialization::writeStringChecked(self->tempItemStore, href)) {
        XML_StopParser(self->parser, XML_FALSE);
        return;
      }
      self->manifestCompact_.push_back({fnvHash32(itemId.c_str()), offset});
    }
    if (!local) return;

    if (itemId == self->coverItemId) {
      self->coverItemHref = href;
    }
    if (self->coverIdHref.empty() && (itemId == "cover" || itemId == "cover-image" || itemId == "cover_image")) {
      self->coverIdHref = href;
    }

    if (mediaType == MEDIA_TYPE_NCX) {
      if (self->tocNcxPath.empty()) {
        self->tocNcxPath = href;
      } else {
        LOG_DBG(TAG, "Warning: Multiple NCX files found in manifest. Ignoring duplicate: %s", href.c_str());
      }
    }

    // EPUB 3: Check for nav document (properties contains "nav")
    if (!properties.empty() && self->tocNavPath.empty()) {
      // Properties is space-separated, check if "nav" is present as a word
      if (properties == "nav" || properties.find("nav ") == 0 || properties.find(" nav") != std::string::npos) {
        self->tocNavPath = href;
        LOG_INF(TAG, "Found EPUB 3 nav document: %s", href.c_str());
      }
    }

    if (self->coverImageHref.empty() && hasToken(properties, "cover-image")) {
      self->coverImageHref = href;
      if (self->coverItemHref.empty()) self->coverItemHref = href;
    }

    // Collect CSS files
    if (mediaType.find("css") != std::string::npos) {
      self->cssFiles_.push_back(href);
      LOG_DBG(TAG, "Found CSS file: %s", href.c_str());
    }
    return;
  }

  if (self->cache) {
    if (self->state == IN_SPINE && (strcmp(name, "itemref") == 0 || strcmp(name, "opf:itemref") == 0)) {
      for (int i = 0; atts[i]; i += 2) {
        if (strcmp(atts[i], "idref") == 0) {
          const uint32_t h = fnvHash32(atts[i + 1]);
          auto it =
              std::lower_bound(self->manifestCompact_.begin(), self->manifestCompact_.end(), ManifestIndexEntry{h, 0});
          while (it != self->manifestCompact_.end() && it->idHash == h) {
            std::string storedId;
            std::string href;
            if (!self->tempItemStore.seek(it->fileOffset) ||
                !serialization::readString(self->tempItemStore, storedId) ||
                !serialization::readString(self->tempItemStore, href)) {
              XML_StopParser(self->parser, XML_FALSE);
              return;
            }
            if (storedId == atts[i + 1]) {
              self->cache->createSpineEntry(href);
              break;
            }
            ++it;
          }
        }
      }
      return;
    }
  }
  // parse the guide
  if (self->state == IN_GUIDE && (strcmp(name, "reference") == 0 || strcmp(name, "opf:reference") == 0)) {
    std::string type;
    std::string guideHref;
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "type") == 0) {
        type = atts[i + 1];
      } else if (strcmp(atts[i], "href") == 0) {
        guideHref = epub::resolveHref(self->baseContentPath, atts[i + 1]);
      }
    }
    if (!guideHref.empty()) {
      if ((type == "text" || type == "start") && self->textReferenceHref.empty()) {
        LOG_INF(TAG, "Found %s reference in guide: %s", type.c_str(), guideHref.c_str());
        self->textReferenceHref = guideHref;
      } else if ((type == "cover" || type == "cover-page") && self->guideCoverPageHref.empty()) {
        LOG_INF(TAG, "Found cover reference in guide: %s", guideHref.c_str());
        self->guideCoverPageHref = guideHref;
      } else {
        LOG_DBG(TAG, "Skipping reference in guide of unhandled type: %s", type.c_str());
      }
    }
    return;
  }
}

void XMLCALL ContentOpfParser::characterData(void* userData, const XML_Char* s, const int len) {
  auto* self = static_cast<ContentOpfParser*>(userData);

  if (self->state == IN_BOOK_TITLE) {
    if (self->title.size() + static_cast<size_t>(len) <= MAX_TITLE_LENGTH) {
      self->title.append(s, len);
    } else if (self->title.size() < MAX_TITLE_LENGTH) {
      const size_t remaining = MAX_TITLE_LENGTH - self->title.size();
      const size_t safeLen = findUtf8Boundary(s, remaining);
      if (safeLen > 0) {
        self->title.append(s, safeLen);
      }
      LOG_DBG(TAG, "Title truncated at %zu bytes", self->title.size());
    }
    return;
  }

  if (self->state == IN_BOOK_AUTHOR) {
    if (self->author.size() + static_cast<size_t>(len) <= MAX_AUTHOR_LENGTH) {
      self->author.append(s, len);
    } else if (self->author.size() < MAX_AUTHOR_LENGTH) {
      const size_t remaining = MAX_AUTHOR_LENGTH - self->author.size();
      const size_t safeLen = findUtf8Boundary(s, remaining);
      if (safeLen > 0) {
        self->author.append(s, safeLen);
      }
      LOG_DBG(TAG, "Author truncated at %zu bytes", self->author.size());
    }
    return;
  }

  if (self->state == IN_BOOK_LANGUAGE) {
    // Language tags are ASCII, no UTF-8 boundary concerns
    constexpr size_t MAX_LANGUAGE_LENGTH = 32;
    if (self->language.size() + static_cast<size_t>(len) <= MAX_LANGUAGE_LENGTH) {
      self->language.append(s, len);
    }
    return;
  }
}

void XMLCALL ContentOpfParser::endElement(void* userData, const XML_Char* name) {
  auto* self = static_cast<ContentOpfParser*>(userData);
  (void)name;

  if (self->state == IN_SPINE && (strcmp(name, "spine") == 0 || strcmp(name, "opf:spine") == 0)) {
    self->state = IN_PACKAGE;
    if (self->cache) {
      self->tempItemStore.close();
      {
        std::vector<ManifestIndexEntry> tmp;
        self->manifestCompact_.swap(tmp);
      }
    }
    return;
  }

  if (self->state == IN_GUIDE && (strcmp(name, "guide") == 0 || strcmp(name, "opf:guide") == 0)) {
    self->state = IN_PACKAGE;
    return;
  }

  if (self->state == IN_MANIFEST && (strcmp(name, "manifest") == 0 || strcmp(name, "opf:manifest") == 0)) {
    self->state = IN_PACKAGE;
    if (self->cache) {
      if (!self->tempItemStore.close()) {
        XML_StopParser(self->parser, XML_FALSE);
        return;
      }
      std::sort(self->manifestCompact_.begin(), self->manifestCompact_.end());
    }
    return;
  }

  if (self->state == IN_BOOK_TITLE && strcmp(name, "dc:title") == 0) {
    self->title.resize(utf8NormalizeNfc(&self->title[0], self->title.size()));
    self->state = IN_METADATA;
    return;
  }

  if (self->state == IN_BOOK_AUTHOR && strcmp(name, "dc:creator") == 0) {
    self->author.resize(utf8NormalizeNfc(&self->author[0], self->author.size()));
    self->state = IN_METADATA;
    return;
  }

  if (self->state == IN_BOOK_LANGUAGE && strcmp(name, "dc:language") == 0) {
    // Trim ASCII whitespace (pretty-printed OPF may have newlines around the tag text)
    auto& lang = self->language;
    const size_t start = lang.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
      lang.clear();
    } else {
      const size_t end = lang.find_last_not_of(" \t\r\n");
      lang = lang.substr(start, end - start + 1);
    }
    self->state = IN_METADATA;
    return;
  }

  if (self->state == IN_METADATA && (strcmp(name, "metadata") == 0 || strcmp(name, "opf:metadata") == 0)) {
    self->state = IN_PACKAGE;
    return;
  }

  if (self->state == IN_PACKAGE && (strcmp(name, "package") == 0 || strcmp(name, "opf:package") == 0)) {
    self->state = START;
    return;
  }
}

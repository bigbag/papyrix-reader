#include "Fb2Parser.h"

#include <BookCacheFiles.h>
#include <BuildArena.h>
#include <ExpatEncodingHandler.h>
#include <Fb2.h>
#include <GfxRenderer.h>
#include <Hyphenation.h>
#include <Logging.h>
#include <Page.h>
#include <ParsedText.h>
#include <ParserScratch.h>
#include <SDCardManager.h>
#include <Utf8.h>
#include <core/PerfLog.h>
#include <esp_heap_caps.h>

#ifdef ARDUINO
#include <esp_task_wdt.h>
#endif

#define TAG "FB2_PARSE"

#include <cstring>
#include <memory>
#include <new>
#include <utility>

namespace {
constexpr size_t READ_CHUNK_SIZE = 4096;

bool isWhitespace(char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; }

const char* stripNamespace(const char* name) {
  const char* local = strrchr(name, ':');
  return local ? local + 1 : name;
}

const char* PARAGRAPH_TAGS[] = {"v", "text-author", "th", "td"};
constexpr int NUM_PARAGRAPH_TAGS = sizeof(PARAGRAPH_TAGS) / sizeof(PARAGRAPH_TAGS[0]);

const char* BLOCK_TAGS[] = {"poem", "stanza", "cite", "epigraph", "annotation"};
constexpr int NUM_BLOCK_TAGS = sizeof(BLOCK_TAGS) / sizeof(BLOCK_TAGS[0]);

bool matches(const char* tag, const char* tags[], int count) {
  for (int i = 0; i < count; i++) {
    if (strcmp(tag, tags[i]) == 0) return true;
  }
  return false;
}

class ScratchReporter {
 public:
  ScratchReporter(const char* tag, BuildArena& arena, uint32_t started)
      : tag_(tag),
        arena_(arena),
        started_(started),
        freeBefore_(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
        largestBefore_(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)) {}

  ~ScratchReporter() {
    LOG_DBG(tag_,
            "Scratch high=%zu/%zu failed=%zu fallbacks=%u scope_failures=%u "
            "heap=%zu->%zu largest=%zu->%zu elapsed=%lu ms",
            arena_.highWater(), arena_.capacity(), arena_.failedAllocSize(), arena_.fallbackCount(),
            arena_.scopeFailureCount(), freeBefore_, heap_caps_get_free_size(MALLOC_CAP_8BIT), largestBefore_,
            heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), static_cast<unsigned long>(millis() - started_));
  }

 private:
  const char* tag_;
  BuildArena& arena_;
  uint32_t started_;
  size_t freeBefore_;
  size_t largestBefore_;
};
}  // namespace

Fb2Parser::Fb2Parser(const Fb2& book, int section, GfxRenderer& renderer, const RenderConfig& config)
    : book_(book), section_(section), renderer_(renderer), config_(config) {}

Fb2Parser::~Fb2Parser() {
  if (xmlParser_) {
    XML_ParserFree(xmlParser_);
    xmlParser_ = nullptr;
  }
  if (resumeFile_) {
    resumeFile_.close();
  }
}

void Fb2Parser::reset() {
  if (xmlParser_) {
    XML_ParserFree(xmlParser_);
    xmlParser_ = nullptr;
  }
  if (resumeFile_) {
    resumeFile_.close();
  }
  hasMore_ = true;
  isRtl_ = false;
  buildScratch_ = nullptr;
  stopRequested_ = false;
  layoutAborted_ = false;
  depth_ = 0;
  skipUntilDepth_ = INT_MAX;
  boldUntilDepth_ = INT_MAX;
  italicUntilDepth_ = INT_MAX;
  inBody_ = false;
  inTitle_ = false;
  inSubtitle_ = false;
  inParagraph_ = false;
  bodyCount_ = 0;
  leavesToSkip_ = 0;
  leafDepth_ = -1;
  partWordBufferIndex_ = 0;
  pendingText_.reset();
  replayRequired_ = false;
  inCdata_ = false;
  directionLocked_ = false;
  windowStart_ = 0;
  currentTextBlock_.reset();
  currentPage_.reset();
  currentPageNextY_ = 0;
  pendingImageId_.clear();
  pendingImage_.reset();
  imageRetryRequired_ = false;
  hasImageRefs_ = false;
  sourceEnd_ = 0;
  emittedSourceEnd_ = 0;
  pagesCreated_ = 0;
  hitMaxPages_ = false;
  pendingSpacing_ = 0;
  fileSize_ = 0;
  bytesConsumed_ = 0;
  anchorMap_.clear();
}

bool Fb2Parser::parsePages(const std::function<void(std::unique_ptr<Page>)>& onPageComplete, uint32_t maxPages,
                           const AbortCallback& shouldAbort) {
  const uint32_t scratchStarted = millis();
  ParserScratch scratchBuffer(renderer_.getFrameBuffer(), renderer_.getBufferSize());
  if (scratchBuffer.data() == renderer_.getFrameBuffer()) renderer_.markFrameBufferBorrowed();
  BuildArena scratch(scratchBuffer.data(), scratchBuffer.capacity());
  ScratchReporter scratchReporter(TAG, scratch, scratchStarted);
  buildScratch_ = &scratch;
  struct ClearScratch {
    BuildArena*& slot;
    ~ClearScratch() { slot = nullptr; }
  } clearScratch{buildScratch_};

  onPageComplete_ = onPageComplete;
  maxPages_ = maxPages;
  pagesCreated_ = 0;
  hitMaxPages_ = false;
  stopRequested_ = false;
  shouldAbort_ = shouldAbort;

  Hyphenation::setLanguage(book_.getLanguage());

  // Keep the 4 KB read buffer off the stack: the foreground "page not cached"
  // render runs this whole parse -> layout -> font-render chain on the 8 KB
  // loopTask stack, where an on-stack buffer this size overflows it (Issue #137).
  auto inputScope = scratch.scope();
  std::unique_ptr<uint8_t[]> ownedBuffer;
  uint8_t* buffer = scratch.allocArray<uint8_t>(READ_CHUNK_SIZE);
  if (!buffer) {
    inputScope.release();
    scratch.noteFallback(READ_CHUNK_SIZE);
    ownedBuffer.reset(new (std::nothrow) uint8_t[READ_CHUNK_SIZE]);
    buffer = ownedBuffer.get();
  }
  if (!buffer) {
    LOG_ERR(TAG, "Failed to allocate read buffer");
    return false;
  }

  const auto failParse = [this] {
    // Image cancellation and cache errors do not set an Expat error.
    if (const auto* error = XML_ErrorString(XML_GetErrorCode(xmlParser_))) {
      LOG_ERR(TAG, "Parse error at line %lu: %s", XML_GetCurrentLineNumber(xmlParser_), error);
    }
    bytesConsumed_ = static_cast<uint32_t>(XML_GetCurrentByteIndex(xmlParser_));
    XML_ParserFree(xmlParser_);
    xmlParser_ = nullptr;
    resumeFile_.close();
    return false;
  };

  const auto suspend = [this] {
    bytesConsumed_ = static_cast<uint32_t>(XML_GetCurrentByteIndex(xmlParser_));
    hasMore_ = true;
    if (replayRequired_) {
      XML_ParserFree(xmlParser_);
      xmlParser_ = nullptr;
      resumeFile_.close();
      currentPage_.reset();
      currentTextBlock_.reset();
    }
    return true;
  };

  const auto& sections = book_.getSectionOffsets();
  if (section_ < 0 || static_cast<size_t>(section_) >= sections.size()) return false;
  const auto& section = sections[section_];
  const auto& intros = book_.getIntroductions();
  constexpr char start[] = "<FictionBook><body>";
  constexpr char end[] = "</body></FictionBook>";
  if (xmlParser_ && resumeFile_) {
    LOG_DBG(TAG, "Resuming parse from previous position");

    if (currentTextBlock_ && !currentTextBlock_->isEmpty()) {
      makePages(!pendingText_);
      if (layoutAborted_) return failParse();
      if (stopRequested_) return true;
    }
    if (pendingText_) {
      pendingOffset_ += consumeText(pendingText_.get() + pendingOffset_, pendingLength_ - pendingOffset_);
      if (layoutAborted_) return failParse();
      if (stopRequested_) return true;
      pendingText_.reset();
    }
    if (pendingSpacing_ > 0) {
      currentPageNextY_ += pendingSpacing_;
      pendingSpacing_ = 0;
    }

    if (pendingImage_) {
      addPendingImage();
      if (stopRequested_) return true;
    }
    auto status = processImages(XML_ResumeParser(xmlParser_));
    if (status == XML_STATUS_ERROR) return failParse();
    if (status == XML_STATUS_SUSPENDED || stopRequested_) return suspend();
  } else {
    if (resumeFile_) resumeFile_.close();

    if (!SdMan.openFileForRead(TAG, book_.getSourcePath(), resumeFile_)) {
      LOG_ERR(TAG, "Failed to open file: %s", book_.getSourcePath().c_str());
      return false;
    }

    // Expat gives all sections in one entity the byte range of the reference.
    fileSize_ = book_.sectionBytes(section_, &nextIntro_) + book_.prologBytes() + sizeof(start) + sizeof(end) - 2;
    const auto first = nextIntro_ < intros.size() && intros[nextIntro_].endOffset <= section.startOffset
                           ? intros[nextIntro_].startOffset
                           : section.startOffset;
    leavesToSkip_ = 0;
    for (int i = section_; i > 0 && sections[i - 1].startOffset >= first; --i) ++leavesToSkip_;
    stopAfterLeaf_ = static_cast<size_t>(section_) + 1 < sections.size() &&
                     sections[section_ + 1].startOffset == section.startOffset;
    for (size_t i = nextIntro_; i < intros.size() && intros[i].startOffset <= section.startOffset; ++i)
      if (intros[i].startOffset == section.startOffset) stopAfterLeaf_ = true;
    readingSection_ = false;
    remaining_ = 0;
    xmlParser_ = XML_ParserCreate(book_.xmlEncoding());
    if (!xmlParser_) {
      LOG_ERR(TAG, "Failed to create XML parser");
      resumeFile_.close();
      return false;
    }

    XML_SetUserData(xmlParser_, this);
    XML_SetUnknownEncodingHandler(xmlParser_, expatUnknownEncodingHandler, nullptr);
    XML_SetElementHandler(xmlParser_, startElement, endElement);
    XML_SetCharacterDataHandler(xmlParser_, characterData);
    XML_SetCdataSectionHandler(
        xmlParser_, [](void* user) { static_cast<Fb2Parser*>(user)->inCdata_ = true; },
        [](void* user) { static_cast<Fb2Parser*>(user)->inCdata_ = false; });

    startNewPage();
    // Keep the source encoding and internal entities for the section fragment.
    for (uint32_t left = book_.prologBytes(); left;) {
      if (shouldAbort_ && shouldAbort_()) return failParse();
      const int n = resumeFile_.read(buffer, std::min<size_t>(left, READ_CHUNK_SIZE));
      if (n <= 0 || XML_Parse(xmlParser_, reinterpret_cast<const char*>(buffer), n, XML_FALSE) != XML_STATUS_OK)
        return failParse();
      left -= static_cast<uint32_t>(n);
    }
    if (XML_Parse(xmlParser_, start, sizeof(start) - 1, XML_FALSE) != XML_STATUS_OK) return failParse();
  }

  uint16_t abortCheckCounter = 0;

  while (!readingSection_ || remaining_) {
    if (++abortCheckCounter % 10 == 0) {
#ifdef ARDUINO
      if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
#endif
    }
    if (shouldAbort_ && (abortCheckCounter % 10 == 0) && shouldAbort_()) {
      LOG_INF(TAG, "Aborted by external request");
      bytesConsumed_ = static_cast<uint32_t>(XML_GetCurrentByteIndex(xmlParser_));
      XML_ParserFree(xmlParser_);
      xmlParser_ = nullptr;
      resumeFile_.close();
      hasMore_ = true;
      return false;
    }

    if (!remaining_) {
      readingSection_ = nextIntro_ >= intros.size() || intros[nextIntro_].endOffset > section.startOffset;
      const auto& range = readingSection_ ? section : intros[nextIntro_++];
      if (range.endOffset > resumeFile_.size() || range.startOffset >= range.endOffset ||
          !resumeFile_.seek(range.startOffset))
        return failParse();
      remaining_ = range.endOffset - range.startOffset;
    }
    constexpr size_t endSize = sizeof(end) - 1;
    int bytesRead = resumeFile_.read(buffer, std::min<size_t>(remaining_, READ_CHUNK_SIZE - endSize));
    if (bytesRead <= 0) return failParse();
    remaining_ -= static_cast<uint32_t>(bytesRead);
    const bool done = readingSection_ && !remaining_;
    if (done) {
      memcpy(buffer + bytesRead, end, endSize);
      bytesRead += endSize;
    }
    auto status = processImages(XML_Parse(xmlParser_, reinterpret_cast<const char*>(buffer), bytesRead, done));
    if (status == XML_STATUS_ERROR) return failParse();

    if (status == XML_STATUS_SUSPENDED || stopRequested_) return suspend();
  }

  // Flush remaining content
  flushPartWordBuffer();
  if (currentTextBlock_ && !currentTextBlock_->isEmpty()) {
    makePages();
    if (layoutAborted_) return failParse();
  }

  // Emit final page
  if (currentPage_ && !currentPage_->elements.empty()) {
    emitPage();
  }

  bytesConsumed_ = static_cast<uint32_t>(XML_GetCurrentByteIndex(xmlParser_));
  XML_ParserFree(xmlParser_);
  xmlParser_ = nullptr;
  resumeFile_.close();
  currentTextBlock_.reset();
  currentPage_.reset();
  hasMore_ = false;

  LOG_INF(TAG, "Parsed %u pages from section %d", pagesCreated_, section_);
  return true;
}

void XMLCALL Fb2Parser::startElement(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto* self = static_cast<Fb2Parser*>(userData);
  const char* localName = stripNamespace(name);

  // Prevent stack overflow from deeply nested XML
  if (self->depth_ >= 100) {
    self->depth_++;
    return;
  }

  if (self->skipUntilDepth_ < self->depth_) {
    self->depth_++;
    return;
  }

  if (strcmp(localName, "binary") == 0) {
    self->skipUntilDepth_ = self->depth_;
    self->depth_++;
    return;
  }

  if (strcmp(localName, "body") == 0) {
    self->bodyCount_++;
    self->inBody_ = (self->bodyCount_ == 1);
    self->depth_++;
    return;
  }

  if (!self->inBody_) {
    self->depth_++;
    return;
  }

  const bool section = strcmp(localName, "section") == 0;
  if (section && self->depth_ + self->book_.omittedDepth(self->section_ - std::max(0, self->leavesToSkip_)) < 99)
    self->leafDepth_ = self->depth_;
  if (self->leavesToSkip_ != 0) {
    ++self->depth_;
    return;
  }
  if (section) {
    if (self->anchorMap_.empty()) self->anchorMap_.emplace_back("section_0", self->pagesCreated_);
  } else if (strcmp(localName, "title") == 0) {
    self->inTitle_ = true;
    self->boldUntilDepth_ = std::min(self->boldUntilDepth_, self->depth_);
    self->flushPartWordBuffer();
    if (self->currentTextBlock_ && !self->currentTextBlock_->isEmpty()) {
      self->makePages();
    }
    self->startNewTextBlock(TextBlock::CENTER_ALIGN);
  } else if (strcmp(localName, "subtitle") == 0) {
    self->inSubtitle_ = true;
    self->boldUntilDepth_ = std::min(self->boldUntilDepth_, self->depth_);
    self->flushPartWordBuffer();
    if (self->currentTextBlock_ && !self->currentTextBlock_->isEmpty()) {
      self->makePages();
    }
    self->startNewTextBlock(TextBlock::CENTER_ALIGN);
  } else if (strcmp(localName, "p") == 0) {
    self->inParagraph_ = true;
    if (!self->currentTextBlock_) {
      TextBlock::BLOCK_STYLE style = self->inTitle_ || self->inSubtitle_
                                         ? TextBlock::CENTER_ALIGN
                                         : static_cast<TextBlock::BLOCK_STYLE>(self->config_.paragraphAlignment);
      self->startNewTextBlock(style);
    }
  } else if (strcmp(localName, "emphasis") == 0) {
    self->flushPartWordBuffer();
    self->italicUntilDepth_ = std::min(self->italicUntilDepth_, self->depth_);
  } else if (strcmp(localName, "code") == 0) {
    self->flushPartWordBuffer();
    self->italicUntilDepth_ = std::min(self->italicUntilDepth_, self->depth_);
  } else if (strcmp(localName, "strong") == 0) {
    self->flushPartWordBuffer();
    self->boldUntilDepth_ = std::min(self->boldUntilDepth_, self->depth_);
  } else if (strcmp(localName, "empty-line") == 0) {
    self->flushPartWordBuffer();
    if (self->currentTextBlock_ && !self->currentTextBlock_->isEmpty()) {
      self->makePages();
    }
    self->addVerticalSpacing(1);
  } else if (strcmp(localName, "image") == 0 && self->config_.showImages) {
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(stripNamespace(atts[i]), "href") != 0) continue;
      const char* ref = atts[i + 1];
      if (ref[0] == '#' && ref[1] && strlen(ref + 1) <= UINT8_MAX) {
        self->pendingImageId_ = ref + 1;
        XML_StopParser(self->xmlParser_, XML_TRUE);
      }
      break;
    }
  } else if (matches(localName, PARAGRAPH_TAGS, NUM_PARAGRAPH_TAGS)) {
    self->inParagraph_ = true;
    if (!self->currentTextBlock_) {
      self->startNewTextBlock(TextBlock::LEFT_ALIGN);
    }
  } else if (matches(localName, BLOCK_TAGS, NUM_BLOCK_TAGS)) {
    self->flushPartWordBuffer();
    if (self->currentTextBlock_ && !self->currentTextBlock_->isEmpty()) {
      self->makePages();
    }
    self->addVerticalSpacing(1);
  }

  self->depth_++;
}

void XMLCALL Fb2Parser::endElement(void* userData, const XML_Char* name) {
  auto* self = static_cast<Fb2Parser*>(userData);
  const char* localName = stripNamespace(name);

  if (self->inBody_ && self->depth_ - 1 == self->leafDepth_ && strcmp(localName, "section") == 0) {
    self->leafDepth_ = -1;
    if (self->leavesToSkip_ > 0 || self->stopAfterLeaf_) --self->leavesToSkip_;
  }
  if (self->skipUntilDepth_ == self->depth_ - 1) {
    self->skipUntilDepth_ = INT_MAX;
    --self->depth_;
    return;
  }
  if (self->leavesToSkip_ != 0 && self->inBody_ && strcmp(localName, "body") != 0) {
    --self->depth_;
    return;
  }

  if (strcmp(localName, "emphasis") == 0 || strcmp(localName, "code") == 0 || strcmp(localName, "strong") == 0) {
    self->flushPartWordBuffer();
  }

  self->depth_--;

  if (self->depth_ <= self->boldUntilDepth_) {
    self->boldUntilDepth_ = INT_MAX;
  }
  if (self->depth_ <= self->italicUntilDepth_) {
    self->italicUntilDepth_ = INT_MAX;
  }

  if (!self->inBody_) {
    if (strcmp(localName, "body") == 0) {
      // Closing body tag — nothing more to do
    }
    return;
  }

  if (strcmp(localName, "body") == 0) {
    self->inBody_ = false;
    return;
  }

  if (strcmp(localName, "title") == 0 || strcmp(localName, "subtitle") == 0) {
    if (strcmp(localName, "title") == 0)
      self->inTitle_ = false;
    else
      self->inSubtitle_ = false;
    self->flushPartWordBuffer();
    self->makePages();
    if (self->currentTextBlock_ && self->currentTextBlock_->isEmpty()) self->currentTextBlock_.reset();
    self->addVerticalSpacing(1);
  } else if (strcmp(localName, "p") == 0 || matches(localName, PARAGRAPH_TAGS, NUM_PARAGRAPH_TAGS)) {
    self->inParagraph_ = false;
    self->flushPartWordBuffer();
    self->makePages();
    if (self->currentTextBlock_ && self->currentTextBlock_->isEmpty()) self->currentTextBlock_.reset();
  } else if (matches(localName, BLOCK_TAGS, NUM_BLOCK_TAGS)) {
    self->flushPartWordBuffer();
    if (self->currentTextBlock_ && !self->currentTextBlock_->isEmpty()) {
      self->makePages();
    }
    self->addVerticalSpacing(1);
  }
}

void XMLCALL Fb2Parser::characterData(void* userData, const XML_Char* s, int len) {
  auto* self = static_cast<Fb2Parser*>(userData);

  if (self->skipUntilDepth_ < self->depth_) return;
  if (!self->inBody_ || self->leavesToSkip_ != 0) return;

  if (self->layoutAborted_ || self->replayRequired_) return;
  const int consumed = self->stopRequested_ ? 0 : self->consumeText(s, len);
  if (consumed == len || self->layoutAborted_) return;

  // Expat can finish a converted token in several callbacks after suspension.
  constexpr size_t limit = READ_CHUNK_SIZE * 3;
  const size_t bytes = len - consumed;
  const size_t used = self->pendingText_ ? self->pendingLength_ : 0;
  if (!self->inCdata_ && bytes <= limit - used) {
    if (!used) {
      const size_t capacity = self->book_.xmlEncoding() ? bytes : limit;
      if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= capacity)
        self->pendingText_.reset(new (std::nothrow) char[capacity]);
      self->pendingOffset_ = 0;
    }
    if (self->pendingText_ && (!used || !self->book_.xmlEncoding())) {
      memcpy(self->pendingText_.get() + used, s + consumed, bytes);
      self->pendingLength_ = static_cast<int>(used + bytes);
      return;
    }
  }
  // Keep the completed pages. PageCache replays the section on the next extension.
  self->replayRequired_ = true;
  self->pendingText_.reset();
}

int Fb2Parser::consumeText(const char* s, int len) {
  for (int i = 0; i < len; ++i) {
    if (isWhitespace(s[i])) {
      if (partWordBufferIndex_) flushPartWordBuffer();
      continue;
    }
    if (partWordBufferIndex_ > MAX_WORD_SIZE - 4) {
      const auto byte = static_cast<unsigned char>(s[i]);
      const int length = byte >= 0xf0 ? 4 : byte >= 0xe0 ? 3 : byte >= 0xc0 ? 2 : 1;
      if (partWordBufferIndex_ + length > MAX_WORD_SIZE) flushPartWordBuffer();
    }
    if (!partWordBufferIndex_ && currentTextBlock_ &&
        (currentTextBlock_->size() >= ParsedText::kMaxWordsPerBlock / 2 || sourceEnd_ - windowStart_ >= 8192)) {
      makePages(false);
      if (stopRequested_ || layoutAborted_) return i;
    }
    partWordBuffer_[partWordBufferIndex_++] = s[i];
  }
  return len;
}

void Fb2Parser::flushPartWordBuffer() {
  if (!currentTextBlock_ || partWordBufferIndex_ == 0) {
    partWordBufferIndex_ = 0;
    return;
  }

  partWordBuffer_[partWordBufferIndex_] = '\0';
  partWordBufferIndex_ = static_cast<int>(utf8NormalizeNfc(partWordBuffer_, partWordBufferIndex_));

  if (!directionLocked_ && !isRtl_ && ScriptDetector::classify(partWordBuffer_) == ScriptDetector::Script::ARABIC) {
    isRtl_ = true;
    currentTextBlock_->setRtl(true);
  }

  sourceEnd_ += partWordBufferIndex_;
  currentTextBlock_->addWord(partWordBuffer_, getCurrentFontFamily(), sourceEnd_, partWordBufferIndex_);
  partWordBufferIndex_ = 0;
}

void Fb2Parser::startNewTextBlock(TextBlock::BLOCK_STYLE style) {
  if (stopRequested_) return;
  if (currentTextBlock_) {
    if (currentTextBlock_->isEmpty()) {
      currentTextBlock_->setStyle(style);
      return;
    }
    makePages();
  }
  if (!pendingImage_) isRtl_ = false;
  currentTextBlock_.reset(new ParsedText(style, config_.indentLevel, config_.hyphenation, true, isRtl_));
  windowStart_ = sourceEnd_;
  directionLocked_ = false;
}

void Fb2Parser::makePages(bool paragraphEnd) {
  if (!currentTextBlock_ || currentTextBlock_->isEmpty()) return;

  flushPartWordBuffer();

  if (!currentPage_) {
    startNewPage();
  }

  const int lineHeight = static_cast<int>(renderer_.getLineHeight(config_.fontId) * config_.lineCompression);
  const uint32_t layoutStarted = perfMsNow();
  const bool completed = currentTextBlock_->layoutAndExtractLines(
      renderer_, config_.fontId, config_.viewportWidth,
      [this](const std::shared_ptr<TextBlock>& line) { addLineToPage(line); }, paragraphEnd,
      [this] {
        if (!hitMaxPages_ && !layoutAborted_ && shouldAbort_) layoutAborted_ = shouldAbort_();
        return hitMaxPages_ || layoutAborted_;
      },
      buildScratch_);
  readerPerfLog("fb2-layout", layoutStarted);
  if (!completed && !hitMaxPages_) {
    layoutAborted_ = true;
    XML_ParsingStatus status;
    XML_GetParsingStatus(xmlParser_, &status);
    if (status.parsing == XML_PARSING) XML_StopParser(xmlParser_, XML_TRUE);
    return;
  }

  if (!paragraphEnd) {
    directionLocked_ = true;
    windowStart_ = sourceEnd_;
    return;
  }
  if (!hitMaxPages_) {
    switch (config_.spacingLevel) {
      case 1:
        currentPageNextY_ += lineHeight / 4;
        break;
      case 3:
        currentPageNextY_ += lineHeight;
        break;
    }
    currentTextBlock_.reset();
  } else if (currentTextBlock_->isEmpty()) {
    switch (config_.spacingLevel) {
      case 1:
        pendingSpacing_ += lineHeight / 4;
        break;
      case 3:
        pendingSpacing_ += lineHeight;
        break;
    }
    currentTextBlock_.reset();
  }
}

// Convert outside the Expat callback so the decoder can use the loop task stack.
XML_Status Fb2Parser::processImages(XML_Status status) {
  while (status == XML_STATUS_SUSPENDED && !pendingImageId_.empty()) {
    flushPartWordBuffer();
    bool cancelled = false;
    const auto abort = [&] {
      if (!cancelled && shouldAbort_ && shouldAbort_()) cancelled = true;
      return cancelled;
    };
    bool retry = false;
    pendingImage_ = book_.loadImage(pendingImageId_, config_, abort, !hasImageRefs_, retry);
    hasImageRefs_ = true;
    pendingImageId_.clear();
    if (abort()) return XML_STATUS_ERROR;
    if (retry) {
      // Invalidate exact counts before a page with a placeholder can reach disk.
      if (!imageRetryRequired_ && !papyrix::removeCacheFile(book_.getCachePath() + "/metrics.bin"))
        return XML_STATUS_ERROR;
      imageRetryRequired_ = true;
      // Keep image-only sections reachable while the cache waits for a retry.
      pendingImage_ = std::make_shared<ImageBlock>("", config_.viewportWidth, renderer_.getLineHeight(config_.fontId));
    }
    if (pendingImage_) {
      if (currentTextBlock_) imageTextStyle_ = currentTextBlock_->getStyle();
      makePages();
      if (layoutAborted_) return XML_STATUS_ERROR;
      if (stopRequested_) break;
      addPendingImage();
      if (stopRequested_) break;
    } else {
      ++sourceEnd_;
    }
    status = XML_ResumeParser(xmlParser_);
  }
  return layoutAborted_ ? XML_STATUS_ERROR : status;
}

void Fb2Parser::addPendingImage() {
  if (inParagraph_ || inTitle_ || inSubtitle_) startNewTextBlock(imageTextStyle_);
  const int height = pendingImage_->getHeight();
  const int x = (config_.viewportWidth - pendingImage_->getWidth()) / 2;
  const bool tall = height > config_.viewportHeight / 2;
  ensureRoom(tall ? config_.viewportHeight : height);
  const int y = tall ? (config_.viewportHeight - height) / 2 : currentPageNextY_;
  currentPage_->elements.push_back(std::make_shared<PageImage>(std::move(pendingImage_), x, y));
  currentPage_->sourceEnd = ++sourceEnd_;
  currentPageNextY_ = tall ? config_.viewportHeight : y + height;
}

void Fb2Parser::emitPage() {
  emittedSourceEnd_ = currentPage_->sourceEnd;
  onPageComplete_(std::move(currentPage_));
  pagesCreated_++;
}

void Fb2Parser::ensureRoom(int height) {
  if (!currentPage_) {
    startNewPage();
  }

  if (currentPageNextY_ + height > config_.viewportHeight && currentPage_->elements.empty()) currentPageNextY_ = 0;
  if (currentPageNextY_ + height > config_.viewportHeight && !currentPage_->elements.empty()) {
    emitPage();
    startNewPage();

    if (maxPages_ > 0 && pagesCreated_ >= maxPages_) {
      hitMaxPages_ = true;
      stopRequested_ = true;
      XML_ParsingStatus status;
      XML_GetParsingStatus(xmlParser_, &status);
      if (status.parsing != XML_SUSPENDED) XML_StopParser(xmlParser_, XML_TRUE);
    }
  }
}

void Fb2Parser::addLineToPage(std::shared_ptr<TextBlock> line) {
  const int lineHeight = static_cast<int>(renderer_.getLineHeight(config_.fontId) * config_.lineCompression);
  ensureRoom(lineHeight);

  currentPage_->elements.push_back(std::make_shared<PageLine>(line, 0, currentPageNextY_));
  currentPage_->sourceEnd = line->sourceLast();
  currentPageNextY_ += lineHeight;
}

void Fb2Parser::startNewPage() {
  currentPage_.reset(new Page());
  currentPageNextY_ = 0;
}

EpdFontFamily::Style Fb2Parser::getCurrentFontFamily() const {
  bool bold = (boldUntilDepth_ < INT_MAX);
  bool italic = (italicUntilDepth_ < INT_MAX);
  if (bold && italic) return EpdFontFamily::BOLD_ITALIC;
  if (bold) return EpdFontFamily::BOLD;
  if (italic) return EpdFontFamily::ITALIC;
  return EpdFontFamily::REGULAR;
}

void Fb2Parser::addVerticalSpacing(int lines) {
  const int lineHeight = static_cast<int>(renderer_.getLineHeight(config_.fontId) * config_.lineCompression);
  if (stopRequested_)
    pendingSpacing_ += lineHeight * lines;
  else
    currentPageNextY_ += lineHeight * lines;
}

#pragma once

#include <ParsedText.h>
#include <RenderConfig.h>
#include <blocks/BlockStyle.h>
#include <blocks/ImageBlock.h>
#include <blocks/TextBlock.h>
#include <expat.h>

#include <bitset>
#include <climits>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../css/CssParser.h"
#include "DataUriStripper.h"

class BuildArena;
class Page;
class GfxRenderer;
class Print;
enum class StreamReadResult : uint8_t;

#define MAX_WORD_SIZE 200
constexpr int MAX_XML_DEPTH = 100;

class ChapterHtmlSlimParser {
  const std::string filepath;
  GfxRenderer& renderer;
  std::function<bool(std::unique_ptr<Page>)> completePageFn;  // Returns false to stop parsing
  std::function<void(int)> progressFn;                        // Progress callback (0-100)
  int depth = 0;
  int skipUntilDepth = INT_MAX;
  int preformattedUntilDepth = INT_MAX;
  // Effective bold and italic per element, indexed by element open-depth plus one.
  // Slot zero holds the document level. Explicit CSS normal, initial, and inherit
  // resolve against the parent slot after the cascade.
  bool boldAtDepth_[MAX_XML_DEPTH + 2] = {};
  bool italicAtDepth_[MAX_XML_DEPTH + 2] = {};
  int preWsPending = 0;
  // buffer for building up words from characters, will auto break if longer than this
  // leave one char at end for null pointer
  char partWordBuffer[MAX_WORD_SIZE + 1] = {};
  int partWordBufferIndex = 0;
  bool partWordBold_ = false;
  bool partWordItalic_ = false;
  bool nextWordStartsCell_ = false;
  std::unique_ptr<ParsedText> currentTextBlock = nullptr;
  uint32_t sourceEnd_ = 0;
  uint32_t placedSourceEnd_ = 0;
  std::unique_ptr<Page> currentPage = nullptr;
  int16_t currentPageNextY = 0;
  RenderConfig config;

  // Image support
  std::string chapterBasePath;
  std::string imageCachePath;
  std::function<StreamReadResult(const std::string&, Print&, size_t, BuildArena*)> readItemFn;
  BuildArena* buildScratch_ = nullptr;

  // CSS support
  const CssParser* cssParser_ = nullptr;

  // XML parser handle for stopping mid-parse
  XML_Parser xmlParser_ = nullptr;
  bool stopRequested_ = false;
  bool pendingEmergencySplit_ = false;
  bool pendingNewTextBlock_ = false;
  bool pendingBlockRtl_ = false;
  TextBlock::BLOCK_STYLE pendingBlockStyle_ = TextBlock::LEFT_ALIGN;
  BlockStyle pendingBlockStyleFull_;
  int16_t pendingSpacing_ = 0;
  bool pendingRtl_ = false;
  std::bitset<MAX_XML_DEPTH> parentRtl_;
  int16_t currentLeftInset_ = 0;
  BlockStyle currentBlockStyle_;
  // Skip spacingLevel after mid-block flushes (<br>, pre newlines)
  bool skipParagraphSpacing_ = false;

  // Block style stack for CSS margin/padding/alignment inheritance
  std::vector<BlockStyle> blockStyleStack_;

  struct ListEntry {
    int depth;
    bool isOrdered;
    int counter;
  };
  std::vector<ListEntry> listStack_;
  char pendingListMarker_[12] = {};
  std::string pendingPlaceholder_;

  std::shared_ptr<ImageBlock> pendingImage_;

  bool aborted_ = false;

  // External abort callback for cooperative cancellation
  std::function<bool()> externalAbortCallback_ = nullptr;
  bool checkExternalAbort();

  // Image failure rate limiting - skip remaining images after consecutive failures
  uint8_t consecutiveImageFailures_ = 0;
  bool imageRetryRequired_ = false;
  static constexpr uint8_t MAX_CONSECUTIVE_IMAGE_FAILURES = 3;

  // Parser safety - timeout and memory checks
  uint32_t parseStartTime_ = 0;
  uint32_t pagesCreated_ = 0;
  static constexpr uint32_t MAX_PARSE_TIME_MS = 20000;  // 20 second timeout
  static constexpr size_t MIN_FREE_HEAP = 8192;         // 8KB minimum free heap

  // Pre-parse data URI stripper to prevent expat OOM on large embedded images
  DataUriStripper dataUriStripper_;

  // Anchor-to-page mapping: element id → page index (0-based)
  std::vector<std::pair<std::string, uint32_t>> anchorMap_;
  // Ids wait for the next source word.
  // The line or image that contains the target supplies its page.
  // On overflow, bind the queued group to the next placed line or image.
  struct PendingAnchor {
    std::string id;
    uint32_t sourceIndex;
    uint32_t page;
  };
  std::vector<PendingAnchor> pendingAnchors_;
  size_t overflowAnchorCount_ = 0;
  static constexpr size_t MAX_PENDING_ANCHORS = 32;
  static constexpr uint32_t kNoSource = UINT32_MAX;
  static constexpr uint32_t kPageUnset = UINT32_MAX;
  uint32_t lastLinePage_ = 0;

  // Check if parsing should abort due to timeout or memory pressure
  bool shouldAbort();

  void startNewTextBlock(TextBlock::BLOCK_STYLE style);
  void addWord(std::string word, EpdFontFamily::Style style, uint32_t sourceBytes = 1);
  void flushPartWordBuffer();
  void reapplyContinuationInsets();
  void makePages();
  void makeEmergencyPages();
  bool finishXmlChunk(bool done);
  void deferAnchor(std::string id);
  void bindOverflowAnchors(uint32_t page);
  void noteAnchorWord(uint32_t sourceIndex);
  void bindAnchorsInLine(const TextBlock& line, uint32_t page);
  void resolvePendingAnchors(uint32_t page, bool wordlessOnly);
  void flushResolvedAnchors();
  std::string cacheImage(const std::string& src);
  void addImageToPage(std::shared_ptr<ImageBlock> image);
  // XML callbacks
  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char** atts);
  static void XMLCALL characterData(void* userData, const XML_Char* s, int len);
  static void XMLCALL endElement(void* userData, const XML_Char* name);
  static void XMLCALL defaultHandler(void* userData, const XML_Char* s, int len);

  // Suspend/resume state
  FsFile file_;
  size_t totalSize_ = 0;
  size_t bytesRead_ = 0;
  int lastProgress_ = -1;
  bool suspended_ = false;  // True when parser is suspended mid-parse (can resume)
  bool xmlDone_ = false;    // XML parser finished but content remains to flush

  bool initParser();
  bool parseLoop();
  void cleanupParser();

 public:
  explicit ChapterHtmlSlimParser(
      const std::string& filepath, GfxRenderer& renderer, const RenderConfig& config,
      const std::function<bool(std::unique_ptr<Page>)>& completePageFn,
      const std::function<void(int)>& progressFn = nullptr, const std::string& chapterBasePath = "",
      const std::string& imageCachePath = "",
      const std::function<StreamReadResult(const std::string&, Print&, size_t, BuildArena*)>& readItemFn = nullptr,
      const CssParser* cssParser = nullptr, const std::function<bool()>& externalAbortCallback = nullptr)
      : filepath(filepath),
        renderer(renderer),
        config(config),
        completePageFn(completePageFn),
        progressFn(progressFn),
        chapterBasePath(chapterBasePath),
        imageCachePath(imageCachePath),
        readItemFn(readItemFn),
        cssParser_(cssParser),
        externalAbortCallback_(externalAbortCallback) {}
  ~ChapterHtmlSlimParser();

  void setBuildScratch(BuildArena* scratch) { buildScratch_ = scratch; }
  void setExternalAbortCallback(const std::function<bool()>& callback) { externalAbortCallback_ = callback; }
  bool parseAndBuildPages();
  bool resumeParsing();
  bool isSuspended() const { return suspended_; }
  void addLineToPage(std::shared_ptr<TextBlock> line);
  bool wasAborted() const { return aborted_; }
  bool requiresImageRebuild() const { return imageRetryRequired_; }
  const std::vector<std::pair<std::string, uint32_t>>& getAnchorMap() const { return anchorMap_; }
  uint32_t bytesRead() const { return static_cast<uint32_t>(bytesRead_); }
  uint32_t totalSize() const { return static_cast<uint32_t>(totalSize_); }
};

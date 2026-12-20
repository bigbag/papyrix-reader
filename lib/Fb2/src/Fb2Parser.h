#pragma once

#include <ContentParser.h>
#include <EpdFontFamily.h>
#include <RenderConfig.h>
#include <ScriptDetector.h>
#include <SdFat.h>
#include <blocks/TextBlock.h>
#include <expat.h>

#include <climits>
#include <functional>
#include <memory>
#include <string>

class BuildArena;
class Fb2;
class ImageBlock;
class Page;
class GfxRenderer;
class ParsedText;

class Fb2Parser : public ContentParser {
 public:
  Fb2Parser(const Fb2& book, int section, GfxRenderer& renderer, const RenderConfig& config);
  ~Fb2Parser() override;

  bool parsePages(const std::function<void(std::unique_ptr<Page>)>& onPageComplete, uint32_t maxPages = 0,
                  const AbortCallback& shouldAbort = nullptr) override;
  bool hasMoreContent() const override { return hasMore_; }
  bool canResume() const override { return xmlParser_ != nullptr; }
  bool requiresImageRebuild() const override { return imageRetryRequired_; }
  void reset() override;
  const std::vector<std::pair<std::string, uint32_t>>& getAnchorMap() const override { return anchorMap_; }
  uint32_t bytesConsumed() const override { return hasImageRefs_ ? emittedSourceEnd_ : bytesConsumed_; }
  uint32_t totalBytes() const override { return hasImageRefs_ ? 0 : static_cast<uint32_t>(fileSize_); }

 private:
  const Fb2& book_;
  const int section_;
  GfxRenderer& renderer_;
  RenderConfig config_;
  bool hasMore_ = true;
  bool isRtl_ = false;
  BuildArena* buildScratch_ = nullptr;

  // Expat state
  XML_Parser xmlParser_ = nullptr;
  bool stopRequested_ = false;
  bool layoutAborted_ = false;

  // XML depth tracking
  int depth_ = 0;
  int skipUntilDepth_ = INT_MAX;
  int boldUntilDepth_ = INT_MAX;
  int italicUntilDepth_ = INT_MAX;
  bool inBody_ = false;
  bool inTitle_ = false;
  bool inSubtitle_ = false;
  bool inParagraph_ = false;
  int bodyCount_ = 0;
  int leavesToSkip_ = 0;
  int leafDepth_ = -1;
  bool stopAfterLeaf_ = false;

  // Word buffer
  static constexpr int MAX_WORD_SIZE = 200;
  char partWordBuffer_[MAX_WORD_SIZE + 1] = {};
  int partWordBufferIndex_ = 0;
  std::unique_ptr<char[]> pendingText_;
  int pendingOffset_ = 0;
  int pendingLength_ = 0;
  bool replayRequired_ = false;
  bool inCdata_ = false;
  bool directionLocked_ = false;
  uint32_t windowStart_ = 0;

  // Page building
  std::unique_ptr<ParsedText> currentTextBlock_;
  std::unique_ptr<Page> currentPage_;
  int16_t currentPageNextY_ = 0;
  std::string pendingImageId_;
  std::shared_ptr<ImageBlock> pendingImage_;
  TextBlock::BLOCK_STYLE imageTextStyle_ = TextBlock::LEFT_ALIGN;
  bool imageRetryRequired_ = false;
  bool hasImageRefs_ = false;
  uint32_t sourceEnd_ = 0;
  uint32_t emittedSourceEnd_ = 0;

  // Anchor map for TOC navigation (section_N → page index)
  std::vector<std::pair<std::string, uint32_t>> anchorMap_;

  // Callback state
  std::function<void(std::unique_ptr<Page>)> onPageComplete_;
  uint32_t maxPages_ = 0;
  uint32_t pagesCreated_ = 0;
  bool hitMaxPages_ = false;
  int16_t pendingSpacing_ = 0;
  AbortCallback shouldAbort_;

  // File reading — kept open between resume calls
  FsFile resumeFile_;
  size_t fileSize_ = 0;
  size_t nextIntro_ = 0;
  uint32_t remaining_ = 0;
  bool readingSection_ = false;
  // PageCache uses the XML byte offset to estimate the number of pages.
  uint32_t bytesConsumed_ = 0;

  // XML callbacks
  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char** atts);
  static void XMLCALL endElement(void* userData, const XML_Char* name);
  static void XMLCALL characterData(void* userData, const XML_Char* s, int len);
  int consumeText(const char* s, int len);

  void flushPartWordBuffer();
  void startNewTextBlock(TextBlock::BLOCK_STYLE style);
  void makePages(bool paragraphEnd = true);
  XML_Status processImages(XML_Status status);
  void addPendingImage();
  void emitPage();
  void ensureRoom(int height);
  void addLineToPage(std::shared_ptr<TextBlock> line);
  void startNewPage();
  EpdFontFamily::Style getCurrentFontFamily() const;
  void addVerticalSpacing(int lines);
};

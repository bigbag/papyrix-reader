#include "ChapterHtmlSlimParser.h"

#include <Bitmap.h>
#include <ExpatEncodingHandler.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <ImageConverter.h>
#include <Logging.h>
#include <Page.h>
#include <SDCardManager.h>
#include <Utf8.h>
#include <ZipFile.h>
#include <core/PerfLog.h>
#include <esp_heap_caps.h>
#include <expat.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>

#include "LayoutCancellation.h"

#define TAG "HTML_PARSER"

using std::min;  // ESP32 Arduino.h provides this via using-declaration

#include "../htmlEntities.h"

const char* HEADER_TAGS[] = {"h1", "h2", "h3", "h4", "h5", "h6"};
constexpr int NUM_HEADER_TAGS = sizeof(HEADER_TAGS) / sizeof(HEADER_TAGS[0]);

// Minimum file size (in bytes) to show progress bar - smaller chapters don't benefit from it
constexpr size_t MIN_SIZE_FOR_PROGRESS = 50 * 1024;  // 50KB

const char* BLOCK_TAGS[] = {"p", "li", "div", "br", "blockquote", "question", "answer", "quotation", "pre"};
constexpr int NUM_BLOCK_TAGS = sizeof(BLOCK_TAGS) / sizeof(BLOCK_TAGS[0]);

const char* BOLD_TAGS[] = {"b", "strong"};
constexpr int NUM_BOLD_TAGS = sizeof(BOLD_TAGS) / sizeof(BOLD_TAGS[0]);

// Monospace inline tags render as italic: no monospace font is bundled, italic is the visual cue.
const char* ITALIC_TAGS[] = {"i", "em", "code", "tt", "kbd", "samp"};
constexpr int NUM_ITALIC_TAGS = sizeof(ITALIC_TAGS) / sizeof(ITALIC_TAGS[0]);

const char* IMAGE_TAGS[] = {"img"};
constexpr int NUM_IMAGE_TAGS = sizeof(IMAGE_TAGS) / sizeof(IMAGE_TAGS[0]);

const char* SKIP_TAGS[] = {"head"};
constexpr int NUM_SKIP_TAGS = sizeof(SKIP_TAGS) / sizeof(SKIP_TAGS[0]);

bool isWhitespace(const char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; }

// paragraphAlignment is the user setting. When CSS sets text-align, CSS wins
// (same as pre-margin parser); otherwise the user setting is used.
BlockStyle blockStyleFromCss(const CssStyle& cssStyle, const float emSize, const uint8_t paragraphAlignment,
                             const uint16_t viewportWidth) {
  BlockStyle bs;
  const float vw = viewportWidth;
  const auto maxHorizontalPx = static_cast<int16_t>(emSize * BlockStyle::MAX_HORIZONTAL_INSET_EM);
  const auto maxVerticalPx = static_cast<int16_t>(emSize * 4.0f);

  bs.marginTop = std::clamp(cssStyle.marginTop.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxVerticalPx);
  bs.marginBottom = std::clamp(cssStyle.marginBottom.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxVerticalPx);
  bs.marginLeft = std::clamp(cssStyle.marginLeft.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxHorizontalPx);
  bs.marginRight = std::clamp(cssStyle.marginRight.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxHorizontalPx);

  bs.paddingTop = std::clamp(cssStyle.paddingTop.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxVerticalPx);
  bs.paddingBottom =
      std::clamp(cssStyle.paddingBottom.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxVerticalPx);
  bs.paddingLeft = std::clamp(cssStyle.paddingLeft.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxHorizontalPx);
  bs.paddingRight =
      std::clamp(cssStyle.paddingRight.toPixelsInt16(emSize, vw), static_cast<int16_t>(0), maxHorizontalPx);

  bs.textAlignDefined = cssStyle.hasTextAlign();
  if (bs.textAlignDefined) {
    switch (cssStyle.textAlign) {
      case TextAlign::Left:
        bs.alignment = TextBlock::LEFT_ALIGN;
        break;
      case TextAlign::Right:
        bs.alignment = TextBlock::RIGHT_ALIGN;
        break;
      case TextAlign::Center:
        bs.alignment = TextBlock::CENTER_ALIGN;
        break;
      case TextAlign::Justify:
        bs.alignment = TextBlock::JUSTIFIED;
        break;
      default:
        bs.alignment = static_cast<TextBlock::BLOCK_STYLE>(paragraphAlignment);
        break;
    }
  } else {
    bs.alignment = static_cast<TextBlock::BLOCK_STYLE>(paragraphAlignment);
  }

  if (cssStyle.hasDirection()) {
    bs.isRtl = (cssStyle.direction == TextDirection::Rtl);
    bs.directionDefined = true;
  }

  return bs;
}

// given the start and end of a tag, check to see if it matches a known tag
bool matches(const char* tag_name, const char* possible_tags[], const int possible_tag_count) {
  for (int i = 0; i < possible_tag_count; i++) {
    if (strcmp(tag_name, possible_tags[i]) == 0) {
      return true;
    }
  }
  return false;
}

// Count input bytes before normalization. Each image takes one position, even if it has no visible pixels.
void ChapterHtmlSlimParser::addWord(std::string word, EpdFontFamily::Style style, uint32_t sourceBytes) {
  const uint32_t sourceFirst = sourceEnd_ + 1;
  sourceEnd_ += sourceBytes;
  noteAnchorWord(sourceFirst);
  currentTextBlock->addWord(std::move(word), style, sourceEnd_, sourceBytes);
}

void ChapterHtmlSlimParser::flushPartWordBuffer() {
  if (!currentTextBlock || partWordBufferIndex == 0) {
    partWordBufferIndex = 0;
    return;
  }

  const bool isBold = partWordBold_;
  const bool isItalic = partWordItalic_;

  EpdFontFamily::Style fontStyle = EpdFontFamily::REGULAR;
  if (isBold && isItalic) {
    fontStyle = EpdFontFamily::BOLD_ITALIC;
  } else if (isBold) {
    fontStyle = EpdFontFamily::BOLD;
  } else if (isItalic) {
    fontStyle = EpdFontFamily::ITALIC;
  }

  partWordBuffer[partWordBufferIndex] = '\0';
  const uint32_t sourceBytes = partWordBufferIndex;
  partWordBufferIndex = utf8NormalizeNfc(partWordBuffer, partWordBufferIndex);
  addWord(partWordBuffer, fontStyle, sourceBytes);
  partWordBufferIndex = 0;
}

// start a new text block if needed
void ChapterHtmlSlimParser::reapplyContinuationInsets() {
  // After makePages() resets currentBlockStyle_, mid-block continuations need the
  // current stack's horizontal insets. Vertical spacing was already spent.
  if (blockStyleStack_.empty()) return;
  BlockStyle cont = blockStyleStack_.back();
  cont.marginTop = 0;
  cont.paddingTop = 0;
  cont.marginBottom = 0;
  cont.paddingBottom = 0;
  if (pendingNewTextBlock_) {
    pendingBlockStyleFull_ = cont;
  } else {
    currentBlockStyle_ = cont;
  }
}

void ChapterHtmlSlimParser::startNewTextBlock(const TextBlock::BLOCK_STYLE style) {
  // A first word can sit wholly in partWordBuffer while the current block
  // still reports empty. Commit it to the old block first, so it keeps the
  // style and direction it was buffered with, before the block is reused or
  // replaced and the new element changes the effective style.
  flushPartWordBuffer();
  if (currentTextBlock) {
    // already have a text block running and it is empty - just reuse it
    if (currentTextBlock->isEmpty()) {
      currentTextBlock->setStyle(style);
      currentTextBlock->setRtl(pendingRtl_);
      return;
    }

    makePages();
    pendingEmergencySplit_ = false;

    // If page batch limit was hit during makePages(), the text block may still
    // contain words that weren't laid out yet. Preserve them for resumeParsing()
    // to process before the XML parser continues.
    if (stopRequested_) {
      pendingNewTextBlock_ = true;
      pendingBlockStyle_ = style;
      pendingBlockStyleFull_ = BlockStyle{};
      return;
    }
  }
  currentTextBlock.reset(new ParsedText(style, config.indentLevel, config.hyphenation, true, pendingRtl_));
}

void XMLCALL ChapterHtmlSlimParser::startElement(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto* self = static_cast<ChapterHtmlSlimParser*>(userData);
  (void)atts;

  // Prevent stack overflow from deeply nested XML
  if (self->depth >= MAX_XML_DEPTH) {
    XML_StopParser(self->xmlParser_, XML_FALSE);
    return;
  }

  // Seed this element's slot with the parent emphasis. Early exits below
  // (images, skipped subtrees) then read fresh values, not stale ones.
  self->boldAtDepth_[self->depth + 1] = self->boldAtDepth_[self->depth];
  self->italicAtDepth_[self->depth + 1] = self->italicAtDepth_[self->depth];

  // Middle of skip
  if (self->skipUntilDepth < self->depth) {
    self->depth += 1;
    return;
  }

  // The HTML hidden attribute carries answer keys, notes, and metadata that
  // must not show; PDF-converted books also hide their OCR layer with it.
  // Check the attribute name only: it can appear with or without a value.
  // This runs before the image and table handlers so hidden subtrees cannot
  // emit placeholders either.
  if (atts != nullptr) {
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "hidden") == 0) {
        self->skipUntilDepth = self->depth;
        self->depth += 1;
        return;
      }
    }
  }

  if (matches(name, IMAGE_TAGS, NUM_IMAGE_TAGS)) {
    std::string srcAttr;
    std::string altText;
    std::string idAttr;
    if (atts != nullptr) {
      for (int i = 0; atts[i]; i += 2) {
        if (strcmp(atts[i], "src") == 0 && atts[i + 1][0] != '\0') {
          srcAttr = atts[i + 1];
        } else if (strcmp(atts[i], "alt") == 0 && atts[i + 1][0] != '\0') {
          altText = atts[i + 1];
        } else if (strcmp(atts[i], "id") == 0 && atts[i + 1][0] != '\0') {
          idAttr = atts[i + 1];
        }
      }
    }
    // Registration is per path: a skipped image (unsupported, aborted, tiny)
    // defers its id without flushing, so the next visible word — fused with
    // any buffered text — adopts it. Visible placement paths defer after
    // draining prior text, so the id names the image or placeholder itself.

    LOG_DBG(TAG, "Found image: src=%s", srcAttr.empty() ? "(empty)" : srcAttr.c_str());

    // Silently skip unsupported image formats (GIF, SVG, WebP, etc.)
    if (!srcAttr.empty() && !ImageConverterFactory::isSupported(srcAttr)) {
      LOG_DBG(TAG, "Skipping unsupported format: %s", srcAttr.c_str());
      self->deferAnchor(idAttr);
      self->depth += 1;
      return;
    }

    // Try to cache and display the image if we have image support configured
    if (!srcAttr.empty() && self->readItemFn && !self->imageCachePath.empty()) {
      // Check abort before and after image caching (conversion can take 10+ seconds for large JPEGs)
      if (self->checkExternalAbort()) {
        self->deferAnchor(idAttr);
        self->depth += 1;
        return;
      }
      std::string cachedPath = self->cacheImage(srcAttr);
      if (self->checkExternalAbort()) {
        self->deferAnchor(idAttr);
        self->depth += 1;
        return;
      }
      if (!cachedPath.empty()) {
        // Read image dimensions from cached BMP
        FsFile bmpFile;
        if (SdMan.openFileForRead("EHP", cachedPath, bmpFile)) {
          Bitmap bitmap(bmpFile, false);
          const auto headerResult = bitmap.parseHeaders();
          if (headerResult == BmpReaderError::Ok && bitmap.hasCompletePixelData()) {
            // Skip tiny decorative images (e.g. 1px-tall line separators) - invisible on e-paper
            if (bitmap.getWidth() < 20 || bitmap.getHeight() < 20) {
              ++self->sourceEnd_;
              bmpFile.close();
              self->deferAnchor(idAttr);
              self->depth += 1;
              return;
            }
            LOG_DBG(TAG, "Image loaded: %dx%d", bitmap.getWidth(), bitmap.getHeight());
            auto imageBlock = std::make_shared<ImageBlock>(cachedPath, bitmap.getWidth(), bitmap.getHeight());
            bmpFile.close();

            // Flush any pending word and text block before adding image;
            // the id must name the image page, never the flushed text.
            self->flushPartWordBuffer();
            self->deferAnchor(idAttr);
            if (self->currentTextBlock && !self->currentTextBlock->isEmpty()) {
              self->makePages();
            }

            self->addImageToPage(std::move(imageBlock));
            self->depth += 1;
            return;
          } else {
            bmpFile.close();
            if (Bitmap::isTransientError(headerResult)) {
              self->imageRetryRequired_ = true;
            } else {
              SdMan.remove(cachedPath.c_str());
              self->imageRetryRequired_ = true;
            }
            LOG_ERR(TAG, "BMP parse failed for cached image");
          }
        } else {
          self->imageRetryRequired_ = true;
          LOG_ERR(TAG, "Failed to open cached BMP: %s", cachedPath.c_str());
        }
      }
    } else {
      LOG_DBG(TAG, "Image skipped: src=%d, readItemFn=%d, imageCachePath=%d", !srcAttr.empty(),
              self->readItemFn != nullptr, !self->imageCachePath.empty());
    }

    // Keep the placeholder out of a block that still has pending text. The
    // id defers after the drain above so the placeholder word adopts it.
    self->startNewTextBlock(TextBlock::CENTER_ALIGN);
    self->deferAnchor(idAttr);
    std::string placeholder = altText.empty() ? "[Image]" : "[Image: " + altText + "]";
    if (self->currentTextBlock && !self->pendingNewTextBlock_) {
      self->addWord(std::move(placeholder), EpdFontFamily::ITALIC);
    } else {
      self->pendingPlaceholder_ = std::move(placeholder);
    }

    self->depth += 1;
    return;
  }

  // Special handling for tables - show placeholder text instead of dropping silently
  // TODO: Render tables - parse table structure (thead, tbody, tr, td, th), calculate
  // column widths, handle colspan/rowspan, and render as formatted text grid.
  if (strcmp(name, "table") == 0) {
    // For now, add placeholder text. Defer it when the batch limit suspended
    // startNewTextBlock(), so it lands in the deferred centered block on resume.
    std::string idAttr;
    if (atts != nullptr) {
      for (int i = 0; atts[i]; i += 2) {
        if (strcmp(atts[i], "id") == 0 && atts[i + 1][0] != '\0') {
          idAttr = atts[i + 1];
        }
      }
    }
    // Same ordering rule as images: commit the buffered word before the id.
    self->flushPartWordBuffer();
    self->deferAnchor(std::move(idAttr));
    self->startNewTextBlock(TextBlock::CENTER_ALIGN);
    if (self->currentTextBlock && !self->pendingNewTextBlock_) {
      self->addWord("[Table omitted]", EpdFontFamily::ITALIC);
    } else {
      self->pendingPlaceholder_ = "[Table omitted]";
    }

    // Skip table contents
    self->skipUntilDepth = self->depth;
    self->depth += 1;
    return;
  }

  if (matches(name, SKIP_TAGS, NUM_SKIP_TAGS)) {
    // start skip
    self->skipUntilDepth = self->depth;
    self->depth += 1;
    return;
  }

  // Skip blocks with role="doc-pagebreak" and epub:type="pagebreak"
  if (atts != nullptr) {
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "role") == 0 && strcmp(atts[i + 1], "doc-pagebreak") == 0 ||
          strcmp(atts[i], "epub:type") == 0 && strcmp(atts[i + 1], "pagebreak") == 0) {
        self->skipUntilDepth = self->depth;
        self->depth += 1;
        return;
      }
    }
  }

  // Skip empty anchor tags with aria-hidden (Pandoc line number anchors)
  // These appear as: <a href="#cb1-1" aria-hidden="true" tabindex="-1"></a>
  if (strcmp(name, "a") == 0 && atts != nullptr) {
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "aria-hidden") == 0 && strcmp(atts[i + 1], "true") == 0) {
        self->skipUntilDepth = self->depth;
        self->depth += 1;
        return;
      }
    }
  }

  // Extract class, style, dir, and id attributes
  std::string classAttr;
  std::string styleAttr;
  std::string dirAttr;
  std::string idAttr;
  if (atts != nullptr) {
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "class") == 0) {
        classAttr = atts[i + 1];
      } else if (strcmp(atts[i], "style") == 0) {
        styleAttr = atts[i + 1];
      } else if (strcmp(atts[i], "dir") == 0) {
        dirAttr = atts[i + 1];
      } else if (strcmp(atts[i], "id") == 0 && atts[i + 1][0] != '\0') {
        idAttr = atts[i + 1];
      }
    }
  }

  // Query CSS for combined style (tag + classes + inline)
  CssStyle cssStyle;
  if (self->cssParser_) {
    cssStyle = self->cssParser_->getCombinedStyle(name, classAttr);
  }
  // Inline styles override stylesheet rules (static method, no instance needed)
  if (!styleAttr.empty()) {
    cssStyle.applyOver(CssParser::parseInlineStyle(styleAttr));
  }
  // HTML dir attribute overrides CSS direction (case-insensitive per HTML spec)
  if (!dirAttr.empty() && strcasecmp(dirAttr.c_str(), "rtl") == 0) {
    cssStyle.direction = TextDirection::Rtl;
    cssStyle.defined.direction = 1;
  } else if (!dirAttr.empty() && strcasecmp(dirAttr.c_str(), "ltr") == 0) {
    cssStyle.direction = TextDirection::Ltr;
    cssStyle.defined.direction = 1;
  }

  // Skip elements with display:none
  if (cssStyle.hasDisplay() && cssStyle.display == CssDisplay::None) {
    self->skipUntilDepth = self->depth;
    self->depth += 1;
    return;
  }

  // Resolve effective emphasis: start from the parent, apply the semantic tag
  // default, then the explicit CSS value. Normal and initial disable the
  // style, inherit falls back to the parent and drops the tag default.
  const bool parentBold = self->boldAtDepth_[self->depth];
  const bool parentItalic = self->italicAtDepth_[self->depth];
  bool effBold = parentBold || matches(name, BOLD_TAGS, NUM_BOLD_TAGS) || matches(name, HEADER_TAGS, NUM_HEADER_TAGS);
  bool effItalic = parentItalic || matches(name, ITALIC_TAGS, NUM_ITALIC_TAGS);
  if (cssStyle.hasFontWeight()) {
    if (cssStyle.fontWeight == CssFontWeight::Bold) {
      effBold = true;
    } else if (cssStyle.fontWeight == CssFontWeight::Inherit) {
      effBold = parentBold;
    } else {
      effBold = false;
    }
  }
  if (cssStyle.hasFontStyle()) {
    if (cssStyle.fontStyle == CssFontStyle::Italic) {
      effItalic = true;
    } else if (cssStyle.fontStyle == CssFontStyle::Inherit) {
      effItalic = parentItalic;
    } else {
      effItalic = false;
    }
  }
  // Emphasis transitions do not flush here: characterData flushes lazily when
  // text with different emphasis arrives, so empty spans keep words joined.
  self->boldAtDepth_[self->depth + 1] = effBold;
  self->italicAtDepth_[self->depth + 1] = effItalic;

  // Track direction for next text block creation
  if (cssStyle.hasDirection()) {
    self->pendingRtl_ = (cssStyle.direction == TextDirection::Rtl);
    self->rtlUntilDepth_ = min(self->rtlUntilDepth_, self->depth);
  }

  // Capture whether the current text block is empty BEFORE startNewTextBlock may flush it.
  // When empty (e.g. <p> opens inside <blockquote> before any text), the parent's vertical
  // margins must be preserved through CSS margin collapsing.
  const bool collapseVertical =
      self->currentTextBlock && self->currentTextBlock->isEmpty() && self->partWordBufferIndex == 0;

  // Helper: apply new block style immediately, or stash it if the old block was
  // suspended mid-layout (pendingNewTextBlock_). Without this, resumeParsing would
  // lay out the old block's remaining words with the new block's margins/width.
  auto applyOrStashBlockStyle = [self, collapseVertical](const BlockStyle& accumulated) {
    auto newStyle = accumulated.withoutBottom();
    if (collapseVertical) {
      newStyle = self->currentBlockStyle_.getCombinedBlockStyle(newStyle, BlockStyle::CombineAxis::Vertical);
    }
    if (self->pendingNewTextBlock_) {
      self->pendingBlockStyleFull_ = newStyle;
    } else {
      self->currentBlockStyle_ = newStyle;
    }
  };

  if (matches(name, HEADER_TAGS, NUM_HEADER_TAGS)) {
    const float emSize = static_cast<float>(self->renderer.getEffectiveLineHeight(self->config.fontId));
    auto headerBlockStyle =
        blockStyleFromCss(cssStyle, emSize, self->config.paragraphAlignment, self->config.viewportWidth);
    headerBlockStyle.textAlignDefined = true;
    if (!cssStyle.hasTextAlign()) {
      headerBlockStyle.alignment = TextBlock::CENTER_ALIGN;
    }
    const auto accumulated =
        self->blockStyleStack_.back().getCombinedBlockStyle(headerBlockStyle, BlockStyle::CombineAxis::Horizontal);
    self->blockStyleStack_.push_back(accumulated);
    self->startNewTextBlock(accumulated.alignment);
    applyOrStashBlockStyle(accumulated);
  } else if (matches(name, BLOCK_TAGS, NUM_BLOCK_TAGS)) {
    if (strcmp(name, "br") == 0) {
      self->flushPartWordBuffer();
      const bool hadContent = self->currentTextBlock && !self->currentTextBlock->isEmpty();
      const auto style = self->currentTextBlock ? self->currentTextBlock->getStyle()
                                                : static_cast<TextBlock::BLOCK_STYLE>(self->config.paragraphAlignment);
      // Mid-block flush: suppress inter-paragraph spacing and restore insets after makePages()
      if (hadContent) self->skipParagraphSpacing_ = true;
      self->startNewTextBlock(style);
      if (hadContent) self->reapplyContinuationInsets();
    } else if (strcmp(name, "pre") == 0) {
      self->preformattedUntilDepth = min(self->preformattedUntilDepth, self->depth);
      self->preWsPending = 0;
      const float emSize = static_cast<float>(self->renderer.getEffectiveLineHeight(self->config.fontId));
      auto preBlockStyle =
          blockStyleFromCss(cssStyle, emSize, self->config.paragraphAlignment, self->config.viewportWidth);
      preBlockStyle.alignment = TextBlock::LEFT_ALIGN;
      preBlockStyle.textAlignDefined = true;
      const auto accumulated =
          self->blockStyleStack_.back().getCombinedBlockStyle(preBlockStyle, BlockStyle::CombineAxis::Horizontal);
      self->blockStyleStack_.push_back(accumulated);
      self->startNewTextBlock(TextBlock::LEFT_ALIGN);
      applyOrStashBlockStyle(accumulated);
    } else {
      const float emSize = static_cast<float>(self->renderer.getEffectiveLineHeight(self->config.fontId));
      const auto resolvedBlockStyle =
          blockStyleFromCss(cssStyle, emSize, self->config.paragraphAlignment, self->config.viewportWidth);
      const auto accumulated =
          self->blockStyleStack_.back().getCombinedBlockStyle(resolvedBlockStyle, BlockStyle::CombineAxis::Horizontal);
      self->blockStyleStack_.push_back(accumulated);
      self->startNewTextBlock(accumulated.alignment);
      applyOrStashBlockStyle(accumulated);

      if (strcmp(name, "li") == 0 && !self->listStack_.empty()) {
        auto& listEntry = self->listStack_.back();
        listEntry.counter++;
        char marker[12] = {};
        if (listEntry.isOrdered) {
          snprintf(marker, sizeof(marker), "%d.", listEntry.counter);
        } else {
          strcpy(marker, "\xe2\x80\xa2");  // U+2022 BULLET
        }
        if (self->currentTextBlock && !self->pendingNewTextBlock_) {
          self->addWord(marker, EpdFontFamily::REGULAR);
        } else {
          memcpy(self->pendingListMarker_, marker, sizeof(self->pendingListMarker_));
        }
      }
    }
  } else if (strcmp(name, "ul") == 0 || strcmp(name, "ol") == 0) {
    self->listStack_.push_back({self->depth, strcmp(name, "ol") == 0, 0});
  }

  // Defer the anchor page until its first content is placed: the open-time
  // page count can precede the page that receives the target.
  self->deferAnchor(std::move(idAttr));

  self->depth += 1;
}

void XMLCALL ChapterHtmlSlimParser::characterData(void* userData, const XML_Char* s, const int len) {
  auto* self = static_cast<ChapterHtmlSlimParser*>(userData);

  // Middle of skip
  if (self->skipUntilDepth < self->depth) {
    return;
  }

  // Zero Width No-Break Space / BOM (U+FEFF) = 0xEF 0xBB 0xBF
  const XML_Char FEFF_BYTE_1 = static_cast<XML_Char>(0xEF);
  const XML_Char FEFF_BYTE_2 = static_cast<XML_Char>(0xBB);
  const XML_Char FEFF_BYTE_3 = static_cast<XML_Char>(0xBF);

  const bool preformatted = self->depth > self->preformattedUntilDepth;

  for (int i = 0; i < len; i++) {
    if (preformatted) {
      const char c = s[i];
      if (c == '\r') continue;  // normalize \r\n to \n
      if (c == '\n') {
        if (self->partWordBufferIndex > 0) self->flushPartWordBuffer();
        self->preWsPending = 0;
        const bool hadContent = self->currentTextBlock && !self->currentTextBlock->isEmpty();
        if (hadContent) self->skipParagraphSpacing_ = true;
        self->startNewTextBlock(TextBlock::LEFT_ALIGN);
        if (hadContent) self->reapplyContinuationInsets();
        continue;
      }
      if (c == ' ' || c == '\t') {
        const int expansion = (c == '\t') ? 4 : 1;
        if (self->partWordBufferIndex > 0) {
          // First whitespace after a word: keep one breakable space (word separator),
          // stash the rest as non-breaking spaces attached to the next word.
          self->flushPartWordBuffer();
          self->preWsPending = expansion - 1;
        } else {
          self->preWsPending += expansion;
        }
        continue;
      }
      // Non-whitespace: flush any pending preserved whitespace as NBSP prefix.
      // Flush mid-drain if the buffer fills, so very long indents don't get truncated.
      if (self->preWsPending > 0) {
        self->partWordBold_ = self->boldAtDepth_[self->depth];
        self->partWordItalic_ = self->italicAtDepth_[self->depth];
      }
      while (self->preWsPending > 0) {
        if (self->partWordBufferIndex > MAX_WORD_SIZE - 2) {
          self->flushPartWordBuffer();
        }
        self->partWordBuffer[self->partWordBufferIndex++] = static_cast<char>(0xc2);
        self->partWordBuffer[self->partWordBufferIndex++] = static_cast<char>(0xa0);
        self->preWsPending--;
      }
      // Fall through to regular accumulation below.
    } else if (isWhitespace(s[i])) {
      // Currently looking at whitespace, if there's anything in the partWordBuffer, flush it
      if (self->partWordBufferIndex > 0) {
        self->flushPartWordBuffer();
      }
      // Skip the whitespace char
      continue;
    }

    // Skip BOM character (sometimes appears before em-dashes in EPUBs)
    if (s[i] == FEFF_BYTE_1) {
      // Check if the next two bytes complete the 3-byte sequence
      if ((i + 2 < len) && (s[i + 1] == FEFF_BYTE_2) && (s[i + 2] == FEFF_BYTE_3)) {
        // Sequence 0xEF 0xBB 0xBF found!
        i += 2;    // Skip the next two bytes
        continue;  // Move to the next iteration
      }
    }

    // Empty elements must not split a word.
    if (self->partWordBufferIndex > 0 && (self->boldAtDepth_[self->depth] != self->partWordBold_ ||
                                          self->italicAtDepth_[self->depth] != self->partWordItalic_)) {
      self->flushPartWordBuffer();
    }

    if (self->partWordBufferIndex >= MAX_WORD_SIZE) {
      // Back up to last valid UTF-8 codepoint boundary to avoid splitting multi-byte chars
      int safeIdx = self->partWordBufferIndex;
      while (safeIdx > 0 && (static_cast<unsigned char>(self->partWordBuffer[safeIdx - 1]) & 0xC0) == 0x80) {
        safeIdx--;
      }
      if (safeIdx > 0 && static_cast<unsigned char>(self->partWordBuffer[safeIdx - 1]) >= 0xC0) {
        safeIdx--;
      }

      if (safeIdx > 0) {
        int overflowLen = self->partWordBufferIndex - safeIdx;
        char overflow[4];
        if (overflowLen > 0) {
          memcpy(overflow, &self->partWordBuffer[safeIdx], overflowLen);
        }
        self->partWordBufferIndex = safeIdx;
        self->flushPartWordBuffer();
        if (overflowLen > 0) {
          memcpy(self->partWordBuffer, overflow, overflowLen);
          self->partWordBufferIndex = overflowLen;
        }
      } else {
        self->flushPartWordBuffer();
      }
    }

    self->partWordBuffer[self->partWordBufferIndex++] = s[i];
    self->partWordBold_ = self->boldAtDepth_[self->depth];
    self->partWordItalic_ = self->italicAtDepth_[self->depth];
  }

  // Flag for deferred split - handled outside XML callback to avoid stack overflow
  if (self->currentTextBlock && self->currentTextBlock->size() > 750) {
    self->pendingEmergencySplit_ = true;
  }
}

void XMLCALL ChapterHtmlSlimParser::endElement(void* userData, const XML_Char* name) {
  auto* self = static_cast<ChapterHtmlSlimParser*>(userData);
  (void)name;

  // A closing tag inside or exiting a skip region (hidden, display:none,
  // table, aria-hidden) must not break the surrounding word: the skipped
  // element never opened a style context, so the buffered part-word belongs
  // to the visible text around it.
  const bool closingSkipped = self->skipUntilDepth <= self->depth - 1;
  if (!closingSkipped && self->partWordBufferIndex > 0) {
    // Inline elements keep their buffered text until the next character.
    const bool shouldBreakText =
        matches(name, BLOCK_TAGS, NUM_BLOCK_TAGS) || matches(name, HEADER_TAGS, NUM_HEADER_TAGS) || self->depth == 1;

    if (shouldBreakText) {
      self->flushPartWordBuffer();
    }
  }

  self->depth -= 1;

  // Inside or exiting a skip region (display:none, <head>, <table>, aria-hidden).
  // startElement returned before pushing blockStyleStack_, so do not pop or
  // addBottom here — that would corrupt parent state.
  if (self->skipUntilDepth <= self->depth) {
    if (self->skipUntilDepth == self->depth) {
      self->skipUntilDepth = INT_MAX;
    }
    return;
  }

  const bool headerOrBlockTag =
      matches(name, HEADER_TAGS, NUM_HEADER_TAGS) || matches(name, BLOCK_TAGS, NUM_BLOCK_TAGS);

  if (headerOrBlockTag && self->currentTextBlock && self->currentTextBlock->isEmpty()) {
    self->currentTextBlock->setStyle(static_cast<TextBlock::BLOCK_STYLE>(self->config.paragraphAlignment));
  }

  if (self->preformattedUntilDepth == self->depth) {
    self->preformattedUntilDepth = INT_MAX;
    self->preWsPending = 0;
  }
  if (self->rtlUntilDepth_ == self->depth) {
    self->rtlUntilDepth_ = INT_MAX;
    self->pendingRtl_ = false;
  }
  if (headerOrBlockTag && strcmp(name, "br") != 0) {
    if (self->blockStyleStack_.size() > 1) {
      self->currentBlockStyle_ = self->currentBlockStyle_.addBottom(self->blockStyleStack_.back());
      self->blockStyleStack_.pop_back();
    }
  }
  while (!self->listStack_.empty() && self->listStack_.back().depth >= self->depth) {
    self->listStack_.pop_back();
  }
}

void XMLCALL ChapterHtmlSlimParser::defaultHandler(void* userData, const XML_Char* s, int len) {
  // Called for text that expat doesn't handle — primarily undeclared entities.
  // Expat handles the 5 built-in XML entities (&amp; &lt; &gt; &quot; &apos;) and any
  // entities declared in the document's DTD. This catches HTML entities like &nbsp;,
  // &mdash;, &ldquo; etc. that many EPUBs use without proper DTD declarations.
  if (len >= 3 && s[0] == '&' && s[len - 1] == ';') {
    const char* utf8 = lookupHtmlEntity(s + 1, len - 2);
    if (utf8) {
      characterData(userData, utf8, static_cast<int>(strlen(utf8)));
      return;
    }
  }
  // Not a recognized entity — silently drop.
  // The default handler also receives XML/DOCTYPE declarations,
  // comments, and processing instructions which must not become visible text.
}

bool ChapterHtmlSlimParser::checkExternalAbort() {
  if (!aborted_ && externalAbortCallback_ && externalAbortCallback_()) aborted_ = true;
  return aborted_;
}

bool ChapterHtmlSlimParser::shouldAbort() {
  if (checkExternalAbort()) return true;

  // Check timeout
  if (millis() - parseStartTime_ > MAX_PARSE_TIME_MS) {
    LOG_ERR(TAG, "Parse timeout exceeded (%u ms)", MAX_PARSE_TIME_MS);
    return true;
  }

  // Check memory pressure
  const size_t freeHeap = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (freeHeap < MIN_FREE_HEAP) {
    LOG_ERR(TAG, "Low memory (%zu bytes free)", freeHeap);
    return true;
  }

  return false;
}

ChapterHtmlSlimParser::~ChapterHtmlSlimParser() { cleanupParser(); }

void ChapterHtmlSlimParser::cleanupParser() {
  if (xmlParser_) {
    XML_SetElementHandler(xmlParser_, nullptr, nullptr);
    XML_SetCharacterDataHandler(xmlParser_, nullptr);
    XML_SetDefaultHandlerExpand(xmlParser_, nullptr);
    XML_ParserFree(xmlParser_);
    xmlParser_ = nullptr;
  }
  if (file_) {
    file_.close();
  }
  currentPage.reset();
  currentTextBlock.reset();
  pendingImage_.reset();
  std::string{}.swap(pendingPlaceholder_);
  pendingAnchors_.clear();
  suspended_ = false;
  xmlDone_ = false;
}

bool ChapterHtmlSlimParser::initParser() {
  parseStartTime_ = millis();
  sourceEnd_ = 0;
  placedSourceEnd_ = 0;
  pendingEmergencySplit_ = false;
  pendingNewTextBlock_ = false;
  pendingSpacing_ = 0;
  aborted_ = false;
  stopRequested_ = false;
  suspended_ = false;
  xmlDone_ = false;
  blockStyleStack_.clear();
  blockStyleStack_.reserve(8);
  memset(boldAtDepth_, 0, sizeof(boldAtDepth_));
  memset(italicAtDepth_, 0, sizeof(italicAtDepth_));
  BlockStyle rootBlockStyle;
  rootBlockStyle.alignment = static_cast<TextBlock::BLOCK_STYLE>(config.paragraphAlignment);
  rootBlockStyle.textAlignDefined = true;
  blockStyleStack_.push_back(rootBlockStyle);
  currentBlockStyle_ = BlockStyle{};
  pendingBlockStyleFull_ = BlockStyle{};
  skipParagraphSpacing_ = false;
  currentLeftInset_ = 0;
  listStack_.clear();
  pendingListMarker_[0] = '\0';
  std::string{}.swap(pendingPlaceholder_);
  pendingImage_.reset();
  dataUriStripper_.reset();
  startNewTextBlock(static_cast<TextBlock::BLOCK_STYLE>(config.paragraphAlignment));

  xmlParser_ = XML_ParserCreate(nullptr);
  if (!xmlParser_) {
    LOG_ERR(TAG, "Couldn't allocate memory for parser");
    return false;
  }

  XML_SetUnknownEncodingHandler(xmlParser_, expatUnknownEncodingHandler, nullptr);

  if (!SdMan.openFileForRead("EHP", filepath, file_)) {
    XML_ParserFree(xmlParser_);
    xmlParser_ = nullptr;
    return false;
  }

  totalSize_ = file_.size();
  bytesRead_ = 0;
  lastProgress_ = -1;
  pagesCreated_ = 0;
  anchorMap_.clear();
  pendingAnchors_.clear();
  lastLinePage_ = 0;

  // Allow parsing documents with undeclared HTML entities (e.g. &nbsp;, &mdash;).
  // Without this, Expat returns XML_ERROR_UNDEFINED_ENTITY for any entity
  // not declared in the document's DTD. UseForeignDTD makes Expat treat
  // undeclared entities as "skipped" rather than errors, passing them to
  // our default handler for resolution via the HTML entity lookup table.
  XML_UseForeignDTD(xmlParser_, XML_TRUE);

  XML_SetUserData(xmlParser_, this);
  XML_SetElementHandler(xmlParser_, startElement, endElement);
  XML_SetCharacterDataHandler(xmlParser_, characterData);
  XML_SetDefaultHandlerExpand(xmlParser_, defaultHandler);

  return true;
}

bool ChapterHtmlSlimParser::parseLoop() {
  int done;

  do {
    if (shouldAbort()) {
      LOG_DBG(TAG, "Aborting parse, pages created: %u", pagesCreated_);
      aborted_ = true;
      break;
    }
    taskYIELD();

    constexpr size_t kReadChunkSize = 4096;
    constexpr size_t kDataUriPrefixSize = 10;
    void* const buf = XML_GetBuffer(xmlParser_, kReadChunkSize + kDataUriPrefixSize);
    if (!buf) {
      LOG_ERR(TAG, "Couldn't allocate memory for buffer");
      cleanupParser();
      return false;
    }

    const int bytesRead = file_.read(static_cast<uint8_t*>(buf), kReadChunkSize);
    if (bytesRead <= 0) {
      LOG_ERR(TAG, "File read error");
      cleanupParser();
      return false;
    }
    size_t len = static_cast<size_t>(bytesRead);

    const size_t originalLen = len;
    len = dataUriStripper_.strip(static_cast<char*>(buf), len, kReadChunkSize + kDataUriPrefixSize);

    bytesRead_ += originalLen;
    if (progressFn && totalSize_ >= MIN_SIZE_FOR_PROGRESS) {
      const int progress = static_cast<int>((bytesRead_ * 100) / totalSize_);
      if (lastProgress_ / 10 != progress / 10) {
        lastProgress_ = progress;
        progressFn(progress);
      }
    }

    done = file_.available() == 0;

    const auto status = XML_ParseBuffer(xmlParser_, static_cast<int>(len), done);
    if (aborted_) {
      cleanupParser();
      return true;
    }
    if (status == XML_STATUS_ERROR) {
      LOG_ERR(TAG, "Parse error at line %lu: %s", XML_GetCurrentLineNumber(xmlParser_),
              XML_ErrorString(XML_GetErrorCode(xmlParser_)));
      cleanupParser();
      return false;
    }

    // XML_STATUS_SUSPENDED means completePageFn returned false (maxPages hit).
    // Parser state is preserved for resume. Close file to free handle.
    if (status == XML_STATUS_SUSPENDED) {
      suspended_ = true;
      file_.close();
      return true;
    }

    // Deferred emergency split - runs outside XML callback to avoid stack overflow.
    // Inside characterData(), the call chain includes expat internal frames (~1-2KB).
    // By splitting here, we save that stack space - critical for external fonts which
    // add extra frames through getExternalGlyphWidth() → ExternalFont::getGlyph() (SD I/O).
    if (pendingEmergencySplit_ && currentTextBlock && !currentTextBlock->isEmpty()) {
      makeEmergencyPages();
    }

    if (aborted_) {
      cleanupParser();
      return true;
    }
    if (stopRequested_) {
      suspended_ = true;
      xmlDone_ = done;
      file_.close();
      return true;
    }
  } while (!done);

  // Reached end of file — finalize unless cancellation already stopped parsing.
  // Process last page if there is still text.
  if (currentTextBlock && !stopRequested_ && !aborted_) {
    makePages();
    if (aborted_) {
      cleanupParser();
      return true;
    }
    if (stopRequested_) {
      // Batch limit hit while flushing final content — stay suspended
      suspended_ = true;
      xmlDone_ = true;
      file_.close();
      return true;
    }
    // Anchors with no content bind to the final page; none exists yet only
    // when nothing was placed, then the last completed page is the closest.
    resolvePendingAnchors(
        currentPage && !currentPage->elements.empty() ? pagesCreated_ : (pagesCreated_ > 0 ? pagesCreated_ - 1 : 0),
        false);
    if (currentPage && !currentPage->elements.empty() && !checkExternalAbort()) {
      completePageFn(std::move(currentPage));
    }
    currentPage.reset();
    currentTextBlock.reset();
  }

  cleanupParser();
  return true;
}

bool ChapterHtmlSlimParser::parseAndBuildPages() {
  if (!initParser()) {
    return false;
  }
  return parseLoop();
}

bool ChapterHtmlSlimParser::resumeParsing() {
  if (!suspended_ || !xmlParser_) {
    return false;
  }
  if (checkExternalAbort()) {
    cleanupParser();
    return true;
  }

  // XML parser already finished — just flush remaining content from finalization
  if (xmlDone_) {
    stopRequested_ = false;
    suspended_ = false;
    parseStartTime_ = millis();

    if (pendingSpacing_ > 0) {
      currentPageNextY += pendingSpacing_;
      pendingSpacing_ = 0;
    }

    if (currentTextBlock && !currentTextBlock->isEmpty()) {
      if (pendingEmergencySplit_) {
        makeEmergencyPages();
      } else {
        makePages();
      }
      if (aborted_) {
        cleanupParser();
        return true;
      }
      if (stopRequested_) {
        // Still more content than fits in one batch — stay suspended
        suspended_ = true;
        return true;
      }
    }

    resolvePendingAnchors(
        currentPage && !currentPage->elements.empty() ? pagesCreated_ : (pagesCreated_ > 0 ? pagesCreated_ - 1 : 0),
        false);
    if (currentPage && !currentPage->elements.empty() && !checkExternalAbort()) {
      completePageFn(std::move(currentPage));
    }
    cleanupParser();
    return true;
  }

  // Reopen file at saved position (closed on suspend to free file handle)
  if (!SdMan.openFileForRead("EHP", filepath, file_)) {
    LOG_ERR(TAG, "Failed to reopen file for resume");
    cleanupParser();
    return false;
  }
  if (!file_.seek(bytesRead_)) {
    cleanupParser();
    return false;
  }

  // Reset per-extend state
  parseStartTime_ = millis();
  stopRequested_ = false;
  suspended_ = false;

  if (pendingSpacing_ > 0) {
    currentPageNextY += pendingSpacing_;
    pendingSpacing_ = 0;
  }

  // Lay out remaining words from the text block that was interrupted when the
  // previous batch hit its page limit. Without this, words after the page-break
  // point in a paragraph are silently lost.
  if (currentTextBlock && !currentTextBlock->isEmpty()) {
    if (pendingEmergencySplit_) {
      makeEmergencyPages();
    } else {
      makePages();
    }
    if (aborted_) {
      cleanupParser();
      return true;
    }
    if (stopRequested_) {
      // Remaining words filled another batch — stay suspended
      suspended_ = true;
      file_.close();
      return true;
    }
  }

  if (pendingImage_) {
    addImageToPage(std::move(pendingImage_));
    if (stopRequested_) {
      suspended_ = true;
      file_.close();
      return true;
    }
  }

  // Complete the deferred startNewTextBlock() that was interrupted by the batch limit.
  // The XML parser already processed startElement() for the new block tag, so we must
  // create the text block here before resuming — otherwise the new paragraph's text
  // would be appended to the old (now empty) text block with wrong style/no break.
  if (pendingNewTextBlock_) {
    pendingNewTextBlock_ = false;
    currentBlockStyle_ = pendingBlockStyleFull_;
    currentTextBlock.reset(
        new ParsedText(pendingBlockStyle_, config.indentLevel, config.hyphenation, true, pendingRtl_));
    if (pendingListMarker_[0] != '\0') {
      addWord(pendingListMarker_, EpdFontFamily::REGULAR);
      pendingListMarker_[0] = '\0';
    }
    if (!pendingPlaceholder_.empty()) {
      addWord(std::move(pendingPlaceholder_), EpdFontFamily::ITALIC);
      pendingPlaceholder_.clear();
    }
  }

  const auto status = XML_ResumeParser(xmlParser_);
  if (aborted_) {
    cleanupParser();
    return true;
  }
  if (status == XML_STATUS_ERROR) {
    LOG_ERR(TAG, "Resume error: %s", XML_ErrorString(XML_GetErrorCode(xmlParser_)));
    cleanupParser();
    return false;
  }

  // If resume itself caused a suspend (maxPages hit again immediately), we're done.
  // Close file to free handle (same as the suspend path inside parseLoop).
  if (status == XML_STATUS_SUSPENDED) {
    suspended_ = true;
    file_.close();
    return true;
  }

  // If the file was already fully read before suspension (small file consumed in one
  // parseLoop iteration), the parser has now finished processing all buffered data.
  // Skip parseLoop() — calling XML_GetBuffer on a finalized parser returns NULL.
  if (file_.available() == 0) {
    if (currentTextBlock && !stopRequested_) {
      makePages();
      if (aborted_) {
        cleanupParser();
        return true;
      }
      if (stopRequested_) {
        suspended_ = true;
        xmlDone_ = true;
        file_.close();
        return true;
      }
      resolvePendingAnchors(
          currentPage && !currentPage->elements.empty() ? pagesCreated_ : (pagesCreated_ > 0 ? pagesCreated_ - 1 : 0),
          false);
      if (currentPage && !currentPage->elements.empty() && !checkExternalAbort()) {
        completePageFn(std::move(currentPage));
      }
      currentPage.reset();
      currentTextBlock.reset();
    }
    cleanupParser();
    return true;
  }

  // Continue the file-reading loop
  return parseLoop();
}

// Queues an id for binding to the page of its first placed content.
void ChapterHtmlSlimParser::deferAnchor(std::string id) {
  if (id.empty()) return;
  if (pendingAnchors_.size() >= MAX_PENDING_ANCHORS) {
    // ponytail: past the cap, bind the queue at its record-time pages;
    // per-id word tracking if a real book exceeds 32 simultaneous ids.
    for (auto& pending : pendingAnchors_) {
      if (pending.page == kPageUnset) pending.page = pending.fallbackPage;
    }
    flushResolvedAnchors();
  }
  pendingAnchors_.push_back({std::move(id), kNoSource, kPageUnset, pagesCreated_});
}

// The next word to be added becomes the first content of every id still
// waiting for one.
void ChapterHtmlSlimParser::noteAnchorWord(const uint32_t sourceIndex) {
  for (auto& pending : pendingAnchors_) {
    if (pending.sourceIndex == kNoSource) pending.sourceIndex = sourceIndex;
  }
}

// A placed line binds the ids whose source word starts in it.
void ChapterHtmlSlimParser::bindAnchorsInLine(const TextBlock& line, const uint32_t page) {
  currentPage->sourceEnd = placedSourceEnd_ = line.sourceLast();
  for (auto& pending : pendingAnchors_) {
    if (pending.page == kPageUnset && pending.sourceIndex != kNoSource && pending.sourceIndex >= line.sourceFirst() &&
        pending.sourceIndex <= line.sourceLast()) {
      pending.page = page;
    }
  }
  flushResolvedAnchors();
}

// Binds ids still waiting for their first word, and optionally all remaining
// ones (end of parse).
void ChapterHtmlSlimParser::resolvePendingAnchors(const uint32_t page, const bool wordlessOnly) {
  for (auto& pending : pendingAnchors_) {
    if (pending.page == kPageUnset && (!wordlessOnly || pending.sourceIndex == kNoSource)) {
      pending.page = page;
    }
  }
  flushResolvedAnchors();
}

// Moves the resolved prefix, in record order, into the anchor map.
void ChapterHtmlSlimParser::flushResolvedAnchors() {
  size_t count = 0;
  while (count < pendingAnchors_.size() && pendingAnchors_[count].page != kPageUnset) ++count;
  for (size_t i = 0; i < count; ++i) {
    anchorMap_.emplace_back(std::move(pendingAnchors_[i].id), pendingAnchors_[i].page);
  }
  pendingAnchors_.erase(pendingAnchors_.begin(), pendingAnchors_.begin() + static_cast<long>(count));
}

void ChapterHtmlSlimParser::addLineToPage(std::shared_ptr<TextBlock> line) {
  if (stopRequested_ || checkExternalAbort()) return;

  if (!currentPage) {
    currentPage.reset(new Page());
    currentPage->sourceEnd = placedSourceEnd_;
    currentPageNextY = 0;
  }

  const int lineHeight = renderer.getEffectiveLineHeight(config.fontId) * config.lineCompression;

  if (currentPageNextY + lineHeight > config.viewportHeight && currentPage->elements.empty()) {
    currentPageNextY = 0;
  }
  if (currentPageNextY + lineHeight > config.viewportHeight && !currentPage->elements.empty()) {
    ++pagesCreated_;
    if (!completePageFn(std::move(currentPage))) {
      if (checkExternalAbort()) return;
      // Preserve this line for the next batch — it's already been
      // extracted from the text block and would be lost otherwise
      currentPage.reset(new Page());
      currentPage->sourceEnd = placedSourceEnd_;
      currentPageNextY = 0;
      currentPage->elements.push_back(std::make_shared<PageLine>(line, currentLeftInset_, currentPageNextY));
      currentPageNextY += lineHeight;
      lastLinePage_ = pagesCreated_;
      bindAnchorsInLine(*line, pagesCreated_);
      stopRequested_ = true;
      if (xmlParser_) {
        XML_StopParser(xmlParser_, XML_TRUE);  // Resumable suspend
      }
      return;
    }
    parseStartTime_ = millis();
    currentPage.reset(new Page());
    currentPage->sourceEnd = placedSourceEnd_;
    currentPageNextY = 0;
  }

  currentPage->elements.push_back(std::make_shared<PageLine>(line, currentLeftInset_, currentPageNextY));
  currentPageNextY += lineHeight;
  lastLinePage_ = pagesCreated_;
  bindAnchorsInLine(*line, pagesCreated_);
}

void ChapterHtmlSlimParser::makeEmergencyPages() {
  const size_t freeHeap = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (freeHeap < MIN_FREE_HEAP) {
    LOG_ERR(TAG, "Low memory (%zu), aborting emergency split", freeHeap);
    aborted_ = true;
    return;
  }
  currentTextBlock->setUseGreedyBreaking(true);
  const int inset = currentBlockStyle_.totalHorizontalInset();
  const uint16_t width =
      (inset < config.viewportWidth) ? static_cast<uint16_t>(config.viewportWidth - inset) : config.viewportWidth;
  currentLeftInset_ = currentBlockStyle_.leftInset();
  const uint32_t layoutStarted = perfMsNow();
  const bool completed = currentTextBlock->layoutAndExtractLines(
      renderer, config.fontId, width, [this](const std::shared_ptr<TextBlock>& line) { addLineToPage(line); }, true,
      [this]() -> bool { return stopRequested_ || shouldAbort(); }, buildScratch_);
  readerPerfLog("epub-layout", layoutStarted);
  pendingEmergencySplit_ = stopRequested_ && !currentTextBlock->isEmpty();
  if (chapter_html::layoutWasAborted(completed, stopRequested_)) aborted_ = true;
}

void ChapterHtmlSlimParser::makePages() {
  if (!currentTextBlock) {
    LOG_ERR(TAG, "No text block to make pages for");
    return;
  }
  pendingEmergencySplit_ = false;

  flushPartWordBuffer();

  // Check memory before expensive layout operation
  const size_t freeHeap = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (freeHeap < MIN_FREE_HEAP) {
    LOG_ERR(TAG, "Insufficient memory for layout (%zu bytes), suspending", freeHeap);
    stopRequested_ = true;
    if (xmlParser_) XML_StopParser(xmlParser_, XML_TRUE);
    return;
  }

  if (!currentPage) {
    currentPage.reset(new Page());
    currentPage->sourceEnd = placedSourceEnd_;
    currentPageNextY = 0;
  }

  const int lineHeight = renderer.getEffectiveLineHeight(config.fontId) * config.lineCompression;

  // Apply top spacing from CSS block style (only once — cleared after to avoid double-applying on resume)
  if (currentBlockStyle_.topInset() > 0) {
    currentPageNextY += currentBlockStyle_.topInset();
    currentBlockStyle_.marginTop = 0;
    currentBlockStyle_.paddingTop = 0;
  }

  // Calculate effective width accounting for horizontal margins/padding
  const int horizontalInset = currentBlockStyle_.totalHorizontalInset();
  const uint16_t effectiveWidth = (horizontalInset < config.viewportWidth)
                                      ? static_cast<uint16_t>(config.viewportWidth - horizontalInset)
                                      : config.viewportWidth;
  currentLeftInset_ = currentBlockStyle_.leftInset();

  const uint32_t layoutStarted = perfMsNow();
  const bool layoutCompleted = currentTextBlock->layoutAndExtractLines(
      renderer, config.fontId, effectiveWidth,
      [this](const std::shared_ptr<TextBlock>& textBlock) { addLineToPage(textBlock); }, true,
      [this]() -> bool { return stopRequested_ || shouldAbort(); }, buildScratch_);
  readerPerfLog("epub-layout", layoutStarted);
  if (chapter_html::layoutWasAborted(layoutCompleted, stopRequested_)) {
    aborted_ = true;
    return;
  }

  // Apply bottom spacing from CSS block style
  if ((!stopRequested_ || currentTextBlock->isEmpty()) && currentBlockStyle_.bottomInset() > 0) {
    currentPageNextY += currentBlockStyle_.bottomInset();
  }

  // Extra paragraph spacing based on spacingLevel (0=none, 1=small, 3=large).
  // Skip when aborted mid-block, or for mid-block continuations (<br>, pre newlines).
  const bool applyParagraphSpacing = !skipParagraphSpacing_;
  if (!stopRequested_) {
    if (applyParagraphSpacing) {
      switch (config.spacingLevel) {
        case 1:
          currentPageNextY += lineHeight / 4;
          break;
        case 3:
          currentPageNextY += lineHeight;
          break;
      }
    }
    skipParagraphSpacing_ = false;
  } else if (currentTextBlock->isEmpty()) {
    if (applyParagraphSpacing) {
      switch (config.spacingLevel) {
        case 1:
          pendingSpacing_ = lineHeight / 4;
          break;
        case 3:
          pendingSpacing_ = lineHeight;
          break;
      }
    }
    skipParagraphSpacing_ = false;
  }
  // If stopRequested_ with remaining words, keep skipParagraphSpacing_ for resume.

  // Keep the block style while a suspended block has unplaced words.
  // Mid-block continuations (<br>, pre newlines) re-apply horizontal insets after this.
  if (!stopRequested_ || currentTextBlock->isEmpty()) {
    currentBlockStyle_ = BlockStyle{};
  }
}

namespace {
enum class ImageMarkerState { Legacy, Permanent, ReadError };

ImageMarkerState readImageMarker(const std::string& path) {
  FsFile file;
  if (!SdMan.openFileForRead(TAG, path, file)) return ImageMarkerState::ReadError;
  const auto size = file.size();
  uint8_t value = 0;
  const int count = size == 1 ? file.read(&value, 1) : 0;
  const bool closed = file.close();
  if (!closed || (size == 1 && count != 1)) return ImageMarkerState::ReadError;
  return size == 1 && value == 1 ? ImageMarkerState::Permanent : ImageMarkerState::Legacy;
}

bool writePermanentImageMarker(const std::string& path) {
  const std::string temp = path + ".tmp";
  FsFile file;
  if (!SdMan.openFileForWrite(TAG, temp, file)) return false;
  const uint8_t value = 1;
  const bool written = file.write(&value, 1) == 1 && file.sync();
  const bool closed = file.close();
  if (!written || !closed) {
    SdMan.remove(temp.c_str());
    return false;
  }
  if (!SdMan.rename(temp.c_str(), path.c_str())) {
    SdMan.remove(temp.c_str());
    return false;
  }
  return true;
}
}  // namespace

std::string ChapterHtmlSlimParser::cacheImage(const std::string& src) {
  // Check abort before starting image processing
  if (checkExternalAbort()) {
    LOG_DBG(TAG, "Abort requested, skipping image");
    return "";
  }

  // Skip data URIs - embedded base64 images can't be extracted and waste memory
  if (src.length() >= 5 && strncasecmp(src.c_str(), "data:", 5) == 0) {
    LOG_DBG(TAG, "Skipping embedded data URI image");
    return "";
  }

  // Resolve relative path from chapter base
  std::string resolvedPath = FsHelpers::normalisePath(chapterBasePath + src);

  // Generate cache filename from hash
  size_t srcHash = std::hash<std::string>{}(resolvedPath);

  std::string cachedBmpPath = imageCachePath + "/" + std::to_string(srcHash) + ".bmp";

  // Check if already cached
  if (SdMan.exists(cachedBmpPath.c_str())) {
    consecutiveImageFailures_ = 0;  // Reset on success
    return cachedBmpPath;
  }

  const std::string failedMarker = imageCachePath + "/" + std::to_string(srcHash) + ".failed";
  if (SdMan.exists(failedMarker.c_str())) {
    const ImageMarkerState marker = readImageMarker(failedMarker);
    if (marker != ImageMarkerState::Legacy) {
      if (marker == ImageMarkerState::ReadError) imageRetryRequired_ = true;
      return "";
    }
    if (!SdMan.remove(failedMarker.c_str())) {
      imageRetryRequired_ = true;
      return "";
    }
  }

  // Bound actual extraction and conversion attempts, not cache hits.
  if (consecutiveImageFailures_ >= MAX_CONSECUTIVE_IMAGE_FAILURES) {
    imageRetryRequired_ = true;
    LOG_DBG(TAG, "Skipping image - too many failures");
    return "";
  }

  // Check if format is supported
  if (!ImageConverterFactory::isSupported(src)) {
    LOG_DBG(TAG, "Unsupported image format: %s", src.c_str());
    if (!writePermanentImageMarker(failedMarker)) imageRetryRequired_ = true;
    consecutiveImageFailures_++;
    return "";
  }

  // Extract image to temp file (include hash in name for uniqueness)
  const std::string tempExt = FsHelpers::isPngFile(src) ? ".png" : ".jpg";
  std::string tempPath = imageCachePath + "/.tmp_" + std::to_string(srcHash) + tempExt;
  FsFile tempFile;
  if (!SdMan.openFileForWrite("EHP", tempPath, tempFile)) {
    LOG_ERR(TAG, "Failed to create temp file for image");
    imageRetryRequired_ = true;
    return "";
  }

  const StreamReadResult extractionResult = readItemFn(resolvedPath, tempFile, 1024, buildScratch_);
  if (extractionResult != StreamReadResult::Success) {
    tempFile.close();
    SdMan.remove(tempPath.c_str());
    if (extractionResult == StreamReadResult::Aborted) aborted_ = true;
    if (checkExternalAbort()) {
      LOG_DBG(TAG, "Image extraction cancelled: %s", resolvedPath.c_str());
      return "";
    }

    LOG_ERR(TAG, "Failed to extract image: %s", resolvedPath.c_str());
    if (extractionResult == StreamReadResult::UnsupportedMethod || extractionResult == StreamReadResult::SizeMismatch ||
        extractionResult == StreamReadResult::NotFound || extractionResult == StreamReadResult::InvalidOffset ||
        extractionResult == StreamReadResult::DecompressionError) {
      if (!writePermanentImageMarker(failedMarker)) imageRetryRequired_ = true;
    } else {
      imageRetryRequired_ = true;
    }
    consecutiveImageFailures_++;
    return "";
  }
  const bool synced = tempFile.sync();
  const bool closed = tempFile.close();
  if (!synced || !closed) {
    SdMan.remove(tempPath.c_str());
    imageRetryRequired_ = true;
    consecutiveImageFailures_++;
    return "";
  }
  if (checkExternalAbort()) {
    SdMan.remove(tempPath.c_str());
    return "";
  }

  const int maxImageHeight = config.viewportHeight;
  ImageConvertConfig convertConfig;
  convertConfig.maxWidth = static_cast<int>(config.viewportWidth);
  convertConfig.maxHeight = maxImageHeight;
  convertConfig.logTag = "EHP";
  convertConfig.shouldAbort = [this] { return checkExternalAbort(); };
  bool transientFailure = false;
  convertConfig.transientFailure = &transientFailure;

  const bool success = ImageConverterFactory::convertToBmp(tempPath, cachedBmpPath, convertConfig);
  SdMan.remove(tempPath.c_str());

  if (!success) {
    SdMan.remove((cachedBmpPath + ".part").c_str());
    if (checkExternalAbort()) {
      LOG_DBG(TAG, "Image conversion cancelled: %s", resolvedPath.c_str());
      return "";
    }

    if (transientFailure) {
      imageRetryRequired_ = true;
    } else {
      if (!writePermanentImageMarker(failedMarker)) imageRetryRequired_ = true;
    }
    LOG_ERR(TAG, "Failed to convert image to BMP: %s", resolvedPath.c_str());
    consecutiveImageFailures_++;
    return "";
  }
  if (checkExternalAbort()) {
    return "";
  }

  consecutiveImageFailures_ = 0;  // Reset on success
  LOG_DBG(TAG, "Cached image: %s", cachedBmpPath.c_str());
  return cachedBmpPath;
}

void ChapterHtmlSlimParser::addImageToPage(std::shared_ptr<ImageBlock> image) {
  if (checkExternalAbort()) return;
  if (stopRequested_) {
    // Batch limit hit while flushing the preceding text block: retain the image
    // so resumeParsing() can drain that text first and then insert it.
    pendingImage_ = std::move(image);
    return;
  }

  const int imageHeight = image->getHeight();
  const int lineHeight = renderer.getEffectiveLineHeight(config.fontId) * config.lineCompression;
  const bool isTallImage = imageHeight > config.viewportHeight / 2;

  if (!currentPage) {
    currentPage.reset(new Page());
    currentPage->sourceEnd = placedSourceEnd_;
    currentPageNextY = 0;
  }

  // Tall images get a dedicated page: flush current page if it has content
  if (isTallImage && currentPage->elements.empty()) currentPageNextY = 0;
  if (isTallImage && !currentPage->elements.empty()) {
    if (checkExternalAbort()) return;
    ++pagesCreated_;
    if (!completePageFn(std::move(currentPage))) {
      if (checkExternalAbort()) return;
      // Page before the image was submitted; the image itself is not on any
      // page yet — retain it for insertion on resume.
      pendingImage_ = std::move(image);
      stopRequested_ = true;
      if (xmlParser_) {
        XML_StopParser(xmlParser_, XML_TRUE);  // Resumable suspend
      }
      return;
    }
    parseStartTime_ = millis();
    currentPage.reset(new Page());
    currentPage->sourceEnd = placedSourceEnd_;
    currentPageNextY = 0;
  }

  // Check if image fits on current page
  if (currentPageNextY + imageHeight > config.viewportHeight && currentPage->elements.empty()) {
    currentPageNextY = 0;
  }
  if (currentPageNextY + imageHeight > config.viewportHeight && !currentPage->elements.empty()) {
    if (checkExternalAbort()) return;
    ++pagesCreated_;
    if (!completePageFn(std::move(currentPage))) {
      if (checkExternalAbort()) return;
      // Current page submitted to make room; image not on any page yet — retain it.
      pendingImage_ = std::move(image);
      stopRequested_ = true;
      if (xmlParser_) {
        XML_StopParser(xmlParser_, XML_TRUE);  // Resumable suspend
      }
      return;
    }
    parseStartTime_ = millis();
    currentPage.reset(new Page());
    currentPage->sourceEnd = placedSourceEnd_;
    currentPageNextY = 0;
  }

  // Center image horizontally (cast to signed to handle images wider than viewport)
  int xPos = (static_cast<int>(config.viewportWidth) - static_cast<int>(image->getWidth())) / 2;
  if (xPos < 0) xPos = 0;

  // Center tall images vertically on their dedicated page
  int yPos = currentPageNextY;
  if (isTallImage && currentPageNextY == 0 && imageHeight < config.viewportHeight) {
    yPos = (config.viewportHeight - imageHeight) / 2;
  }

  currentPage->elements.push_back(std::make_shared<PageImage>(std::move(image), xPos, yPos));
  currentPage->sourceEnd = placedSourceEnd_ = ++sourceEnd_;
  currentPageNextY = yPos + imageHeight + lineHeight;
  resolvePendingAnchors(pagesCreated_, true);

  // Complete the page after a tall image so text continues on the next page
  if (isTallImage) {
    if (checkExternalAbort()) return;
    ++pagesCreated_;
    if (!completePageFn(std::move(currentPage))) {
      if (checkExternalAbort()) return;
      stopRequested_ = true;
      if (xmlParser_) {
        XML_StopParser(xmlParser_, XML_TRUE);  // Resumable suspend
      }
      return;
    }
    parseStartTime_ = millis();
    currentPage.reset();
    currentPageNextY = 0;
  }
}

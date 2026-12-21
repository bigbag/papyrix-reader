#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <Epub/parsers/ChapterHtmlSlimParser.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <JpegToBmpConverter.h>
#include <Page.h>
#include <SDCardManager.h>
#include <ZipFile.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "platform_stubs.h"
#include "test_utils.h"

uint8_t GfxRenderer::frameBuffer_[papyrix::hal::Display::BUFFER_SIZE];

namespace {
using Pages = std::vector<std::unique_ptr<Page>>;
constexpr const char* CHAPTER = "/book/chapter.xhtml";
constexpr const char* CACHE = "/cache/images";
const auto glyphs = [] {
  std::array<EpdGlyph, 95> values{};
  for (auto& glyph : values) {
    glyph.width = 6;
    glyph.height = 10;
    glyph.advanceX = 7;
    glyph.top = 10;
  }
  return values;
}();
const EpdUnicodeInterval intervals[] = {{32, 126, 0}};
const EpdFontData fontData = {nullptr, glyphs.data(), intervals, 1, 14, 10, 3, false};

void cacheImage(const std::string& source, unsigned height, unsigned viewportWidth = 300) {
  constexpr unsigned width = 20;
  const unsigned pixels = ((width * 3 + 3) / 4) * 4 * height;
  std::string bmp(54 + pixels, '\0');
  const auto put = [&bmp](size_t offset, unsigned value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) bmp[offset + i] = static_cast<char>(value >> (8 * i));
  };
  bmp[0] = 'B';
  bmp[1] = 'M';
  put(2, bmp.size(), 4);
  put(10, 54, 4);
  put(14, 40, 4);
  put(18, width, 4);
  put(22, height, 4);
  put(26, 1, 2);
  put(28, 24, 2);
  put(34, pixels, 4);
  const auto path = FsHelpers::normalisePath("/book/" + source);
  SdMan.registerFile(std::string(CACHE) + "/" + std::to_string(std::hash<std::string>{}(path)) + "_" +
                         std::to_string(viewportWidth) + "x120.bmp",
                     bmp);
}

std::string filler(unsigned count, bool inset = false) {
  std::string result;
  for (unsigned i = 0; i < count; ++i) {
    result += inset ? "<p style=\"margin-left:14px\">" : "<p>";
    result += "aa bb cc dd ee ff gg hh ii jj kk ll mm nn oo pp</p>";
  }
  return result;
}

using ReadItem = std::function<StreamReadResult(const std::string&, Print&, size_t, BuildArena*)>;

bool parse(GfxRenderer& renderer, const RenderConfig& config, const std::string& body, unsigned batch, Pages& pages,
           const ReadItem& readItem = [](const std::string&, Print&, size_t, BuildArena*) {
             return StreamReadResult::NotFound;
           },
           bool* retryRequested = nullptr, const CssParser* css = nullptr) {
  SdMan.registerFile(CHAPTER, "<html><body>" + body + "</body></html>");
  unsigned created = 0;
  bool full = false;
  ChapterHtmlSlimParser parser(
      CHAPTER, renderer, config,
      [&](std::unique_ptr<Page> page) {
        if (full) return false;
        pages.push_back(std::move(page));
        full = batch != 0 && ++created >= batch;
        return !full;
      },
      nullptr, "/book/", CACHE, readItem, css);
  if (!parser.parseAndBuildPages()) return false;
  for (unsigned guard = 0; parser.isSuspended() && guard < 128; ++guard) {
    created = 0;
    full = false;
    if (!parser.resumeParsing()) return false;
  }
  if (retryRequested) *retryRequested = parser.requiresImageRebuild();
  return !parser.isSuspended() && !parser.wasAborted();
}

std::vector<std::string> snapshot(const Pages& pages) {
  std::vector<std::string> result;
  for (size_t index = 0; index < pages.size(); ++index) {
    result.push_back("page " + std::to_string(index));
    for (const auto& element : pages[index]->elements) {
      std::string line = std::to_string(element->xPos) + "," + std::to_string(element->yPos);
      if (element->getTag() == TAG_PageImage) {
        const auto& image = static_cast<const PageImage&>(*element).getImageBlock();
        line += " image " + image.getCachedBmpPath() + " " + std::to_string(image.getWidth()) + "x" +
                std::to_string(image.getHeight());
      } else {
        const auto& block = static_cast<const PageLine&>(*element).getTextBlock();
        line += " text " + std::to_string(block.getStyle());
        for (const auto& word : block.getWords()) {
          line += " [" + word.word + ":" + std::to_string(word.style) + ":" + std::to_string(word.xPos) + "]";
        }
      }
      result.push_back(std::move(line));
    }
  }
  return result;
}

std::vector<std::string> markers(const Pages& pages, const std::vector<std::string>& wanted) {
  std::vector<std::string> result;
  for (const auto& page : pages) {
    for (const auto& element : page->elements) {
      if (element->getTag() == TAG_PageImage) {
        result.push_back("IMAGE");
      } else {
        for (const auto& word : static_cast<const PageLine&>(*element).getTextBlock().getWords()) {
          if (std::find(wanted.begin(), wanted.end(), word.word) != wanted.end()) result.push_back(word.word);
        }
      }
    }
  }
  return result;
}

bool centeredPlaceholder(const Pages& pages, const std::string& expected) {
  for (const auto& page : pages) {
    for (const auto& element : page->elements) {
      if (element->getTag() != TAG_PageLine) continue;
      const auto& block = static_cast<const PageLine&>(*element).getTextBlock();
      for (const auto& word : block.getWords()) {
        if (word.word == expected)
          return block.getStyle() == TextBlock::CENTER_ALIGN && word.style == EpdFontFamily::ITALIC;
      }
    }
  }
  return false;
}
StreamReadResult readStoredFile(const std::string& path, Print& out, size_t, BuildArena*) {
  FsFile input;
  if (!SdMan.openFileForRead("TEST", path, input)) return StreamReadResult::OpenFailed;
  uint8_t buffer[256];
  int count = 0;
  while ((count = input.read(buffer, sizeof(buffer))) > 0) {
    if (out.write(buffer, count) != static_cast<size_t>(count)) {
      input.close();
      return StreamReadResult::WriteError;
    }
  }
  input.close();
  return count == 0 ? StreamReadResult::Success : StreamReadResult::ReadError;
}
}  // namespace

int main() {
  TestUtils::TestRunner runner("Chapter HTML suspension");
  SdMan.reset();
  papyrix::hal::Display display(0, 0, 0, 0, 0, 0);
  GfxRenderer renderer(display);
  EpdFont font(&fontData);
  renderer.insertFont(1, EpdFontFamily(&font, &font, &font, &font));
  const RenderConfig config(1, 1.0f, 0, 1, 0, false, true, 300, 120);
  cacheImage("tall.png", 90);
  cacheImage("small.png", 40);
  for (unsigned batch : {0u, 1u}) {
    const std::string body = "<div dir='rtl'><p>one two</p><section style='direction:ltr'>" + filler(6) +
                             "<p>three four</p></section><p>five six</p></div><p>seven eight</p>";
    Pages pages;
    runner.expectTrue(parse(renderer, config, body, batch, pages), "Read nested direction changes");
    std::vector<bool> rtl;
    for (const auto& page : pages) {
      for (const auto& element : page->elements) {
        const auto& words = static_cast<const PageLine&>(*element).getTextBlock().getWords();
        if (words.size() == 2 && words.front().word.size() > 2) rtl.push_back(words.front().xPos > words.back().xPos);
      }
    }
    runner.expectTrue(rtl == std::vector<bool>({true, false, true, false}),
                      "Restore parent direction after a nested override and at the document level");
  }
  {
    const RenderConfig oneLine(1, 1.0f, 0, 1, 0, false, true, 300, 14);
    const std::string body = "<ol dir='rtl'><li>A</li><li>B</li><li dir='ltr'/></ol>";
    Pages reference, batched;
    runner.expectTrue(parse(renderer, oneLine, body, 0, reference) && reference.size() == 3 &&
                          parse(renderer, oneLine, body, 1, batched) && snapshot(batched) == snapshot(reference),
                      "An empty list item keeps its own marker direction across suspension");
  }
  {
    CssParser css;
    SdMan.registerFile("/book/style.css", ".omit { display: none; }");
    runner.expectTrue(css.parseFile("/book/style.css"), "Read hidden element styles");
    const std::string visible = filler(5) + "<p>beforeafter</p><img src='small.png'/>";
    const std::string markup =
        filler(5) + "<p>before<script>code</script><style>.unused{}</style>"
        "<img style='display:none' src='missing.png'/><img class='omit' src='tall.png'/>"
        "<table class='omit'><tr><td>cell</td></tr></table>after</p>"
        "<img class='omit' style='display:block' src='small.png'/>";
    Pages reference;
    runner.expectTrue(parse(renderer, config, visible, 0, reference), "Read visible text and image");
    runner.expectTrue(reference.size() > 1, "A single-page batch must resume");
    for (unsigned batch : {0u, 1u}) {
      Pages actual;
      unsigned reads = 0;
      const auto readImage = [&](const std::string&, Print&, size_t, BuildArena*) {
        ++reads;
        return StreamReadResult::NotFound;
      };
      runner.expectTrue(parse(renderer, config, markup, batch, actual, readImage, nullptr, &css),
                        "Read the chapter with hidden objects");
      runner.expectEq(0u, reads, "Skip hidden resources before extraction");
      runner.expectTrue(snapshot(actual) == snapshot(reference), "Hidden content leaves no text, placeholder or gap");
    }
  }
  {
    const std::string markup =
        "<img src='tall.png'/><p style='margin-top:56px;padding-top:56px'>after</p>";
    for (unsigned batch : {0u, 1u}) {
      Pages pages;
      runner.expectTrue(parse(renderer, config, markup, batch, pages), "large inset after image parses");
      runner.expectTrue(pages.size() == 2, "large inset after image does not create an empty page");
      uint32_t previous = 0;
      for (const auto& page : pages) {
        runner.expectFalse(page->elements.empty(), "large inset emits no blank pages");
        runner.expectTrue(page->sourceEnd >= previous, "large inset preserves source progress");
        previous = page->sourceEnd;
      }
    }
    for (unsigned batch : {0u, 1u}) {
      Pages pages;
      runner.expectTrue(parse(renderer, config, "<img src='tall.png'/>", batch, pages), "final image parses");
      runner.expectTrue(pages.size() == 1 && !pages.front()->elements.empty(),
                        "final tall image has no empty trailing page");
    }
  }
  {
    RenderConfig narrow = config;
    narrow.hyphenation = true;
    narrow.viewportWidth = 45;
    narrow.viewportHeight = 30;
    const std::string word = "e\xCC\x81-one-two-three-four-five-six";
    SdMan.registerFile(CHAPTER, "<html><body><p id='split'>" + word + "</p></body></html>");
    Pages pages;
    ChapterHtmlSlimParser parser(CHAPTER, renderer, narrow, [&](std::unique_ptr<Page> page) {
      pages.push_back(std::move(page));
      return true;
    });
    runner.expectTrue(parser.parseAndBuildPages(), "normalized split word parses");
    runner.expectTrue(pages.size() > 1, "normalized word spans pages");
    for (size_t i = 1; i < pages.size(); ++i) {
      runner.expectTrue(pages[i]->sourceEnd > pages[i - 1]->sourceEnd, "normalized word advances page progress");
    }
    runner.expectTrue(!pages.empty() && pages.back()->sourceEnd == word.size(),
                      "normalized word retains its original source end");
    const auto& anchors = parser.getAnchorMap();
    runner.expectTrue(!anchors.empty() && anchors.front().first == "split" && anchors.front().second == 0,
                      "split word anchor binds its first page");
  }
  {
    RenderConfig narrow = config;
    narrow.hyphenation = true;
    narrow.viewportWidth = 90;
    cacheImage("tall.png", 90, narrow.viewportWidth);
    const std::string markup =
        "<img src='recover.png' alt='例 hyphen&#173;ated&#173;description'/><p>A</p><img src='tall.png'/>";
    Pages failed;
    runner.expectTrue(parse(renderer, narrow, markup, 1, failed,
                            [](const std::string&, Print&, size_t, BuildArena*) { return StreamReadResult::ReadError; }),
                      "mixed-script placeholder suspends and resumes");
    for (unsigned height : {1u, 90u}) {
      cacheImage("recover.png", height, narrow.viewportWidth);
      Pages recovered;
      runner.expectTrue(parse(renderer, narrow, markup, 1, recovered), "decorative and visible images recover");
      runner.expectTrue(failed.size() >= 2 && recovered.size() >= 2 && failed.front()->sourceEnd > 0 &&
                            failed[failed.size() - 2]->sourceEnd == recovered[recovered.size() - 2]->sourceEnd,
                        "source position before the next image does not depend on placeholder fragments");
    }
  }
  const struct {
    const char* name;
    const char* markup;
    const char* expected;
  } cases[] = {
      {"tall", "<img src=\"tall.png\"/>", "IMAGE"},
      {"small", "<img src=\"small.png\"/>", "IMAGE"},
      {"fallback", "<img src=\"missing.png\" alt=\"missing image label\"/>", "[Image: missing image label]"},
  };
  for (const auto& item : cases) {
    for (unsigned count = 0; count <= 12; ++count) {
      const auto label = std::string(item.name) + " boundary " + std::to_string(count);
      const auto body = filler(count, true) + "<div>tailword" + item.markup + "</div><p>afterword</p>" + filler(2);
      const std::vector<std::string> expected = {"tailword", item.expected, "afterword"};
      Pages reference;
      runner.expectTrue(parse(renderer, config, body, 0, reference), label + " parses without a batch limit");
      runner.expectTrue(markers(reference, expected) == expected, label + " retains content once in document order");
      for (unsigned batch : {1U, 2U, 5U}) {
        const auto batchLabel = label + " batch " + std::to_string(batch);
        Pages batched;
        runner.expectTrue(parse(renderer, config, body, batch, batched), batchLabel + " resumes to completion");
        runner.expectTrue(snapshot(batched) == snapshot(reference),
                          batchLabel + " preserves content, style and geometry");
        if (std::string(item.expected) != "IMAGE") {
          runner.expectTrue(centeredPlaceholder(batched, item.expected),
                            batchLabel + " keeps the placeholder centered and italic");
        }
      }
    }
  }

  {
    const std::string table =
        "<table><caption><em>Caption</em></caption><thead><tr><th>First</th><th>Second</th></tr></thead>"
        "<tbody><tr><td>A<span>lpha</span></td><td hidden=''>Hidden</td><td><strong>Beta</strong></td></tr>"
        "<tr><td style='display:none'>Invisible</td><td><p>Gamma</p></td><td><span style='font-style:italic'>Delta</span>"
        "</td></tr></tbody></table>tail<p>After</p>";
    Pages expected;
    runner.expectTrue(parse(renderer, config,
                            "<p><em>Caption</em></p><p><strong>First Second</strong></p>"
                            "<p>Alpha <strong>Beta</strong></p><p>Gamma <em>Delta</em></p><p>tail</p><p>After</p>",
                            0, expected),
                      "Read the equivalent table text without table markup");
    for (unsigned batch : {0U, 1U, 5U}) {
      Pages actual;
      runner.expectTrue(parse(renderer, config, table, batch, actual), "Read a caption, header, and two rows");
      runner.expectTrue(snapshot(actual) == snapshot(expected),
                        "Keep cell boundaries, inline styles, row breaks, and text after the table");
    }
  }
  {
    Pages pages;
    runner.expectTrue(parse(renderer, config, "<table><tr><td>A&#173;</td><td><b>B</b></td><td>,</td></tr></table>",
                            0, pages),
                      "Read cells with a soft hyphen and punctuation");
    if (!pages.empty() && !pages.front()->elements.empty()) {
      const auto& words = static_cast<const PageLine&>(*pages.front()->elements.front()).getTextBlock().getWords();
      runner.expectTrue(words.size() == 3 && words[0].word == "A" && words[1].word == "B" &&
                            words[1].style == EpdFontFamily::BOLD && words[2].word == "," &&
                            words[2].xPos > words[1].xPos + renderer.getTextWidth(config.fontId, "B", EpdFontFamily::BOLD),
                        "Do not join words or attach punctuation across cells");
    } else {
      runner.expectTrue(false, "Place cells with punctuation");
    }
  }
  {
    RenderConfig narrow = config;
    narrow.viewportWidth = 110;
    narrow.viewportHeight = 56;
    std::string markup = "<table><tr><td>";
    for (unsigned i = 0; i < 200; ++i) markup += "aa ";
    markup += "</td></tr><tr><td>";
    for (unsigned i = 0; i < 1500; ++i) markup += "bb ";
    markup += "</td><td>Last</td></tr></table><p>After</p>";
    Pages expected, batched;
    runner.expectTrue(parse(renderer, narrow, markup, 0, expected) && expected.size() > 5,
                      "Read the long row after the page limit");
    runner.expectTrue(parse(renderer, narrow, markup, 5, batched) && snapshot(batched) == snapshot(expected),
                      "Lay out long rows at the same input boundary after resuming");
  }
  {
    RenderConfig narrow = config;
    narrow.viewportWidth = 110;
    narrow.viewportHeight = 56;
    std::string words = "First ";
    for (unsigned i = 0; i < 200; ++i) words += "item ";
    const std::string table =
        "<table><tr><td>" + words + "</td><td>Last</td></tr><tr><td>Next</td></tr></table><p>After</p>";
    Pages expected;
    runner.expectTrue(parse(renderer, narrow, "<p>" + words + "Last</p><p>Next</p><p>After</p>", 0, expected) &&
                          expected.size() > 5,
                      "Read a row that spans more than one five-page batch");
    for (unsigned batch : {0U, 1U, 5U}) {
      Pages actual;
      runner.expectTrue(parse(renderer, narrow, table, batch, actual), "Read and resume the long row");
      runner.expectTrue(snapshot(actual) == snapshot(expected), "Keep all words in a row that spans pages");
    }

    const std::string afterEmpty = "<p>" + words + "</p><p>tail tail</p><p>After</p>";
    const std::string emptyTable =
        "<p>" + words + "</p><table dir='rtl' style='margin-bottom:28px'/>tail tail<p>After</p>";
    expected.clear();
    runner.expectTrue(parse(renderer, narrow, afterEmpty, 0, expected), "Read text with no empty table");
    for (unsigned batch : {0U, 1U, 5U}) {
      Pages actual;
      runner.expectTrue(parse(renderer, narrow, emptyTable, batch, actual), "Read past an empty table");
      runner.expectTrue(snapshot(actual) == snapshot(expected),
                        "An empty table does not change the preceding text block or the direction of the following text");
    }
  }

  std::string spacedWords;
  for (unsigned count = 1; count <= 40; ++count) {
    spacedWords += "one two three four five ";
    const auto body = "<p style=\"margin-bottom:28px\">" + spacedWords + "</p>" + filler(20);
    Pages reference;
    Pages batched;
    const auto label = "bottom spacing boundary " + std::to_string(count);
    runner.expectTrue(parse(renderer, config, body, 0, reference), label + " parses");
    runner.expectTrue(parse(renderer, config, body, 1, batched), label + " resumes");
    runner.expectTrue(snapshot(batched) == snapshot(reference), label + " retains spacing and page positions");
  }

  {
    std::string body = "<p style=\"margin-top:28px\">";
    for (unsigned i = 0; i < 800; ++i) body += "aa ";
    body += "</p>";
    Pages reference;
    runner.expectTrue(parse(renderer, config, body, 0, reference), "final-buffer paragraph parses");
    for (unsigned batch : {1U, 5U}) {
      Pages batched;
      runner.expectTrue(parse(renderer, config, body, batch, batched), "final-buffer paragraph resumes");
      runner.expectTrue(snapshot(batched) == snapshot(reference), "final-buffer resume preserves paragraph spacing");
    }
    SdMan.registerFile(CHAPTER, "<html><body>" + body + "</body></html>");
    unsigned committed = 0;
    ChapterHtmlSlimParser parser(CHAPTER, renderer, config, [&](auto) {
      ++committed;
      return false;
    });
    runner.expectTrue(parser.parseAndBuildPages() && parser.isSuspended(), "final-buffer layout suspends with words");
    const unsigned savedCount = committed;
    testSetLargestFreeBlock(1024);
    const bool resumed = parser.resumeParsing();
    testResetLargestFreeBlock();
    runner.expectTrue(resumed && parser.wasAborted(), "low memory cannot complete unfinished EOF layout");
    runner.expectEq(savedCount, committed, "low-memory EOF resume does not publish a final page");
  }

  {
    std::string body = "<p style=\"margin-bottom:28px\">";
    for (unsigned i = 0; i < 800; ++i) body += "aa ";
    body += "</p><img src=\"small.png\"/>" + filler(2);
    Pages reference;
    runner.expectTrue(parse(renderer, config, body, 0, reference), "large block before image parses");
    for (unsigned batch : {1U, 5U}) {
      Pages batched;
      runner.expectTrue(parse(renderer, config, body, batch, batched), "large block before image resumes");
      runner.expectTrue(snapshot(batched) == snapshot(reference), "image retains spacing after a scheduled split");
    }
  }

  {
    // The first input block ends when emergency layout starts a new page.
    std::string body = "<p data-pad=\"" + std::string(31, 'x') + "\">";
    for (unsigned i = 0; i < 1346; ++i) body += "aa ";
    for (unsigned i = 0; i < 500; ++i) body += "elongated ";
    body += "</p>";
    Pages reference;
    Pages batched;
    runner.expectTrue(parse(renderer, config, body, 0, reference), "read-boundary paragraph parses");
    runner.expectTrue(parse(renderer, config, body, 1, batched), "read-boundary paragraph resumes");
    runner.expectTrue(snapshot(batched) == snapshot(reference), "drained emergency split does not split later text");
  }

  {
    std::string body = "<p style=\"margin-bottom:14px\">";
    for (unsigned i = 0; i < 126; ++i) body += "aa ";
    body += "</p><img src=\"small.png\"/>tailword<p>afterword</p>" + filler(2);
    Pages reference;
    Pages batched;
    runner.expectTrue(parse(renderer, config, body, 0, reference), "drained block before image parses");
    runner.expectTrue(parse(renderer, config, body, 1, batched), "drained block before image resumes");
    runner.expectTrue(snapshot(batched) == snapshot(reference), "drained block applies bottom spacing only once");
  }

  const auto body = filler(6) + "<div>first<img src=\"tall.png\"/></div>" + filler(6) +
                    "<div>second<img src=\"small.png\"/></div>" + filler(6) + "<p>afterword</p>";
  const std::vector<std::string> expected = {"first", "IMAGE", "second", "IMAGE", "afterword"};
  Pages reference;
  runner.expectTrue(parse(renderer, config, body, 0, reference), "multiple images parse without a batch limit");
  runner.expectTrue(markers(reference, expected) == expected, "multiple images retain document order and occur once");
  Pages batched;
  runner.expectTrue(parse(renderer, config, body, 1, batched), "multiple images resume through repeated stops");
  runner.expectTrue(snapshot(batched) == snapshot(reference), "repeated stops retain every page and element");

  {
    std::ifstream fixture(TEST_JPEG_FIXTURE, std::ios::binary);
    const std::string jpeg((std::istreambuf_iterator<char>(fixture)), std::istreambuf_iterator<char>());
    runner.expectTrue(!jpeg.empty(), "real JPEG fixture is available");
    SdMan.registerFile("book/art +#1.jpg", jpeg);
    Pages linked;
    runner.expectTrue(parse(renderer, config, "<img src='./art%20+%231.jpg?size=1#pic'/>", 0, linked, readStoredFile) &&
                          markers(linked, {"IMAGE"}) == std::vector<std::string>{"IMAGE"},
                      "Decode image references without treating plus as a space");
    SdMan.registerFile("book/rotate.jpg", jpeg);
    unsigned rotationExtractions = 0;
    for (bool portrait : {true, false, true}) {
      RenderConfig rotated = config;
      rotated.viewportWidth = portrait ? 50 : 100;
      rotated.viewportHeight = portrait ? 100 : 50;
      Pages pages;
      const auto extract = [&](const std::string& path, Print& out, size_t chunk, BuildArena* scratch) {
        ++rotationExtractions;
        return readStoredFile(path, out, chunk, scratch);
      };
      runner.expectTrue(parse(renderer, rotated, "<img src='rotate.jpg'/>", 1, pages, extract),
                        "Read an illustration after rotation");
      int16_t x, y, w, h;
      runner.expectTrue(pages.size() == 1 && pages.front()->getImageBoundingBox(x, y, w, h) &&
                            (portrait ? w == rotated.viewportWidth : h == rotated.viewportHeight) &&
                            w <= rotated.viewportWidth && h <= rotated.viewportHeight,
                        "The converted image fits the current viewport");
    }
    runner.expectEq(2u, rotationExtractions, "Reuse the first conversion after rotating back");
    FsFile jpegInput;
    jpegInput.setBuffer(jpeg);
    FsFile limitedOutput;
    limitedOutput.setBuffer("");
    limitedOutput.setWriteLimit(70);
    bool writeTransient = false;
    runner.expectFalse(JpegToBmpConverter::jpegFileToBmpStreamWithSize(jpegInput, limitedOutput, 300, 120, nullptr,
                                                                       &writeTransient),
                       "real JPEG short write fails");
    runner.expectTrue(writeTransient, "real JPEG short write reports a transient failure");
    jpegInput.setBuffer(jpeg);
    jpegInput.setFailBufferReadAfter(0);
    bool readTransient = false;
    runner.expectFalse(JpegToBmpConverter::jpegFileToBmpStreamWithSize(jpegInput, limitedOutput, 300, 120, nullptr,
                                                                       &readTransient),
                       "real JPEG input read error fails");
    runner.expectTrue(readTransient, "real JPEG input read error reports a transient failure");
    const auto markerFor = [](const char* source) {
      const auto path = FsHelpers::normalisePath("/book/" + std::string(source));
      return std::string(CACHE) + "/" + std::to_string(std::hash<std::string>{}(path)) + ".failed";
    };
    for (bool existing : {true, false}) {
      for (unsigned fault = 0; fault < 5; ++fault) {
        const std::string source = "cached-read-" + std::to_string(fault) + (existing ? ".png" : ".jpg");
        const auto resolved = FsHelpers::normalisePath("/book/" + source);
        const auto bmpPath =
            std::string(CACHE) + "/" + std::to_string(std::hash<std::string>{}(resolved)) + "_300x120.bmp";
        const std::string label = source + " ";
        if (existing) {
          cacheImage(source, 40);
        } else {
          SdMan.registerFile("book/" + source, jpeg);
        }
        unsigned extractions = 0;
        const auto extract = [&](const std::string& path, Print& out, size_t chunk, BuildArena* scratch) {
          ++extractions;
          return readStoredFile(path, out, chunk, scratch);
        };
        bool injected = false;
        SdMan.setReadObserver([&](const char* path) {
          if (injected || bmpPath != path) return;
          injected = true;
          if (fault == 0) {
            SdMan.setOpenFileForReadFailCount(1);
          } else if (fault == 1) {
            SdMan.setFailBufferReadAfter(gMockBufferReadCalls);
          } else if (fault < 4) {
            SdMan.setFailSeekAfter(fault - 2);
          } else {
            SdMan.setReadLimit(20);
          }
        });
        Pages unreadable;
        bool readRetry = false;
        const auto markup = "<p>before</p><img src=\"" + source + "\"/><p>after</p>";
        const bool parsed = parse(renderer, config, markup, 0, unreadable, extract, &readRetry);
        SdMan.setReadObserver({});
        SdMan.setFailBufferReadAfter(SIZE_MAX);
        SdMan.setFailSeekAfter(SIZE_MAX);
        SdMan.setReadLimit(SIZE_MAX);
        runner.expectTrue(parsed, label + "read failure preserves the text parse");
        runner.expectTrue(markers(unreadable, {"before", "[Image]", "after"}) ==
                              std::vector<std::string>{"before", "[Image]", "after"},
                          label + "read failure preserves text and a placeholder");
        runner.expectTrue(readRetry, label + "read failure requests a section rebuild");
        runner.expectTrue(SdMan.exists(bmpPath), label + "read failure keeps the cached BMP");
        runner.expectFalse(SdMan.exists(markerFor(source.c_str())), label + "read failure leaves no permanent marker");
        Pages readable;
        readRetry = true;
        runner.expectTrue(parse(renderer, config, markup, 0, readable, extract, &readRetry),
                          label + "retries after the read fault clears");
        runner.expectTrue(markers(readable, {"before", "IMAGE", "after"}) ==
                              std::vector<std::string>{"before", "IMAGE", "after"},
                          label + "recovers the cached image in order");
        runner.expectFalse(readRetry, label + "successful read clears the retry request");
        runner.expectEq(existing ? 0U : 1U, extractions, label + "recovery reuses the BMP without extraction");
      }
    }
    for (const auto failure : {StreamReadResult::AllocFailed, StreamReadResult::ReadError}) {
      const std::string source = "extract-" + std::to_string(static_cast<int>(failure)) + ".jpg";
      SdMan.registerFile("book/" + source, jpeg);
      bool failExtraction = true;
      const auto transientExtraction = [&failExtraction, failure](const std::string& path, Print& out, size_t chunk,
                                                                  BuildArena* scratch) {
        if (failExtraction) {
          failExtraction = false;
          return failure;
        }
        return readStoredFile(path, out, chunk, scratch);
      };
      Pages extractionFailed;
      bool extractionRetry = false;
      runner.expectTrue(parse(renderer, config, "<img src=\"" + source + "\"/>", 0, extractionFailed,
                              transientExtraction, &extractionRetry),
                        "transient extraction failure preserves the text parse");
      runner.expectTrue(extractionRetry, "transient extraction failure requests a rebuild");
      runner.expectFalse(SdMan.exists(markerFor(source.c_str())),
                         "transient extraction failure leaves no permanent marker");
      Pages extractionRecovered;
      runner.expectTrue(parse(renderer, config, "<img src=\"" + source + "\"/>", 0, extractionRecovered,
                              transientExtraction),
                        "extraction retries after a transient failure");
      runner.expectTrue(markers(extractionRecovered, {"IMAGE"}) == std::vector<std::string>{"IMAGE"},
                        "valid image recovers without marker deletion");
    }
    for (const auto result :
         {StreamReadResult::UnsupportedMethod, StreamReadResult::SizeMismatch, StreamReadResult::NotFound,
          StreamReadResult::InvalidOffset, StreamReadResult::DecompressionError}) {
      const std::string source = "permanent-" + std::to_string(static_cast<int>(result)) + ".jpg";
      SdMan.registerFile("book/" + source, jpeg);
      int attempts = 0;
      const auto permanentFailure = [result, &attempts](const std::string&, Print&, size_t, BuildArena*) {
        ++attempts;
        return result;
      };
      for (int pass = 0; pass < 2; ++pass) {
        Pages damagedArchive;
        bool archiveRetry = true;
        runner.expectTrue(parse(renderer, config, "<img src=\"" + source + "\"/>", 0, damagedArchive,
                                permanentFailure, &archiveRetry),
                          "permanent ZIP failure preserves the text parse");
        runner.expectFalse(archiveRetry, "proven ZIP damage does not request a rebuild");
      }
      runner.expectEq(1, attempts, "permanent ZIP marker prevents another extraction");
      runner.expectTrue(SdMan.exists(markerFor(source.c_str())), "permanent ZIP failure leaves a marker");
    }
    {
      const std::string source = "zip-damaged.jpg";
      const std::string entry = "book/" + source;
      const auto makeZip = [&](bool damaged) {
        std::string compressed;
        if (damaged) {
          compressed = std::string(1, '\x07');
        } else {
          const uint16_t length = static_cast<uint16_t>(jpeg.size());
          compressed = std::string(1, '\x01');
          compressed.push_back(static_cast<char>(length));
          compressed.push_back(static_cast<char>(length >> 8));
          compressed.push_back(static_cast<char>(~length));
          compressed.push_back(static_cast<char>(~length >> 8));
          compressed += jpeg;
        }
        std::vector<uint8_t> zip;
        const auto u16 = [&](uint16_t n) {
          zip.push_back(n);
          zip.push_back(n >> 8);
        };
        const auto u32 = [&](uint32_t n) {
          u16(n);
          u16(n >> 16);
        };
        u32(0x04034b50);
        u16(20);
        u16(0);
        u16(8);
        u16(0);
        u16(0);
        u32(0);
        u32(compressed.size());
        u32(jpeg.size());
        u16(entry.size());
        u16(0);
        zip.insert(zip.end(), entry.begin(), entry.end());
        zip.insert(zip.end(), compressed.begin(), compressed.end());
        const uint32_t central = zip.size();
        u32(0x02014b50);
        u16(20);
        u16(20);
        u16(0);
        u16(8);
        u16(0);
        u16(0);
        u32(0);
        u32(compressed.size());
        u32(jpeg.size());
        u16(entry.size());
        u16(0);
        u16(0);
        u16(0);
        u16(0);
        u32(0);
        u32(0);
        zip.insert(zip.end(), entry.begin(), entry.end());
        const uint32_t centralSize = zip.size() - central;
        u32(0x06054b50);
        u16(0);
        u16(0);
        u16(1);
        u16(1);
        u32(centralSize);
        u32(central);
        u16(0);
        return zip;
      };
      const auto markup = "<p>before</p><img src=\"" + source + "\"/><p>after</p>";
      const auto extract = [](const std::string& path, Print& out, size_t chunk, BuildArena* scratch) {
        return ZipFile("/image-test.zip").readFileToStreamDetailed(path.c_str(), out, chunk, nullptr, nullptr, scratch);
      };
      SdMan.setFileData("/image-test.zip", makeZip(true));
      Pages damaged;
      bool retry = true;
      runner.expectTrue(parse(renderer, config, markup, 0, damaged, extract, &retry), "damaged ZIP preserves chapter");
      runner.expectTrue(
          markers(damaged, {"before", "[Image]", "after"}) == std::vector<std::string>{"before", "[Image]", "after"},
          "damaged deflate keeps text and placeholder in order");
      runner.expectFalse(retry, "damaged deflate does not request a rebuild");
      runner.expectTrue(SdMan.exists(markerFor(source.c_str())), "damaged deflate creates permanent marker");
      SdMan.remove(markerFor(source.c_str()).c_str());
      SdMan.setFileData("/image-test.zip", makeZip(false));
      const auto failRead = [&](const std::string& path, Print& out, size_t chunk, BuildArena* scratch) {
        SdMan.setFailBufferReadAfter(gMockBufferReadCalls + 4);
        const auto result = extract(path, out, chunk, scratch);
        SdMan.setFailBufferReadAfter(SIZE_MAX);
        return result;
      };
      Pages unreadable;
      retry = false;
      runner.expectTrue(parse(renderer, config, markup, 0, unreadable, failRead, &retry),
                        "ZIP read error preserves chapter");
      runner.expectTrue(
          markers(unreadable, {"before", "[Image]", "after"}) == std::vector<std::string>{"before", "[Image]", "after"},
          "ZIP read error keeps text and placeholder in order");
      runner.expectTrue(retry, "ZIP read error requests a rebuild");
      runner.expectFalse(SdMan.exists(markerFor(source.c_str())), "ZIP read error leaves no permanent marker");
      Pages recovered;
      retry = true;
      runner.expectTrue(parse(renderer, config, markup, 0, recovered, extract, &retry), "ZIP read retry parses");
      runner.expectTrue(
          markers(recovered, {"before", "IMAGE", "after"}) == std::vector<std::string>{"before", "IMAGE", "after"},
          "ZIP read retry recovers the image");
      runner.expectFalse(retry, "ZIP read retry clears rebuild request");
    }
    for (int damage = 0; damage < 2; ++damage) {
      const std::string source = "corrupt-cache-" + std::to_string(damage) + ".jpg";
      const auto resolved = FsHelpers::normalisePath("/book/" + source);
      const auto bmpPath = std::string(CACHE) + "/" + std::to_string(std::hash<std::string>{}(resolved)) + "_300x120.bmp";
      SdMan.registerFile("book/" + source, jpeg);
      if (damage == 0) {
        SdMan.registerFile(bmpPath, "BM");
      } else {
        std::string truncated(54, '\0');
        truncated[0] = 'B';
        truncated[1] = 'M';
        truncated[10] = 54;
        truncated[14] = 40;
        truncated[18] = 20;
        truncated[22] = 20;
        truncated[26] = 1;
        truncated[28] = 24;
        SdMan.registerFile(bmpPath, truncated);
      }
      Pages damagedCache;
      bool retry = false;
      const auto markup = "<p>before</p><img src=\"" + source + "\"/><p>after</p>";
      runner.expectTrue(parse(renderer, config, markup, 0, damagedCache, readStoredFile, &retry),
                        "truncated cached BMP preserves text");
      runner.expectTrue(markers(damagedCache, {"before", "[Image]", "after"}) ==
                            std::vector<std::string>{"before", "[Image]", "after"},
                        "truncated cached BMP displays a placeholder");
      runner.expectTrue(retry, "truncated cached BMP requests a bounded rebuild");
      runner.expectFalse(SdMan.exists(bmpPath), "truncated cached BMP is removed");
      Pages recoveredCache;
      retry = true;
      runner.expectTrue(parse(renderer, config, markup, 0, recoveredCache, readStoredFile, &retry),
                        "source replaces a truncated cached BMP");
      runner.expectTrue(markers(recoveredCache, {"before", "IMAGE", "after"}) ==
                            std::vector<std::string>{"before", "IMAGE", "after"},
                        "replacement displays the image and text");
      runner.expectFalse(retry, "replacement does not request another rebuild");
    }
    {
      std::string malformed(62, '\0');
      malformed[0] = 'B';
      malformed[1] = 'M';
      malformed[10] = 58;
      malformed[14] = 40;
      malformed[18] = 20;
      malformed[22] = 20;
      malformed[26] = 1;
      malformed[28] = 1;
      SdMan.registerFile("book/malformed.bmp", malformed);
      for (int pass = 0; pass < 2; ++pass) {
        Pages malformedPages;
        bool retry = true;
        runner.expectTrue(parse(renderer, config, "<img src=\"malformed.bmp\"/>", 0, malformedPages,
                                readStoredFile, &retry),
                          "malformed source BMP preserves the chapter");
        runner.expectTrue(centeredPlaceholder(malformedPages, "[Image]"), "malformed BMP keeps a placeholder");
        runner.expectFalse(retry, "malformed BMP does not request a rebuild");
      }
      runner.expectTrue(SdMan.exists(markerFor("malformed.bmp")), "malformed BMP receives a permanent marker");
    }
    {
      SdMan.registerFile("book/after-markers.jpg", jpeg);
      const std::string markup = "<img src=\"malformed.bmp\"/><img src=\"malformed.bmp\"/>"
                                 "<img src=\"malformed.bmp\"/><img src=\"small.png\"/>"
                                 "<img src=\"after-markers.jpg\"/>";
      Pages pages;
      bool retry = true;
      runner.expectTrue(parse(renderer, config, markup, 0, pages, readStoredFile, &retry),
                        "repeated permanent image failures preserve the chapter");
      runner.expectTrue(markers(pages, {"[Image]", "IMAGE"}) ==
                            std::vector<std::string>{"[Image]", "[Image]", "[Image]", "IMAGE", "IMAGE"},
                        "permanent markers do not suppress cached or new images");
      runner.expectFalse(retry, "permanent markers do not request a rebuild");
    }
    {
      int attempts = 0;
      const auto missing = [&attempts](const std::string&, Print&, size_t, BuildArena*) {
        ++attempts;
        return StreamReadResult::NotFound;
      };
      const std::string markup = "<img src=\"absent-a.jpg\"/><img src=\"absent-b.jpg\"/>"
                                 "<img src=\"absent-c.jpg\"/><img src=\"absent-d.jpg\"/>"
                                 "<img src=\"small.png\"/>";
      Pages pages;
      bool retry = false;
      runner.expectTrue(parse(renderer, config, markup, 0, pages, missing, &retry), "image failures remain bounded");
      runner.expectTrue(retry, "suppressed uncached image requests a rebuild");
      runner.expectEq(3, attempts, "three failed extractions suppress another extraction");
      runner.expectTrue(markers(pages, {"[Image]", "IMAGE"}) ==
                            std::vector<std::string>{"[Image]", "[Image]", "[Image]", "[Image]", "IMAGE"},
                        "a cached image remains visible after the extraction limit");
    }
    const std::string body = "<p>before</p><img src=\"recover.jpg\"/><p>after</p>";
    SdMan.registerFile("book/recover.jpg", jpeg);
    testSetLargestFreeBlock(8192);
    Pages failed;
    bool retryRequested = false;
    const bool firstParsed = parse(renderer, config, body, 0, failed, readStoredFile, &retryRequested);
    testResetLargestFreeBlock();
    runner.expectTrue(firstParsed, "image heap-guard failure preserves the text parse");
    runner.expectTrue(markers(failed, {"before", "[Image]", "after"}) ==
                          std::vector<std::string>{"before", "[Image]", "after"},
                      "temporary image failure retains ordered text and placeholder");
    runner.expectFalse(SdMan.exists(markerFor("recover.jpg")),
                       "temporary image conversion failure leaves no durable marker");
    runner.expectTrue(retryRequested, "temporary image failure requests a section rebuild");
    Pages recovered;
    runner.expectTrue(parse(renderer, config, body, 0, recovered, readStoredFile),
                      "image parse retries after heap recovers");
    runner.expectTrue(markers(recovered, {"before", "IMAGE", "after"}) ==
                          std::vector<std::string>{"before", "IMAGE", "after"},
                      "valid image and surrounding text recover in order");

    SdMan.registerFile("book/temp-open.jpg", jpeg);
    bool tempOpenRetry = false;
    Pages tempOpen;
    SdMan.setOpenFileForWriteFailCount(1);
    runner.expectTrue(parse(renderer, config,
                            "<p>before</p><img src=\"temp-open.jpg\"/><p>after</p>", 0, tempOpen, readStoredFile,
                            &tempOpenRetry),
                      "temporary image-file creation failure preserves the text parse");
    runner.expectTrue(tempOpenRetry, "temporary image-file creation requests a rebuild");
    runner.expectFalse(SdMan.exists(markerFor("temp-open.jpg")),
                       "temporary image-file creation leaves no permanent marker");

    SdMan.registerFile("book/legacy.jpg", jpeg);
    SdMan.registerFile(markerFor("legacy.jpg"), "legacy");
    Pages legacy;
    runner.expectTrue(parse(renderer, config,
                            "<p>before</p><img src=\"legacy.jpg\"/><p>after</p>", 0, legacy, readStoredFile),
                      "chapter with a legacy failure marker parses");
    runner.expectTrue(markers(legacy, {"before", "IMAGE", "after"}) ==
                          std::vector<std::string>{"before", "IMAGE", "after"},
                      "legacy failure marker does not block a valid image");

    SdMan.registerFile("book/broken.jpg", "not a JPEG");
    const std::string brokenMarker = markerFor("broken.jpg");
    for (int attempt = 0; attempt < 2; ++attempt) {
      Pages damaged;
      bool damagedRetry = true;
      runner.expectTrue(parse(renderer, config,
                              "<p>before</p><img src=\"broken.jpg\"/><p>after</p>", 0, damaged, readStoredFile,
                              &damagedRetry),
                        "damaged JPEG parse remains bounded");
      runner.expectTrue(centeredPlaceholder(damaged, "[Image]"), "damaged JPEG keeps its placeholder");
      runner.expectFalse(damagedRetry, "damaged JPEG does not request a rebuild");
    }
    runner.expectTrue(SdMan.exists(brokenMarker), "permanent image failure marker bounds later retries");

    SdMan.registerFile("book/marker.jpg", jpeg);
    const std::string unreadableMarker = markerFor("marker.jpg");
    SdMan.registerFile(unreadableMarker, std::string(1, '\1'));
    SdMan.setReadObserver([&unreadableMarker](const char* path) {
      if (unreadableMarker == path) SdMan.setOpenFileForReadFailCount(1);
    });
    Pages markerReadFailed;
    bool markerReadRetry = false;
    runner.expectTrue(parse(renderer, config, "<img src=\"marker.jpg\"/>", 0, markerReadFailed, readStoredFile,
                            &markerReadRetry),
                      "marker read failure preserves the text parse");
    SdMan.setReadObserver({});
    runner.expectTrue(markerReadRetry, "marker read failure requests a transient retry");
    runner.expectTrue(SdMan.exists(unreadableMarker), "marker read failure does not delete a permanent marker");
    runner.expectTrue(centeredPlaceholder(markerReadFailed, "[Image]"),
                      "marker read failure does not reconvert the image");

    SdMan.setReadObserver([&](const char* path) {
      if (unreadableMarker == path) SdMan.setReadLimit(0);
    });
    Pages shortMarker;
    bool shortMarkerRetry = false;
    runner.expectTrue(parse(renderer, config, "<img src=\"marker.jpg\"/>", 0, shortMarker, readStoredFile,
                            &shortMarkerRetry),
                      "short marker read preserves the chapter");
    SdMan.setReadObserver({});
    SdMan.setReadLimit(SIZE_MAX);
    runner.expectTrue(shortMarkerRetry, "short marker read requests retry");
    runner.expectTrue(SdMan.exists(unreadableMarker), "short marker read preserves the marker");

    SdMan.registerFile("book/oversized-marker.jpg", jpeg);
    SdMan.registerFile(markerFor("oversized-marker.jpg"), std::string("\1x", 2));
    Pages oversizedMarker;
    runner.expectTrue(parse(renderer, config, "<img src=\"oversized-marker.jpg\"/>", 0, oversizedMarker,
                            readStoredFile),
                      "oversized marker is retried");
    runner.expectTrue(markers(oversizedMarker, {"IMAGE"}) == std::vector<std::string>{"IMAGE"},
                      "oversized marker cannot hide an image");

    for (int fault = 0; fault < 3; ++fault) {
      const std::string source = "marker-write-" + std::to_string(fault) + ".jpg";
      const std::string marker = markerFor(source.c_str());
      if (fault == 0) SdMan.setPathWriteLimit(marker + ".tmp", 0);
      if (fault == 1) SdMan.setPathSyncResult(marker + ".tmp", false);
      if (fault == 2) SdMan.setPathCloseResult(marker + ".tmp", false);
      Pages pages;
      bool retry = false;
      runner.expectTrue(parse(renderer, config, "<img src=\"" + source + "\"/>", 0, pages,
                              [](const std::string&, Print&, size_t, BuildArena*) { return StreamReadResult::NotFound; },
                              &retry),
                        "marker write failure keeps the chapter");
      runner.expectTrue(retry, "marker write failure requests retry");
      runner.expectFalse(SdMan.exists(marker), "failed marker publication leaves no permanent marker");
    }

    {
      const std::string marker = markerFor("existing-marker.jpg");
      SdMan.registerFile(marker, std::string(1, '\1'));
      SdMan.failNextExists(marker);
      SdMan.setRenameResult(false);
      Pages pages;
      bool retry = false;
      const bool parsed = parse(renderer, config, "<img src=\"existing-marker.jpg\"/>", 0, pages,
                                [](const std::string&, Print&, size_t, BuildArena*) { return StreamReadResult::NotFound; },
                                &retry);
      SdMan.setRenameResult(true);
      runner.expectTrue(parsed && retry, "failed marker publication requests retry");
      FsFile markerFile;
      uint8_t value = 0;
      const bool opened = SdMan.openFileForRead("TEST", marker, markerFile);
      runner.expectTrue(opened && markerFile.size() == 1 && markerFile.read(&value, 1) == 1 && value == 1,
                        "failed marker publication preserves the existing permanent marker");
      if (opened) markerFile.close();
    }

    for (bool closeFailure : {false, true}) {
      const std::string source = closeFailure ? "temp-close.jpg" : "temp-sync.jpg";
      SdMan.registerFile("book/" + source, jpeg);
      const auto resolved = FsHelpers::normalisePath("/book/" + source);
      const std::string temp = std::string(CACHE) + "/.tmp_" +
                               std::to_string(std::hash<std::string>{}(resolved)) + ".jpg";
      if (closeFailure) SdMan.setPathCloseResult(temp, false);
      else SdMan.setPathSyncResult(temp, false);
      int attempts = 0;
      const auto extract = [&attempts](const std::string& path, Print& out, size_t chunk, BuildArena* scratch) {
        ++attempts;
        return readStoredFile(path, out, chunk, scratch);
      };
      const std::string image = "<img src=\"" + source + "\"/>";
      Pages pages;
      bool retry = false;
      runner.expectTrue(parse(renderer, config, image + image + image + image, 0, pages, extract, &retry),
                        "temporary extraction failure keeps the chapter");
      runner.expectTrue(retry, "temporary extraction failure requests retry");
      runner.expectEq(3, attempts, "three temporary file failures suppress a fourth extraction");
      runner.expectTrue(markers(pages, {"[Image]"}) ==
                            std::vector<std::string>{"[Image]", "[Image]", "[Image]", "[Image]"},
                        "failed and suppressed extractions show placeholders");
      runner.expectFalse(SdMan.exists(temp), "failed extraction removes the temporary file");
      runner.expectFalse(SdMan.exists(markerFor(source.c_str())), "failed extraction leaves no marker");
    }

    SdMan.registerFile(CHAPTER, "<html><body><img src=\"one-shot.jpg\"/><p>later</p></body></html>");
    bool fire = false;
    Pages oneShotPages;
    ChapterHtmlSlimParser oneShot(
        CHAPTER, renderer, config, [&](std::unique_ptr<Page> page) {
          oneShotPages.push_back(std::move(page));
          return true;
        }, nullptr, "/book/", CACHE,
        [&](const std::string&, Print&, size_t, BuildArena*) {
          fire = true;
          return StreamReadResult::Aborted;
        }, nullptr, [&] {
          const bool result = fire;
          fire = false;
          return result;
        });
    runner.expectTrue(oneShot.parseAndBuildPages(), "one-shot cancellation terminates parsing");
    runner.expectTrue(oneShot.wasAborted(), "one-shot cancellation remains latched");
    runner.expectTrue(oneShotPages.empty(), "one-shot cancellation publishes no pages");
    runner.expectFalse(SdMan.exists(markerFor("one-shot.jpg")), "one-shot cancellation leaves no marker");

    SdMan.registerFile("book/convert-cancel.jpg", jpeg);
    SdMan.registerFile(CHAPTER, "<html><body><img src=\"convert-cancel.jpg\"/><p>later</p></body></html>");
    bool conversionStarted = false;
    bool conversionCancelled = false;
    Pages conversionPages;
    SdMan.setReadObserver([&](const char* path) {
      if (std::string(path).find("/.tmp_") != std::string::npos) conversionStarted = true;
    });
    ChapterHtmlSlimParser conversionParser(
        CHAPTER, renderer, config, [&](std::unique_ptr<Page> page) {
          conversionPages.push_back(std::move(page));
          return true;
        }, nullptr, "/book/", CACHE, readStoredFile, nullptr, [&] {
          if (!conversionStarted || conversionCancelled) return false;
          conversionCancelled = true;
          return true;
        });
    runner.expectTrue(conversionParser.parseAndBuildPages(), "one-shot conversion cancellation terminates parsing");
    SdMan.setReadObserver({});
    runner.expectTrue(conversionCancelled && conversionParser.wasAborted(), "conversion cancellation is latched");
    runner.expectTrue(conversionPages.empty(), "cancelled conversion publishes no pages");
    runner.expectFalse(SdMan.exists(markerFor("convert-cancel.jpg")), "cancelled conversion leaves no marker");

    {
      const std::string source = "late-cancel.jpg";
      const auto resolved = FsHelpers::normalisePath("/book/" + source);
      const std::string bmp = std::string(CACHE) + "/" + std::to_string(std::hash<std::string>{}(resolved)) + "_300x120.bmp";
      SdMan.registerFile("book/" + source, jpeg);
      SdMan.registerFile(CHAPTER, "<html><body><img src=\"" + source + "\"/></body></html>");
      Pages pages;
      ChapterHtmlSlimParser parser(
          CHAPTER, renderer, config, [&](std::unique_ptr<Page> page) {
            pages.push_back(std::move(page));
            return true;
          }, nullptr, "/book/", CACHE, readStoredFile, nullptr, [&] { return SdMan.exists(bmp); });
      runner.expectTrue(parser.parseAndBuildPages() && parser.wasAborted(), "late image cancellation aborts parsing");
      runner.expectTrue(pages.empty(), "late image cancellation publishes no pages");
      runner.expectTrue(SdMan.exists(bmp), "late image cancellation preserves the published BMP");
      Pages recovered;
      runner.expectTrue(parse(renderer, config, "<img src=\"" + source + "\"/>", 0, recovered),
                        "later parse uses the published BMP");
      runner.expectTrue(markers(recovered, {"IMAGE"}) == std::vector<std::string>{"IMAGE"},
                        "published BMP remains usable after cancellation");
    }

    SdMan.registerFile("book/cancel.jpg", jpeg);
    SdMan.registerFile(CHAPTER, "<html><body><img src=\"cancel.jpg\"/></body></html>");
    bool cancel = false;
    Pages cancelledConversion;
    ChapterHtmlSlimParser cancelledParser(
        CHAPTER, renderer, config,
        [&cancelledConversion](std::unique_ptr<Page> page) {
          cancelledConversion.push_back(std::move(page));
          return true;
        }, nullptr, "/book/", CACHE,
        [&cancel](const std::string& path, Print& out, size_t chunk, BuildArena* scratch) {
          const StreamReadResult extracted = readStoredFile(path, out, chunk, scratch);
          cancel = extracted == StreamReadResult::Success;
          return extracted;
        },
        nullptr, [&cancel] { return cancel; });
    runner.expectTrue(cancelledParser.parseAndBuildPages(), "cancelled image conversion finishes without output");
    runner.expectTrue(markers(cancelledConversion, {"[Image]", "IMAGE"}).empty(),
                      "cancelled image conversion publishes no image or placeholder");
    runner.expectFalse(SdMan.exists(markerFor("cancel.jpg")), "cancelled image conversion leaves no marker");
  }

  SdMan.registerFile(CHAPTER, "<html><body><div>tailword<img src=\"tall.png\"/></div><p>afterword</p></body></html>");
  bool abort = false;
  Pages cancelled;
  ChapterHtmlSlimParser parser(
      CHAPTER, renderer, config,
      [&](std::unique_ptr<Page> page) {
        cancelled.push_back(std::move(page));
        return false;
      },
      nullptr, "/book/", CACHE,
      [](const std::string&, Print&, size_t, BuildArena*) { return StreamReadResult::NotFound; }, nullptr,
      [&] { return abort; });
  runner.expectTrue(parser.parseAndBuildPages() && parser.isSuspended(),
                    "image insertion can suspend after preceding text");
  abort = true;
  runner.expectTrue(parser.resumeParsing() && parser.wasAborted() && !parser.isSuspended(),
                    "cancellation ends a suspended parse");
  runner.expectTrue(markers(cancelled, {"tailword", "afterword"}) == std::vector<std::string>{"tailword"},
                    "cancellation does not publish the pending image or later text");
  runner.expectFalse(parser.resumeParsing(), "cancelled parser cannot resume");
  return runner.allPassed() ? 0 : 1;
}

#include <Display.h>
#include <Epub.h>
#include <Epub/parsers/ChapterHtmlSlimParser.h>
#include <EpubChapterParser.h>
#include <GfxRenderer.h>
#include <HtmlParser.h>
#include <Page.h>
#include <PageCache.h>
#include <RenderConfig.h>
#include <SDCardManager.h>
#include <platform_stubs.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "test_utils.h"

namespace {
constexpr const char* bookPath = "/books/anchors.epub";
constexpr const char* chapterHref = "OEBPS/chapter.xhtml";
using Snapshot = std::vector<std::string>;

std::string storedChapter(const std::string& html, const std::string& css = "", const std::string& image = "") {
  const std::string opf =
      "<package xmlns='http://www.idpf.org/2007/opf'><metadata/><manifest>"
      "<item id='chapter' href='chapter.xhtml' media-type='application/xhtml+xml'/>" +
      std::string(css.empty() ? "" : "<item id='css' href='style.css' media-type='text/css'/>") +
      "</manifest><spine><itemref idref='chapter'/></spine></package>";
  std::vector<std::pair<std::string_view, std::string_view>> entries = {
      {chapterHref, html},
      {"META-INF/container.xml",
       "<container version='1.0' xmlns='urn:oasis:names:tc:opendocument:xmlns:container'><rootfiles>"
       "<rootfile full-path='OEBPS/content.opf' media-type='application/oebps-package+xml'/>"
       "</rootfiles></container>"},
      {"OEBPS/content.opf", opf}};
  if (!css.empty()) entries.emplace_back("OEBPS/style.css", css);
  if (!image.empty()) entries.emplace_back("OEBPS/pic.jpg", image);
  uint32_t offsets[5] = {};
  std::string zip;
  auto put16 = [&](uint16_t n) {
    zip.push_back(static_cast<char>(n));
    zip.push_back(static_cast<char>(n >> 8));
  };
  auto put32 = [&](uint32_t n) { for (int i = 0; i < 4; ++i) zip.push_back(static_cast<char>(n >> (i * 8))); };
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& [name, data] = entries[i];
    offsets[i] = zip.size();
    put32(0x04034b50);
    for (uint16_t n : {20, 0, 0, 0, 0}) put16(n);
    put32(0);
    put32(data.size());
    put32(data.size());
    put16(name.size());
    put16(0);
    zip += name;
    zip += data;
  }
  const uint32_t central = zip.size();
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& [name, data] = entries[i];
    put32(0x02014b50);
    for (uint16_t n : {20, 20, 0, 0, 0, 0}) put16(n);
    put32(0);
    put32(data.size());
    put32(data.size());
    put16(name.size());
    for (int n = 0; n < 4; ++n) put16(0);
    put32(0);
    put32(offsets[i]);
    zip += name;
  }
  const uint32_t centralSize = zip.size() - central;
  put32(0x06054b50);
  put16(0);
  put16(0);
  put16(entries.size());
  put16(entries.size());
  put32(centralSize);
  put32(central);
  put16(0);
  return zip;
}

void appendPage(Snapshot& result, const Page& page) {
  result.emplace_back("PAGE");
  for (const auto& element : page.elements) {
    std::string line = std::to_string(element->xPos) + "," + std::to_string(element->yPos);
    if (element->getTag() == TAG_PageLine) {
      const auto& block = static_cast<const PageLine&>(*element).getTextBlock();
      line += " style=" + std::to_string(block.getStyle());
      for (const auto& word : block.getWords()) {
        line += " [" + word.word + ":" + std::to_string(word.style) + ":" + std::to_string(word.xPos) + "]";
      }
    } else if (element->getTag() == TAG_PageImage) {
      const auto& image = static_cast<const PageImage&>(*element).getImageBlock();
      line += " image=" + image.getCachedBmpPath() + ":" + std::to_string(image.getWidth()) + "x" +
              std::to_string(image.getHeight());
    }
    result.push_back(std::move(line));
  }
}

void registerImage(const std::string& cachePath, const RenderConfig& config, const std::string& href = "OEBPS/pic.png") {
  constexpr unsigned pixels = 60 * 40;
  std::string bmp(54 + pixels, '\0');
  auto put = [&](size_t offset, unsigned value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) bmp[offset + i] = static_cast<char>(value >> (8 * i));
  };
  bmp[0] = 'B';
  bmp[1] = 'M';
  put(2, bmp.size(), 4);
  put(10, 54, 4);
  put(14, 40, 4);
  put(18, 20, 4);
  put(22, 40, 4);
  put(26, 1, 2);
  put(28, 24, 2);
  put(34, pixels, 4);
  SdMan.registerFile(cachePath + "/" + std::to_string(std::hash<std::string>{}(href)) + "_" +
                         std::to_string(config.viewportWidth) + "x" + std::to_string(config.viewportHeight) + ".bmp",
                     bmp);
}

class TimedEpubParser : public EpubChapterParser {
 public:
  using EpubChapterParser::EpubChapterParser;
  bool slow = false;
  bool parsePages(const std::function<void(std::unique_ptr<Page>)>& callback, uint32_t maxPages,
                  const AbortCallback& abort) override {
    return EpubChapterParser::parsePages([&](std::unique_ptr<Page> page) {
      if (slow) testSetManualMillis(millis() + 1000);
      callback(std::move(page));
    }, maxPages, abort);
  }
};

}  // namespace

int main() {
  TestUtils::TestRunner runner("EpubIndexAnchors");
  papyrix::hal::Display display;
  GfxRenderer renderer(display);
  const RenderConfig config(1, 1.0f, 0, 0, 0, false, true, 400, 560, 11);

  for (bool large : {false, true}) {
    SdMan.reset();
    const std::string html = "<html><body>" + std::string(large ? 65536 : 0, ' ') +
                             "<p class \t= 'intro'>Read once</p></body></html>";
    SdMan.registerFile(bookPath, storedChapter(html, "p { font-weight: bold; }"));
    auto epub = std::make_shared<Epub>(bookPath, "/lookup");
    unsigned opens = 0;
    SdMan.setReadObserver([&](const char* path) { if (std::string_view(path) == bookPath) ++opens; });
    runner.expectTrue(epub->load() && epub->prepareCssStyles(epub->sourceFingerprint()), "Load metadata and styles");
    runner.expectEq(4u, opens, "One open for the fingerprint, container, package and stylesheet each");
    if (large) {
      SdMan.registerFile(epub->getCachePath() + "/chapters/" + std::to_string(epub->sourceFingerprint()) + "_0.xhtml",
                         "<html><p class=\"\" = 'intro'>");
    }
    for (bool warm : {false, true}) {
      opens = 0;
      auto layout = config;
      if (warm) ++layout.sourceFingerprint;
      EpubChapterParser parser(epub, 0, renderer, layout);
      unsigned pages = 0;
      runner.expectTrue(parser.parsePages([&](auto) { ++pages; }) && pages == 1, "Read a complete styled page");
      runner.expectEq(large && warm ? 0u : 1u, opens, "Read size and contents together, or reuse prepared XHTML");
    }
    SdMan.setReadObserver({});
  }

  {
    SdMan.reset();
    const RenderConfig small(1, 1.0f, 0, 0, 0, true, true, 400, 64, 11);
    SdMan.registerFile(bookPath, storedChapter("<html><body><img src='pic.png' alt='例'/>"
                                              "<img src='next.png'/><img src='last.png'/></body></html>"));
    auto epub = std::make_shared<Epub>(bookPath, "/image-turn");
    runner.expectTrue(epub->load(), "Image reflow book loads");
    const std::string images = epub->getCachePath() + "/images";
    const auto bmp = [&](const char* href) {
      return images + "/" + std::to_string(std::hash<std::string>{}(href)) + "_400x64.bmp";
    };
    SdMan.registerFile(bmp("OEBPS/pic.png"), "incomplete");
    registerImage(images, small, "OEBPS/next.png");
    registerImage(images, small, "OEBPS/last.png");
    const std::string path = epub->getCachePath() + "/turn.bin";
    EpubChapterParser parser(epub, 0, renderer, small, images);
    PageCache original(path);
    runner.expectTrue(original.create(parser, small, 1) && original.isPartial(),
                      "Cache a mixed-script placeholder before the next image");
    parser.reset();
    registerImage(images, small);
    PageCache resumed(path);
    PageCache::PageTurn turn;
    runner.expectTrue(resumed.load(small) && resumed.create(parser, small, 4, 0, nullptr, false, &turn),
                      "Rebuild after the first image recovers");
    const auto page = resumed.loadPage(turn.resolve(resumed, 1));
    runner.expectTrue(page && page->elements.size() == 1 && page->hasImages() &&
                          static_cast<const PageImage&>(*page->elements.front()).getImageBlock().getCachedBmpPath() ==
                              bmp("OEBPS/next.png"),
                      "The turn after a fragmented placeholder shows the next unread image");
  }

  for (char quote : {'\'', '"'}) {
    SdMan.reset();
    testResetLargestFreeBlock();
    std::string html = "<html><head><title>Continuous</title></head><body><p id='start'>FIRST ";
    std::string expectedWords = "FIRST ";
    for (int i = 0; i < 5450; ++i) {
      html += "aa bb cc dd ";
      expectedWords += "aa bb cc dd ";
    }
    html += "<a id='middle' href='#end' title=" + std::string(1, quote) + std::string(300, 'x') + "я" + quote +
            "><em>INSIDE</em></a> ";
    expectedWords += "INSIDE ";
    for (int i = 0; i < 6550; ++i) {
      html += "ee ff gg hh ";
      expectedWords += "ee ff gg hh ";
    }
    html += "LAST</p><img src='pic.png'/><p id='end' style='page-break-before:always'>FINAL</p></body></html>";
    expectedWords += "LAST FINAL ";
    SdMan.registerFile(bookPath, storedChapter(html));
    SdMan.registerFile("/direct.xhtml", html);
    auto epub = std::make_shared<Epub>(bookPath, "/cache");
    runner.expectTrue(epub->load(), "Create native spine metadata");
    runner.expectTrue(epub->load(false), "Load native spine metadata");
    const std::string images = epub->getCachePath() + "/images";
    registerImage(images, config);

    Snapshot reference;
    std::string referenceWords;
    ChapterHtmlSlimParser direct("/direct.xhtml", renderer, config, [&](std::unique_ptr<Page> page) {
      appendPage(reference, *page);
      for (const auto& element : page->elements) {
        if (element->getTag() != TAG_PageLine) continue;
        for (const auto& word : static_cast<const PageLine&>(*element).getTextBlock().getWords()) {
          referenceWords += word.word + " ";
        }
      }
      return true;
    }, nullptr, "OEBPS/", images,
    [&](const std::string& href, Print& out, size_t chunk, BuildArena* scratch) -> StreamReadResult {
      return epub->readItemContentsToStreamDetailed(href, out, chunk, nullptr, scratch);
    });
    runner.expectTrue(direct.parseAndBuildPages() && !direct.wasAborted(), "Parse complete source XHTML");
    runner.expectEqual(expectedWords, referenceWords, "Every source word survives in order");
    runner.expectTrue(std::any_of(reference.begin(), reference.end(),
                                  [](const auto& row) { return row.find(" image=") != std::string::npos; }),
                      "The relative image remains in the chapter");
    const auto expectedAnchors = direct.getAnchorMap();
    runner.expectEq(size_t{3}, expectedAnchors.size(), "Each source target occurs exactly once");

    for (unsigned mode = 0; mode < 5; ++mode) {
      const unsigned batch = mode == 0 ? 0 : mode == 1 ? 1 : mode == 4 ? 30 : 5;
      const bool cold = mode >= 3;
      const std::string path = epub->getCachePath() + "/pages-" + std::to_string(mode) + ".bin";
      TimedEpubParser parser(epub, 0, renderer, config, images);
      auto cache = std::make_unique<PageCache>(path);
      bool ok = cache->create(parser, config, batch);
      if (mode == 4) {
        testSetManualMillis(0);
        parser.slow = true;
      }
      for (unsigned guard = 0; ok && cache->isPartial() && guard < 1000; ++guard) {
        if (!cold) runner.expectTrue(parser.canResume(), "A batch boundary retains the live parser");
        if (cold) {
          parser.reset();
          cache = std::make_unique<PageCache>(path);
          ok = cache->load(config);
        }
        ok = ok && cache->extend(parser, batch);
      }
      if (mode == 4) {
        runner.expectTrue(millis() > 20000, "Slow cold replay exceeds the stall timeout while making progress");
        testUseRealtimeMillis();
      }
      runner.expectTrue(ok && !cache->isPartial(), "Complete chapter in mode " + std::to_string(mode));
      Snapshot actual;
      for (uint32_t i = 0; i < cache->pageCount(); ++i) {
        auto page = cache->loadPage(i);
        runner.expectTrue(page != nullptr, "Load committed page");
        if (page) appendPage(actual, *page);
      }
      if (actual != reference) {
        const size_t common = std::min(actual.size(), reference.size());
        size_t at = 0;
        while (at < common && actual[at] == reference[at]) ++at;
        printf("First layout difference at row %zu (mode %u):\nexpected: %s\nactual: %s\n", at, mode,
               at < reference.size() ? reference[at].c_str() : "<end>",
               at < actual.size() ? actual[at].c_str() : "<end>");
      }
      runner.expectTrue(actual == reference, "No artificial section page in mode " + std::to_string(mode));
      runner.expectTrue(parser.getAnchorMap() == expectedAnchors, "Stable source anchor targets");
      parser.reset();
      runner.expectTrue(parser.getAnchorMap().empty(), "Reset clears previous anchors");
    }
    const std::string recoveryPath = epub->getCachePath() + "/recovery.bin";
    for (unsigned fault = 0; fault < 3; ++fault) {
      EpubChapterParser parser(epub, 0, renderer, config, images);
      PageCache cache(recoveryPath);
      runner.expectTrue(cache.create(parser, config, 5), "Create committed recovery batch");
      Snapshot savedPages;
      for (uint32_t page = 0; page < 5; ++page) appendPage(savedPages, *cache.loadPage(page));
      parser.reset();
      if (fault == 1) testSetLargestFreeBlock(1024);
      if (fault == 2) testSetManualMillis(0);
      cache.extend(parser, 5, [&]() {
        if (fault == 2) testSetManualMillis(millis() + 20001);
        return fault == 0;
      });
      testResetLargestFreeBlock();
      testUseRealtimeMillis();
      PageCache reloaded(recoveryPath);
      runner.expectTrue(reloaded.load(config) && reloaded.isPartial(), "Interruption preserves a partial cache");
      runner.expectEq(uint32_t{5}, reloaded.pageCount(), "Interruption keeps the committed count");
      Snapshot recoveredPages;
      for (uint32_t page = 0; page < reloaded.pageCount(); ++page) {
        auto loaded = reloaded.loadPage(page);
        runner.expectTrue(loaded != nullptr, "Committed page survives interruption");
        if (loaded) appendPage(recoveredPages, *loaded);
      }
      runner.expectTrue(savedPages == recoveredPages, "Interruption preserves committed page contents");
      parser.reset();
      for (unsigned guard = 0; reloaded.isPartial() && guard < 100; ++guard) {
        if (!reloaded.extend(parser, 50)) break;
      }
      Snapshot completed;
      for (uint32_t page = 0; page < reloaded.pageCount(); ++page) {
        auto loaded = reloaded.loadPage(page);
        if (loaded) appendPage(completed, *loaded);
      }
      runner.expectTrue(!reloaded.isPartial() && completed == reference, "Retry preserves every source page");
    }
    {
      HtmlParser parser("/direct.xhtml", epub->getCachePath(), renderer, config);
      unsigned pages = 0;
      unsigned initialChecks = 0;
      auto emit = [&](auto) { ++pages; };
      runner.expectTrue(parser.parsePages(emit, 1, [&] { ++initialChecks; return false; }) && parser.canResume(),
                        "Suspend standalone HTML after one page");
      const unsigned checks = initialChecks;
      bool stopped = false;
      parser.parsePages(emit, 1, [&] { stopped = true; return true; });
      runner.expectTrue(stopped && initialChecks == checks && pages == 1,
                        "Resumed HTML checks only the current request before it emits another page");
    }
    {
      unsigned pages = 0;
      ChapterHtmlSlimParser badRead("/direct.xhtml", renderer, config, [&](auto) { ++pages; return true; });
      SdMan.setFailBufferReadAfter(0);
      runner.expectFalse(badRead.parseAndBuildPages(), "Negative SD read fails parsing");
      runner.expectEq(0u, pages, "A failed SD read produces no page");
      SdMan.setFailBufferReadAfter(SIZE_MAX);
      ChapterHtmlSlimParser badSeek("/direct.xhtml", renderer, config, [&](auto) { ++pages; return false; });
      runner.expectTrue(badSeek.parseAndBuildPages() && badSeek.isSuspended(), "Prepare a suspended parser");
      const unsigned committed = pages;
      SdMan.setFailSeekAfter(0);
      runner.expectFalse(badSeek.resumeParsing(), "Failed resume seek stops parsing");
      runner.expectEq(committed, pages, "Failed resume seek cannot duplicate source pages");
      SdMan.setFailSeekAfter(SIZE_MAX);
    }
    const std::string sentinel = epub->getCachePath() + "/progress.bin";
    SdMan.registerFile(sentinel, "USER-PROGRESS");
    for (unsigned failure = 0; failure < 4; ++failure) {
      const uint32_t fingerprint = 100 + failure;
      const std::string finalPath =
          epub->getCachePath() + "/chapters/v2_" + std::to_string(fingerprint) + "_0.xhtml";
      FsFile interrupted = SdMan.open((finalPath + ".tmp").c_str(), O_WRONLY | O_CREAT | O_TRUNC);
      interrupted.write("<html>INTERRUPTED", 17);
      interrupted.close();
      if (failure == 0) SdMan.setWriteLimit(10);
      if (failure == 1) SdMan.setSyncResult(false);
      if (failure == 2) SdMan.setRenameResult(false);
      unsigned checks = 0;
      auto abort = [&]() { return failure == 3 && ++checks > 30; };
      std::string prepared;
      runner.expectFalse(epub->prepareChapterHtml(0, fingerprint, prepared, nullptr, nullptr, abort),
                         "Failed preparation does not publish a chapter");
      runner.expectTrue(prepared.empty() && !SdMan.exists(finalPath.c_str()), "No incomplete final is reusable");
      SdMan.setWriteLimit(SIZE_MAX);
      SdMan.setSyncResult(true);
      SdMan.setRenameResult(true);
      runner.expectTrue(epub->prepareChapterHtml(0, fingerprint, prepared, nullptr, nullptr, nullptr),
                        "Preparation retries after interruption");
      runner.expectEqual(html, SdMan.getWrittenData(prepared), "Retry produces complete XHTML");
    }
    std::string prepared;
    SdMan.registerFile(bookPath, storedChapter("<html><body><p>Replacement</p></body></html>"));
    runner.expectTrue(epub->prepareChapterHtml(0, 12, prepared, nullptr, nullptr, nullptr), "Prepare new generation");
    runner.expectEqual("<html><body><p>Replacement</p></body></html>", SdMan.getWrittenData(prepared),
                       "A new source identity does not reuse old text");
    runner.expectTrue(epub->prepareChapterHtml(0, 0, prepared, nullptr, nullptr, nullptr), "Prepare unknown identity");
    SdMan.registerFile(bookPath, storedChapter("<html><body><p>Changed again</p></body></html>"));
    runner.expectTrue(epub->prepareChapterHtml(0, 0, prepared, nullptr, nullptr, nullptr), "Regenerate unknown identity");
    runner.expectEqual("<html><body><p>Changed again</p></body></html>", SdMan.getWrittenData(prepared),
                       "Fingerprint zero never reuses stale text");
    FsFile saved = SdMan.open(sentinel.c_str());
    char progress[14] = {};
    runner.expectEq(13, saved.read(progress, 13), "User progress remains readable");
    runner.expectEqual("USER-PROGRESS", std::string(progress, 13), "Preparation preserves user data");
  }
  {
    SdMan.reset();
    testResetLargestFreeBlock();
    const std::string html = "<html><body><p>Styled words for the first line.</p><p>Next paragraph.</p></body></html>";
    const std::string css = "p { margin-left: 3em; text-align: right; font-style: italic; }";
    SdMan.registerFile(bookPath, storedChapter(html, css));
    auto epub = std::make_shared<Epub>(bookPath, "/styled");
    runner.expectTrue(epub->load(), "Styled chapter metadata loads");
    const auto cachePath = epub->getCachePath() + "/pages.bin";
    EpubChapterParser parser(epub, 0, renderer, config, "");
    PageCache cache(cachePath);
    runner.expectTrue(cache.create(parser, config, 0), "Styled chapter creates a full cache");
    Snapshot cold;
    for (uint32_t p = 0; p < cache.pageCount(); ++p) appendPage(cold, *cache.loadPage(p));
    runner.expectTrue(epub->getCssParser() && epub->getCssParser()->getTagStyle("p").hasMarginLeft(),
                      "Layout prepares external paragraph rules");
    auto warmBook = std::make_shared<Epub>(bookPath, "/styled");
    runner.expectTrue(warmBook->load(false), "Warm layout loads metadata");
    EpubChapterParser warm(warmBook, 0, renderer, config, "");
    Snapshot repeated;
    runner.expectTrue(warm.parsePages([&](auto page) { appendPage(repeated, *page); }, 0),
                      "Warm layout uses persisted rules");
    runner.expectTrue(cold == repeated, "Cold and warm styled pages match");
    SdMan.remove(bookPath);
    SdMan.remove((epub->getCachePath() + "/styles.bin").c_str());
    PageCache cached(cachePath);
    runner.expectTrue(cached.load(config), "Complete page cache loads without source or styles");
    Snapshot cachedPages;
    for (uint32_t p = 0; p < cached.pageCount(); ++p) appendPage(cachedPages, *cached.loadPage(p));
    runner.expectTrue(cold == cachedPages, "Cached pages keep their stored styling");
  }

  {
    SdMan.reset();
    testResetLargestFreeBlock();
    std::string html = "<html><body><p id='first'>First ";
    for (unsigned i = 0; i < 1500; ++i) html += "word ";
    html += "</p><p id='last'>Last paragraph.</p></body></html>";
    const std::string source = storedChapter(html, "p { text-align: right; }");
    SdMan.registerFile(bookPath, source);
    auto epub = std::make_shared<Epub>(bookPath, "/failed-extend");
    runner.expectTrue(epub->load(), "Partial styled chapter metadata loads");
    Snapshot reference;
    EpubChapterParser complete(epub, 0, renderer, config, "");
    runner.expectTrue(complete.parsePages([&](auto page) { appendPage(reference, *page); }, 0),
                      "Reference chapter completes");
    const auto referenceAnchors = complete.getAnchorMap();
    EpubChapterParser initial(epub, 0, renderer, config, "");
    const auto path = epub->getCachePath() + "/pages.bin";
    PageCache cache(path);
    runner.expectTrue(cache.create(initial, config, 1) && cache.isPartial(), "Styled partial cache is created");
    const auto committedBytes = SdMan.getWrittenData(cache.storagePath());
    Snapshot committedPage;
    appendPage(committedPage, *cache.loadPage(0));
    initial.reset();
    SdMan.remove((epub->getCachePath() + "/styles.bin").c_str());
    auto fresh = std::make_shared<Epub>(bookPath, "/failed-extend");
    runner.expectTrue(fresh->load(false), "Cold extension loads cached metadata");
    EpubChapterParser parser(fresh, 0, renderer, config, "");
    SdMan.remove(bookPath);
    runner.expectFalse(cache.extend(parser, 1), "CSS preparation failure fails cold extension");
    runner.expectEqual(committedBytes, SdMan.getWrittenData(cache.storagePath()),
                       "Failed extension preserves committed bytes");
    PageCache reopened(path);
    runner.expectTrue(reopened.load(config) && reopened.isPartial(), "Failed extension remains retryable");
    Snapshot restoredPage;
    appendPage(restoredPage, *reopened.loadPage(0));
    runner.expectTrue(committedPage == restoredPage, "Failed extension preserves the styled page");
    SdMan.registerFile(bookPath, source);
    runner.expectTrue(reopened.extend(parser, 5) && !reopened.isPartial(), "CSS preparation retry completes");
    Snapshot restored;
    for (uint32_t page = 0; page < reopened.pageCount(); ++page) appendPage(restored, *reopened.loadPage(page));
    runner.expectTrue(restored == reference, "Retry keeps every source page and its styling");
    runner.expectTrue(parser.getAnchorMap() == referenceAnchors, "Retry recovers every source anchor");
  }

  {
    SdMan.reset();
    std::string html = "<html><body><p>";
    for (unsigned i = 0; i < 3000; ++i) html += "word ";
    html += "</p><img src='pic.jpg'/><p>after</p></body></html>";
    SdMan.registerFile(bookPath, storedChapter(html, "", std::string(16384, 'x')));
    auto epub = std::make_shared<Epub>(bookPath, "/image-abort");
    runner.expectTrue(epub->load(), "Image cancellation book loads");
    const std::string images = epub->getCachePath() + "/images";
    EpubChapterParser parser(epub, 0, renderer, config, images);
    unsigned pages = 0;
    runner.expectTrue(parser.parsePages([&](auto) { ++pages; }, 1), "Chapter suspends before its image");
    runner.expectTrue(parser.canResume(), "Image chapter can resume");
    bool extracting = false;
    bool cancelled = false;
    unsigned pagesAtExtraction = 0;
    size_t readsAtOpen = 0;
    SdMan.setReadObserver([&](const char* path) {
      if (std::string(path) == bookPath) {
        extracting = true;
        pagesAtExtraction = pages;
        readsAtOpen = gMockBufferReadCalls;
      }
      if (std::string(path).find("/.tmp_") != std::string::npos) extracting = false;
    });
    const bool result = parser.parsePages([&](auto) { ++pages; }, 0, [&] {
      if (!extracting || cancelled) return false;
      cancelled = true;
      return true;
    });
    SdMan.setReadObserver({});
    runner.expectTrue(cancelled, "Resumed image extraction receives cancellation");
    runner.expectFalse(result, "Cancelled extraction fails the batch");
    runner.expectEq(pagesAtExtraction, pages, "Cancelled extraction publishes no page");
    runner.expectTrue(gMockBufferReadCalls - readsAtOpen < 16,
                      "Cancelled image extraction stops before reading the full payload");
  }

  {
    SdMan.reset();
    SdMan.registerFile(bookPath, storedChapter("<html><body><p>Retry after cancellation.</p></body></html>"));
    auto epub = std::make_shared<Epub>(bookPath, "/stateful-abort");
    runner.expectTrue(epub->load(), "Stateful cancellation book loads");
    EpubChapterParser parser(epub, 0, renderer, config, "");
    AbortCallback abort = [first = true]() mutable {
      if (!first) return false;
      first = false;
      return true;
    };
    unsigned pages = 0;
    runner.expectFalse(parser.parsePages([&](auto) { ++pages; }, 0, abort), "One-shot cancellation stops first batch");
    runner.expectEq(0u, pages, "Cancelled batch emits no pages");
    runner.expectTrue(parser.parsePages([&](auto) { ++pages; }, 0, abort), "Retry reuses the stateful callback");
    runner.expectTrue(pages > 0, "Retry emits the chapter");
  }

  {
    SdMan.reset();
    SdMan.registerFile(bookPath, storedChapter("<html><body><p>Cancelled chapter.</p></body></html>"));
    auto epub = std::make_shared<Epub>(bookPath, "/size-abort");
    runner.expectTrue(epub->load(), "Size cancellation book loads");
    runner.expectTrue(epub->prepareCssStyles(epub->sourceFingerprint()), "Size cancellation styles prepared");
    EpubChapterParser parser(epub, 0, renderer, config, "");
    bool opened = false;
    size_t readsAtOpen = 0;
    SdMan.setReadObserver([&](const char* path) {
      if (std::string(path) == bookPath) {
        opened = true;
        readsAtOpen = gMockBufferReadCalls;
      }
    });
    unsigned pages = 0;
    const bool result = parser.parsePages([&](auto) { ++pages; }, 0, [&] { return opened; });
    SdMan.setReadObserver({});
    runner.expectTrue(opened, "Chapter size lookup opens archive");
    runner.expectFalse(result, "Chapter size lookup cancellation fails the batch");
    runner.expectEq(0u, pages, "Cancelled chapter size lookup emits no pages");
    runner.expectTrue(gMockBufferReadCalls - readsAtOpen <= 1, "Cancellation stops before central entry reads");
    runner.expectFalse(SdMan.exists((epub->getCachePath() + "/.tmp_0.html").c_str()),
                       "Cancelled size lookup does not extract chapter");
  }

  {
    SdMan.reset();
    SdMan.registerFile(bookPath, storedChapter("<html><body><p>Do not publish without styles.</p></body></html>",
                                               std::string(65537, 'x')));
    auto epub = std::make_shared<Epub>(bookPath, "/failed-style");
    runner.expectTrue(epub->load(), "Oversized CSS leaves metadata usable");
    EpubChapterParser parser(epub, 0, renderer, config, "");
    unsigned pages = 0;
    runner.expectFalse(parser.parsePages([&](auto) { ++pages; }, 0), "Incomplete styles prevent new layout");
    runner.expectEq(0u, pages, "CSS failure emits no unstyled page");
    PageCache cache(epub->getCachePath() + "/pages.bin");
    runner.expectFalse(cache.create(parser, config, 0), "CSS failure cannot create a complete page cache");
    runner.expectFalse(cache.load(config), "Failed style preparation leaves no reusable page cache");
  }

  return runner.allPassed() ? 0 : 1;
}

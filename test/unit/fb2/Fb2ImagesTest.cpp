#include <cstring>
#include <Fb2.h>
#include <Fb2Parser.h>
#include <GfxRenderer.h>
#include <Page.h>
#include <PageCache.h>
#include <SDCardManager.h>
#include <platform_stubs.h>

#include "test_utils.h"

namespace {
constexpr char path[] = "/books/images.fb2";
constexpr char png[] = "iVBORw0KGgoAAAANSUhEUgAAADAAAAAgCAAAAABxv6TAAAAAFklEQVR4nGNgGAWjYBSMglEwChgwAAAGIAABwDxRqQAAAABJRU5ErkJggg==";
constexpr char tiny[] = "iVBORw0KGgoAAAANSUhEUgAAABMAAAAgCAAAAADV1RwTAAAAEElEQVR4nGNgGAWjgGHAAAACgAABpAXqZgAAAABJRU5ErkJggg==";

std::string bookXml(const std::string& body, const std::string& data = png) {
  return "\xEF\xBB\xBF<?xml version='1.0' encoding='UTF-8'?><FictionBook xmlns:x='http://www.w3.org/1999/xlink'>"
         "<description><title-info><book-title>Pictures</book-title><coverpage><image x:href='#art'/></coverpage>"
         "</title-info></description><body><section>" + body + "</section></body>"
         "<binary id='bad'>!!!!</binary><binary id='tiny'>" + tiny + "</binary>"
         "<binary content-type='image/png' id='art'>\n" + data + "\n</binary></FictionBook>";
}

std::string contents(const Page& page) {
  std::string result;
  for (const auto& element : page.elements) {
    if (element->getTag() == TAG_PageImage) {
      result += static_cast<const PageImage&>(*element).getImageBlock().getCachedBmpPath().empty() ? "?" : "#";
    } else {
      for (const auto& word : static_cast<const PageLine&>(*element).getTextBlock().getWords()) result += word.word;
    }
  }
  return result;
}
}  // namespace

int main() {
  TestUtils::TestRunner runner("FB2 images");
  papyrix::hal::Display display;
  GfxRenderer renderer(display);
  testResetLargestFreeBlock();
  SdMan.reset();
  SdMan.registerFile(path, bookXml("<p>before<image x:href='#art'/>after</p><image href='#art'/>"));
  Fb2 book(path, "/cache");
  runner.expectTrue(book.load() && book.extractEmbeddedCover("/cover.png"), "BOM offsets preserve the embedded cover");
  RenderConfig config(1, 1.0f, 0, 0, 0, false, true, 80, 40, book.sourceFingerprint());
  const auto dir = book.getCachePath();
  {
    config.showImages = false;
    Fb2Parser parser(book, 0, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "beforeafter" &&
                          !SdMan.exists(dir + "/images"), "disabled images do not decode or discard text");
    config.showImages = true;
  }
  {
    Fb2Parser parser(book, 0, renderer, config);
    PageCache cache(dir + "/pages_0.bin");
    bool ok = cache.create(parser, config, 1);
    for (int i = 0; ok && cache.isPartial() && i < 4; ++i) ok = cache.extend(parser, 1);
    runner.expectTrue(ok && cache.pageCount() == 4 && !cache.isPartial(), "one-page batches span both images");
    std::string result, firstImage;
    for (uint32_t i = 0; i < cache.pageCount(); ++i) {
      auto page = cache.loadPage(i);
      if (!page) continue;
      result += contents(*page);
      if (page->elements.empty() || page->elements.front()->getTag() != TAG_PageImage) continue;
      const auto& image = static_cast<const PageImage&>(*page->elements.front());
      const auto& block = image.getImageBlock();
      if (firstImage.empty()) firstImage = block.getCachedBmpPath();
      runner.expectTrue(image.xPos == 16 && image.yPos == 4 && block.getWidth() == 48 && block.getHeight() == 32 &&
                            firstImage == block.getCachedBmpPath() && SdMan.exists(firstImage),
                        "repeated references share a centered, converted PNG");
    }
    runner.expectEqual("before#after#", result, "cached pages retain text on both sides of an inline image");
    Fb2 reopened(path, "/cache");
    runner.expectTrue(reopened.load(), "reopen a book with generated sections");
    Fb2Parser replay(reopened, 0, renderer, config);
    std::string full;
    int sourceReads = 0;
    SdMan.setReadObserver([&](const char* name) { if (std::string(name) == path) ++sourceReads; });
    runner.expectTrue(replay.parsePages([&](auto page) { full += contents(*page); }) && full == result && !sourceReads,
                      "full layout reuses the cached bitmaps without reading the book");
    SdMan.setReadObserver({});
    const auto index = dir + "/images.idx";
    SdMan.registerFile(index, SdMan.getWrittenData(index).substr(0, 8));
    Fb2 repaired(path, "/cache");
    runner.expectTrue(repaired.load() && SdMan.exists(firstImage), "repair the index without orphaning cached pages");
    Fb2Parser restored(repaired, 0, renderer, config);
    full.clear();
    runner.expectTrue(restored.parsePages([&](auto page) { full += contents(*page); }) && full == result,
                      "rebuild a truncated index even when its fingerprint is intact");
  }
  {
    SdMan.registerFile(path, bookXml("<image href='#art'/><image href='#bad'/><image href='#tiny'/>"
                                     "<image href='#missing'/><image href='other.fb2#art'/><p>end</p>"));
    Fb2 replacement(path, "/cache");
    runner.expectTrue(replacement.load() && replacement.sourceFingerprint() != config.sourceFingerprint,
                      "replacing the source refreshes the sections and image offsets");
    config.sourceFingerprint = replacement.sourceFingerprint();
    Fb2Parser parser(replacement, 0, renderer, config);
    SdMan.setOpenFileForWriteFailCount(1);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "?end" &&
                          parser.requiresImageRebuild(), "SD failure retains text and requests another build");
    parser.reset();
    text.clear();
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "#end" &&
                          !parser.requiresImageRebuild(), "malformed, tiny, missing and external images are skipped");
  }
  {
    SdMan.registerFile(path, bookXml("<image href='#art'/>"));
    Fb2 imagesOnly(path, "/cache");
    runner.expectTrue(imagesOnly.load(), "open an image-only section");
    config.sourceFingerprint = imagesOnly.sourceFingerprint();
    Fb2Parser parser(imagesOnly, 0, renderer, config);
    SdMan.setOpenFileForWriteFailCount(1);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "?" &&
                          parser.requiresImageRebuild(), "a failed image-only page remains reachable");
    parser.reset();
    text.clear();
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "#" &&
                          !parser.requiresImageRebuild(), "retry restores the illustration");
  }
  {
    SdMan.registerFile(path, bookXml("<p>start</p><image href='#art'/><p>next</p>"));
    Fb2 mixed(path, "/cache");
    SdMan.setPathWriteLimit(dir + "/section_0.fb2", 20);
    runner.expectTrue(!mixed.load(), "do not publish a replacement with a short section write");
    SdMan.clearPathWriteLimit(dir + "/section_0.fb2");
    Fb2 next(path, "/cache");
    runner.expectTrue(next.load(), "retry the interrupted replacement");
    config.sourceFingerprint = next.sourceFingerprint();
    Fb2Parser parser(next, 0, renderer, config);
    PageCache cache(dir + "/reflow.bin");
    SdMan.setPathWriteLimit(dir + "/images/source.tmp", 2);
    runner.expectTrue(cache.create(parser, config, 1) && cache.isPartial() && cache.requiresImageRebuild(),
                      "first page includes the failed image");
    SdMan.clearPathWriteLimit(dir + "/images/source.tmp");
    parser.reset();
    PageCache::PageTurn turn;
    const bool rebuilt = cache.create(parser, config, 4, 0, nullptr, false, &turn);
    auto page = cache.loadPage(turn.resolve(cache, 1));
    runner.expectTrue(rebuilt && page && contents(*page) == "next", "a recovered tall image does not repeat text");
  }
  {
    SdMan.registerFile(path, "<FictionBook><body><section><p>Text</p></section><section/></body></FictionBook>");
    Fb2 trailing(path, "/cache");
    runner.expectTrue(trailing.load() && trailing.getSectionCount() == 2, "open a book with a trailing empty section");
    Fb2Parser first(trailing, 0, renderer, config);
    Fb2Parser last(trailing, 1, renderer, config);
    std::string text;
    runner.expectTrue(first.parsePages([&](auto page) { text += contents(*page); }) && text == "Text" &&
                          last.parsePages([&](auto) { text += "extra"; }) && text == "Text",
                      "a self-closing section does not duplicate the previous page");
  }
  {
    SdMan.registerFile(path, bookXml("<section id='empty' /><section><!-- </section> --><p>Next</p>"
                                     "<image href='#art'/></section  >"));
    Fb2 nested(path, "/cache");
    runner.expectTrue(nested.load() && nested.getSectionCount() == 2, "scan adjacent sections after a UTF-8 BOM");
    auto metadata = SdMan.getWrittenData(dir + "/meta.bin");
    if (metadata.size() < sizeof(uint32_t) || nested.getSectionCount() != 2) return 1;
    const uint32_t shortened = nested.getSectionOffsets().back().endOffset - 1;
    memcpy(&metadata[metadata.size() - sizeof(shortened)], &shortened, sizeof(shortened));
    SdMan.registerFile(dir + "/meta.bin", metadata);
    SdMan.remove(nested.getSectionPath(1).c_str());
    Fb2 reopened(path, "/cache");
    runner.expectTrue(reopened.load(), "rescan missing sections instead of trusting damaged offsets");
    Fb2Parser parser(reopened, 1, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "Next#",
                      "section copies ignore tag text in comments and retain illustrations");
    int opens = 0;
    SdMan.setReadObserver([&](const char* name) {
      if (std::string(name) == path && ++opens > 1) SdMan.setOpenFileForReadFailCount(1);
    });
    Fb2 cached(path, "/cache");
    runner.expectTrue(cached.load() && opens == 1, "a complete cache only needs the source fingerprint");
    SdMan.setReadObserver({});
  }
  {
    const auto xml = "<?xml version='1.0' encoding='windows-1251'?><FictionBook>" + std::string(1500, ' ') +
                     "<body><section><p>\xCF\xF0\xE8\xE2\xE5\xF2</p><image href='#art'/></section></body>"
                     "<binary id='art'>" + png + "</binary></FictionBook>";
    SdMan.registerFile(path, xml);
    Fb2 legacy(path, "/cache");
    runner.expectTrue(legacy.load(), "scan a legacy book after long ASCII metadata");
    Fb2Parser parser(legacy, 0, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "Привет#",
                      "both scans use the same Windows-1251 encoding");
  }
  {
    SdMan.registerFile(path, bookXml("<image href='#art'/><p>safe</p>", std::string(700000, 'A')));
    Fb2 large(path, "/cache");
    runner.expectTrue(large.load(), "open an oversized binary");
    Fb2Parser parser(large, 0, renderer, config);
    int polls = 0;
    runner.expectTrue(!parser.parsePages([](auto) {}, 0, [&] { return ++polls == 10; }) &&
                          !SdMan.exists(dir + "/images/source.tmp"), "latch a one-shot cancellation during extraction");
    parser.reset();
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "safe" &&
                          !parser.requiresImageRebuild() && !SdMan.exists(dir + "/images/source.tmp"),
                      "a binary over 512 KiB leaves no partial image");
    runner.expectTrue(large.extractEmbeddedCover("/large.bin") && SdMan.getWrittenData("/large.bin").size() == 525000,
                      "the inline image limit does not change existing cover extraction");
  }
  return runner.allPassed() ? 0 : 1;
}

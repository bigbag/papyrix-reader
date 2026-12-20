#include <algorithm>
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
constexpr char jpeg[] =
    "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAUDBAQEAwUEBAQFBQUGBwwIBwcHBw8LCwkMEQ8SEhEPERETFhwXExQaFRERGCEYGh0dHx8f"
    "ExciJCIeJBweHx7/wAALCAAUABQBAREA/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAwQFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9"
    "AQIDAAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFhcYGRolJicoKSo0NTY3ODk6Q0RFRkdISUpTVFVWV1hZWmNkZWZn"
    "aGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjpKWmp6ipqrKztLW2t7i5usLDxMXGx8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP0"
    "9fb3+Pn6/9oACAEBAAA/APjKiiiiiiiiv//Z";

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
  SdMan.setFailSeekAfter(1);
  runner.expectTrue(book.extractEmbeddedCover("/single-seek.png") && SdMan.getWrittenData("/single-seek.png") ==
                        SdMan.getWrittenData("/cover.png"), "seek once to the binary after reading the prolog");
  SdMan.setFailSeekAfter(SIZE_MAX);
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
    PageCache cache(dir + "/cancel.bin");
    runner.expectTrue(cache.create(parser, config, 1) && parser.canResume(), "pause after the first page");
    bool readingIndex = false;
    SdMan.setReadObserver([&](const char* name) { if (name == dir + "/images.idx") readingIndex = true; });
    const unsigned errors = testLogErrorCount;
    const bool extended = cache.extend(parser, 5, [&] { return readingIndex; });
    SdMan.setReadObserver({});
    runner.expectTrue(testLogErrorCount == errors, "cancelling a resumed image is not a parse error");
    auto page = cache.loadPage(0);
    runner.expectTrue(readingIndex && !extended && !parser.canResume() && cache.pageCount() == 1 && page &&
                          contents(*page) == "before", "cancel a resumed image lookup without losing the last page");
    runner.expectTrue(cache.extend(parser, 5) && cache.pageCount() == 4 && !cache.isPartial(),
                      "finish the illustrated chapter after cancellation");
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
    runner.expectTrue(reopened.load(), "reopen a book with indexed sections");
    auto revised = config;
    revised.sourceFingerprint = reopened.layoutFingerprint();
    PageCache previous(dir + "/pages_0.bin");
    runner.expectTrue(!previous.load(revised) && SdMan.exists(firstImage),
                      "Reject old page layouts without invalidating the converted image");
    Fb2Parser replay(reopened, 0, renderer, config);
    std::string full;
    int sourceReads = 0;
    SdMan.setReadObserver([&](const char* name) { if (std::string(name) == path) ++sourceReads; });
    runner.expectTrue(replay.parsePages([&](auto page) { full += contents(*page); }) && full == result && sourceReads == 1,
                      "reflow reads the section once without extracting cached images again");
    SdMan.setReadObserver({});
    const auto index = dir + "/images.idx";
    SdMan.registerFile(index, SdMan.getWrittenData(index).substr(0, 8));
    Fb2 repaired(path, "/cache");
    runner.expectTrue(repaired.load() && SdMan.exists(firstImage), "repair the index without orphaning cached pages");
    Fb2Parser restored(repaired, 0, renderer, config);
    full.clear();
    runner.expectTrue(restored.parsePages([&](auto page) { full += contents(*page); }) && full == result,
                      "rebuild a truncated index even when its fingerprint is intact");
    auto damaged = SdMan.getWrittenData(index);
    if (damaged.empty()) return 1;
    damaged.at(0) ^= 1;
    SdMan.registerFile(dir + "/metrics.bin", "old counts");
    SdMan.registerFile(index, damaged);
    Fb2 recovered(path, "/cache");
    runner.expectTrue(recovered.load() && SdMan.exists(firstImage), "a damaged fingerprint keeps current bitmaps");
    runner.expectTrue(!SdMan.exists(dir + "/metrics.bin"), "invalidating layout also invalidates page counts");
    Fb2Parser interrupted(recovered, 0, renderer, config);
    SdMan.setReadObserver([&](const char* name) {
      if (name == index) SdMan.setFailBufferReadAfter(gMockBufferReadCalls + 3);
    });
    runner.expectTrue(interrupted.parsePages([](auto) {}) && interrupted.requiresImageRebuild() && SdMan.exists(index),
                      "a short lookup read must not delete a valid image index");
    SdMan.setReadObserver({});
    SdMan.setFailBufferReadAfter(SIZE_MAX);
    interrupted.reset();
    full.clear();
    runner.expectTrue(interrupted.parsePages([&](auto page) { full += contents(*page); }) && full == result,
                      "the next layout can read the same index");
    damaged = SdMan.getWrittenData(index);
    const uint32_t invalidOffset = 1;
    const size_t bucket = std::hash<std::string_view>{}("art") % 64;
    if (damaged.size() < (bucket + 3) * sizeof(uint32_t)) return 1;
    memcpy(damaged.data() + (bucket + 2) * sizeof(uint32_t), &invalidOffset, sizeof(invalidOffset));
    SdMan.registerFile(index, damaged);
    interrupted.reset();
    runner.expectTrue(interrupted.parsePages([](auto) {}) && interrupted.requiresImageRebuild(),
                      "reject an impossible bucket offset even with a valid index header");
    interrupted.reset();
    full.clear();
    runner.expectTrue(interrupted.parsePages([&](auto page) { full += contents(*page); }) && full == result,
                      "retry rebuilds an invalid bucket without reopening the book");
  }
  {
    SdMan.registerFile(path, bookXml("<image href='#art'/><image href='#bad'/><image href='#tiny'/>"
                                     "<image href='#missing'/><image href='other.fb2#art'/><p>end</p>"));
    const auto partial = dir + "/images/" + std::to_string(config.sourceFingerprint) + "_1_80x40.bmp.part";
    SdMan.registerFile(partial, "partial");
    SdMan.registerFile(dir + "/images/source.tmp", "interrupted");
    Fb2 replacement(path, "/cache");
    runner.expectTrue(replacement.load() && replacement.sourceFingerprint() != config.sourceFingerprint,
                      "replacing the source refreshes the sections and image offsets");
    runner.expectTrue(!SdMan.exists(partial) && !SdMan.exists(dir + "/images/source.tmp"),
                      "replacing a book removes interrupted image files");
    config.sourceFingerprint = replacement.sourceFingerprint();
    Fb2Parser parser(replacement, 0, renderer, config);
    SdMan.registerFile(dir + "/metrics.bin", "exact counts");
    SdMan.setOpenFileForWriteFailCount(1);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "?end" &&
                          parser.requiresImageRebuild(), "SD failure retains text and requests another build");
    runner.expectTrue(!SdMan.exists(dir + "/metrics.bin"), "invalidate counts before publishing a placeholder");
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
    SdMan.setPathWriteLimit(dir + "/section_0.fb2", 0);
    runner.expectTrue(mixed.load() && !SdMan.exists(dir + "/section_0.fb2"), "open without copying the chapter to SD");
    SdMan.clearPathWriteLimit(dir + "/section_0.fb2");
    Fb2 next(path, "/cache");
    runner.expectTrue(next.load(), "reopen without section copies");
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
    SdMan.registerFile(path, bookXml(std::string(4096 - strlen("<section>"), ' ') + "<!--" +
                                    std::string(4096, 'x') + "--><p>A</p><image href='#art'/><p>B</p>"));
    Fb2 deferred(path, "/cache");
    runner.expectTrue(deferred.load(), "index a chapter with a long comment");
    Fb2Parser parser(deferred, 0, renderer, config);
    std::string text;
    for (int i = 0; i < 5 && parser.hasMoreContent(); ++i)
      runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }, 1), "resume the final XML block");
    runner.expectTrue(!parser.hasMoreContent() && text == "A#B", "render the image after a deferred XML token");
  }
  for (bool longName : {false, true}) {
    auto xml = bookXml("<p>Text</p>");
    const std::string authors = longName
        ? "<author><nickname>" + std::string(127, 'A') + "ЯZ</nickname></author>"
        : "<author><first-name>Лев</first-name><middle-name>Никол&#1072;евич</middle-name>"
          "<last-name>Толстой</last-name><nickname>Alias</nickname></author>"
          "<author><nickname>  Anonymous  </nickname></author>";
    xml.insert(xml.find("<book-title>"), authors);
    SdMan.registerFile(path, xml);
    const auto expected = longName ? std::string(127, 'A') : std::string("Лев Николаевич Толстой, Anonymous");
    Fb2 home(path, "/cache"), bookWithAuthors(path, "/cache"), warm(path, "/cache");
    runner.expectTrue(home.loadMetadataOnly() && home.getAuthor() == expected, "Read full names and pen names on Home");
    runner.expectTrue(bookWithAuthors.load() && bookWithAuthors.getAuthor() == expected &&
                          warm.load() && warm.getAuthor() == expected, "Cache complete author names on UTF-8 boundaries");
  }
  for (const auto* extra : {"</nickname></author><author><nickname>李", "    Lee", "    &#76;ee"}) {
    const std::string firstName(125, 'A');
    auto xml = bookXml("<p>Text</p>");
    xml.insert(xml.find("<book-title>"), "<author><nickname>" + firstName + extra +
               "</nickname></author><author><nickname>Bob</nickname></author>");
    SdMan.registerFile(path, xml);
    Fb2 names(path, "/cache"), warm(path, "/cache");
    runner.expectTrue(names.load() && names.getAuthor() == firstName && warm.loadMetadataOnly() &&
                          warm.getAuthor() == firstName, "Stop at the first name that cannot fit");
  }
  {
    SdMan.registerFile(path, "<!DOCTYPE FictionBook [<!ENTITY pair '<section><title><p>Part</p></title>"
                             "<section><p>A</p><binary>AA==</binary></section><section/><section><p>B</p></section></section>"
                             "<section><p>C</p></section>'>]><FictionBook><body>&pair;</body></FictionBook>");
    Fb2 first(path, "/cache"), warm(path, "/cache");
    runner.expectTrue(first.load(), "index sibling sections in one entity");
    int opens = 0;
    SdMan.setReadObserver([&](const char* name) { if (std::string(name) == path) ++opens; });
    runner.expectTrue(warm.load() && opens == 1, "reuse shared entity offsets without a full book scan");
    SdMan.setReadObserver({});
    for (const auto* bookWithPair : {&first, &warm}) {
      runner.expectTrue(bookWithPair->getSectionCount() == 4, "Keep each chapter in the shared source range");
      const char* expected[] = {"PartA", "", "B", "C"};
      for (int i = 0; i < 4; ++i) {
        Fb2Parser parser(*bookWithPair, i, renderer, config);
        std::string text;
        for (int page = 0; page < 10 && parser.hasMoreContent(); ++page) {
          if (!parser.parsePages([&](auto p) { text += contents(*p); }, bookWithPair == &warm ? 1 : 0)) break;
        }
        runner.expectTrue(!parser.hasMoreContent() && text == expected[i], "Render only the selected entity chapter");
      }
    }
  }
  for (const auto* gap : {"", "\n"}) {
    auto xml = bookXml(std::string("&pair;") + gap + "<section><p>C</p></section>");
    xml.insert(xml.find("<FictionBook"), "<!DOCTYPE FictionBook [<!ENTITY pair \"<section><p>A</p></section>"
                                         "<section><p>B</p></section><image href='#art'/>\">]>");
    SdMan.registerFile(path, xml);
    for (unsigned batch : {0u, 1u}) {
      Fb2 combined(path, "/cache");
      runner.expectTrue(combined.load(), "Open an introduction at the end of a shared range");
      Fb2Parser parser(combined, 2, renderer, config);
      std::string text;
      for (int i = 0; i < 5 && parser.hasMoreContent(); ++i) {
        if (!parser.parsePages([&](auto p) { text += contents(*p); }, batch)) break;
      }
      runner.expectTrue(!parser.hasMoreContent() && text == "#C", "Read only the trailing image and next chapter");
    }
  }
  for (int parents : {0, 1}) {
    std::string nested;
    for (int i = 0; i < 97 - parents; ++i) nested += "<section>";
    nested += "<section/><section/>";
    for (int i = 0; i < 97 - parents; ++i) nested += "</section>";
    auto xml = parents ? bookXml("&pair;") : std::string("<FictionBook><body>&pair;</body></FictionBook>");
    xml.insert(xml.find("<FictionBook"), "<!DOCTYPE FictionBook [<!ENTITY pair '" + nested +
                                          "<section><p>Middle</p></section><section><p>Last</p></section>'>]>");
    SdMan.registerFile(path, xml);
    for (int pass = 0; pass < 2; ++pass) {
      Fb2 deep(path, "/cache");
      runner.expectTrue(deep.load() && deep.getSectionCount() == 3, "Index only sections below the depth limit");
      Fb2Parser parser(deep, 1, renderer, config);
      std::string text;
      runner.expectTrue(parser.parsePages([&](auto p) { text += contents(*p); }) && text == "Middle",
                        "Count omitted parents when selecting a shared chapter");
    }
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
    const size_t suffix = 3 * sizeof(uint32_t) + sizeof(uint8_t) + nested.getSectionCount();
    if (metadata.size() < sizeof(uint32_t) + suffix || nested.getSectionCount() != 2) return 1;
    const uint32_t shortened = nested.getSectionOffsets().back().endOffset - 1;
    memcpy(&metadata[metadata.size() - suffix - sizeof(shortened)], &shortened, sizeof(shortened));
    SdMan.registerFile(dir + "/meta.bin", metadata);
    Fb2 reopened(path, "/cache");
    runner.expectTrue(reopened.load(), "rescan damaged section offsets");
    Fb2Parser parser(reopened, 1, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "Next#",
                      "section ranges ignore tag text in comments and retain illustrations");
    int opens = 0;
    SdMan.setReadObserver([&](const char* name) {
      if (std::string(name) == path && ++opens > 1) SdMan.setOpenFileForReadFailCount(1);
    });
    Fb2 cached(path, "/cache");
    runner.expectTrue(cached.load() && opens == 1, "a complete cache only needs the source fingerprint");
    SdMan.setReadObserver({});
  }
  for (const std::string title : {"\xCA\xED\xE8\xE3\xE0", "ASCII title"}) {
    const auto xml = "<?xml version='1.0' encoding='windows-1251'?><!DOCTYPE FictionBook [<!ENTITY ref 'art'>]>"
                     "<FictionBook><description><title-info><book-title>" + title + "</book-title>"
                     "<annotation><p><image href='#art'/></p></annotation></title-info>"
                     "</description><body><section>" + std::string(4200, ' ') +
                     "<p>\xCF\xF0\xE8\xE2\xE5\xF2</p><image href='#&ref;'/></section></body>"
                     "<binary id='art'>" + png + "</binary></FictionBook>";
    SdMan.registerFile(path, xml);
    for (int i = 0; i < 2; ++i) {
      Fb2 legacy(path, "/cache");
      runner.expectTrue(legacy.load(), "open a Windows-1251 book");
      Fb2Parser parser(legacy, 0, renderer, config);
      std::string text;
      runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "Привет#",
                        "cold and warm layouts use the book encoding after a long ASCII prefix");
    }
  }
  for (const std::string encoding : {"windows-1251", "ISO-8859-2"}) {
    const std::string word = encoding == "windows-1251" ? "И" : "ASCII";
    std::string xml = "<?xml version='1.0' encoding='" + encoding + "'?><FictionBook><body><section><p>";
    xml.resize(4095, ' ');
    SdMan.registerFile(path, xml + word + "</p></section></body></FictionBook>");
    Fb2 book(path, "/cache");
    runner.expectTrue(book.load(), "open UTF-8 and ASCII files with stale declarations");
    Fb2Parser parser(book, 0, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == word,
                      "keep the first character at the probe boundary");
  }
  {
    std::string word;
    for (int i = 0; i < 67; ++i) word += "中";
    word += " " + std::string(199, 'a') + "Я " + std::string(198, 'b') + "𐐀";
    SdMan.registerFile(path, bookXml("<p>" + word + "</p>"));
    Fb2 textBook(path, "/cache");
    runner.expectTrue(textBook.load(), "Index a chapter with long UTF-8 words");
    auto wide = config;
    wide.viewportWidth = 4000;
    Fb2Parser parser(textBook, 0, renderer, wide);
    std::string text;
    word.erase(std::remove(word.begin(), word.end(), ' '), word.end());
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == word,
                      "Keep complete two, three and four byte characters at word boundaries");
  }
  {
    SdMan.registerFile(path, bookXml("<title><p>Chapter</p></title><poem><title><p>Poem</p></title></poem>"
                                     "<image href='#art'/>"));
    Fb2 initial(path, "/cache"), home(path, "/cache"), reader(path, "/cache");
    runner.expectTrue(initial.load() && initial.tocCount() == 1, "only a section title creates a TOC entry");
    auto metadata = SdMan.getWrittenData(dir + "/meta.bin");
    if (metadata.empty()) return 1;
    metadata.pop_back();
    SdMan.registerFile(dir + "/meta.bin", metadata);
    SdMan.registerFile(dir + "/cover.bmp", "keep");
    runner.expectTrue(home.loadMetadataOnly() && home.getTitle() == "Pictures" && reader.load() &&
                          reader.tocCount() == 1 && reader.getTocItem(0).title == "Chapter",
                      "Home cannot publish partially read offsets without their TOC");
    runner.expectTrue(SdMan.exists(dir + "/cover.bmp"), "repairing a damaged section list preserves verified artwork");
    metadata.front() = 7;
    SdMan.registerFile(dir + "/meta.bin", metadata);
    SdMan.registerFile(dir + "/section_0.fb2", "old");
    SdMan.registerFile(dir + "/section_notes.fb2", "notes");
    SdMan.registerFile(dir + "/pages_0.bin", "pages");
    Fb2 migrated(path, "/cache");
    runner.expectTrue(migrated.load() && !SdMan.exists(dir + "/section_0.fb2") &&
                          SdMan.exists(dir + "/section_notes.fb2") && SdMan.exists(dir + "/pages_0.bin"),
                      "remove only legacy section copies after migration");
    SdMan.remove((dir + "/images.idx").c_str());
    SdMan.registerFile(dir + "/section_1.fb2", "old");
    Fb2 missingIndex(path, "/cache");
    runner.expectTrue(missingIndex.load() && !SdMan.exists(dir + "/section_1.fb2"),
                      "remove legacy copies even without an image index");
  }
  {
    auto xml = bookXml("<title><p>Part</p></title><epigraph><p>Quote</p></epigraph>"
                       "<annotation><p>Intro<image href='#art'/>More</p></annotation>"
                       "<section><title><p>First</p></title><p>A</p></section>"
                       "<section><title><p>Second</p></title><section><p>B</p></section></section>");
    xml.insert(xml.find("<body>") + 6, "<title><p>Book</p></title><epigraph><p>Start</p></epigraph>");
    SdMan.registerFile(path, xml);
    for (unsigned batch : {0u, 1u}) {
      Fb2 nested(path, "/cache");
      runner.expectTrue(nested.load() && nested.getSectionCount() == 2 && nested.getSectionForTocEntry(2) == 1,
                        "Keep nested chapter numbers across a cache reopen");
      for (int i = 0; i < 2; ++i) {
        Fb2Parser parser(nested, i, renderer, config);
        std::string text;
        for (int page = 0; page < 24 && parser.hasMoreContent(); ++page) {
          if (!parser.parsePages([&](auto p) { text += contents(*p); }, batch)) break;
        }
        runner.expectTrue(!parser.hasMoreContent() && text == (i ? "SecondB" : "BookStartPartQuoteIntro#MoreFirstA"),
                          "Read each parent introduction before its first child only");
      }
    }
  }
  {
    auto xml = bookXml("<image href='#art'/><section><p>One</p><image href='#art'/></section>"
                       "<image href='#art'/><section><image href='#art'/><section><p>Two</p></section></section>");
    xml.insert(xml.find("</body>"), std::string(128 * 1024, ' '));
    SdMan.registerFile(path, xml);
    Fb2 singlePass(path, "/cache");
    const auto reads = gMockBufferReadCalls;
    SdMan.setReadLimit(xml.size());
    runner.expectTrue(singlePass.load() && singlePass.getSectionCount() == 2 && gMockBufferReadCalls - reads < 64,
                      "index a large book without rereading the encoding sample");
    SdMan.setReadLimit(SIZE_MAX);
    std::string text;
    for (int i = 0; i < 2; ++i) {
      Fb2Parser parser(singlePass, i, renderer, config);
      runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }), "read nested image ranges");
    }
    runner.expectEqual("#One###Two", text, "keep parent and leaf images in order without duplication");
  }
  {
    std::string pictures;
    for (int i = 0; i < 4097; ++i) pictures += "<image href='#art'/>";
    SdMan.registerFile(path, bookXml(pictures));
    Fb2 album(path, "/cache");
    testSetLargestFreeBlock(32 * 1024);
    runner.expectTrue(album.load() && album.getIntroductions().capacity() == 0,
                      "a leaf with thousands of inline images does not retain a second image list");
    testResetLargestFreeBlock();
    SdMan.registerFile(path, bookXml("<image href='#art'/><section>" + pictures + "</section>"));
    Fb2 withFrontispiece(path, "/cache");
    runner.expectTrue(withFrontispiece.load() && withFrontispiece.getIntroductions().size() == 1 &&
                          withFrontispiece.getIntroductions().capacity() < 16,
                      "inline images do not grow the permanent frontispiece list");
    pictures.clear();
    for (int i = 0; i < 100; ++i) pictures += "<image href='#art'/>";
    const auto xml = bookXml(pictures + "<section><p>End</p></section>");
    SdMan.registerFile(path, xml);
    Fb2 parent(path, "/cache"), reopened(path, "/cache");
    int opens = 0;
    SdMan.setReadObserver([&](const char* name) { if (std::string(name) == path) ++opens; });
    runner.expectTrue(parent.load() && opens == 2 && parent.getIntroductions().size() == 1,
                      "Index a long preface in one pass");
    opens = 0;
    runner.expectTrue(reopened.load() && opens == 1 && reopened.sectionBytes(0) == pictures.size() +
                          strlen("<section><p>End</p></section>"), "Include the cached introduction in page estimates");
    SdMan.setReadObserver({});
    Fb2Parser parser(reopened, 0, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == std::string(100, '#') + "End",
                      "a late child retains every image and the full text");
  }
  for (bool homeFirst : {true, false}) {
    SdMan.reset();
    auto xml = bookXml("<title><p>Chapter</p></title><p>Text</p>");
    SdMan.registerFile(path, xml);
    Fb2 original(path, "/cache");
    runner.expectTrue(original.load(), "index the original FB2");
    for (const char* name : {"/cover.bmp", "/thumb.bmp", "/.cover.failed", "/.thumb.failed",
                             "/progress.bin", "/bookmarks.bin"})
      SdMan.registerFile(dir + name, "original");
    Fb2 unchanged(path, "/cache");
    runner.expectTrue(unchanged.loadMetadataOnly() && SdMan.exists(dir + "/cover.bmp") &&
                          SdMan.exists(dir + "/thumb.bmp"), "keep artwork for the same source");
    xml.replace(xml.find("Pictures"), 8, "New Book");
    SdMan.registerFile(path, xml);
    Fb2 changed(path, "/cache");
    runner.expectTrue((homeFirst ? changed.loadMetadataOnly() : changed.load()) && changed.getTitle() == "New Book",
                      "a same-size replacement updates the title on first open");
    runner.expectTrue(!SdMan.exists(dir + "/cover.bmp") && !SdMan.exists(dir + "/thumb.bmp") &&
                          !SdMan.exists(dir + "/.cover.failed") && !SdMan.exists(dir + "/.thumb.failed"),
                      "a replacement removes stale artwork and failure markers");
    Fb2 reader(path, "/cache");
    runner.expectTrue(reader.load() && reader.getTitle() == "New Book" && reader.getTocItem(0).title == "Chapter" &&
                          SdMan.exists(dir + "/progress.bin") && SdMan.exists(dir + "/bookmarks.bin"),
                      "reader rebuilds chapter offsets and keeps user files");
    SdMan.registerFile(dir + "/cover.bmp", "new");
    SdMan.setOpenFileForReadFailCount(4);
    Fb2 failed(path, "/cache");
    runner.expectTrue(!failed.load() && SdMan.exists(dir + "/cover.bmp"),
                      "failed source reads do not remove existing artwork");
    Fb2 restored(path, "/cache");
    runner.expectTrue(restored.loadMetadataOnly() && restored.getTitle() == "New Book" &&
                          SdMan.exists(dir + "/cover.bmp"), "Home retains verified artwork after a failed reader open");
  }
  {
    SdMan.registerFile(path, "<FictionBook><body><section><section><p>Text</p></section></section></body></FictionBook>");
    Fb2 home(path, "/cache"), cached(path, "/cache"), reader(path, "/cache");
    SdMan.remove((dir + "/meta.bin").c_str());
    runner.expectTrue(home.loadMetadataOnly() && home.getSectionCount() == 0, "Home does not index a book without title-info");
    int opens = 0;
    SdMan.setReadObserver([&](const char* name) { if (std::string(name) == path) ++opens; });
    runner.expectTrue(cached.loadMetadataOnly() && opens == 1, "Home checks the source without parsing sections again");
    SdMan.setReadObserver({});
    runner.expectTrue(reader.load() && reader.getSectionCount() == 1, "the reader indexes the complete book after Home");
  }
  for (const char* output : {"/.cover-source.tmp", "/cover.bmp.part"}) {
    SdMan.reset();
    SdMan.registerFile(path, bookXml("<p>Text</p>", jpeg));
    Fb2 first(path, "/cache");
    runner.expectTrue(first.load(), "open a book with an embedded cover");
    SdMan.setPathWriteLimit(dir + output, 1);
    runner.expectTrue(!first.generateCoverBmp(true) && !SdMan.exists(dir + "/.cover.failed") &&
                          !SdMan.exists(dir + "/.cover-source.tmp") && !SdMan.exists(dir + "/cover.bmp.part"),
                      "short writes leave no permanent cover failure");
    SdMan.clearPathWriteLimit(dir + output);
    Fb2 reopened(path, "/cache");
    runner.expectTrue(reopened.load() && reopened.generateCoverBmp(true) &&
                          home_thumbnail::validateCover(reopened.getCoverBmpPath()), "retry the cover on the next open");
  }
  for (const char* data : {"!!!!", "QUJDRA=="}) {
    SdMan.reset();
    SdMan.registerFile(path, bookXml("<p>Text</p>", data));
    Fb2 invalid(path, "/cache");
    runner.expectTrue(invalid.load(), "open a book with an invalid cover");
    SdMan.registerFile(invalid.getCoverBmpPath(), "broken");
    runner.expectTrue(!invalid.generateCoverBmp(true) && SdMan.exists(dir + "/.cover.failed") &&
                          !SdMan.exists(invalid.getCoverBmpPath()), "invalid cover data does not trigger repeated extraction");
  }
  {
    SdMan.reset();
    SdMan.registerFile(path, bookXml("<p>Text</p>", jpeg));
    Fb2 cancelled(path, "/cache");
    runner.expectTrue(cancelled.load(), "load the cover cancellation fixture");
    bool fired = false;
    runner.expectTrue(!cancelled.generateCoverBmp(true, [&] {
      if (fired || !SdMan.exists(dir + "/.cover-source.tmp")) return false;
      fired = true;
      return true;
    }) && fired && !SdMan.exists(dir + "/.cover.failed") && cancelled.generateCoverBmp(true),
                      "one-shot cancellation permits another cover attempt");
    SdMan.failNextExists(cancelled.getCoverBmpPath());
    SdMan.setPathWriteLimit(dir + "/.cover-source.tmp", 0);
    runner.expectTrue(cancelled.generateCoverBmp(true), "a false negative lookup cannot hide a valid cover");
  }
  {
    const auto previousIndex = SdMan.getWrittenData(dir + "/images.idx");
    const auto previousMetadata = SdMan.getWrittenData(dir + "/meta.bin");
    SdMan.registerFile(path, bookXml("<p>Incomplete</p>") + "<extra/>");
    Fb2 invalid(path, "/cache");
    runner.expectTrue(!invalid.load() && !SdMan.exists(dir + "/images.idx.tmp") &&
                          SdMan.getWrittenData(dir + "/images.idx") == previousIndex &&
                          SdMan.getWrittenData(dir + "/meta.bin") == previousMetadata,
                      "a late XML error discards pending changes and preserves the previous cache");
  }
  {
    const std::string data = jpeg;
    auto xml = bookXml("<title><p><image href='#&ref;'/></p></title><image href='#art'/><image href='#art'/>"
                       "<section><p>Child</p></section><section><p>End</p></section>",
                       "&start;<![CDATA[" + data.substr(4, 101) + "]]><!-- split -->" + data.substr(105));
    xml.insert(xml.find("<body>") + 6, "&pair;");
    xml.insert(xml.find("<FictionBook"), "<!DOCTYPE FictionBook [<!ENTITY mime 'image/jpeg'><!ENTITY ref 'art'>"
                                         "<!ENTITY pair \"<image href='#art'/><image href='#art'/>\">"
                                         "<!ENTITY start '/9j/'>]>");
    xml.replace(xml.find("image/png"), 9, "&mime;");
    SdMan.registerFile(path, xml);
    Fb2 illustrated(path, "/cache");
    runner.expectTrue(illustrated.load() && illustrated.getSectionCount() == 2 &&
                          illustrated.extractEmbeddedCover("/cover.jpg") && SdMan.getWrittenData("/cover.jpg").size() == 339,
                      "decode JPEG character data through CDATA and comments");
    std::string text;
    for (int i = 0; i < 2; ++i) {
      Fb2Parser parser(illustrated, i, renderer, config);
      runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }), "read an illustrated parent");
    }
    runner.expectEqual("#####ChildEnd", text, "body, title and parent images precede only the first leaf");
    Fb2 warm(path, "/cache");
    runner.expectTrue(warm.load(), "reopen parent image ranges");
    Fb2Parser resumed(warm, 0, renderer, config);
    text.clear();
    for (int i = 0; i < 8 && resumed.hasMoreContent(); ++i)
      runner.expectTrue(resumed.parsePages([&](auto page) { text += contents(*page); }, 1), "resume a parent image");
    runner.expectEqual("#####Child", text, "resume inside parent images without reading the next section");
  }
  {
    SdMan.registerFile(path, bookXml("<p>A</p><p>B</p><subtitle>One two three four five six</subtitle>"
                                     "<p>Body</p><image href='#art'/>"));
    SdMan.setPathWriteLimit(dir + "/images.idx.tmp", 2);
    Fb2 retryBook(path, "/cache");
    runner.expectTrue(retryBook.load(), "text remains available after an index write failure");
    SdMan.clearPathWriteLimit(dir + "/images.idx.tmp");
    Fb2Parser parser(retryBook, 0, renderer, config);
    std::string text;
    bool bodyAligned = false;
    std::string pages;
    const auto capture = [&](auto page) {
      text += contents(*page);
      pages += contents(*page) + "|";
      for (const auto& element : page->elements) {
        if (element->getTag() != TAG_PageLine) continue;
        const auto& block = static_cast<const PageLine&>(*element).getTextBlock();
        if (!block.getWords().empty() && block.getWords()[0].word == "Body")
          bodyAligned = block.getStyle() == config.paragraphAlignment;
      }
    };
    bool ok = parser.parsePages(capture, 1);
    for (int i = 0; ok && parser.hasMoreContent() && i < 5; ++i) ok = parser.parsePages(capture, 1);
    runner.expectTrue(ok && bodyAligned && text == "ABOnetwothreefourfivesixBody#" && !parser.requiresImageRebuild(),
                      "resume restores paragraph alignment and repairs the missing index without a reopen");
    const auto batched = pages;
    pages.clear();
    parser.reset();
    runner.expectTrue(parser.parsePages(capture) && pages == batched, "subtitle spacing is independent of batch size");
    SdMan.removeDir((dir + "/images").c_str());
    testSetLargestFreeBlock(32 * 1024);
    parser.reset();
    text.clear();
    runner.expectTrue(parser.parsePages(capture) && text == "ABOnetwothreefourfivesixBody?" && parser.requiresImageRebuild(),
                      "defer PNG conversion without losing text when the decoder cannot fit");
    testResetLargestFreeBlock();
  }
  {
    auto xml = bookXml("<image href='#рис'/>");
    xml.replace(xml.find("UTF-8"), 5, "windows-1251");
    xml.replace(xml.find("id='art'"), 8, "id='рис'");
    SdMan.registerFile(path, xml.substr(3));
    Fb2 first(path, "/cache"), warm(path, "/cache");
    runner.expectTrue(first.load() && warm.load(), "open a UTF-8 source with a legacy declaration twice");
    SdMan.remove((dir + "/images.idx").c_str());
    Fb2Parser parser(warm, 0, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "#",
                      "repair uses the detected source encoding for non-ASCII identifiers");
  }
  {
    SdMan.registerFile(path, bookXml("<section><image href='#art'/></section><section><p>Last</p></section>"));
    SdMan.setPathWriteLimit(dir + "/meta.bin", 3);
    Fb2 incomplete(path, "/cache");
    runner.expectTrue(incomplete.load() && incomplete.getSectionCount() == 2, "a failed metadata write retains both sections");
    SdMan.clearPathWriteLimit(dir + "/meta.bin");
    Fb2Parser parser(incomplete, 0, renderer, config);
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "#",
                      "a failed metadata write does not block images");
    Fb2 reopened(path, "/cache");
    runner.expectTrue(reopened.load() && reopened.getSectionCount() == 2, "an image repair cannot publish stale metadata");
  }
  {
    SdMan.registerFile(path, bookXml("<image href='#art'/><p>safe</p>", std::string(700000, 'A')));
    Fb2 large(path, "/cache");
    runner.expectTrue(large.load(), "open an oversized binary");
    Fb2Parser parser(large, 0, renderer, config);
    int polls = 0;
    const unsigned errors = testLogErrorCount;
    runner.expectTrue(!parser.parsePages([](auto) {}, 0, [&] { return ++polls == 10; }) &&
                          !SdMan.exists(dir + "/images/source.tmp"), "latch a one-shot cancellation during extraction");
    runner.expectTrue(testLogErrorCount == errors, "cancelling the first image is not a parse error");
    parser.reset();
    std::string text;
    runner.expectTrue(parser.parsePages([&](auto page) { text += contents(*page); }) && text == "safe" &&
                          !parser.requiresImageRebuild() && !SdMan.exists(dir + "/images/source.tmp"),
                      "a binary over 512 KiB leaves no partial image");
    runner.expectTrue(large.extractEmbeddedCover("/large.bin") && SdMan.getWrittenData("/large.bin").size() == 525000,
                      "the inline image limit does not change existing cover extraction");
    SdMan.setPathWriteLimit("/short.bin", 513);
    runner.expectTrue(!large.extractEmbeddedCover("/short.bin") && !SdMan.exists("/short.bin"),
                      "remove an incomplete cover after a short sector write");
    SdMan.clearPathWriteLimit("/short.bin");
  }
  {
    std::string body = "<p>";
    std::string expected;
    for (int i = 0; i < 20000; ++i) {
      const auto word = std::to_string(i % 101);
      body += word + " ";
      expected += word;
    }
    SdMan.registerFile(path, bookXml(body + "end</p><p>after</p>"));
    Fb2 longBook(path, "/cache");
    runner.expectTrue(longBook.load(), "Index a long paragraph");
    auto large = config;
    large.viewportWidth = 320;
    large.viewportHeight = 160;
    large.spacingLevel = 3;
    std::vector<std::string> reference;
    for (unsigned batch : {0u, 1u, 5u}) {
      Fb2Parser parser(longBook, 0, renderer, large);
      const auto before = gMockBufferReadCalls;
      std::vector<std::string> pages;
      const auto emit = [&](auto page) { pages.push_back(contents(*page)); };
      bool ok = parser.parsePages(emit, batch);
      if (batch == 1)
        runner.expectTrue(ok && pages.size() == 1 && gMockBufferReadCalls - before < 5,
                          "Return the first page before reading the rest of the paragraph");
      while (ok && parser.hasMoreContent() && pages.size() < 20000) {
        const auto count = pages.size();
        ok = parser.parsePages(emit, batch) && (pages.size() > count || !parser.hasMoreContent());
      }
      std::string text;
      for (const auto& page : pages) text += page;
      runner.expectTrue(ok && text == expected + "endafter", "Keep all words across long paragraph windows");
      if (!batch) reference = std::move(pages);
      else runner.expectTrue(pages == reference, "Keep page breaks when resuming a long paragraph");
    }
  }
  {
    std::string legacy = "<?xml version='1.0' encoding='windows-1251'?><FictionBook><body><section><p>";
    std::string expected;
    for (int i = 0; i < 3000; ++i) {
      legacy += i % 2 ? "\xDF " : "\xFE ";
      expected += i % 2 ? "Я" : "ю";
    }
    SdMan.registerFile(path, legacy + "</p></section></body></FictionBook>");
    Fb2 converted(path, "/cache");
    runner.expectTrue(converted.load(), "Index a long Windows-1251 paragraph");
    Fb2Parser parser(converted, 0, renderer, config);
    std::string text;
    for (int i = 0; parser.hasMoreContent() && i < 3000; ++i) {
      if (!parser.parsePages([&](auto page) { text += contents(*page); }, 1)) break;
    }
    runner.expectTrue(!parser.hasMoreContent() && text == expected, "Resume each converted text callback in order");
  }
  for (bool byteLimit : {false, true}) {
    std::string words;
    if (byteLimit) {
      for (int i = 0; i < 204; ++i) words += "abcdefghijklmnopqrstabcdefghijklmnopqrst ";
      words += "abcdefghijklmnopqrstuvwxyzab ";
    } else {
      for (int i = 0; i < 255; ++i) words += "a ";
    }
    SdMan.registerFile(path, bookXml("<p>" + words + "co&#173;<strong>operate</strong></p>"));
    Fb2 joined(path, "/cache");
    runner.expectTrue(joined.load(), "Index a split word at the window boundary");
    Fb2Parser parser(joined, 0, renderer, config);
    bool found = false;
    runner.expectTrue(parser.parsePages([&](auto page) {
      for (const auto& line : page->elements)
        for (const auto& word : static_cast<const PageLine&>(*line).getTextBlock().getWords())
          if (word.word == "cooperate") found = true;
    }) && found, "Keep a soft hyphen join at a window boundary");
  }
  for (bool separate : {false, true}) {
    std::string body, expected;
    for (int i = 0; i < 10000; ++i) {
      body += separate ? "中a&#173; " : "中&#173;";
      expected += separate ? "中a" : "中";
    }
    SdMan.registerFile(path, bookXml("<p>" + body + "end</p>"));
    Fb2 joined(path, "/cache");
    runner.expectTrue(joined.load(), "Index repeated CJK joins");
    Fb2Parser parser(joined, 0, renderer, config);
    const auto before = gMockBufferReadCalls;
    std::string text;
    const auto append = [&](auto page) { text += contents(*page); };
    bool ok = parser.parsePages(append, 1);
    runner.expectTrue(ok && !text.empty() && gMockBufferReadCalls - before < 5,
                      "Repeated soft hyphens do not postpone the first page");
    while (ok && parser.hasMoreContent()) ok = parser.parsePages(append, 5);
    runner.expectTrue(ok && text == expected + "end", "Resume every CJK fragment in order");
  }
  for (bool cjk : {false, true}) {
    std::string words;
    for (int i = 0; i < (cjk ? 190 : 255); ++i) words += "a ";
    if (cjk) {
      for (int i = 0; i < 65; ++i) words += "中";
    }
    const auto prefix = cjk ? std::string("abc") : std::string(198, 'x');
    const auto suffix = cjk ? "<strong>de&#173;</strong>f" : "<strong>b</strong>";
    const auto expected = prefix + (cjk ? "def" : "b");
    SdMan.registerFile(path, bookXml("<p>" + words + prefix + "&#173;" + suffix + "</p>"));
    Fb2 joined(path, "/cache");
    runner.expectTrue(joined.load(), "Index a full word buffer with a trailing soft hyphen");
    auto wide = config;
    wide.viewportWidth = 3000;
    for (unsigned batch : {0u, 1u}) {
      Fb2Parser parser(joined, 0, renderer, wide);
      bool found = false;
      do {
        if (!parser.parsePages([&](auto page) {
          for (const auto& line : page->elements)
            for (const auto& word : static_cast<const PageLine&>(*line).getTextBlock().getWords())
              if (word.word == expected) found = true;
        }, batch)) break;
      } while (parser.hasMoreContent());
      runner.expectTrue(found, "Join a word after a full UTF-8 buffer");
    }
  }
  {
    std::string words;
    for (int i = 0; i < 512; ++i) words += "a ";
    SdMan.registerFile(path, bookXml("<p>" + words + "كتاب end word</p>"));
    Fb2 mixed(path, "/cache");
    runner.expectTrue(mixed.load(), "Index a paragraph with mixed scripts");
    Fb2Parser parser(mixed, 0, renderer, config);
    bool consistent = true;
    runner.expectTrue(parser.parsePages([&](auto page) {
      for (const auto& line : page->elements) {
        const auto& run = static_cast<const PageLine&>(*line).getTextBlock().getWords();
        if (run.size() > 1 && run.front().xPos > run.back().xPos) consistent = false;
      }
    }) && consistent, "Do not reverse a paragraph after its first lines are visible");
  }
  for (bool cdata : {false, true}) {
    SdMan.reset();
    std::string words;
    for (int i = 0; i < (cdata ? 600 : 9000); ++i) words += "a ";
    auto xml = bookXml("<image href='#art'/><p>&text;</p>");
    xml.insert(xml.find("<FictionBook"), "<!DOCTYPE FictionBook [<!ENTITY text '" +
                   (cdata ? "<![CDATA[" + words + "]]>" : words) + "'>]>");
    SdMan.registerFile(path, xml);
    Fb2 illustrated(path, "/cache");
    runner.expectTrue(illustrated.load(), "Index an illustrated paragraph in an entity");
    runner.expectTrue(illustrated.extractEmbeddedCover("/entity.png") && SdMan.getWrittenData("/entity.png").size() == 79,
                      "Finish the deferred binary after a long XML declaration");
    auto layout = config;
    layout.viewportHeight = 60;
    Fb2Parser parser(illustrated, 0, renderer, layout);
    PageCache cache(dir + "/entity-turn.bin");
    testSetLargestFreeBlock(32 * 1024);
    const bool created = cache.create(parser, layout, 5);
    testResetLargestFreeBlock();
    runner.expectTrue(created && cache.requiresImageRebuild(), "Cache the image placeholder");
    parser.reset();
    PageCache::PageTurn turn;
    runner.expectTrue(cache.create(parser, layout, 1, 0, nullptr, true, &turn) && turn.resolve(cache, -1) >= 5,
                      "Recover the reading boundary after a cold entity restart");
    if (cdata) {
      bool ok = true;
      while (ok && cache.isPartial()) ok = cache.extend(parser, 5);
      std::string text;
      for (unsigned i = 0; i < cache.pageCount(); ++i)
        if (auto page = cache.loadPage(i)) text += contents(*page);
      runner.expectTrue(ok && text == "#" + std::string(600, 'a'), "Finish an entity that contains CDATA");
    }
  }
  {
    std::string words;
    for (int i = 0; i < 9000; ++i) words += "a ";
    SdMan.registerFile(path, "<!DOCTYPE FictionBook [<!ENTITY text '" + words + "'>]>"
                             "<FictionBook><body><section><p>&text;</p></section></body></FictionBook>");
    Fb2 expanded(path, "/cache");
    runner.expectTrue(expanded.load(), "Index a paragraph from a large entity");
    Fb2Parser parser(expanded, 0, renderer, config);
    PageCache cache(dir + "/large-entity.bin");
    testSetLargestFreeBlock(8192);
    const bool first = cache.create(parser, config, 1);
    testResetLargestFreeBlock();
    runner.expectTrue(first && cache.isPartial() && cache.pageCount() == 1 && cache.extend(parser, 1) &&
                          cache.pageCount() == 2, "Keep the first page and extend after a large entity");
  }
  {
    SdMan.registerFile(path, "<FictionBook><body><section><p>first</p><p>second</p></section></body></FictionBook>");
    Fb2 textBook(path, "/cache");
    runner.expectTrue(textBook.load(), "Index text for a layout cancellation");
    Fb2Parser parser(textBook, 0, renderer, config);
    PageCache cache(dir + "/interrupted.bin");
    int checks = 0;
    runner.expectTrue(!cache.create(parser, config, 0, 0, [&] { return ++checks == 2; }) &&
                          !parser.canResume() && !cache.load(config),
                      "A one-shot layout cancellation cannot publish an incomplete chapter");
    std::string text;
    runner.expectTrue(cache.create(parser, config, 0), "Retry the interrupted paragraph");
    for (unsigned i = 0; i < cache.pageCount(); ++i) {
      if (auto page = cache.loadPage(i)) text += contents(*page);
    }
    runner.expectEqual("firstsecond", text, "Retry includes the cancelled paragraph");
  }
  {
    SdMan.registerFile(path, bookXml("<table><tr><th>Name</th><th>Value</th></tr>"
                                     "<tr><td><strong>كتاب</strong></td><td>one two</td></tr>"
                                     "<tr><td/><td>Three</td></tr></table><p>the end</p>"));
    Fb2 table(path, "/cache");
    runner.expectTrue(table.load(), "Open an FB2 table");
    for (unsigned batch : {0u, 1u}) {
      Fb2Parser parser(table, 0, renderer, config);
      std::string text;
      int leftToRight = 0;
      for (int i = 0; i < 8 && parser.hasMoreContent(); ++i) {
        if (!parser.parsePages([&](auto page) {
          text += contents(*page);
          for (const auto& line : page->elements) {
            const auto& words = static_cast<const PageLine&>(*line).getTextBlock().getWords();
            if (words.size() == 2 && words.front().xPos < words.back().xPos) ++leftToRight;
          }
        }, batch)) break;
      }
      runner.expectTrue(!parser.hasMoreContent() && text == "NameValueكتابonetwoThreetheend", "Read cells in row order");
      runner.expectTrue(leftToRight == 2, "Do not carry Arabic direction into another cell or paragraph");
    }
  }
  {
    SdMan.registerFile(path, bookXml("<title><p>Part</p></title><section><title><p>First</p></title><p>A</p></section>"
                                     "<section><p>B</p></section><section><title><p>" + std::string(255, 'Z') +
                                     "Я" + std::string(65536, 'Z') +
                                     "</p></title><p>C</p></section><section><title><p>Last</p></title></section>"));
    for (int pass = 0; pass < 2; ++pass) {
      Fb2 chapters(path, "/cache");
      runner.expectTrue(chapters.load(), "open nested chapters");
      runner.expectTrue(chapters.getTocItem(2).title == std::string(255, 'Z'), "do not split a UTF-8 chapter title");
      const auto opens = SdMan.readOpenCount();
      std::string titles;
      const bool ok = chapters.readToc([&](const char* title, uint16_t section) {
        titles += std::string(title, std::min<size_t>(strlen(title), 5)) + std::to_string(section);
      });
      runner.expectTrue(ok && titles == "Part0First0ZZZZZ2Last3" && SdMan.readOpenCount() - opens <= 1,
                        "read all chapter titles and section numbers in one pass");
      SdMan.setFailBufferReadAfter(gMockBufferReadCalls + 3);
      runner.expectTrue(!chapters.readToc([](const char*, uint16_t) {}), "reject a partial chapter list");
      SdMan.setFailBufferReadAfter(SIZE_MAX);
    }
  }
  {
    std::string source = bookXml("<p>safe</p>");
    SdMan.registerFile(path, source);
    Fb2 changed(path, "/cache");
    runner.expectTrue(changed.load(), "index the source before a read failure");
    Fb2Parser parser(changed, 0, renderer, config);
    SdMan.setReadLimit(10);
    runner.expectTrue(!parser.parsePages([](auto) {}) && !parser.canResume(), "reject a short prolog read");
    parser.reset();
    SdMan.setReadLimit(changed.prologBytes() + 10);
    runner.expectTrue(!parser.parsePages([](auto) {}) && !parser.canResume(), "reject a short section read");
    SdMan.setReadLimit(SIZE_MAX);
    parser.reset();
    source.replace(source.find("</p>", source.find("<body>")), 4, "</x>");
    SdMan.registerFile(path, source);
    const unsigned errors = testLogErrorCount;
    runner.expectTrue(!parser.parsePages([](auto) {}) && testLogErrorCount > errors, "report malformed section XML");
  }
  return runner.allPassed() ? 0 : 1;
}

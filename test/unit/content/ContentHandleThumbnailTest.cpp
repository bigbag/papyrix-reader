#include "test_utils.h"

#include <ContentHandle.h>
#include <BookCache.h>
#include <Epub.h>
#include <Fb2.h>
#include <CoverHelpers.h>
#include <HomeThumbnail.h>
#include <HardwareIdentity.h>
#include <SDCardManager.h>
#include <platform_stubs.h>

#include <core/StorageLimits.h>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

// ============================================================================
// Minimal XTC builder (same layout as XtcProviderCoverTest)
// ============================================================================
static std::string buildXtcFile1Bit(uint16_t width, uint16_t height, const std::vector<uint8_t>& pixelData) {
  constexpr size_t headerSize = 56;  // sizeof(xtc::XtcHeader)
  constexpr size_t pageTableOffset = headerSize + 128 + 64;
  const size_t pageDataOffset = pageTableOffset + 16;

  const size_t bitmapSize = ((width + 7) / 8) * static_cast<size_t>(height);
  const size_t pageDataSize = 22 + bitmapSize;

  std::string buf(pageDataOffset + pageDataSize, '\0');
  auto* data = reinterpret_cast<uint8_t*>(&buf[0]);

  auto* hdr = reinterpret_cast<uint32_t*>(data);
  hdr[0] = 0x00435458;  // XTC\0
  data[4] = 1;
  data[5] = 0;
  data[6] = 1;  // pageCount
  data[9] = 1;  // hasMetadata
  memcpy(data + 0x18, &pageTableOffset, 8);
  memcpy(data + 0x20, &pageDataOffset, 8);
  memcpy(data + headerSize, "XTC Book", 8);

  const uint64_t pteOffset = pageTableOffset;
  memcpy(data + pteOffset, &pageDataOffset, 8);
  const uint32_t pteSize = static_cast<uint32_t>(pageDataSize);
  memcpy(data + pteOffset + 8, &pteSize, 4);
  memcpy(data + pteOffset + 12, &width, 2);
  memcpy(data + pteOffset + 14, &height, 2);

  const uint32_t magic = 0x00475458;  // XTG\0
  memcpy(data + pageDataOffset, &magic, 4);
  memcpy(data + pageDataOffset + 4, &width, 2);
  memcpy(data + pageDataOffset + 6, &height, 2);
  memcpy(data + pageDataOffset + 10, &bitmapSize, 4);  // dataSize at 0x0A

  const size_t toCopy = std::min(pixelData.size(), bitmapSize);
  if (toCopy > 0) memcpy(data + pageDataOffset + 22, pixelData.data(), toCopy);
  return buf;
}

// ============================================================================
// Minimal 24-bpp BMP gradient (exercises the canonical BMP converter)
// ============================================================================
static std::string build24bpp(const uint16_t w, const uint16_t h) {
  const uint32_t rowSize = (static_cast<uint32_t>(w) * 3 + 3) / 4 * 4;
  std::string data(14 + 40 + rowSize * h, '\0');
  auto put32 = [&](const size_t off, const uint32_t v) { memcpy(&data[off], &v, 4); };
  data[0] = 'B';
  data[1] = 'M';
  put32(2, static_cast<uint32_t>(data.size()));
  put32(10, 54);
  put32(14, 40);
  put32(18, w);
  put32(22, -static_cast<int32_t>(h));
  memcpy(&data[26], "\x01\x00", 2);
  memcpy(&data[28], "\x18\x00", 2);
  put32(34, rowSize * h);
  for (uint16_t row = 0; row < h; row++) {
    const uint16_t y = static_cast<uint16_t>(h - 1 - row);
    for (uint16_t x = 0; x < w; x++) {
      const uint8_t v = static_cast<uint8_t>((x * 255) / (w > 1 ? w - 1 : 1));
      const size_t off = 54 + static_cast<size_t>(row) * rowSize + static_cast<size_t>(x) * 3;
      data[off] = v;
      data[off + 1] = v;
      data[off + 2] = v;
    }
  }
  return data;
}

// ============================================================================
// Stored (uncompressed) ZIP builder for the EPUB fixture
// ============================================================================
namespace {

struct ZipEntry {
  std::string name;
  std::string data;
};

uint32_t crc32Of(const std::string& data) {
  static uint32_t table[256];
  static bool initialized = false;
  if (!initialized) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    initialized = true;
  }
  uint32_t crc = 0xFFFFFFFFu;
  for (const char c : data) crc = table[(crc ^ static_cast<uint8_t>(c)) & 0xFF] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}

void put16z(std::string& out, const uint16_t v) {
  const uint8_t b[2] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8)};
  out.append(reinterpret_cast<const char*>(b), 2);
}

void put32z(std::string& out, const uint32_t v) {
  const uint8_t b[4] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
                        static_cast<uint8_t>(v >> 24)};
  out.append(reinterpret_cast<const char*>(b), 4);
}

std::string buildStoredZip(const std::vector<ZipEntry>& entries) {
  std::string out;
  std::string central;
  for (const ZipEntry& e : entries) {
    const uint32_t crc = crc32Of(e.data);
    const uint32_t size = static_cast<uint32_t>(e.data.size());
    const uint32_t offset = static_cast<uint32_t>(out.size());
    put32z(out, 0x04034b50);
    put16z(out, 20);
    put16z(out, 0);
    put16z(out, 0);  // stored
    put16z(out, 0);
    put16z(out, 0);
    put32z(out, crc);
    put32z(out, size);
    put32z(out, size);
    put16z(out, static_cast<uint16_t>(e.name.size()));
    put16z(out, 0);
    out += e.name;
    out += e.data;

    put32z(central, 0x02014b50);
    put16z(central, 20);
    put16z(central, 20);
    put16z(central, 0);
    put16z(central, 0);
    put16z(central, 0);
    put16z(central, 0);
    put32z(central, crc);
    put32z(central, size);
    put32z(central, size);
    put16z(central, static_cast<uint16_t>(e.name.size()));
    put16z(central, 0);
    put16z(central, 0);
    put16z(central, 0);
    put16z(central, 0);
    put32z(central, 0);
    put32z(central, offset);
    central += e.name;
  }
  const uint32_t cdOffset = static_cast<uint32_t>(out.size());
  const uint32_t cdSize = static_cast<uint32_t>(central.size());
  out += central;
  put32z(out, 0x06054b50);
  put16z(out, 0);
  put16z(out, 0);
  put16z(out, static_cast<uint16_t>(entries.size()));
  put16z(out, static_cast<uint16_t>(entries.size()));
  put32z(out, cdSize);
  put32z(out, cdOffset);
  put16z(out, 0);
  return out;
}

std::string buildEpub(const std::string& title = "EPUB Book") {
  const std::string container =
      "<?xml version=\"1.0\"?>"
      "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
      "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" "
      "media-type=\"application/oebps-package+xml\"/></rootfiles></container>";
  const std::string opf =
      "<?xml version=\"1.0\"?>"
      "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" unique-identifier=\"id\">"
      "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
      "<dc:title>" + title + "</dc:title><dc:creator>Author</dc:creator>"
      "<dc:identifier id=\"id\">test-1</dc:identifier>"
      "<meta name=\"cover\" content=\"cover-img\"/>"
      "</metadata>"
      "<manifest>"
      "<item id=\"cover-img\" href=\"cover.bmp\" media-type=\"image/bmp\"/>"
      "<item id=\"ch1\" href=\"ch1.xhtml\" media-type=\"application/xhtml+xml\"/>"
      "</manifest>"
      "<spine><itemref idref=\"ch1\"/></spine></package>";
  const std::string chapter =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
      "<html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>c</title></head>"
      "<body><p>Hello EPUB</p></body></html>";

  std::vector<ZipEntry> entries = {
      {"mimetype", "application/epub+zip"},
      {"META-INF/container.xml", container},
      {"OEBPS/content.opf", opf},
      {"OEBPS/ch1.xhtml", chapter},
      {"OEBPS/cover.bmp", build24bpp(40, 20)},
  };
  return buildStoredZip(entries);
}

std::string buildFb2() {
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
         "<FictionBook xmlns=\"http://www.gribuser.ru/xml/fictionbook/2.0\" "
         "xmlns:l=\"http://www.w3.org/1999/xlink\">"
         "<description><title-info><book-title>FB2 Book</book-title></title-info></description>"
         "<body><section><p>Text</p></section></body>"
         "</FictionBook>";
}

}  // namespace

// ============================================================================
// Dispatch scenarios
// ============================================================================
int main() {
  TestUtils::TestRunner runner("ContentHandleThumbnailTest");
  testResetLargestFreeBlock();
  auto& identity = papyrix::board::HardwareIdentity::instance();
  struct CoverSizeCase {
    papyrix::board::BoardId board;
    int sourceWidth;
    int sourceHeight;
    int expectedWidth;
    int expectedHeight;
    const char* name;
  };
  const CoverSizeCase coverSizeCases[] = {
      {papyrix::board::BoardId::X4, 600, 300, 480, 240, "X4 cover uses 480x800 bounds"},
      {papyrix::board::BoardId::X3, 600, 300, 528, 264, "X3 cover uses 528x792 bounds"},
      {papyrix::board::BoardId::X4, 48, 24, 48, 24, "small cover is not upscaled"},
  };
  for (const CoverSizeCase& c : coverSizeCases) {
    SdMan.clearFiles();
    SdMan.clearWrittenFiles();
    SdMan.reset();
    runner.expectTrue(
        identity.applyBoardSelection({c.board, papyrix::board::BoardSelectionSource::Override}, {}),
        (std::string(c.name) + ": board selected").c_str());
    SdMan.registerFile("/cover.bmp", build24bpp(c.sourceWidth, c.sourceHeight));
    runner.expectTrue(CoverHelpers::convertImageToBmp("/cover.bmp", "/converted.bmp", "TEST", true),
                      (std::string(c.name) + ": conversion succeeds").c_str());
    home_thumbnail::Info info;
    runner.expectTrue(home_thumbnail::validateCover("/converted.bmp", &info),
                      (std::string(c.name) + ": output is valid").c_str());
    runner.expectEq(c.expectedWidth, info.width, (std::string(c.name) + ": width").c_str());
    runner.expectEq(c.expectedHeight, info.height, (std::string(c.name) + ": height").c_str());
  }


  struct Case {
    const char* name;
    const char* path;
    std::string content;
    bool withSidecar;  // register <stem>.bmp sidecar next to the document
  };

  const std::vector<Case> cases = {
      {"txt", "/books/story.txt", "Once upon a time.\n", true},
      {"markdown", "/books/story.md", "# Title\n\nBody text.\n", true},
      {"html", "/books/story.html", "<html><body><p>Hi</p></body></html>", true},
      {"fb2", "/books/story.fb2", buildFb2(), true},
      {"epub", "/books/story.epub", buildEpub(), false},
  };

  for (const Case& c : cases) {
    SdMan.clearFiles();
    SdMan.clearWrittenFiles();
    SdMan.reset();
    SdMan.registerFile(c.path, c.content);
    if (c.withSidecar) SdMan.registerFile(std::string(c.name) == "fb2" ? "/books/story.bmp" : "/books/cover.bmp",
                                         build24bpp(48, 24));

    papyrix::ContentHandle handle;
    const std::string label = std::string("open ") + c.name;
    runner.expectTrue(handle.open(c.path, "/cache").ok(), label.c_str());

    const std::string coverPath = handle.getCoverPath();
    runner.expectTrue(!coverPath.empty(), (std::string(c.name) + ": cover path non-empty").c_str());

    // Pre-cancelled thumbnail request never touches storage (must run before
    // any artifacts exist, otherwise a valid thumbnail short-circuits to Ready)
    runner.expectTrue(handle.generateThumbnail([]() { return true; }) == home_thumbnail::Result::Cancelled,
                      (std::string(c.name) + ": pre-cancelled returns Cancelled").c_str());

    const std::string generated = handle.generateCover(true, nullptr);
    runner.expectTrue(!generated.empty(), (std::string(c.name) + ": cover generated").c_str());
    runner.expectTrue(home_thumbnail::validateCover(coverPath),
                      (std::string(c.name) + ": published cover is valid").c_str());

    const std::string thumbPath = handle.getThumbnailPath();
    runner.expectTrue(!thumbPath.empty(), (std::string(c.name) + ": thumbnail path non-empty").c_str());
    runner.expectTrue(handle.generateThumbnail(nullptr) == home_thumbnail::Result::Ready,
                      (std::string(c.name) + ": thumbnail generated").c_str());
    runner.expectTrue(home_thumbnail::validate(thumbPath),
                      (std::string(c.name) + ": thumbnail is valid").c_str());

    const std::string dir = handle.cacheDir();
    handle.close();
    SdMan.registerFile(dir + "/progress.bin.bak", "last");
    SdMan.registerFile(dir + "/bookmarks.txt", "notes");
    SdMan.registerFile(dir + "/custom.txt", "keep");
    if (std::string(c.name) == "html") {
      SdMan.registerFile(dir + "/pages_-1039698260.bin", "old pages");
      SdMan.registerFile(dir + "/pages_-1039698260.bin.g45", "old generation");
      SdMan.registerFile(dir + "/.norm_tmp.html", "partial");
    }
    runner.expectTrue(papyrix::clearBookCache(c.path, "/cache"), label + ": clear one book");
    runner.expectTrue(!SdMan.exists(coverPath) && !SdMan.exists(thumbPath), label + ": remove artwork");
    if (std::string(c.name) == "html") {
      runner.expectTrue(!SdMan.exists(dir + "/pages_-1039698260.bin") &&
                            !SdMan.exists(dir + "/pages_-1039698260.bin.g45") && !SdMan.exists(dir + "/.norm_tmp.html"),
                        "clear HTML pages with a signed font ID and interrupted normalization");
    }
    runner.expectTrue(SdMan.exists(c.path) && SdMan.exists(dir + "/progress.bin.bak") &&
                          SdMan.exists(dir + "/bookmarks.txt") && SdMan.exists(dir + "/custom.txt"),
                      label + ": retain source and user files");
  }

  {
    SdMan.reset();
    constexpr auto path = "/books/story.Fb2.ZiP";
    auto xml = buildFb2();
    xml.insert(xml.find("</title-info>"), "<coverpage><image l:href='#art'/></coverpage>");
    xml.insert(xml.find("</FictionBook>"), "<binary id='art' content-type='image/png'>Y292ZXI=</binary>");
    const auto archive = buildStoredZip({{"__MACOSX/nested/._Story.fb2", "metadata"}, {"readme.txt", "details"},
                                         {"../" + std::string(300, 'a') + "/Story.FB2", xml}});
    SdMan.registerFile(path, archive);
    SdMan.registerFile("/books/story.bmp", build24bpp(48, 24));
    Fb2 metadata(path, "/cache");
    runner.expectTrue(!metadata.loadMetadataOnly() && SdMan.writtenFilePaths().empty(),
                      "Home does not extract an archive that the reader has not opened");
    papyrix::ContentHandle handle;
    if (handle.open(path, "/cache").ok()) {
      const auto* book = handle.asFb2()->getFb2();
      const auto dir = book->getCachePath();
      const auto src = book->getSourcePath();
      const auto oldId = book->sourceFingerprint();
      const auto cover = handle.generateCover(true);
      runner.expectTrue(book->getPath() == path && src.find(dir + "/") == 0 && !SdMan.exists("/Story.FB2") &&
                            SdMan.getWrittenData(src) == xml && book->getSectionCount() == 1,
                        "Only the cache receives the expanded book; the archive remains its identity");
      runner.expectTrue(metadata.loadMetadataOnly() && metadata.getTitle() == "FB2 Book",
                        "Home reuses metadata for the nested FB2 archive");
      runner.expectTrue(!cover.empty() && home_thumbnail::validateCover(cover),
                        "Use a cover named after the archive without either extension");
      runner.expectTrue(book->extractEmbeddedCover("/zipped-cover.png") &&
                            SdMan.getWrittenData("/zipped-cover.png") == "cover",
                        "Embedded cover reads bytes from the extracted XML");
      SdMan.remove(cover.c_str());
      runner.expectTrue(metadata.generateCoverBmp(true) && home_thumbnail::validateCover(cover) &&
                            metadata.extractEmbeddedCover("/sleep-cover.png") &&
                            SdMan.getWrittenData("/sleep-cover.png") == "cover",
                        "Sleep can regenerate a missing cover from cached archive data");
      handle.close();

      SdMan.setFreeBytes(papyrix::kMinOpenBookFreeBytes);
      runner.expectTrue(handle.open(path, "/cache").ok() && handle.asFb2()->getFb2()->sourceFingerprint() == oldId,
                        "An unchanged archive needs no second extraction");
      handle.close();
      SdMan.setFreeBytes(UINT64_MAX);
      SdMan.registerFile(src, std::string(xml.size(), 'x'));
      runner.expectTrue(handle.open(path, "/cache").ok() && SdMan.getWrittenData(src) == xml,
                        "Rebuild a damaged copy even when the size has not changed");
      handle.close();
      const auto pending = dir + "/.source.fb2.tmp";
      SdMan.registerFile(pending, "interrupted");
      SdMan.registerFile(dir + "/progress.bin", "last read");
      SdMan.registerFile(dir + "/bookmarks.bin", "saved");
      SdMan.registerFile(dir + "/metrics.bin", "stale counts");
      auto replacement = xml;
      replacement.replace(replacement.find("FB2 Book"), 8, "New Book");
      SdMan.registerFile(path, buildStoredZip(
                                   {{"readme.txt", "details"}, {"../" + std::string(300, 'a') + "/Story.FB2", replacement}}));
      Fb2 updated(path, "/cache");
      runner.expectTrue(!updated.loadMetadataOnly() && updated.getTitle() == "story" && SdMan.exists(src),
                        "A replaced archive no longer authorizes the previous Home title or cover");
      runner.expectTrue(handle.open(path, "/cache").ok() && !SdMan.exists(dir + "/metrics.bin") &&
                            !SdMan.exists(src) && !SdMan.exists(pending) && !SdMan.exists(cover),
                        "Reopening a replacement invalidates old extracted data, artwork, and page counts");
      const auto updatedSource = handle.asFb2() ? handle.asFb2()->getFb2()->getSourcePath() : std::string{};
      runner.expectTrue(updated.loadMetadataOnly() && updated.getTitle() == "New Book" &&
                            updated.sourceFingerprint() != oldId, "Home uses the new cached metadata");
      handle.close();
      runner.expectTrue(papyrix::clearBookCache(path, "/cache") && !SdMan.exists(updatedSource) &&
                            SdMan.exists(path) && SdMan.exists(dir + "/progress.bin") &&
                            SdMan.exists(dir + "/bookmarks.bin"), "Clear derived ZIP data without losing reader state");
    } else {
      runner.expectTrue(false, "Content dispatch opens the FB2 archive");
    }
  }
  {
    SdMan.reset();
    constexpr auto path = "/books/invalid.fb2.zip";
    const auto xml = buildFb2();
    for (const auto& entries : {std::vector<ZipEntry>{{"readme.txt", "details"}},
                               std::vector<ZipEntry>{{"book.fb2", xml}, {"book.fb2", xml}},
                               std::vector<ZipEntry>{{"book.fb2", xml}, {std::string(300, 'a') + ".Fb2", xml}}}) {
      SdMan.registerFile(path, buildStoredZip(entries));
      Fb2 book(path, "/cache");
      runner.expectTrue(!book.load() && SdMan.writtenFilePaths().empty(),
                        "Reject missing or ambiguous FB2 members before writing");
    }
    const auto valid = buildStoredZip({{"book.fb2", xml}});
    auto corrupt = valid;
    corrupt[30 + sizeof("book.fb2") - 1 + xml.find("FB2 Book")] = 'X';
    SdMan.registerFile(path, corrupt);
    Fb2 book(path, "/cache");
    runner.expectTrue(!book.load() && SdMan.writtenFilePaths().empty(),
                      "Reject a changed member even when its XML and length remain valid");
    SdMan.registerFile(path, valid);
    SdMan.setFreeBytes(xml.size() - 1);
    runner.expectTrue(!book.load() && SdMan.writtenFilePaths().empty(), "Do not start extraction without space");
    SdMan.setFreeBytes(UINT64_MAX);
    const auto pending = book.getCachePath() + "/.source.fb2.tmp";
    SdMan.setPathWriteLimit(pending, xml.size() - 1);
    runner.expectTrue(!book.load() && SdMan.writtenFilePaths().empty(), "Remove an incomplete copy after a short write");
    SdMan.clearPathWriteLimit(pending);
    SdMan.setRenameFailOnCall(1);
    runner.expectTrue(!book.load() && SdMan.writtenFilePaths().empty(), "Remove staging data if publication fails");
    SdMan.setRenameFailOnCall(0);
    runner.expectTrue(book.load() && book.getTitle() == "FB2 Book", "Retry extraction after a write failure");
  }
  {
    SdMan.reset();
    constexpr auto path = "/books/cancel.fb2.zip";
    auto xml = buildFb2();
    xml.insert(xml.find("<body>"), "<!--" + std::string(24 * 1024, 'x') + "-->");
    SdMan.registerFile(path, buildStoredZip({{"book.fb2", xml}}));
    papyrix::ContentHandle handle;
    const auto pending = Fb2(path, "/cache").getCachePath() + "/.source.fb2.tmp";
    const auto result = handle.open(path, "/cache", [&] { return !SdMan.getWrittenData(pending).empty(); });
    runner.expectTrue(result.err == papyrix::Error::Cancelled && !handle.isOpen() &&
                          SdMan.writtenFilePaths().empty(), "Cancel during extraction without publishing partial data");
    Fb2 home(path, "/cache");
    runner.expectTrue(!home.loadMetadataOnly() && SdMan.writtenFilePaths().empty(),
                      "The Home metadata lookup does not restart a cancelled extraction");
    runner.expectTrue(handle.open(path, "/cache").ok(), "Retry after cancelling extraction");
  }
  {
    SdMan.reset();
    constexpr auto path = "/books/reserve.fb2.zip";
    const auto xml = buildFb2();
    SdMan.registerFile(path, buildStoredZip({{"book.fb2", xml}}));
    const auto pending = Fb2(path, "/cache").getCachePath() + "/.source.fb2.tmp";
    papyrix::ContentHandle handle;
    SdMan.setFreeBytes(papyrix::kMinOpenBookFreeBytes + xml.size() - 1);
    runner.expectTrue(handle.open(path, "/cache").err == papyrix::Error::CacheFull && SdMan.writtenFilePaths().empty(),
                      "Do not consume the reader's free-space reserve for the extracted book");
    SdMan.setFreeBytes(papyrix::kMinOpenBookFreeBytes + xml.size());
    runner.expectTrue(handle.open(path, "/cache").ok(), "Extract when free space covers the book and the reserve");
    handle.close();
    SdMan.registerFile(pending, "interrupted");
    SdMan.setFreeBytes(papyrix::kMinOpenBookFreeBytes - 1);
    runner.expectTrue(handle.open(path, "/cache").err == papyrix::Error::CacheFull && !SdMan.exists(pending),
                      "Remove interrupted staging even when the pre-open reserve is not met");
  }

  {
    SdMan.reset();
    SdMan.registerFile("/upgrade.epub", buildEpub());
    Epub book("/upgrade.epub", "/cache");
    runner.expectTrue(book.load() && book.generateCoverBmp(true), "Seed the EPUB before the path upgrade");
    const auto dir = book.getCachePath();
    const auto fingerprint = book.sourceFingerprint();
    SdMan.registerFile(dir + "/.source", std::string(reinterpret_cast<const char*>(&fingerprint), sizeof(fingerprint)));
    SdMan.registerFile(dir + "/styles.bin", "old rules");
    SdMan.mkdir((dir + "/chapters").c_str());
    SdMan.registerFile(dir + "/chapters/old.xhtml", "wrong chapter");
    SdMan.registerFile(dir + "/progress.bin", "saved");
    runner.expectTrue(!book.load(false) && book.load() && book.load(false), "Upgrade the same source only once");
    runner.expectTrue(!SdMan.exists(dir + "/styles.bin") && !SdMan.exists(dir + "/chapters/old.xhtml") &&
                          !SdMan.exists(book.getCoverBmpPath()) && SdMan.exists(dir + "/progress.bin"),
                      "Expire resources that used old ZIP names without losing progress");
  }

  {
    SdMan.reset();
    constexpr auto path = "/books/changed.epub";
    SdMan.registerFile(path, buildEpub());
    Epub book(path, "/cache");
    runner.expectTrue(book.load() && book.generateCoverBmp(true), "build the original EPUB cache");
    const std::string dir = book.getCachePath();
    const auto oldId = book.sourceFingerprint();
    SdMan.mkdir((dir + "/chapters").c_str());
    SdMan.registerFile(dir + "/.norm_keep.html", "unrelated");
    SdMan.registerFile(dir + "/.tmp_5.html", "partial");
    SdMan.registerFile(dir + "/.norm_42.html", "partial");
    for (const char* name : {"/images/old.png", "/sections/1.bin", "/chapters/1.html", "/styles.bin",
                             "/thumb.bmp", "/.thumb.failed", "/.cover.failed", "/book.bin.bak", "/toc.retry"}) {
      SdMan.registerFile(dir + name, "stale");
    }
    for (const char* name : {"/progress.bin", "/bookmarks.bin", "/progress.bin.r", "/bookmarks.bin.bak",
                             "/progress.bin.r0", "/bookmarks.bin.r1", "/bookmarks.bin.alt"}) {
      SdMan.registerFile(dir + name, "user");
    }
    Epub other("/books/other.epub", "/cache");
    SdMan.registerFile(other.getCoverBmpPath(), "other");
    SdMan.registerFile(path, buildEpub("New Title"));
    SdMan.setFileModifyDateTime(path, 1, 2);
    SdMan.setOpenFileForReadFailCount(3);
    SdMan.failNextExists(path);
    runner.expectFalse(book.load(false), "a failed source lookup cannot authorize the previous EPUB");
    runner.expectFalse(book.load(false), "cache-only mode rejects a different source");
    runner.expectTrue(book.loadMetadataOnly() && book.getTitle() == "New Title" && !book.hasCachedMetadata(),
                      "Home gets the new title without using old artwork");
    SdMan.failRemoveBeforeMutation(dir + "/styles.bin");
    runner.expectFalse(book.load(), "failed invalidation cannot publish a new identity");
    runner.expectFalse(book.load(false), "interrupted cleanup is not a cache hit");
    SdMan.setPathSyncResult(dir + "/.source", false);
    runner.expectFalse(book.load(), "a failed identity sync stops publication");
    SdMan.setPathSyncResult(dir + "/.source", true);
    runner.expectTrue(book.load() && book.getTitle() == "New Title" && book.sourceFingerprint() != oldId,
                      "retry rebuilds metadata for the replacement");
    runner.expectTrue(!SdMan.exists(dir + "/.norm_42.html") &&
                          !SdMan.exists(dir + "/.tmp_5.html") && SdMan.exists(dir + "/.norm_keep.html"),
                      "interrupted HTML files expire without removing unrelated files");
    for (const char* name : {"/images/old.png", "/sections/1.bin", "/chapters/1.html", "/styles.bin",
                             "/cover.bmp", "/thumb.bmp", "/.thumb.failed", "/.cover.failed", "/book.bin.bak"}) {
      runner.expectFalse(SdMan.exists(dir + name), std::string("expired ") + name);
    }
    SdMan.registerFile(dir + "/images/new.png", "new");
    runner.expectTrue(book.load(false) && SdMan.exists(dir + "/images/new.png"), "unchanged source reuses images");
    SdMan.setOpenFileForReadFailCount(3);
    runner.expectTrue(book.load() && book.getTitle() == "New Title" && !SdMan.exists(dir + "/.source"),
                      "unavailable source fingerprint allows a fresh, session-only build");
    runner.expectTrue(!book.load(false) && book.load(), "a session-only build cannot become a persistent hit");
    runner.expectTrue(papyrix::clearBookCache(path, "/cache") && !book.load(false), "clear this book only");
    runner.expectTrue(SdMan.exists(other.getCoverBmpPath()), "other book retains its cover");
    for (const char* name : {"/progress.bin", "/bookmarks.bin", "/progress.bin.r", "/bookmarks.bin.bak",
                             "/progress.bin.r0", "/bookmarks.bin.r1", "/bookmarks.bin.alt"}) {
      runner.expectTrue(SdMan.exists(dir + name), std::string("preserved ") + name);
    }
  }
  for (const auto* folder : {"", "/books.v2"}) {
    SdMan.reset();
    const auto stem = std::string(folder) + "/story.part";
    SdMan.registerFile(stem + ".fb2", buildFb2());
    Fb2 book(stem + ".fb2", "/cache");
    const auto generic = std::string(folder) + "/cover.bmp";
    SdMan.registerFile(generic, build24bpp(40, 24));
    runner.expectTrue(book.load() && book.findCoverImage() == generic, "Use the folder cover without a sidecar");
    SdMan.registerFile(stem + ".bmp", build24bpp(48, 24));
    runner.expectTrue(book.findCoverImage() == stem + ".bmp", "Prefer the FB2 filename over the title and folder cover");
    SdMan.failNextExists(stem + ".bmp");
    bool attempted = false;
    SdMan.setReadObserver([&](const char* name) {
      if (name == stem + ".bmp") {
        attempted = true;
        SdMan.setOpenFileForReadFailCount(1);
      }
    });
    runner.expectTrue(!book.generateCoverBmp(true) && attempted && !SdMan.exists(book.getCoverBmpPath()),
                      "A temporary sidecar read failure does not publish the folder cover");
    SdMan.setReadObserver({});
    SdMan.registerFile(stem + ".bmp", "BM");
    runner.expectTrue(book.generateCoverBmp(true) && home_thumbnail::validateCover(book.getCoverBmpPath()),
                      "Use the folder cover if the matching BMP is incomplete");
  }
  {
    SdMan.reset();
    const std::string path = "/books/story.fb2";
    const std::string dir = "/cache/fb2_" + std::to_string(std::hash<std::string>{}(path));
    SdMan.mkdir((dir + "/images").c_str());
    SdMan.registerFile(dir + "/images/1.bmp", "data");
    SdMan.registerFile(dir + "/images.idx", "data");
    for (const char* name : {"/pages_2.bin.g12.anchors.bak", "/section_2.fb2", "/pages_notes.bin", "/bookmarks.bin"})
      SdMan.registerFile(dir + name, "data");
    SdMan.failRemoveBeforeMutation(dir + "/pages_2.bin.g12.anchors.bak");
    runner.expectTrue(!papyrix::clearBookCache(path.c_str(), "/cache") && SdMan.exists(dir + "/images/1.bmp"),
                      "interrupted page cleanup keeps the referenced bitmaps");
    runner.expectTrue(papyrix::clearBookCache(path.c_str(), "/cache") &&
                          !SdMan.exists(dir + "/pages_2.bin.g12.anchors.bak") && !SdMan.exists(dir + "/section_2.fb2") &&
                          !SdMan.exists(dir + "/images/1.bmp") && !SdMan.exists(dir + "/images.idx") &&
                          SdMan.exists(dir + "/pages_notes.bin") && SdMan.exists(dir + "/bookmarks.bin"),
                      "FB2 clear removes generated sections, pages and images but keeps bookmarks");
  }

  // ---- XTC: cover derives from page 0 (no sidecar involved) ----
  {
    SdMan.clearFiles();
    SdMan.clearWrittenFiles();
    SdMan.reset();
    SdMan.registerFile("/books/comic.xtc", buildXtcFile1Bit(16, 8, std::vector<uint8_t>(16, 0xFF)));

    papyrix::ContentHandle handle;
    runner.expectTrue(handle.open("/books/comic.xtc", "/cache").ok(), "open xtc");
    runner.expectTrue(!handle.generateCover(true, nullptr).empty(), "xtc: cover generated from page 0");
    runner.expectTrue(home_thumbnail::validateCover(handle.getCoverPath()), "xtc: cover valid");
    runner.expectTrue(handle.generateThumbnail(nullptr) == home_thumbnail::Result::Ready,
                      "xtc: thumbnail generated");
    const auto thumb = handle.getThumbnailPath();
    handle.close();
    runner.expectTrue(papyrix::clearBookCache("/books/comic.xtc", "/cache") && !SdMan.exists(thumb),
                      "XTC clear removes the cached thumbnail");
  }

  // ---- TXT without any cover source: dispatch reports Unavailable ----
  {
    SdMan.clearFiles();
    SdMan.clearWrittenFiles();
    SdMan.reset();
    SdMan.registerFile("/books/plain.txt", "No images here.\n");

    papyrix::ContentHandle handle;
    runner.expectTrue(handle.open("/books/plain.txt", "/cache").ok(), "open plain txt");
    runner.expectTrue(handle.generateThumbnail(nullptr) == home_thumbnail::Result::Unavailable,
                      "plain txt: no cover source is Unavailable");
    handle.close();
  }

  return runner.allPassed() ? 0 : 1;
}

#include <I18n.h>
#include <SDCardManager.h>
#include <ThemeManager.h>
#include <platform_stubs.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "content/RecentBooksStore.h"
#include "core/Core.h"
#include "states/FileListState.h"
#include "test_utils.h"
#include "ui/ImageFileView.h"

namespace {
struct Row {
  int y;
  std::string name;
  bool selected;
};

std::vector<Row> rows;
std::string backLabel;
std::string openedBook;
constexpr char PARTIAL_LABEL[] = "Some files";
constexpr char ERROR_LABEL[] = "Test folder-read error";

std::vector<MockDirectoryEntry> makeBooks(int count) {
  std::vector<MockDirectoryEntry> entries;
  for (int i = count; i > 0; --i) entries.push_back({"Book " + std::to_string(i) + ".epub", false});
  entries.push_back({".hidden.epub", false});
  entries.push_back({"System Volume Information", true});
  entries.push_back({"unrecognized.bin", false});
  return entries;
}
}  // namespace

uint8_t GfxRenderer::frameBuffer_[papyrix::hal::Display::BUFFER_SIZE];

ThemeManager::ThemeManager() : activeTheme(getBuiltinLightTheme()), themeName{} {}
ThemeManager& ThemeManager::instance() {
  static ThemeManager theme;
  return theme;
}

namespace papyrix {
ContentHandle::ContentHandle() {}
ContentHandle::~ContentHandle() {}
const ModeTransition& getTransition() {
  static const ModeTransition transition{};
  return transition;
}
void showTransitionNotification(const char*) {}
void saveTransition(BootMode, const char* path, ReturnTo) { openedBook = path; }
RecentBooksStore& RecentBooksStore::instance() { std::abort(); }
void RecentBooksStore::remove(const std::string&) { std::abort(); }
}  // namespace papyrix

namespace ui {
void fileEntry(const GfxRenderer&, const Theme&, int y, const char* name, bool, bool selected) {
  rows.push_back({y, name, selected});
}
void buttonBar(const GfxRenderer&, const Theme&, const char* back, const char*, const char*, const char*) {
  backLabel = back;
}
void centeredMessage(const GfxRenderer&, const Theme&, int, const char*) { std::abort(); }
void render(const GfxRenderer&, const Theme&, const ConfirmDialogView&) { std::abort(); }
touch::DialogLayout confirmDialogBounds(const GfxRenderer&, const Theme&, const ConfirmDialogView&) { std::abort(); }
void removeImageCache(const std::string&) { std::abort(); }
bool needsBmpConversion(const std::string&) { std::abort(); }
std::string ensureRenderableBmp(const std::string&, int, int, const char*) { std::abort(); }
void drawImageError(const GfxRenderer&, const Theme&, const char*, const ButtonBar&) { std::abort(); }
bool renderImageFile(GfxRenderer&, const Theme&, const std::string&, int, const ButtonBar&) { std::abort(); }
}  // namespace ui

int main() {
  using namespace papyrix;
  TestUtils::TestRunner runner("FileListState");
  Core core;
  GfxRenderer renderer(core.display);
  FileListState state(renderer);
  I18N.setOverride("PARTIAL_LIST", PARTIAL_LABEL);
  I18N.setOverride("FOLDER_READ_ERROR", ERROR_LABEL);
  SdMan.reset();
  runner.expectTrue(core.storage.init().ok(), "mounts the fixture card");
  core.settings.frontButtonLayout = Settings::FrontBCLR;
  SdMan.registerDirectory("/", {{"Books", true}, {"Unavailable", true}});
  SdMan.registerDirectory("/Books", makeBooks(128));
  SdMan.registerDirectory("/Empty", {{".hidden.epub", false}, {"unrecognized.bin", false}});

  auto draw = [&] {
    rows.clear();
    backLabel.clear();
    renderer.clearCenteredTextCalls();
    renderer.drawText(0, 0, 0, "");
    state.render(core);
  };
  auto show = [&](const char* directory) {
    state.exit(core);
    state.setDirectory(directory);
    state.enter(core);
    draw();
  };
  auto send = [&](Event event) {
    core.events.push(event);
    return state.update(core);
  };
  auto displayed = [&](const char* text) {
    const auto& calls = renderer.centeredTextCalls();
    return renderer.lastText() == text ||
           std::any_of(calls.begin(), calls.end(), [&](const auto& call) {
             return call.text == text || call.text.find(std::string(text) + " (") == 0;
           });
  };
  auto selected = [&](const char* title) {
    return std::any_of(rows.begin(), rows.end(), [&](const Row& row) { return row.selected && row.name == title; });
  };
  auto tap = [&](int16_t x, int16_t y) { return send(Event::tap({x, y})); };
  auto back = [&] { send(Event::buttonPress(Button::Back)); };
  auto wrapToLast = [&] {
    send(Event::buttonPress(Button::Up));
    draw();
  };

  SdMan.registerDirectory("/Packed", {{"Story.Fb2.ZIP", false}, {"Other.zip", false}, {"Book.TeXt", false}});
  show("/Packed");
  runner.expectTrue(rows.size() == 2 && selected("Book.TeXt") && rows[1].name == "Story.Fb2.ZIP",
                    "list supported books but hide generic ZIP files");
  if (rows.size() == 2) {
    tap(20, rows[1].y);
    runner.expectEqual("/Packed/Story.Fb2.ZIP", openedBook, "open the archive by its original path");
  }

  {
    show("/Empty");
    runner.expectTrue(rows.empty() && displayed(tr(NO_FILES_FOUND)), "shows the empty-folder message");
    runner.expectFalse(displayed(ERROR_LABEL) || displayed(PARTIAL_LABEL), "does not warn about ignored files");
    runner.expectEqual(tr(BACK), backLabel, "shows Back in an empty folder");
  }

  {
    SdMan.setWriteLimit(0);
    show("/Books");
    runner.expectTrue(selected("Book 1.epub") && rows.size() >= 10 && rows[1].name == "Book 2.epub" &&
                          rows[9].name == "Book 10.epub",
                      "shows books in natural order");
    runner.expectFalse(displayed(PARTIAL_LABEL), "ignored entries do not push the list over the RAM limit");
    wrapToLast();
    runner.expectTrue(selected("Book 128.epub"), "the final RAM row is selectable");
  }

  {
    SdMan.reset();
    SdMan.registerDirectory("/", {{"Books", true}, {"Unavailable", true}});
    SdMan.registerDirectory("/Books", makeBooks(129));
    show("/Books");
    runner.expectTrue(selected("Book 1.epub"), "the index includes the last scanned book");
    runner.expectFalse(displayed(PARTIAL_LABEL), "a successful index is not partial");
    wrapToLast();
    runner.expectTrue(selected("Book 129.epub"), "Up wraps to the final naturally sorted row");
    if (!rows.empty()) {
      const int y = rows.back().y;
      openedBook.clear();
      tap(20, y + 30);
      runner.expectTrue(openedBook.empty(), "blank space after the last row does not open a book");
      tap(20, y);
      runner.expectEqual("/Books/Book 129.epub", openedBook, "the final indexed row opens by touch");
    }
  }

  {
    SdMan.reset();
    SdMan.registerDirectory("/", {{"Books", true}, {"Unavailable", true}});
    SdMan.registerDirectory("/Books", makeBooks(129));
    SdMan.setWriteLimit(0);
    show("/Books");
    runner.expectTrue(displayed(PARTIAL_LABEL), "shows a warning when the fallback omits an accepted book");
    runner.expectFalse(displayed(ERROR_LABEL), "the fallback is readable");
    runner.expectTrue(selected("Book 2.epub"), "keeps the first 128 accepted entries and sorts them");
    openedBook.clear();
    tap(20, 59);
    runner.expectTrue(openedBook.empty(), "the warning above the first row does not open a book");
    tap(20, 60);
    runner.expectEqual("/Books/Book 2.epub", openedBook, "the partial list keeps the first row touch target");
    back();
    draw();
    runner.expectTrue(selected("Books") && !displayed(PARTIAL_LABEL), "Back selects the folder and clears the warning");
  }

  {
    testSetLargestFreeBlock(1024);
    show("/Books");
    runner.expectTrue(rows.empty() && displayed(ERROR_LABEL), "shows the error instead of an empty folder");
    runner.expectFalse(displayed(tr(NO_FILES_FOUND)) || displayed(PARTIAL_LABEL), "does not report an incomplete scan");
    runner.expectEqual(tr(BACK), backLabel, "shows Back on a read error");
    testResetLargestFreeBlock();
  }

  {
    show("/Unavailable");
    runner.expectTrue(rows.empty() && displayed(ERROR_LABEL), "displays the directory-open failure");
    tap(20, 760);
    draw();
    runner.expectTrue(selected("Unavailable") && !displayed(ERROR_LABEL), "touch Back restores the parent selection");
    SdMan.registerDirectory("/Unavailable", {{"Recovered.epub", false}});
    send(Event::buttonPress(Button::Center));
    draw();
    runner.expectTrue(selected("Recovered.epub"), "reopening the folder reads its entries again");
    runner.expectFalse(displayed(ERROR_LABEL) || displayed(PARTIAL_LABEL), "successful retry clears the error");
  }

  {
    SdMan.registerFile("/Unavailable", "not a folder");
    show("/Unavailable");
    runner.expectTrue(rows.empty() && displayed(ERROR_LABEL), "rejects a path that no longer names a directory");
  }

  {
    SdMan.registerDirectory("/Interrupted", makeBooks(3));
    SdMan.failDirectoryReadsAfter("/Interrupted", 2);
    show("/Interrupted");
    runner.expectTrue(selected("Book 2.epub") && rows.size() == 2 && displayed(PARTIAL_LABEL),
                      "shows usable entries and a warning after an interrupted scan");

    SdMan.failDirectoryReadsAfter("/Interrupted", 0);
    show("/Interrupted");
    runner.expectTrue(rows.empty() && displayed(ERROR_LABEL) && !displayed(tr(NO_FILES_FOUND)),
                      "reports a read error when iteration fails before any entry");

    SdMan.failDirectoryReadsAfter("/Interrupted", SIZE_MAX);
    SdMan.setOpenFailCount(2);
    show("/Interrupted");
    runner.expectTrue(selected("Book 1.epub") && rows.size() == 3 && !displayed(PARTIAL_LABEL) &&
                          !displayed(ERROR_LABEL),
                      "a complete fallback scan clears the warning after earlier failures");
  }

  SdMan.reset();
  auto large = makeBooks(1001);
  std::string longName;
  for (int i = 0; i < 128; ++i) longName += "ü";
  large.push_back({longName + ".epub", false});
  SdMan.registerDirectory("/Long", large);
  show("/Long");
  wrapToLast();
  runner.expectTrue(selected("Book 1001.epub") && displayed(PARTIAL_LABEL),
                    "a long UTF-8 name does not limit the index to the RAM fallback");

  SdMan.registerDirectory("/Names", {{"", false}, {"Visible.epub", false}});
  show("/Names");
  runner.expectTrue(selected("Visible.epub") && displayed(PARTIAL_LABEL),
                    "an unreadable name does not hide later books or imply a complete list");
  SdMan.registerDirectory("/Names", {{"", true}});
  show("/Names");
  runner.expectTrue(rows.empty() && displayed(ERROR_LABEL), "an unreadable filename is not an empty folder");

  return runner.allPassed() ? 0 : 1;
}

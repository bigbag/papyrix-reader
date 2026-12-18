#include <Page.h>
#include <Theme.h>

#include <memory>
#include <vector>

#include "../../src/content/BookmarkManager.h"
#include "../../src/core/PapyrixSettings.h"
#include "../../src/images/PapyrixLogo.h"
#include "../../src/ui/views/AppLauncherViews.h"
#include "../../src/ui/views/BootSleepViews.h"
#include "../../src/ui/views/Game2048View.h"
#include "../../src/ui/views/GoView.h"
#include "../../src/ui/views/HomeView.h"
#include "../../src/ui/views/LightsOutView.h"
#include "../../src/ui/views/ReaderViews.h"
#include "../../src/ui/views/SokobanView.h"
#include "Scenes.h"

namespace screens {
namespace {

void home(GfxRenderer& r, const Theme& t, bool) {
  ui::HomeView view;
  view.setBook("The Secret Garden", "Frances Hodgson Burnett", "/Books/The Secret Garden.epub");
  view.setBattery(87);
  ui::render(r, t, view);
}

void homeEmpty(GfxRenderer& r, const Theme& t, bool) {
  ui::HomeView view;
  view.setBattery(87);
  ui::render(r, t, view);
}

void files(GfxRenderer& r, const Theme& t, bool) {
  ui::FileListView view;
  view.setPath("/Books");
  view.addFile("Classics", true);
  view.addFile("The Secret Garden.epub", false);
  view.addFile("The Time Machine.epub", false);
  view.addFile("A Room with a View.txt", false);
  view.selected = 1;
  ui::render(r, t, view);
}

void filesEmpty(GfxRenderer& r, const Theme& t, bool) {
  ui::FileListView view;
  view.setPath("/Books/Empty");
  ui::render(r, t, view);
}

void chapters(GfxRenderer& r, const Theme& t, bool) {
  ui::ChapterListView view;
  view.buttons = ui::ButtonBar(tr(BACK), tr(GO), "<<", ">>");
  view.addChapter("Chapter I. There Is No One Left", 1);
  view.addChapter("Chapter II. Mistress Mary Quite Contrary", 12);
  view.addChapter("Chapter III. Across the Moor", 25);
  view.addChapter("Chapter IV. Martha", 38);
  view.addChapter("Chapter V. The Cry in the Corridor", 51);
  view.currentChapter = 2;
  view.selected = 2;
  ui::render(r, t, view);
}

void chaptersEmpty(GfxRenderer& r, const Theme& t, bool) {
  ui::ChapterListView view;
  view.buttons = ui::ButtonBar(tr(BACK), tr(GO), "<<", ">>");
  ui::render(r, t, view);
}

void readerPage(GfxRenderer& r, const Theme& t, bool touch, bool componentStatus) {
  r.clearScreen(t.backgroundColor);
  Page page;
  const int lineHeight = r.getLineHeight(t.readerFontId) + 8;
  int y = 0;
  const auto line = [&](const char* text, EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
    std::vector<TextBlock::WordData> words{{text, 0, style}};
    auto block = std::make_shared<TextBlock>(std::move(words), TextBlock::LEFT_ALIGN);
    page.elements.push_back(std::make_shared<PageLine>(block, 0, y));
    y += lineHeight;
  };
  line("CHAPTER III", EpdFontFamily::BOLD);
  y += lineHeight / 2;
  line("Across the Moor", EpdFontFamily::BOLD);
  y += lineHeight / 2;
  line("The train went on through the");
  line("quiet afternoon. Mary watched");
  line("the fields change beyond the");
  line("window, wondering what her new");
  line("home would be like.");
  y += lineHeight / 2;
  page.elements.push_back(std::make_shared<PageImage>(std::make_shared<ImageBlock>("", 160, 48), 0, y));
  y += 48 + lineHeight / 2;
  line("At last the hills appeared, and");
  line("the wide moor lay before her.");
  line("Somewhere beyond it, a garden");
  line("waited behind a locked door.");
  int top, right, bottom, left;
  r.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  left += 5;
  right += 5;
  bottom += 23;
  page.render(r, t.readerFontId, left, top, t.primaryTextBlack);
  if (componentStatus) {
    ui::ReaderStatusView status;
    status.setPage(42, 240);
    ui::renderStatusBar(r, t, status);
  } else {
    const ui::ReaderStatusBarData status{42, 240, "The Secret Garden", 87, papyrix::Settings::StatusShow};
    ui::readerStatusBar(r, t, left, right, bottom, status);
  }
  if (touch) ui::readerTouchHints(r, t.primaryTextBlack);
}

void reader(GfxRenderer& r, const Theme& t, bool touch) { readerPage(r, t, touch, false); }

void readerStatusComponent(GfxRenderer& r, const Theme& t, bool touch) { readerPage(r, t, touch, true); }

void bookmarks(GfxRenderer& r, const Theme& t, bool) {
  papyrix::Bookmark items[] = {
      {0, 7, 7, "Chapter I. There Is No One Left, p.8"},
      {2, 4, 42, "Chapter III. Across the Moor, p.5"},
      {3, 11, 63, "Chapter IV. Martha, p.12"},
  };
  ui::BookmarkListView view;
  view.buttons = ui::ButtonBar(tr(BACK), tr(GO), tr(ADD), tr(DELETE_BTN));
  view.setItemCount(3);
  view.selected = 1;
  const int visibleCount = (r.getScreenHeight() - 130) / (t.itemHeight + t.itemSpacing);
  ui::render(r, t, view, items, visibleCount);
}

void bookmarksEmpty(GfxRenderer& r, const Theme& t, bool) {
  ui::BookmarkListView view;
  view.buttons = ui::ButtonBar(tr(BACK), tr(GO), tr(ADD), tr(DELETE_BTN));
  const int visibleCount = (r.getScreenHeight() - 130) / (t.itemHeight + t.itemSpacing);
  ui::render(r, t, view, nullptr, visibleCount);
}

void readerMenu(GfxRenderer& r, const Theme& t, bool touch) {
  reader(r, t, touch);
  ui::ReaderMenuView view;
  view.show();
  view.hasTouch = touch;
  view.showBack = !touch;
  view.hasFrontLight = touch;
  view.brightness = 45;
  view.warmth = 30;
  ui::render(r, t, view);
}

void cover(GfxRenderer& r, const Theme& t, bool) {
  ui::CoverPageView view;
  view.setTitle("The Secret Garden");
  view.setAuthor("Frances Hodgson Burnett");
  // The firmware logo is stored in panel orientation.
  constexpr int stride = PapyrixLogoSize / 8;
  std::vector<uint8_t> pixels(PapyrixLogoSize * stride, 0xff);
  for (int y = 0; y < PapyrixLogoSize; ++y) {
    for (int x = 0; x < PapyrixLogoSize; ++x) {
      if ((PapyrixLogo[(PapyrixLogoSize - 1 - x) * stride + y / 8] & (0x80 >> (y & 7))) == 0) {
        pixels[y * stride + x / 8] &= ~(0x80 >> (x & 7));
      }
    }
  }
  view.setCover(pixels.data(), PapyrixLogoSize, PapyrixLogoSize);
  ui::render(r, t, view);
}

void bookStats(GfxRenderer& r, const Theme& t, bool) {
  ui::BookStatsView view;
  view.setBook("The Secret Garden", "Frances Hodgson Burnett");
  view.setStats(true, 18, 7680, 7);
  view.showBookActions = true;
  ui::render(r, t, view);
}

void apps(GfxRenderer& r, const Theme& t, bool) {
  papyrix::MiniApp entries[9]{};
  entries[papyrix::APP_IMAGEVIEWER].name = "Image Viewer";
  entries[papyrix::APP_PRINTER].name = "Printer";
  entries[papyrix::APP_LOCALSEND].name = "LocalSend";
  entries[papyrix::APP_POMODORO].name = "Pomodoro";
  entries[papyrix::APP_CLOCK].name = "Clock";
  entries[papyrix::APP_2048].name = "2048";
  entries[papyrix::APP_GO].name = "Go";
  entries[papyrix::APP_LIGHTS_OUT].name = "Lights Out";
  entries[papyrix::APP_SOKOBAN].name = "Sokoban";
  ui::AppMenuView view;
  view.appCount = 9;
  view.itemCount = view.appCount + ui::AppMenuView::EXTRA_COUNT;
  view.selected = 2;
  ui::render(r, t, view, entries);
}

void boot(GfxRenderer& r, const Theme& t, bool) {
  ui::BootView view;
  view.setStatus("Starting...");
  ui::render(r, t, view);
}

void sleep(GfxRenderer& r, const Theme& t, bool) {
  ui::SleepView view;
  view.setLogo(PapyrixLogo, PapyrixLogoSize, PapyrixLogoSize);
  ui::render(r, t, view);
}

void sleepDark(GfxRenderer& r, const Theme& t, bool) {
  ui::SleepView view;
  view.setLogo(PapyrixLogo, PapyrixLogoSize, PapyrixLogoSize);
  view.setDarkMode(true);
  ui::render(r, t, view);
}

void game2048(GfxRenderer& r, const Theme& t, bool touch) {
  papyrix::game2048::Game game{{1, 2, 3, 0, 2, 4, 1, 0, 3, 5, 2, 1, 4, 6, 3, 2}, 1248};
  ui::renderGame2048(r, t, game, touch);
}

void gameGo(GfxRenderer& r, const Theme& t, bool touch) {
  gogame::Position position;
  position.cells[20] = gogame::Color::Black;
  position.cells[21] = gogame::Color::White;
  position.cells[30] = gogame::Color::Black;
  position.cells[31] = gogame::Color::White;
  position.cells[40] = gogame::Color::Black;
  position.cells[49] = gogame::Color::White;
  position.lastMove = 49;
  position.turns = 6;
  ui::renderGo(r, t, position, 50, touch, false, nullptr);
}

void gameLightsOut(GfxRenderer& r, const Theme& t, bool touch) {
  auto game = papyrix::lightsout::generate(0x12415);
  game.moves = 4;
  ui::renderLightsOut(r, t, game, touch);
}

void gameSokoban(GfxRenderer& r, const Theme& t, bool touch) {
  papyrix::sokoban::Game game;
  papyrix::sokoban::start(game, 1);
  ui::renderSokoban(r, t, game, touch);
}

}  // namespace

const Scene readerScenes[] = {
    {"home", "Home", "Home and library", "HomeView", home},
    {"home-empty", "Home without a book", "Home and library", "HomeView", homeEmpty},
    {"files", "Files", "Home and library", "FileListView", files},
    {"files-empty", "Empty folder", "Home and library", "FileListView", filesEmpty},
    {"chapters", "Chapters", "Reader", "ChapterListView", chapters},
    {"bookmarks", "Bookmarks", "Reader", "BookmarkListView", bookmarks},
    {"bookmarks-empty", "Empty bookmarks", "Reader", "BookmarkListView", bookmarksEmpty},
    {"chapters-empty", "Empty chapters", "Reader", "ChapterListView", chaptersEmpty},
    {"reader", "Book page", "Reader", "Page + readerStatusBar", reader},
    {"reader-status-component", "ReaderStatusView component", "View components", "ReaderStatusView",
     readerStatusComponent},
    {"reader-menu", "Reader menu", "Reader", "ReaderMenuView", readerMenu},
    {"cover", "CoverPageView component", "View components", "CoverPageView", cover},
    {"book-stats", "Book statistics", "Reader", "BookStatsView", bookStats},
    {"apps", "Apps", "Apps and games", "AppMenuView", apps},
    {"boot", "Starting", "Boot and sleep", "BootView", boot},
    {"sleep", "Sleep", "Boot and sleep", "SleepView", sleep},
    {"sleep-dark", "Sleep dark", "Boot and sleep", "SleepView", sleepDark},
    {"game-2048", "2048", "Apps and games", "renderGame2048", game2048},
    {"game-go", "Go", "Apps and games", "renderGo", gameGo},
    {"game-lights-out", "Lights Out", "Apps and games", "renderLightsOut", gameLightsOut},
    {"game-sokoban", "Sokoban", "Apps and games", "renderSokoban", gameSokoban},
};
const std::size_t readerSceneCount = sizeof(readerScenes) / sizeof(readerScenes[0]);

}  // namespace screens

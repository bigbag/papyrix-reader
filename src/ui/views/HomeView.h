#pragma once

#include <GfxRenderer.h>
#include <HomeThumbnail.h>
#include <I18n.h>
#include <Theme.h>
#include <Utf8.h>

#include <cstdint>
#include <cstring>

#include "../Elements.h"

namespace ui {

// ============================================================================
// HomeView - Main home screen with current book and direct action buttons
// ============================================================================

struct CardDimensions {
  int x, y, width, height;

  struct CoverArea {
    int x, y, width, height;
  };

  static constexpr CardDimensions calculate(int screenWidth, int screenHeight) {
    const int w = screenWidth * 7 / 10;  // 70% width for larger cover
    const int h = screenHeight / 2 + 100;
    const int x = (screenWidth - w) / 2;
    constexpr int y = 50;
    return {x, y, w, h};
  }

  constexpr CoverArea getCoverArea() const {
    const int coverWidth = width < home_thumbnail::MAX_WIDTH ? width : home_thumbnail::MAX_WIDTH;
    const int coverHeight = height < home_thumbnail::MAX_HEIGHT ? height : home_thumbnail::MAX_HEIGHT;
    return {x + (width - coverWidth) / 2, y + (height - coverHeight) / 2, coverWidth, coverHeight};
  }
};

static_assert(CardDimensions::calculate(480, 800).getCoverArea().width == 320);
static_assert(CardDimensions::calculate(480, 800).getCoverArea().height == 440);

struct HomeView {
  enum class Hit : uint8_t { None, Read, Browse, Apps, Settings };
  static constexpr int MAX_TITLE_LEN = 256;
  static constexpr int MAX_AUTHOR_LEN = 96;
  static constexpr int MAX_PATH_LEN = 128;
  static constexpr int MAX_EMPTY_HINT_LINES = 2;

  ButtonBar buttons;

  // Current book info
  char bookTitle[MAX_TITLE_LEN] = {0};
  char bookAuthor[MAX_AUTHOR_LEN] = {0};
  char bookPath[MAX_PATH_LEN] = {0};
  bool hasBook = false;
  bool showRecents = true;  // home entry: Books (Recent) when true, Files when false

  // Cover from BMP file rendered by HomeState
  bool hasCoverBmp = false;

  // Font override for title/author (resolved by state, -1 = use theme default)
  int titleFontId = -1;

  // UI state
  int8_t batteryPercent = 100;
  bool batteryCharging = false;
  bool needsRender = true;
  bool batteryNeedsRender = false;

  void setBook(const char* title, const char* author, const char* path) {
    copyUtf8Safe(bookTitle, title, MAX_TITLE_LEN);
    copyUtf8Safe(bookAuthor, author, MAX_AUTHOR_LEN);
    strncpy(bookPath, path, MAX_PATH_LEN - 1);
    bookPath[MAX_PATH_LEN - 1] = '\0';
    hasBook = true;
    needsRender = true;
  }

  // strncpy can split a multi-byte UTF-8 codepoint at the tail (renders as tofu).
  // If the last codepoint is incomplete, drop it.
  static void copyUtf8Safe(char* dst, const char* src, int cap) {
    strncpy(dst, src, cap - 1);
    dst[cap - 1] = '\0';
    int n = static_cast<int>(strlen(dst));
    if (n == 0) return;
    int leadIdx = n - 1;
    while (leadIdx > 0 && (static_cast<unsigned char>(dst[leadIdx]) & 0xC0) == 0x80) {
      --leadIdx;
    }
    const unsigned char lead = static_cast<unsigned char>(dst[leadIdx]);
    int expect;
    if (lead < 0x80)
      expect = 1;
    else if ((lead >> 5) == 0x6)
      expect = 2;
    else if ((lead >> 4) == 0xE)
      expect = 3;
    else if ((lead >> 3) == 0x1E)
      expect = 4;
    else
      expect = 1;
    if (n - leadIdx < expect) {
      dst[leadIdx] = '\0';
    }
  }

  void clearBook() {
    bookTitle[0] = '\0';
    bookAuthor[0] = '\0';
    bookPath[0] = '\0';
    hasBook = false;
    hasCoverBmp = false;
    buttons.labels[0] = "";
    needsRender = true;
  }

  void setBattery(int percent) {
    if (batteryPercent != percent) {
      batteryPercent = static_cast<int8_t>(percent);
      batteryNeedsRender = true;
    }
  }

  void setBatteryCharging(bool charging) {
    if (batteryCharging != charging) {
      batteryCharging = charging;
      batteryNeedsRender = true;
    }
  }

  void clear() {
    clearBook();
    batteryPercent = 100;
    batteryCharging = false;
    batteryNeedsRender = false;
  }

  Hit hitTest(touch::Point point, int16_t screenWidth, int16_t screenHeight, bool frontLrbc = false) const {
    const int action = touch::semanticButtonBarIndex(point, screenWidth, screenHeight, frontLrbc);
    if (action == 0) return hasBook ? Hit::Read : Hit::None;
    if (action == 1) return Hit::Browse;
    if (action == 2) return Hit::Apps;
    if (action == 3) return Hit::Settings;
    const auto cover = CardDimensions::calculate(screenWidth, screenHeight);
    const touch::Rect coverBounds{static_cast<int16_t>(cover.x), static_cast<int16_t>(cover.y),
                                  static_cast<int16_t>(cover.width), static_cast<int16_t>(cover.height)};
    if (hasBook && coverBounds.contains(point)) return Hit::Read;
    return Hit::None;
  }
};

void render(const GfxRenderer& r, const Theme& t, const HomeView& v);

struct BatteryRegion {
  int x, y, width, height;
};
BatteryRegion renderBatteryOnly(const GfxRenderer& r, const Theme& t, const HomeView& v);

struct RecentHit {
  static constexpr int LIST_START_Y = 60;
  enum class Type : uint8_t { None, Entry, Back, Open, Files, Info };
  Type type = Type::None;
  int index = -1;
};

inline RecentHit recentHitTest(touch::Point point, int16_t screenWidth, int16_t screenHeight, int16_t rowHeight,
                               int rowCount, bool frontLrbc = false) {
  const int action = touch::semanticButtonBarIndex(point, screenWidth, screenHeight, frontLrbc);
  if (action >= 0) {
    constexpr RecentHit::Type actions[] = {RecentHit::Type::Back, RecentHit::Type::Open, RecentHit::Type::Files,
                                           RecentHit::Type::Info};
    return {actions[action], -1};
  }
  const int row = touch::rowAt(
      point,
      {0, RecentHit::LIST_START_Y, screenWidth, static_cast<int16_t>(screenHeight - RecentHit::LIST_START_Y - 50)},
      rowHeight, rowCount);
  return row < 0 ? RecentHit{} : RecentHit{RecentHit::Type::Entry, row};
}

// ============================================================================
// FileListView - Paginated file browser
// ============================================================================

struct FileListView {
  static constexpr int MAX_FILES = 64;
  static constexpr int LIST_START_Y = 65;
  static constexpr int NAME_LEN = 48;
  static constexpr int PATH_LEN = 128;
  static constexpr int PAGE_SIZE = 12;

  // File entry structure (packed for memory efficiency)
  struct FileEntry {
    char name[NAME_LEN];
    bool isDirectory;
  };

  ButtonBar buttons;

  // Path and file list
  char currentPath[PATH_LEN] = "/";
  FileEntry files[MAX_FILES];
  uint8_t fileCount = 0;
  uint8_t page = 0;
  uint8_t selected = 0;
  bool needsRender = true;

  void clear() {
    fileCount = 0;
    page = 0;
    selected = 0;
    needsRender = true;
  }

  bool addFile(const char* name, bool isDir) {
    if (fileCount < MAX_FILES) {
      strncpy(files[fileCount].name, name, NAME_LEN - 1);
      files[fileCount].name[NAME_LEN - 1] = '\0';
      files[fileCount].isDirectory = isDir;
      fileCount++;
      return true;
    }
    return false;
  }

  void setPath(const char* path) {
    strncpy(currentPath, path, PATH_LEN - 1);
    currentPath[PATH_LEN - 1] = '\0';
    needsRender = true;
  }

  int getPageCount() const { return (fileCount + PAGE_SIZE - 1) / PAGE_SIZE; }

  int getPageStart() const { return page * PAGE_SIZE; }

  int getPageEnd() const {
    int end = (page + 1) * PAGE_SIZE;
    return end > fileCount ? fileCount : end;
  }

  void moveUp() {
    if (selected > 0) {
      selected--;
      // Update page if needed
      if (selected < getPageStart()) {
        page--;
      }
      needsRender = true;
    }
  }

  void moveDown() {
    if (selected < fileCount - 1) {
      selected++;
      // Update page if needed
      if (selected >= getPageEnd()) {
        page++;
      }
      needsRender = true;
    }
  }

  void pageUp() {
    if (page > 0) {
      page--;
      selected = page * PAGE_SIZE;
      needsRender = true;
    }
  }

  void pageDown() {
    if (page < getPageCount() - 1) {
      page++;
      selected = page * PAGE_SIZE;
      needsRender = true;
    }
  }

  const FileEntry* getSelectedFile() const {
    if (selected < fileCount) {
      return &files[selected];
    }
    return nullptr;
  }
};

void render(const GfxRenderer& r, const Theme& t, const FileListView& v);

struct FileListHit {
  static constexpr int LIST_START_Y = 60;
  enum class Type : uint8_t { None, Entry, Back, Open, Delete };
  Type type = Type::None;
  int index = -1;
};

inline FileListHit fileListHitTest(touch::Point point, int16_t screenWidth, int16_t screenHeight, int16_t rowHeight,
                                   int pageStart, int visibleCount, bool frontLrbc = false) {
  const int action = touch::semanticButtonBarIndex(point, screenWidth, screenHeight, frontLrbc);
  if (action == 0) return {FileListHit::Type::Back, -1};
  if (action == 1) return {FileListHit::Type::Open, -1};
  if (action == 3) return {FileListHit::Type::Delete, -1};
  const int row = touch::rowAt(
      point,
      {0, FileListHit::LIST_START_Y, screenWidth, static_cast<int16_t>(screenHeight - FileListHit::LIST_START_Y - 50)},
      rowHeight, visibleCount);
  return row < 0 ? FileListHit{} : FileListHit{FileListHit::Type::Entry, pageStart + row};
}

// ============================================================================
// ChapterListView - Chapter/TOC selection for readers
// ============================================================================

struct ChapterListView {
  static constexpr int MAX_CHAPTERS = 256;
  static constexpr int TITLE_LEN = 64;

  struct Chapter {
    char title[TITLE_LEN];
    uint16_t pageNum;
    uint8_t depth;  // Nesting level (0 = root)
  };

  ButtonBar buttons;
  Chapter chapters[MAX_CHAPTERS];
  uint16_t chapterCount = 0;
  uint16_t currentChapter = 0;  // The chapter user is currently reading
  uint16_t selected = 0;
  uint16_t scrollOffset = 0;  // First visible item
  bool needsRender = true;

  void clear() {
    chapterCount = 0;
    selected = 0;
    scrollOffset = 0;
    needsRender = true;
  }

  bool addChapter(const char* title, uint16_t pageNum, uint8_t depth = 0) {
    if (chapterCount < MAX_CHAPTERS) {
      utf8SafeCopy(chapters[chapterCount].title, TITLE_LEN, title);
      chapters[chapterCount].pageNum = pageNum;
      chapters[chapterCount].depth = depth;
      chapterCount++;
      return true;
    }
    return false;
  }

  void setCurrentChapter(uint16_t idx) {
    currentChapter = idx;
    selected = idx;
    scrollOffset = idx;  // Start with current chapter at top
    needsRender = true;
  }

  void moveUp() {
    if (chapterCount == 0) return;
    selected = (selected == 0) ? chapterCount - 1 : selected - 1;
    needsRender = true;
  }

  void moveDown() {
    if (chapterCount == 0) return;
    selected = (selected + 1) % chapterCount;
    needsRender = true;
  }

  void movePageUp(int count) {
    if (chapterCount == 0 || count <= 0) return;
    selected = (selected >= count) ? selected - count : 0;
    needsRender = true;
  }

  void movePageDown(int count) {
    if (chapterCount == 0 || count <= 0) return;
    int target = selected + count;
    selected = (target < chapterCount) ? static_cast<uint16_t>(target) : chapterCount - 1;
    needsRender = true;
  }

  // Adjust scroll to keep selected visible (call before rendering)
  void ensureVisible(int visibleCount) {
    if (chapterCount == 0 || visibleCount <= 0) return;
    const int sel = selected;
    const int off = scrollOffset;
    if (sel < off) {
      scrollOffset = static_cast<uint16_t>(sel);
    } else if (sel >= off + visibleCount) {
      scrollOffset = static_cast<uint16_t>(sel - visibleCount + 1);
    }
  }
};

void render(const GfxRenderer& r, const Theme& t, ChapterListView& v);

}  // namespace ui

#include "ImageViewerApp.h"

#include <Arduino.h>
#include <Display.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <RuntimeState.h>
#include <SDCardManager.h>
#include <SdFat.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "../core/Core.h"
#include "../ui/Elements.h"
#include "../ui/ImageFileView.h"
#include "MiniAppInput.h"
#include "ThemeManager.h"

#define TAG "IMG_VIEWER"

extern GfxRenderer renderer;

namespace papyrix {
namespace imageviewer_app {

static constexpr const char* IMAGES_DIR = "/images";
static constexpr const char* PRINTOUTS_DIR = "/printouts";
static constexpr const char* SETTINGS_PATH = "/.papyrix/apps/image-viewer.txt";
static constexpr const char* SETTINGS_BACKUP_PATH = "/.papyrix/apps/image-viewer.txt.bak";
static constexpr const char* SETTINGS_RECORDS[] = {"/.papyrix/apps/image-viewer.0", "/.papyrix/apps/image-viewer.1"};
static constexpr uint32_t SLIDESHOW_INTERVALS[] = {0, 30000, 60000, 300000};
static constexpr const char* SLIDESHOW_LABELS[] = {"Off", "30s", "60s", "5min"};
static constexpr int SLIDESHOW_COUNT = static_cast<int>(std::size(SLIDESHOW_INTERVALS));
static_assert(std::size(SLIDESHOW_INTERVALS) == std::size(SLIDESHOW_LABELS));

static constexpr uint32_t MAX_IMAGE_FILE_SIZE = 10 * 1024 * 1024;  // 10 MB

struct State {
  std::vector<std::string> files;
  int currentIndex = 0;
  int slideshowSetting = 0;
  unsigned long lastAdvanceMs = 0;
  int8_t menuSelected = 0;
  bool saveFailed = false;
  int8_t activeSlot = -1;
  uint32_t generation = 0;
  bool savesBlocked = false;
};
static RuntimeState<State> state;

enum class SettingsRead { Missing, Invalid, IOError, Valid };

static SettingsRead readSettingsFile(Core& core, const char* path, uint8_t* buf, size_t capacity, size_t& length) {
  FsFile file;
  if (!core.storage.openDir("/", file).ok()) return SettingsRead::IOError;
  const char* const components[] = {".papyrix", "apps", strrchr(path, '/') + 1};
  for (const char* name : components) {
    if (!file.isDirectory()) {
      file.close();
      return SettingsRead::IOError;
    }
    FsFile next;
    const bool opened = next.open(&file, name, O_RDONLY);
    const bool readError = file.getError() != 0;
    const bool closed = file.close();
    if (readError || !closed) {
      next.close();
      return SettingsRead::IOError;
    }
    if (!opened) return SettingsRead::Missing;
    file = std::move(next);
  }
  const uint64_t fileSize = file.fileSize();
  if (fileSize > capacity) return file.close() ? SettingsRead::Invalid : SettingsRead::IOError;
  length = fileSize;
  const int read = file.read(buf, length);
  const bool closed = file.close();
  return read < 0 || static_cast<size_t>(read) != length || !closed ? SettingsRead::IOError : SettingsRead::Valid;
}

static uint32_t settingsChecksum(const uint8_t* data, size_t length) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < length; ++i) hash = (hash ^ data[i]) * 16777619u;
  return hash;
}

static uint32_t settingsNumber(const uint8_t* data) {
  return uint32_t(data[0]) | (uint32_t(data[1]) << 8) | (uint32_t(data[2]) << 16) | (uint32_t(data[3]) << 24);
}

static void putSettingsNumber(uint8_t* data, uint32_t value) {
  for (int i = 0; i < 4; ++i) data[i] = static_cast<uint8_t>(value >> (8 * i));
}

static SettingsRead readRecord(Core& core, int slot, uint32_t& generation, int& setting) {
  uint8_t buf[13];
  size_t length = 0;
  const auto result = readSettingsFile(core, SETTINGS_RECORDS[slot], buf, sizeof(buf), length);
  if (result != SettingsRead::Valid) return result;
  if (length != sizeof(buf) || memcmp(buf, "IVS1", 4) != 0 || buf[8] >= SLIDESHOW_COUNT ||
      settingsNumber(buf + 9) != settingsChecksum(buf, 9))
    return SettingsRead::Invalid;
  generation = settingsNumber(buf + 4);
  setting = buf[8];
  return SettingsRead::Valid;
}

static SettingsRead readLegacy(Core& core, const char* path, int& setting) {
  uint8_t buf[64];
  size_t length = 0;
  const auto result = readSettingsFile(core, path, buf, sizeof(buf) - 1, length);
  if (result != SettingsRead::Valid) return result;
  buf[length] = '\0';
  char* line = reinterpret_cast<char*>(buf);
  while (char* nl = strchr(line, '\n')) {
    const auto size = nl - line;
    if ((size == 19 || (size == 20 && line[19] == '\r')) && strncmp(line, "slideshowInterval=", 18) == 0 &&
        line[18] >= '0' && line[18] < '0' + SLIDESHOW_COUNT) {
      setting = line[18] - '0';
      return SettingsRead::Valid;
    }
    line = nl + 1;
  }
  return SettingsRead::Invalid;
}

static bool loadSettings(Core& core) {
  uint32_t generations[2] = {};
  int settings[2] = {};
  const auto first = readRecord(core, 0, generations[0], settings[0]);
  const auto second = readRecord(core, 1, generations[1], settings[1]);
  if (first == SettingsRead::IOError || second == SettingsRead::IOError) return false;
  if (first == SettingsRead::Valid || second == SettingsRead::Valid) {
    const uint32_t difference = generations[1] - generations[0];
    const int slot =
        second == SettingsRead::Valid && (first != SettingsRead::Valid || (difference != 0 && difference < 0x80000000u))
            ? 1
            : 0;
    state->activeSlot = slot;
    state->generation = generations[slot];
    state->slideshowSetting = settings[slot];
    return true;
  }
  int backup = 0, original = 0;
  const auto backupResult = readLegacy(core, SETTINGS_BACKUP_PATH, backup);
  const auto originalResult = readLegacy(core, SETTINGS_PATH, original);
  if (backupResult == SettingsRead::IOError || originalResult == SettingsRead::IOError) return false;
  if (backupResult == SettingsRead::Valid)
    state->slideshowSetting = backup;
  else if (originalResult == SettingsRead::Valid)
    state->slideshowSetting = original;
  return true;
}

static bool saveSettings(Core& core, int setting) {
  if (state->savesBlocked) return false;
  const auto directory = core.storage.exists("/.papyrix/apps");
  if (!directory.ok() || (!directory.value && !core.storage.mkdir("/.papyrix/apps").ok())) return false;
  const int slot = state->activeSlot == 0 ? 1 : 0;
  const uint32_t generation = state->generation + 1;
  uint8_t buf[13] = {'I', 'V', 'S', '1'};
  putSettingsNumber(buf + 4, generation);
  buf[8] = static_cast<uint8_t>(setting);
  putSettingsNumber(buf + 9, settingsChecksum(buf, 9));
  FsFile file;
  if (!core.storage.openUpdate(SETTINGS_RECORDS[slot], file).ok()) {
    state->savesBlocked = true;
    return false;
  }
  if (file.fileSize() > sizeof(buf)) {
    file.close();
    state->savesBlocked = true;
    return false;
  }
  const bool written = file.write(buf, sizeof(buf)) == sizeof(buf);
  const bool synced = written && file.sync();
  const bool closed = file.close();
  if (!synced || !closed) {
    state->savesBlocked = true;
    return false;
  }
  state->activeSlot = slot;
  state->generation = generation;
  return true;
}

static void scanImages() {
  state->files.clear();

  // /printouts holds the printer output tray next to the user images.
  for (const char* scanDir : {IMAGES_DIR, PRINTOUTS_DIR}) {
    FsFile dir = SdMan.open(scanDir);
    if (!dir || !dir.isDirectory()) {
      if (dir) dir.close();
      continue;
    }

    char name[256];
    FsFile entry;
    while ((entry = dir.openNextFile())) {
      if (entry.isDirectory()) {
        entry.close();
        continue;
      }

      entry.getName(name, sizeof(name));

      if (name[0] == '.') {
        entry.close();
        continue;
      }

      if (FsHelpers::isImageFile(name) && entry.fileSize() <= MAX_IMAGE_FILE_SIZE) {
        std::string path = std::string(scanDir) + "/" + name;
        state->files.push_back(path);
      }

      entry.close();
    }
    dir.close();
  }

  std::sort(state->files.begin(), state->files.end());

  LOG_INF(TAG, "Found %zu images", state->files.size());
}

static bool renderImage() {
  const Theme& theme = THEME;
  const int viewportH = renderer.getScreenHeight() - ui::IMAGE_VIEW_BUTTON_BAR_HEIGHT;

  renderer.clearScreen(theme.backgroundColor);

  if (state->files.empty()) {
    ui::ButtonBar buttons("Back", "Menu", "", "");
    ui::drawImageError(renderer, theme, "No images in /images/", buttons);
    return false;
  }

  const std::string& path = state->files[state->currentIndex];

  // Convert non-BMP images to a hidden cache BMP (original file kept)
  if (ui::needsBmpConversion(path)) {
    ui::centeredMessage(renderer, theme, theme.uiFontId, tr(CONVERTING));
  }

  const std::string bmpPath = ui::ensureRenderableBmp(path, renderer.getScreenWidth(), viewportH, TAG);
  if (bmpPath.empty()) {
    renderer.clearScreen(theme.backgroundColor);
    ui::ButtonBar buttons("Back", "Menu", "<", ">");
    ui::drawImageError(renderer, theme, tr(CONVERSION_FAILED), buttons);
    return false;
  }

  ui::ButtonBar buttons("Back", "Menu", "<", ">");
  return ui::renderImageFile(renderer, theme, bmpPath, viewportH, buttons);
}

bool enter(Core& core) {
  if (!state.create()) return false;
  LOG_INF(TAG, "Image Viewer enter");
  state->currentIndex = 0;
  state->lastAdvanceMs = millis();
  state->menuSelected = 0;

  if (!loadSettings(core)) return false;
  scanImages();
  return true;
}

bool update(Core& core) {
  (void)core;

  uint32_t interval = SLIDESHOW_INTERVALS[state->slideshowSetting];
  if (interval == 0 || state->files.empty()) return false;

  unsigned long now = millis();
  if (now - state->lastAdvanceMs >= interval) {
    state->currentIndex = (state->currentIndex + 1) % static_cast<int>(state->files.size());
    state->lastAdvanceMs = now;
    return true;
  }
  return false;
}

static void onButton(Core& core, Button btn) {
  (void)core;

  if (state->files.empty()) return;

  const int count = static_cast<int>(state->files.size());

  switch (btn) {
    case Button::Left:
      state->currentIndex = (state->currentIndex - 1 + count) % count;
      state->lastAdvanceMs = millis();

      break;
    case Button::Right:
      state->currentIndex = (state->currentIndex + 1) % count;
      state->lastAdvanceMs = millis();

      break;
    default:
      break;
  }
}

static void renderMenu(Core& core);

miniapps::Frame render(Core& core, bool menuOpen) {
  if (menuOpen) {
    renderMenu(core);
    return {miniapps::Refresh::Fast, false};
  }
  return {renderImage() ? miniapps::Refresh::None : miniapps::Refresh::Fast, false};
}

void exit(Core& core) {
  (void)core;
  LOG_INF(TAG, "Image Viewer exit");
  state.reset();
}

static void renderMenu(Core& core) {
  (void)core;
  renderer.clearScreen(THEME.backgroundColor);
  char label[32];
  snprintf(label, sizeof(label), "Slideshow: %s", SLIDESHOW_LABELS[state->slideshowSetting]);

  const char* items[] = {label};
  ui::popupMenu(renderer, THEME, "Image Viewer", items, 1, state->menuSelected);
  if (state->saveFailed) {
    renderer.drawCenteredText(THEME.smallFontId, renderer.getScreenHeight() - 80, "Save failed. Check SD card.",
                              THEME.primaryTextBlack);
  }
  const int btnY = renderer.getScreenHeight() - 50;
  renderer.clearArea(0, btnY, renderer.getScreenWidth(), 50, THEME.backgroundColor);
  ui::buttonBar(renderer, THEME, ui::ButtonBar(tr(BACK), tr(CONFIRM), "<", ">"));
}

static void onMenuButton(Core& core, Button btn) {
  switch (btn) {
    case Button::Left:
    case Button::Right: {
      int delta = (btn == Button::Right) ? 1 : -1;
      const int setting = (state->slideshowSetting + delta + SLIDESHOW_COUNT) % SLIDESHOW_COUNT;
      state->saveFailed = !saveSettings(core, setting);
      if (!state->saveFailed) {
        state->slideshowSetting = setting;
        state->lastAdvanceMs = millis();
      }

      break;
    }
    default:
      break;
  }
}

miniapps::Action handleEvent(Core& core, const Event& event, bool menuOpen) {
  return handleAppButtons(core, event, menuOpen, onButton, onMenuButton);
}

}  // namespace imageviewer_app
}  // namespace papyrix

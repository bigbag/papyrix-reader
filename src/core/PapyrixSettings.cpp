#include "PapyrixSettings.h"

#include <HardwareIdentity.h>
#include <Logging.h>
#include <SDCardManager.h>
#include <SdFat.h>
#include <Serialization.h>

#include "../FontManager.h"
#include "../Theme.h"
#include "../config.h"
#include "../hal/SavedFile.h"
#include "../hal/Storage.h"
#include "SettingsSerialization.h"

#define TAG "SETTINGS"

namespace papyrix {

namespace {
const char* settingsReadStatusName(const SettingsReadStatus status) {
  switch (status) {
    case SettingsReadStatus::InvalidMagic:
      return "invalid magic";
    case SettingsReadStatus::UnsupportedVersion:
      return "unsupported version";
    case SettingsReadStatus::Truncated:
      return "truncated data";
    default:
      return "ok";
  }
}

// Do not publish a truncated settings record.
constexpr Settings kSizeProbe{};
constexpr uint32_t kMinSettingsBytes =
    sizeof(uint32_t) +  // kSettingsMagic
    sizeof(uint8_t) +   // kSettingsFileVersion
    sizeof(uint8_t) +   // kSettingsFieldCount
    sizeof(kSizeProbe.sleepScreen) + sizeof(kSizeProbe.textLayout) + sizeof(kSizeProbe.shortPwrBtn) +
    sizeof(kSizeProbe.statusBar) + sizeof(kSizeProbe.orientation) + sizeof(kSizeProbe.fontSize) +
    sizeof(kSizeProbe.pagesPerRefresh) + sizeof(kSizeProbe.sideButtonLayout) + sizeof(kSizeProbe.autoSleepMinutes) +
    sizeof(kSizeProbe.paragraphAlignment) + sizeof(kSizeProbe.hyphenation) + sizeof(kSizeProbe.textAntiAliasing) +
    sizeof(kSizeProbe.showImages) + sizeof(kSizeProbe.startupBehavior) + sizeof(kSizeProbe._reserved) +
    sizeof(kSizeProbe.lineSpacing) + sizeof(kSizeProbe.themeName) + sizeof(kSizeProbe.lastBookPath) +
    sizeof(kSizeProbe.pendingTransition) + sizeof(kSizeProbe.transitionReturnTo) +
    sizeof(kSizeProbe.sunlightFadingFix) + sizeof(kSizeProbe.fileListDir) + sizeof(kSizeProbe.fileListSelectedName) +
    sizeof(kSizeProbe.fileListSelectedIndex) + sizeof(kSizeProbe.frontButtonLayout) +
    sizeof(kSizeProbe.fullBookProcess) + sizeof(kSizeProbe.showRecents) + sizeof(kSizeProbe.recycleBinEnabled) +
    sizeof(kSizeProbe.touchPageTurns) + sizeof(kSizeProbe.pendingBookPath) + sizeof(kSizeProbe.frontLightTimeout) +
    sizeof(kSizeProbe.smoothFrontLight) + sizeof(kSizeProbe.sleepImage) + sizeof(kSizeProbe.holdChapterSwitch);
}  // namespace

Result<void> Settings::save(hal::Storage& storage) const {
  if (!storage.isMounted()) return ErrVoid(Error::SdCardNotFound);
  return saveToFile() ? Ok() : ErrVoid(Error::IOError);
}

static Result<void> loadSettings(Settings& settings) {
  FsFile inputFile;
  const hal::SavedFile saved(PAPYRIX_SETTINGS_FILE);
  settings.saveBlocked = !saved.missing();
  if (!saved.openRead(inputFile)) return ErrVoid(settings.saveBlocked ? Error::IOError : Error::FileNotFound);

  Settings decoded;
  const SettingsReadStatus status = readSettingsFile(inputFile, settings, decoded);
  const bool readError = inputFile.getError() != 0;
  if (!inputFile.close() || readError) return ErrVoid(Error::IOError);
  settings.saveBlocked = false;

  if (status == SettingsReadStatus::Ok) {
    settings = decoded;
    settings.saveBlocked = false;
    LOG_INF(TAG, "Settings loaded from file");
    return Ok();
  }

  LOG_ERR(TAG, "Failed to load settings: %s", settingsReadStatusName(status));
  if (status == SettingsReadStatus::UnsupportedVersion || status == SettingsReadStatus::InvalidMagic) {
    return ErrVoid(Error::UnsupportedVersion);
  }
  return ErrVoid(Error::IOError);
}

Result<void> Settings::load(hal::Storage& storage) {
  if (!storage.isMounted()) return ErrVoid(Error::SdCardNotFound);
  return loadSettings(*this);
}

int Settings::getReaderFontId(const Theme& theme) const {
  switch (fontSize) {
    case FontXSmall:
      return FONT_MANAGER.getReaderFontId(theme.readerFontFamilyXSmall, theme.readerFontIdXSmall);
    case FontMedium:
      return FONT_MANAGER.getReaderFontId(theme.readerFontFamilyMedium, theme.readerFontIdMedium);
    case FontLarge:
      return FONT_MANAGER.getReaderFontId(theme.readerFontFamilyLarge, theme.readerFontIdLarge);
    default:  // FontSmall
      return FONT_MANAGER.getReaderFontId(theme.readerFontFamilySmall, theme.readerFontId);
  }
}

bool Settings::hasExternalReaderFont(const Theme& theme) const {
  const char* family = nullptr;
  switch (fontSize) {
    case FontXSmall:
      family = theme.readerFontFamilyXSmall;
      break;
    case FontMedium:
      family = theme.readerFontFamilyMedium;
      break;
    case FontLarge:
      family = theme.readerFontFamilyLarge;
      break;
    default:
      family = theme.readerFontFamilySmall;
      break;
  }
  return family && *family;
}

RenderConfig Settings::getRenderConfig(const Theme& theme, uint16_t viewportWidth, uint16_t viewportHeight) const {
  const int fontId = getReaderFontId(theme);
  return RenderConfig(fontId, getLineCompression(), getIndentLevel(), getSpacingLevel(), paragraphAlignment,
                      static_cast<bool>(hyphenation), static_cast<bool>(showImages), viewportWidth, viewportHeight, 0,
                      FONT_MANAGER.activeReaderFontFingerprint());
}

// Legacy methods that use SdMan directly (for early init before Core)
bool Settings::saveToFile() const {
  if (saveBlocked) return false;
  SdMan.mkdir(PAPYRIX_DIR);
  SdMan.mkdir(PAPYRIX_CACHE_DIR);
  SdMan.mkdir(board::HardwareIdentity::instance().cacheDir());

  return hal::SavedFile(PAPYRIX_SETTINGS_FILE).save([this](FsFile& file) {
    return writeSettingsFile(file, *this) && file.position() >= kMinSettingsBytes;
  });
}

bool Settings::loadFromFile() { return loadSettings(*this).ok(); }

}  // namespace papyrix

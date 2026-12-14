#include <cstring>

#include "Scenes.h"
#include "ui/views/CalibreViews.h"
#include "ui/views/NetworkViews.h"
#include "ui/views/SettingsViews.h"
#include "ui/views/UtilityViews.h"

namespace screens {
namespace {

void settings(GfxRenderer& r, const Theme& t, bool) {
  ui::SettingsMenuView v;
  ui::render(r, t, v);
}

void cleanup(GfxRenderer& r, const Theme& t, bool) {
  ui::CleanupMenuView v;
  ui::render(r, t, v);
}

void systemInfo(GfxRenderer& r, const Theme& t, bool touch) {
  ui::SystemInfoView v;
  using Field = ui::SystemInfoView::Field;
  v.setField(Field::Version, "Version", "Sample");
  v.setField(Field::Uptime, "Uptime", "2h 15m");
  v.setField(Field::Battery, "Battery", "84%");
  v.setField(Field::Chip, "Chip", touch ? "ESP32-S3" : "ESP32-C3");
  v.setField(Field::Cpu, "CPU", touch ? "240 MHz" : "160 MHz");
  v.setField(Field::FreeMemory, "Free memory", "180 KB");
  v.setField(Field::InternalDisk, "Internal storage", "6 MB free");
  v.setField(Field::SdCard, "SD card", "12 GB free");
  ui::render(r, t, v);
}

void readerSettings(GfxRenderer& r, const Theme& t, bool touch) {
  ui::ReaderSettingsView::initDefs();
  ui::ReaderSettingsView v;
  v.visibleCount = touch ? v.SETTING_COUNT : v.SETTING_COUNT - 1;
  v.values[0] = 2;
  v.values[1] = 1;
  v.values[2] = 1;
  v.values[4] = 1;
  v.values[5] = 1;
  v.values[6] = 1;
  v.values[7] = 1;
  v.values[9] = 1;
  ui::render(r, t, v);
}

void screenSettings(GfxRenderer& r, const Theme& t, bool touch) {
  ui::ScreenSettingsView::initDefs();
  ui::ScreenSettingsView v;
  v.frontLightAvailable = touch;
  v.values[1] = 45;
  v.values[2] = 30;
  v.themeCount = 1;
  std::strcpy(v.themeNames[0], "light");
  v.values[6] = 1;
  v.values[7] = 1;
  v.values[9] = papyrix::Settings::SleepCustom;
  v.sleepImage = "mountains.bmp";
  ui::render(r, t, v);
}

void sleepImages(GfxRenderer& r, const Theme& t, bool) {
  ui::SleepImageView v;
  v.page.count = 4;
  v.page.total = 4;
  std::strcpy(v.page.names[1], "mountains.bmp");
  std::strcpy(v.page.names[2], "forest.bmp");
  std::strcpy(v.page.names[3], "library.bmp");
  v.savedName = "mountains.bmp";
  v.selected = 1;
  ui::render(r, t, v);
}

void deviceSettings(GfxRenderer& r, const Theme& t, bool) {
  ui::DeviceSettingsView::initDefs();
  ui::DeviceSettingsView v;
  v.values[2] = 1;
  v.values[3] = 1;
  v.values[4] = 1;
  v.values[5] = 2;
  v.values[6] = 1;
  ui::render(r, t, v);
}

void settingsConfirm(GfxRenderer& r, const Theme& t, bool) {
  ui::ConfirmDialogView v;
  v.setup(tr(FACTORY_RESET_Q), tr(FACTORY_RESET_MSG1), tr(FACTORY_RESET_MSG2));
  ui::render(r, t, v);
}

void firmwareUpdate(GfxRenderer& r, const Theme& t, bool) {
  ui::FirmwareUpdateView v;
  v.state = ui::FirmwareUpdateView::State::Flashing;
  std::strcpy(v.statusLine, tr(FLASHING_UPDATE));
  v.progressPercent = 62;
  ui::render(r, t, v);
}

void message(GfxRenderer& r, const Theme& t, bool) {
  ui::MessageView v;
  v.setMessage(tr(SCANNING));
  ui::render(r, t, v);
}

void confirm(GfxRenderer& r, const Theme& t, bool) {
  ui::ConfirmView v;
  v.setTitle(tr(FORGET_NETWORK));
  v.setMessage("Home WiFi");
  v.selectNo();
  ui::render(r, t, v);
}

template <bool visible>
void keyboard(GfxRenderer& r, const Theme& t, bool) {
  ui::KeyboardView v;
  v.setTitle(tr(ENTER_PASSWORD));
  v.setPassword(true);
  v.showPassword = visible;
  for (const char c : "booklover")
    if (c) v.appendChar(c);
  ui::render(r, t, v);
}

void networkMode(GfxRenderer& r, const Theme& t, bool) {
  ui::NetworkModeView v;
  v.showSaved = true;
  v.itemCount = 4;
  ui::render(r, t, v);
}

void phoneSetup(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiSetupView v;
  strcpy(v.password, "123456abcdef");
  ui::render(r, t, v);
}

void phoneJoined(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiSetupView v;
  v.joined = true;
  ui::render(r, t, v);
}

void phoneStopFailed(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiSetupView v;
  v.stopFailed = true;
  ui::render(r, t, v);
}

void wifiMenu(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiMenuView v;
  v.title = tr(SAVED_NETWORKS);
  v.items[0] = "Home WiFi";
  v.items[1] = "Library";
  v.items[2] = tr(ADD);
  v.count = 3;
  v.buttons = ui::ButtonBar{tr(BACK), tr(OPEN), "<", ">"};
  ui::render(r, t, v);
}

void wifi(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiListView v;
  v.addNetwork("Home WiFi", 85, true);
  v.addNetwork("Library", 63, true);
  v.addNetwork("Guest", 40, false);
  ui::render(r, t, v);
}

template <bool phone>
void wifiScanning(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiListView v;
  v.phoneSetup = phone;
  v.setScanning(true, tr(SCANNING));
  ui::render(r, t, v);
}

void wifiEmpty(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiListView v;
  ui::render(r, t, v);
}

void wifiConnecting(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiConnectingView v;
  v.setSsid("Home WiFi");
  v.setConnecting();
  ui::render(r, t, v);
}

void wifiFailed(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiConnectingView v;
  v.setSsid("Home WiFi");
  v.setFailed(tr(CONNECTION_FAILED));
  ui::render(r, t, v);
}

void wifiConnected(GfxRenderer& r, const Theme& t, bool) {
  ui::WifiConnectingView v;
  v.setSsid("Home WiFi");
  v.setConnected("192.168.1.42");
  ui::render(r, t, v);
}

void webServer(GfxRenderer& r, const Theme& t, bool) {
  ui::WebServerView v;
  v.setServerInfo("Home WiFi", "192.168.1.42", false);
  ui::render(r, t, v);
}

void calibre(GfxRenderer& r, const Theme& t, bool) {
  ui::CalibreView v;
  v.setReceiving("The Time Machine.epub", 384 * 1024, 1024 * 1024);
  ui::render(r, t, v);
}

}  // namespace

const Scene settingsScenes[] = {
    {"settings", "Settings", "Settings", "SettingsMenuView", settings},
    {"settings-cleanup", "Cleanup", "Settings", "CleanupMenuView", cleanup},
    {"settings-system-info", "System information", "Settings", "SystemInfoView", systemInfo},
    {"settings-reader", "Reader settings", "Settings", "ReaderSettingsView", readerSettings},
    {"settings-screen", "Screen settings", "Settings", "ScreenSettingsView", screenSettings},
    {"settings-sleep-images", "Sleep images", "Settings", "SleepImageView", sleepImages},
    {"settings-device", "Device settings", "Settings", "DeviceSettingsView", deviceSettings},
    {"settings-confirm", "Settings confirmation", "Settings", "ConfirmDialogView", settingsConfirm},
    {"settings-firmware-progress", "Firmware update progress", "Settings", "FirmwareUpdateView", firmwareUpdate},
    {"message", "Message", "Utilities", "MessageView", message},
    {"confirm", "Confirmation", "Utilities", "ConfirmView", confirm},
    {"keyboard", "Keyboard", "Utilities", "KeyboardView", keyboard<false>},
    {"keyboard-visible", "Visible password", "Utilities", "KeyboardView", keyboard<true>},
    {"network-mode", "Network mode", "Network", "NetworkModeView", networkMode},
    {"wifi-phone-scanning", "Phone setup scan", "Network", "WifiListView", wifiScanning<true>},
    {"wifi-phone", "Phone setup", "Network", "WifiSetupView", phoneSetup},
    {"wifi-phone-joined", "Phone connected", "Network", "WifiSetupView", phoneJoined},
    {"wifi-phone-stop-failed", "Hotspot shutdown failed", "Network", "WifiSetupView", phoneStopFailed},
    {"wifi-saved", "Saved networks", "Network", "WifiMenuView", wifiMenu},
    {"wifi", "WiFi networks", "Network", "WifiListView", wifi},
    {"wifi-scanning", "Scanning for networks", "Network", "WifiListView", wifiScanning<false>},
    {"wifi-empty", "No networks found", "Network", "WifiListView", wifiEmpty},
    {"wifi-connecting", "Connecting to WiFi", "Network", "WifiConnectingView", wifiConnecting},
    {"wifi-failed", "WiFi connection failed", "Network", "WifiConnectingView", wifiFailed},
    {"wifi-connected", "WiFi connected", "Network", "WifiConnectingView", wifiConnected},
    {"web-server", "Web server", "Network", "WebServerView", webServer},
    {"calibre-transfer", "Calibre transfer", "Network", "CalibreView", calibre},
};
const std::size_t settingsSceneCount = sizeof(settingsScenes) / sizeof(settingsScenes[0]);

}  // namespace screens

#include <Arduino.h>
#include <GfxRenderer.h>
#include <SDCardManager.h>
#include <WiFi.h>
#include <builtinFonts/reader_2b.h>
#include <builtinFonts/reader_bold_2b.h>
#include <builtinFonts/ui_12.h>
#include <builtinFonts/ui_bold_12.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "../settings/MurphyM4SettingsFixture.h"
#include "network/PapyrixWebServer.h"
#include "network/WifiCredentialStore.h"
#include "network/WifiSetupPortal.h"
#include "states/NetworkState.h"
#include "test_utils.h"
#include "PasswordVisibility.h"

namespace {
int serverStarts = 0;
bool sleepDuringTransfer = false;
bool cancelledDuringTransfer = false;
bool portalRunning = false;
int portalNetworks = 0;
bool failPortal = false;
bool submitted = false;
const char* submittedSsid = "First";
const char* submittedPassword = "replacement";
}

namespace papyrix {
WifiSetupPortal::~WifiSetupPortal() { portalRunning = false; }
bool WifiSetupPortal::begin(const ui::WifiListView& list) {
  portalNetworks = list.networkCount;
  if (failPortal) return false;
  portalRunning = true;
  return true;
}
bool WifiSetupPortal::joined() const { return true; }
bool WifiSetupPortal::poll(char* ssid, char* password) {
  if (!submitted) return false;
  submitted = false;
  strcpy(ssid, submittedSsid);
  strcpy(password, submittedPassword);
  return true;
}
PapyrixWebServer::PapyrixWebServer() = default;
PapyrixWebServer::~PapyrixWebServer() = default;
void PapyrixWebServer::begin() {
  ++serverStarts;
  running_ = true;
}
void PapyrixWebServer::stop() { running_ = false; }
bool hal::Input::pollForSleep(uint16_t) { return sleepDuringTransfer; }
void PapyrixWebServer::handleClient(const std::function<bool()>& shouldAbort) {
  delay(20);
  cancelledDuringTransfer = shouldAbort();
}
}  // namespace papyrix

int main(int argc, char** argv) {
  TestUtils::TestRunner runner("Network connection cancellation and handoff");
  testPasswordVisibility(runner);
  auto& core = papyrix::core;
  auto& store = papyrix::WIFI_STORE;
  auto prepare = [&](papyrix::SyncMode purpose) {
    core.wifi.shutdown();
    WiFi.reset();
    SdMan.reset();
    store.clearAll();
    if (!store.addCredential("Second", "second-password") || !store.addCredential("First", "first-password"))
      throw std::runtime_error("cannot prepare saved networks");
    core.pendingSync = purpose;
    core.pendingAppId = -1;
    testSetManualMillis(0);
    serverStarts = 0;
    sleepDuringTransfer = false;
    cancelledDuringTransfer = false;
    failPortal = false;
    submitted = false;
    submittedSsid = "First";
    submittedPassword = "replacement";
  };
  GfxRenderer renderer(core.display);
  renderer.begin();
  EpdFont regular(&ui_12), bold(&ui_bold_12);
  EpdFont readerRegular(&reader_2b), readerBold(&reader_bold_2b);
  renderer.insertFont(UI_FONT_ID, EpdFontFamily(&regular, &bold));
  renderer.insertFont(READER_FONT_ID, EpdFontFamily(&readerRegular, &readerBold));
  const std::filesystem::path renderDir = argc == 3 && std::string(argv[1]) == "--render-dir" ? argv[2] : "";
  auto capture = [&](papyrix::NetworkState& state, const char* name) {
    state.render(core);
    if (renderDir.empty()) return;
    std::filesystem::create_directories(renderDir);
    std::ofstream file(renderDir / name);
    file << "P1\n" << renderer.getScreenWidth() << ' ' << renderer.getScreenHeight() << '\n';
    for (int y = 0; y < renderer.getScreenHeight(); ++y) {
      for (int x = 0; x < renderer.getScreenWidth(); ++x) {
        papyrix::board::PanelPoint point{};
        if (!papyrix::board::panelFromLogical(
                static_cast<papyrix::board::DisplayOrientation>(renderer.getOrientation()), 800, 480, x, y, point))
          throw std::runtime_error("invalid display coordinates");
        file << ((core.display.getFrameBuffer()[point.y * 100 + point.x / 8] & (0x80 >> (point.x % 8))) ? 0 : 1) << ' ';
      }
      file << '\n';
    }
    if (!file.good()) throw std::runtime_error("cannot save test image");
  };
  auto push = [&](const papyrix::Event& event) {
    if (!core.events.push(event)) throw std::runtime_error("input queue full");
  };
  auto pushTap = [&](ui::touch::Rect bounds) {
    push(papyrix::Event::tap({int16_t(bounds.x + bounds.width / 2), int16_t(bounds.y + bounds.height / 2)}));
  };
  auto press = [&](papyrix::NetworkState& state, papyrix::Button button) {
    push(papyrix::Event::buttonPress(button));
    return state.update(core);
  };
  using papyrix::Button;
  using papyrix::StateId;
  using papyrix::SyncMode;
  auto pushBack = [&](bool touch) {
    if (touch)
      pushTap(ui::buttonBarButtonBounds(renderer, core.settings.frontButtonLayout == papyrix::Settings::FrontLRBC ? 2 : 0));
    else
      push(papyrix::Event::buttonPress(Button::Back));
  };

  for (int action = 0; action < 3; ++action) {
    prepare(SyncMode::FileTransfer);
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    if (action == 2)
      sleepDuringTransfer = true;
    else
      pushBack(action == 1);
    const auto next = state.update(core).next;
    runner.expectTrue(cancelledDuringTransfer && next == (action == 2 ? StateId::Sleep : StateId::AppLauncher),
                      "Back, touchscreen Stop and Power interrupt a synchronous transfer");
    state.exit(core);
    runner.expectTrue(WiFi.getMode() == WIFI_OFF && core.events.empty(), "transfer exit releases WiFi and input");
  }

  auto openPhoneSetup = [&](papyrix::NetworkState& state) {
    state.enter(core);
    if (core.pendingSync == SyncMode::LocalsendSetup && store.getCount()) press(state, Button::Back);
    if (core.pendingSync == SyncMode::WifiSetup) press(state, Button::Down);
    if (store.getCount()) press(state, Button::Down);
    press(state, Button::Center);
    state.update(core);
  };
  auto fillStore = [&]() {
    for (int i = store.getCount(); i < papyrix::WifiCredentialStore::MAX_NETWORKS; ++i) {
      if (!store.addCredential(std::to_string(i).c_str(), "password")) throw std::runtime_error("cannot fill Recent");
    }
  };

  auto exhaustRefusals = [&](papyrix::NetworkState& state) {
    for (int attempt = 1; attempt <= 3; ++attempt) {
      delay(499);
      state.update(core);
      runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_STA, "phone setup waits during scan backoff");
      delay(1);
      state.update(core);
    }
  };

  for (int refusals = 1; refusals <= 3; ++refusals) {
    prepare(SyncMode::NtpSync);
    testSetManualMillis(UINT32_MAX - 599);
    WiFi.scanCount = WIFI_SCAN_FAILED;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    for (int attempt = 1; attempt <= refusals; ++attempt) {
      delay(499);
      state.update(core);
      runner.expectEq(attempt, WiFi.asyncScans, "no early retry across millis rollover");
      if (attempt == refusals) WiFi.scanCount = 1;
      delay(1);
      state.update(core);
      runner.expectEq(attempt + 1, WiFi.asyncScans, "retry starts at 500 ms");
    }
    if (refusals == 3) capture(state, "recovered-scan.pbm");
    press(state, Button::Center);
    runner.expectTrue(WiFi.attemptedSsids == std::vector<std::string>{"fixture"},
                      "the recovered network can be selected");
    state.exit(core);
  }
  {
    prepare(SyncMode::NtpSync);
    WiFi.scanCount = WIFI_SCAN_FAILED;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    for (int attempt = 0; attempt < 5; ++attempt) {
      delay(500);
      state.update(core);
    }
    runner.expectTrue(WiFi.asyncScans == 4 && WiFi.synchronousScans == 0, "a refusal stops after three retries");
    press(state, Button::Right);
    WiFi.scanCount = 1;
    delay(500);
    state.update(core);
    press(state, Button::Center);
    runner.expectTrue(WiFi.asyncScans == 6 && !WiFi.attemptedSsids.empty(), "manual scan has a new retry budget");
    state.exit(core);
  }
  for (const bool phone : {false, true}) {
    for (const uint32_t duration : {4999u, 5000u, 60001u}) {
      prepare(phone ? SyncMode::FileTransfer : SyncMode::NtpSync);
      WiFi.scanCount = WIFI_SCAN_RUNNING;
      papyrix::NetworkState state(renderer);
      if (phone) openPhoneSetup(state);
      else state.enter(core);
      delay(duration);
      WiFi.scanCount = WIFI_SCAN_FAILED;
      state.update(core);
      const bool retry = duration < 5000;
      runner.expectTrue(portalRunning == (phone && !retry), "only a terminal phone scan opens the portal");
      WiFi.scanCount = 1;
      delay(500);
      state.update(core);
      runner.expectTrue(WiFi.asyncScans == (retry ? 2 : 1) && !WiFi.synchronousScans,
                        "only a quick asynchronous refusal is retried");
      if (phone) runner.expectTrue(portalRunning && portalNetworks == int(retry), "portal uses the final scan list");
      state.exit(core);
    }
  }
  for (const bool touch : {false, true}) {
    prepare(SyncMode::FileTransfer);
    WiFi.scanCount = WIFI_SCAN_FAILED;
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    delay(500);
    pushBack(touch);
    state.update(core);
    delay(1000);
    state.update(core);
    runner.expectTrue(WiFi.asyncScans == 1 && !WiFi.apStarts && WiFi.getMode() == WIFI_OFF,
                      "Back cancels a due retry before it can start a scan or hotspot");
    state.exit(core);
  }
  {
    prepare(SyncMode::NtpSync);
    WiFi.syncFailureDelay = 1;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    delay(5000);
    state.update(core);
    WiFi.scanCount = 1;
    delay(500);
    state.update(core);
    runner.expectTrue(WiFi.asyncScans == 2 && WiFi.synchronousScans == 1,
                      "a fast fallback refusal has its own timer after a slow empty scan");
    state.exit(core);
  }
  {
    prepare(SyncMode::NtpSync);
    papyrix::NetworkState state(renderer);
    state.enter(core);
    state.update(core);
    for (int attempt = 0; attempt < 3; ++attempt) {
      delay(500);
      state.update(core);
    }
    runner.expectTrue(WiFi.asyncScans == 3 && WiFi.synchronousScans == 3,
                      "genuinely empty lists keep two retries with synchronous fallback");
    WiFi.syncFailureDelay = 60001;
    press(state, Button::Right);
    state.update(core);
    delay(500);
    state.update(core);
    runner.expectTrue(WiFi.asyncScans == 4 && WiFi.synchronousScans == 4, "a fallback timeout is not an empty list");
    state.exit(core);
  }

  {
    prepare(SyncMode::FileTransfer);
    store.clearAll();
    WiFi.scanCount = WIFI_SCAN_RUNNING;
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    press(state, Button::Back);
    WiFi.scanCount = 1;
    state.update(core);
    runner.expectTrue(WiFi.getMode() == WIFI_OFF && !portalRunning && WiFi.attemptedSsids.empty(),
                      "a late scan result cannot reopen cancelled phone setup");
    press(state, Button::Center);
    state.update(core);
    runner.expectTrue(portalRunning, "phone setup is the first transfer option without saved networks");
    state.exit(core);
    runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_OFF, "leaving the active portal releases the radio");
  }
  {
    prepare(SyncMode::WifiSetup);
    store.clearAll();
    WiFi.scanCount = WIFI_SCAN_FAILED;
    WiFi.failAP = true;
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    exhaustRefusals(state);
    runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_OFF, "failed phone hotspot leaves the radio off");
    WiFi.failAP = false;
    failPortal = true;
    press(state, Button::Center);
    exhaustRefusals(state);
    state.update(core);
    runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_OFF, "portal startup failure stops the hotspot");
    failPortal = false;
    press(state, Button::Center);
    exhaustRefusals(state);
    state.update(core);
    runner.expectTrue(portalRunning, "manual phone entry remains available when scanning fails");
    submitted = true;
    state.update(core);
    runner.expectTrue(serverStarts == 1 && store.getCount() == 1 && store.loadFromFile() &&
                          store.hasSavedCredential("First") && WiFi.getMode() == WIFI_STA,
                      "first phone setup persists a manual network and opens the admin server without Done");
    state.exit(core);
  }
  for (const bool save : {false, true}) {
    prepare(SyncMode::FileTransfer);
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    submittedSsid = "New protected";
    submittedPassword = "new-password";
    submitted = true;
    state.update(core);
    runner.expectTrue(core.wifi.isConnected() && !serverStarts && !store.hasSavedCredential(submittedSsid),
                      "new protected phone connection asks before saving or starting the server");
    if (!save) press(state, Button::Right);
    if (save) {
      SdMan.setSyncResult(false);
      press(state, Button::Center);
      runner.expectTrue(!serverStarts && !store.hasSavedCredential(submittedSsid),
                        "save failure keeps the prompt open without saving credentials");
      SdMan.setSyncResult(true);
    }
    press(state, Button::Center);
    runner.expectTrue(serverStarts == 1 && store.loadFromFile() &&
                          store.hasSavedCredential(submittedSsid) == save,
                      save ? "Yes saves and opens file transfer" : "No opens file transfer without saving");
    state.exit(core);
  }
  for (const char* previous : {"second-password", ""}) {
    for (const auto answer : {Button::Center, Button::Right, Button::Back}) {
      prepare(SyncMode::FileTransfer);
      if (!store.updateCredential("Second", "Second", previous)) return 1;
      papyrix::NetworkState state(renderer);
      openPhoneSetup(state);
      submittedSsid = "Second";
      submitted = true;
      state.update(core);
      runner.expectTrue(core.wifi.isConnected() && !serverStarts && store.loadFromFile() &&
                            std::string(store.findCredential("Second")->password) == previous &&
                            std::string(store.getCredentials()[0].ssid) == "First",
                        "a replacement waits for consent before changing the saved password or priority");
      press(state, answer);
      if (answer == Button::Right) press(state, Button::Center);
      const bool save = answer == Button::Center;
      runner.expectTrue(serverStarts == 1 && store.loadFromFile() &&
                            std::string(store.findCredential("Second")->password) == (save ? submittedPassword : previous) &&
                            std::string(store.getCredentials()[0].ssid) == (save ? "Second" : "First"),
                        "only Yes saves and promotes the replacement, and all answers start file transfer");
      state.exit(core);
    }
  }
  {
    prepare(SyncMode::FileTransfer);
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    submittedPassword = "first-password";
    submitted = true;
    SdMan.setSyncResult(false);
    state.update(core);
    runner.expectTrue(serverStarts == 1 && core.wifi.isConnected(),
                      "an unchanged phone password starts file transfer without a prompt or a rewrite");
    state.exit(core);
  }
  {
    prepare(SyncMode::WifiSetup);
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    submittedSsid = "Second";
    submittedPassword = "second-password";
    submitted = true;
    SdMan.setSyncResult(false);
    state.update(core);
    runner.expectTrue(serverStarts == 1 && core.wifi.isConnected() && store.loadFromFile() &&
                          std::string(store.getCredentials()[0].ssid) == "First",
                      "failure to promote an unchanged Settings network does not stop WiFi");
    state.exit(core);
  }
  for (const bool touch : {false, true}) {
    prepare(SyncMode::FileTransfer);
    store.clearAll();
    WiFi.scanCount = WIFI_SCAN_RUNNING;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    WiFi.scanCount = 1;
    pushBack(touch);
    state.update(core);
    runner.expectTrue(WiFi.getMode() == WIFI_OFF && !portalRunning && WiFi.apStarts == 0,
                      "cancellation at scan completion does not start the phone hotspot");
    state.exit(core);
  }
  for (const bool touch : {false, true}) {
    prepare(SyncMode::FileTransfer);
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    submitted = true;
    pushBack(touch);
    state.update(core);
    runner.expectTrue(WiFi.getMode() == WIFI_OFF && WiFi.attemptedSsids.empty() && !serverStarts,
                      "cancellation at phone submission does not start a station connection");
    state.exit(core);
  }
  for (const bool afterSubmission : {false, true}) {
    prepare(SyncMode::FileTransfer);
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    runner.expectEq(0, WiFi.synchronousScans, "phone setup does not synchronously rescan an empty result");
    WiFi.failMode = true;
    if (afterSubmission) {
      submitted = true;
      state.update(core);
    }
    press(state, Button::Back);
    capture(state, "stop-failed.pbm");
    runner.expectTrue(core.wifi.isAPMode() && WiFi.getMode() == WIFI_AP && !portalRunning &&
                          WiFi.attemptedSsids.empty() && !serverStarts,
                      "failed shutdown reports the active radio without offering a dead portal");
    WiFi.failMode = false;
    press(state, afterSubmission ? Button::Center : Button::Back);
    runner.expectTrue(!core.wifi.isAPMode() && WiFi.getMode() == WIFI_OFF && !portalRunning,
                      "Back and Retry stop the hotspot without restarting setup");
    state.exit(core);
  }
  for (const bool stillBlocked : {false, true}) {
    prepare(SyncMode::FileTransfer);
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    WiFi.failMode = true;
    submitted = true;
    state.update(core);
    WiFi.failMode = stillBlocked;
    WiFi.scanCount = WIFI_SCAN_RUNNING;
    press(state, Button::Center);
    if (stillBlocked) {
      runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_AP, "failed Retry keeps the shutdown error");
      WiFi.failMode = false;
      press(state, Button::Center);
      runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_OFF, "shutdown Retry only stops the radio");
    } else {
      runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_STA, "Retry stops the old hotspot before scanning");
      WiFi.scanCount = 1;
      state.update(core);
      runner.expectTrue(portalRunning && WiFi.getMode() == WIFI_AP, "the new hotspot waits for the scan to finish");
    }
    state.exit(core);
  }
  {
    prepare(SyncMode::FileTransfer);
    store.clearAll();
    WiFi.scanCount = WIFI_SCAN_FAILED;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    runner.expectTrue(!portalRunning && !WiFi.apStarts, "an immediate refusal keeps phone setup in scan mode");
    capture(state, "phone-scan-retry.pbm");
    exhaustRefusals(state);
    runner.expectTrue(portalRunning && WiFi.asyncScans == 4 && WiFi.apStarts == 1 && portalNetworks == 0,
                      "phone setup offers manual input after three refused retries");
    state.exit(core);
  }
  for (const bool cancel : {true, false}) {
    prepare(SyncMode::FileTransfer);
    WiFi.connectDelayMs = 20000;
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    submitted = true;
    state.update(core);
    runner.expectTrue(!portalRunning && WiFi.attemptActive && !serverStarts &&
                          std::string(store.findCredential("First")->password) == "first-password",
                      "pending station connection has not committed the submitted password");
    if (cancel) press(state, Button::Back);
    delay(20000);
    state.update(core);
    runner.expectTrue(WiFi.getMode() == WIFI_OFF && !serverStarts && store.loadFromFile() &&
                          std::string(store.findCredential("First")->password) == "first-password",
                      cancel ? "cancel prevents a late credential update" : "timeout prevents a late credential update");
    press(state, Button::Center);
    state.update(core);
    runner.expectTrue(portalRunning, "phone setup restarts after cancellation or timeout");
    state.exit(core);
  }
  {
    prepare(SyncMode::FileTransfer);
    WiFi.scanCount = 1;
    WiFi.scannedSsid = "First";
    WiFi.failBegin = true;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Down);
    press(state, Button::Down);
    press(state, Button::Center);
    press(state, Button::Center);
    WiFi.failBegin = false;
    press(state, Button::Center);
    pushTap(ui::KeyboardView{}.keyBounds(0, 8, renderer.getScreenWidth(), THEME.screenMarginSide));
    state.update(core);
    runner.expectTrue(!serverStarts && WiFi.attemptedSsids.size() == 1 && store.loadFromFile() &&
                          std::string(store.getCredentials()[0].password) == "first-password",
                      "an empty retry cannot erase a saved password for an SSID that now scans as open");
    state.exit(core);
  }
  {
    prepare(SyncMode::NtpSync);
    fillStore();
    WiFi.scanCount = 1;
    WiFi.scannedSsid = "Clock";
    WiFi.scannedEncryption = WIFI_AUTH_WPA2_PSK;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    state.update(core);
    press(state, Button::Center);
    for (int i = 0; i < 8; ++i) press(state, Button::Center);
    pushTap(ui::KeyboardView{}.keyBounds(0, 8, renderer.getScreenWidth(), THEME.screenMarginSide));
    state.update(core);
    runner.expectTrue(press(state, Button::Center).next == StateId::AppLauncher && store.loadFromFile() &&
                          store.getCount() == 8 && !store.hasSavedCredential("Second") &&
                          std::string(store.getCredentials()[0].ssid) == "Clock",
                      "Clock saves a new password in a full list and keeps the station");
    state.exit(core);
    runner.expectTrue(core.wifi.isConnected(), "Clock inherits the connected station");
  }
  for (const auto answer : {Button::Right, Button::Back}) {
    prepare(SyncMode::FileTransfer);
    fillStore();
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    submittedSsid = "Ninth";
    submitted = true;
    state.update(core);
    press(state, answer);
    if (answer == Button::Right) press(state, Button::Center);
    runner.expectTrue(serverStarts == 1 && store.loadFromFile() && store.getCount() == 8 &&
                          store.hasSavedCredential("Second") && !store.hasSavedCredential("Ninth"),
                      "declining a password save does not evict a network");
    state.exit(core);
  }
  for (const bool secured : {false, true}) {
    prepare(SyncMode::FileTransfer);
    fillStore();
    if (!store.promoteCredential("Second")) return 1;
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    submittedSsid = "Ninth";
    submittedPassword = secured ? "new-password" : "";
    submitted = true;
    SdMan.setRenameFailOnCall(3);
    state.update(core);
    if (secured) {
      runner.expectTrue(!serverStarts && store.hasSavedCredential("First"), "replacement waits for consent");
      SdMan.setSyncResult(false);
      press(state, Button::Center);
      runner.expectTrue(!serverStarts && store.hasSavedCredential("First"), "failed replacement keeps the last network");
      SdMan.setSyncResult(true);
      press(state, Button::Center);
    }
    runner.expectTrue(serverStarts == 1 && core.wifi.isConnected() && store.loadFromFile() &&
                          store.getCount() == papyrix::WifiCredentialStore::MAX_NETWORKS &&
                          std::string(store.getCredentials()[0].ssid) == "Ninth" &&
                          std::string(store.getCredentials()[0].password) == submittedPassword &&
                          !store.hasSavedCredential("First") && store.hasSavedCredential("Second"),
                      "phone transfer replaces the last network in Recent and promotes the new one");
    state.exit(core);
  }
  for (const auto purpose : {SyncMode::WifiSetup, SyncMode::CalibreWireless, SyncMode::PrinterSetup,
                             SyncMode::LocalsendSetup, SyncMode::FileTransfer}) {
    for (const bool writeFails : {false, true}) {
      prepare(purpose);
      fillStore();
      papyrix::NetworkState state(renderer);
      openPhoneSetup(state);
      submittedSsid = "Ninth";
      if (purpose == SyncMode::FileTransfer) submittedPassword = "";
      submitted = true;
      SdMan.setSyncResult(!writeFails);
      state.update(core);
      const bool transfer = purpose == SyncMode::WifiSetup || purpose == SyncMode::FileTransfer;
      if (!transfer) {
        const auto destination = purpose == SyncMode::CalibreWireless ? StateId::CalibreSync : StateId::AppLauncher;
        runner.expectTrue(!serverStarts && !portalRunning && press(state, Button::Center).next == destination,
                          "phone setup returns to the requesting app even if saving fails");
      }
      SdMan.setSyncResult(true);
      runner.expectTrue(store.loadFromFile() && store.getCount() == 8 &&
                            store.hasSavedCredential("Second") == writeFails &&
                            std::string(store.getCredentials()[0].ssid) == (writeFails ? "7" : "Ninth"),
                        "phone setup replaces only the last network and only after a successful write");
      if (purpose == SyncMode::WifiSetup && writeFails) {
        runner.expectTrue(WiFi.getMode() == WIFI_OFF && !serverStarts, "Settings requires a saved network");
        press(state, Button::Center);
        state.update(core);
        submittedSsid = "First";
        submitted = true;
        state.update(core);
        runner.expectTrue(store.loadFromFile() && store.hasSavedCredential("Second") &&
                              std::string(store.getCredentials()[0].ssid) == "First" &&
                              std::string(store.getCredentials()[0].password) == "replacement",
                          "retry updates an existing network without eviction");
      }
      if (transfer) {
        runner.expectTrue(serverStarts == 1 && core.wifi.isConnected(), "transfer opens without Done");
        state.exit(core);
      } else {
        state.exit(core);
        runner.expectTrue(core.wifi.isConnected() && WiFi.getMode() == WIFI_STA, "the app inherits the live station");
      }
    }
  }
  {
    prepare(SyncMode::WifiSetup);
    fillStore();
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    for (int i = 0; i < 8; ++i) press(state, Button::Down);
    capture(state, "full-recent.pbm");
    press(state, Button::Center);
    for (const int column : {0, 8, 8}) {
      pushTap(ui::KeyboardView{}.keyBounds(column == 0 ? 1 : 0, column, renderer.getScreenWidth(),
                                           THEME.screenMarginSide));
      state.update(core);
    }
    runner.expectTrue(store.loadFromFile() && store.getCount() == 8 && !store.hasSavedCredential("Second") &&
                          std::string(store.getCredentials()[0].ssid) == "a" && WiFi.attemptedSsids.empty(),
                      "Saved networks adds an open network to a full list without connecting");
    state.exit(core);
  }

  {
    papyrix::NetworkState state(renderer);
    auto clockPicker = [&]() {
      prepare(SyncMode::NtpSync);
      WiFi.scanCount = 1;
      state.enter(core);
      state.update(core);
      capture(state, "clock-picker.pbm");
      const auto* frame = core.display.getFrameBuffer();
      std::vector<uint8_t> pixels(frame, frame + 800 * 480 / 8);
      state.exit(core);
      return pixels;
    };
    const auto expected = clockPicker();
    prepare(SyncMode::FileTransfer);
    WiFi.scanCount = 1;
    state.enter(core);
    press(state, Button::Down);
    press(state, Button::Center);
    state.update(core);
    runner.expectTrue(portalRunning, "the phone portal starts before cancellation");
    press(state, Button::Back);
    WiFi.failAP = true;
    press(state, Button::Down);
    press(state, Button::Down);
    press(state, Button::Center);
    press(state, Button::Back);
    capture(state, "picker-after-hotspot-failure.pbm");
    runner.expectTrue(memcmp(core.display.getFrameBuffer(), expected.data(), expected.size()) == 0,
                      "Back after hotspot failure restores the normal picker after phone setup cancellation");
    press(state, Button::Back);
    press(state, Button::Back);
    state.exit(core);
    runner.expectTrue(clockPicker() == expected, "Clock keeps its scan and connect controls after phone setup");
  }
  {
    prepare(SyncMode::WifiSetup);
    WiFi.scanCount = 1;
    papyrix::NetworkState state(renderer);
    openPhoneSetup(state);
    runner.expectTrue(portalRunning && WiFi.getMode() == WIFI_AP && WiFi.apPassword.size() == 12 && !serverStarts,
                      "phone setup starts a protected hotspot without file access");
    press(state, Button::Back);
    runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_OFF, "Back closes phone setup");
    press(state, Button::Center);
    state.update(core);
    WiFi.failBegin = true;
    submitted = true;
    state.update(core);
    runner.expectTrue(!portalRunning && WiFi.getMode() == WIFI_OFF &&
                          std::string(store.findCredential("First")->password) == "first-password",
                      "a failed phone connection preserves saved credentials");
    WiFi.failBegin = false;
    press(state, Button::Center);
    state.update(core);
    runner.expectTrue(portalRunning, "Retry restarts phone setup");
    SdMan.setSyncResult(false);
    submitted = true;
    state.update(core);
    runner.expectTrue(WiFi.getMode() == WIFI_OFF &&
                          std::string(store.findCredential("First")->password) == "first-password",
                      "a storage failure rolls back the password and allows retry");
    SdMan.setSyncResult(true);
    press(state, Button::Center);
    state.update(core);
    submitted = true;
    state.update(core);
    runner.expectTrue(!portalRunning && core.wifi.isConnected() && serverStarts == 1 &&
                          std::string(store.findCredential("First")->password) == "replacement",
                      "phone setup replaces credentials only after connection");
    runner.expectTrue(press(state, Button::Back).next == StateId::Settings, "Back closes the server after phone setup");
    state.exit(core);
    prepare(SyncMode::FileTransfer);
    WiFi.scanCount = 1;
    openPhoneSetup(state);
    submittedSsid = "Guest";
    submittedPassword = "";
    submitted = true;
    state.update(core);
    runner.expectTrue(serverStarts == 1 && store.hasSavedCredential("Guest") &&
                          std::string(store.getCredentials()[0].ssid) == "Guest",
                      "phone setup saves an open network and makes it first");
    state.exit(core);
  }
  for (bool touch : {false, true}) {
    prepare(SyncMode::LocalsendSetup);
    core.pendingAppId = 2;
    WiFi.connectDelayMs = 60000;
    papyrix::NetworkState state(renderer);
    const auto started = millis();
    state.enter(core);
    runner.expectTrue(millis() - started < 1000 && WiFi.attemptedSsids == std::vector<std::string>{"First"},
                      "LocalSend starts one saved network without waiting for the deadline");
    pushBack(touch);
    state.update(core);
    delay(16000);
    runner.expectTrue(state.update(core).next == StateId::Network && WiFi.getMode() == WIFI_OFF &&
                          WiFi.attemptedSsids.size() == 1, "Cancel stops LocalSend before the next saved network");
    runner.expectTrue(press(state, Button::Back).next == StateId::AppLauncher && core.pendingAppId < 0 &&
                          core.pendingSync == SyncMode::None, "Back leaves the picker without relaunching LocalSend");
    state.exit(core);
  }
  {
    prepare(SyncMode::LocalsendSetup);
    core.pendingAppId = 2;
    WiFi.connectDelayMs = 60000;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    delay(15000);
    state.update(core);
    WiFi.connectDelayMs = 0;
    runner.expectTrue(state.update(core).next == StateId::AppLauncher && core.pendingAppId == 2 &&
                          WiFi.attemptedSsids == std::vector<std::string>{"First", "Second"} && !serverStarts,
                      "LocalSend receives the second connection without starting the web server");
    state.exit(core);
    runner.expectTrue(core.wifi.isConnected() && std::string(store.getCredentials()[0].ssid) == "Second",
                      "LocalSend keeps the live station and promotes the working network");
  }
  {
    prepare(SyncMode::LocalsendSetup);
    core.pendingAppId = 2;
    WiFi.connectDelayMs = 60000;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    push(papyrix::Event::buttonLongPress(Button::Power));
    push(papyrix::Event::buttonPress(Button::Back));
    runner.expectTrue(state.update(core).next == StateId::Sleep,
                      "A queued Power hold interrupts LocalSend before the first connection deadline");
    state.exit(core);
    runner.expectTrue(core.events.empty(), "Back after Power cannot dismiss a sleep error");
    runner.expectTrue(WiFi.getMode() == WIFI_OFF && core.pendingAppId < 0 && core.pendingSync == SyncMode::None,
                      "Sleep during setup cannot relaunch LocalSend offline if sleep fails");
  }
  {
    prepare(SyncMode::LocalsendSetup);
    store.clearAll();
    papyrix::NetworkState state(renderer);
    state.enter(core);
    runner.expectTrue(WiFi.attemptedSsids.empty() && press(state, Button::Back).next == StateId::AppLauncher,
                      "LocalSend opens the picker directly with no saved network");
    state.exit(core);
  }
  {
    prepare(SyncMode::WifiSetup);
    WiFi.connectDelayMs = 60000;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    press(state, Button::Center);
    const auto started = millis();
    press(state, Button::Center);
    runner.expectTrue(millis() - started < 1000 && WiFi.attemptActive,
                      "saved connection starts without blocking the UI for its deadline");
    capture(state, "connecting.pbm");
    runner.expectTrue(press(state, Button::Back).next == StateId::Network && WiFi.getMode() == WIFI_OFF,
                      "Cancel stops the pending radio attempt without leaving Settings WiFi");
    delay(60000);
    state.update(core);
    runner.expectFalse(core.wifi.isConnected() || WiFi.status() == WL_CONNECTED,
                       "cancelled UI connection cannot complete later");
    press(state, Button::Center);
    runner.expectTrue(WiFi.attemptActive && WiFi.attemptedSsids.size() == 2,
                      "Cancel returns to the saved network action so Connect can start again");
    state.exit(core);
  }
  {
    prepare(SyncMode::FileTransfer);
    WiFi.connectDelayMs = 60000;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    const auto started = millis();
    press(state, Button::Center);
    runner.expectTrue(millis() - started < 1000 && WiFi.attemptedSsids == std::vector<std::string>{"First"},
                      "Recent starts one credential without blocking or trying the next network");
    runner.expectTrue(press(state, Button::Back).next == StateId::Network && WiFi.getMode() == WIFI_OFF,
                      "Recent Cancel returns to network mode selection and stops the radio");
    press(state, Button::Center);
    runner.expectTrue(WiFi.attemptedSsids == std::vector<std::string>{"First", "First"},
                      "Recent can restart from its first credential after cancellation");
    state.exit(core);
  }
  {
    prepare(SyncMode::CalibreWireless);
    WiFi.connectDelayMs = 60000;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    delay(15000);
    state.update(core);
    runner.expectTrue(WiFi.attemptedSsids == std::vector<std::string>{"First", "Second"},
                      "Recent advances to the next credential after the first deadline");
    WiFi.connectDelayMs = 0;
    runner.expectTrue(state.update(core).next == StateId::CalibreSync && core.wifi.isConnected(),
                      "successful Recent connection hands the live station to Calibre");
    runner.expectTrue(std::string(store.getCredentials()[0].ssid) == "Second",
                      "successful fallback becomes the first saved network");
    state.exit(core);
    runner.expectTrue(core.wifi.isConnected(), "Calibre handoff does not stop the station");
    core.wifi.shutdown();
  }
  {
    prepare(SyncMode::FileTransfer);
    WiFi.failBegin = true;
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    state.update(core);
    runner.expectTrue(WiFi.attemptedSsids == std::vector<std::string>{"First", "Second"} && WiFi.getMode() == WIFI_OFF,
                      "Recent exhausts immediate failures without leaving a station attempt running");
    press(state, Button::Center);
    runner.expectEq(size_t{2}, WiFi.attemptedSsids.size(), "all failures select Join instead of restarting Recent");
    state.exit(core);
  }
  {
    prepare(SyncMode::WifiSetup);
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Center);
    press(state, Button::Center);
    press(state, Button::Center);
    runner.expectTrue(core.wifi.isConnected() && serverStarts == 1,
                      "a manual connection opens the web server without waiting for Done");
    state.exit(core);
    runner.expectEq(WIFI_OFF, WiFi.getMode(), "leaving WiFi setup releases the radio");
  }
  for (const uint8_t layout : {papyrix::Settings::FrontBCLR, papyrix::Settings::FrontLRBC}) {
    prepare(SyncMode::WifiSetup);
    fillStore();
    WiFi.scanCount = 1;
    WiFi.scannedSsid = "Secured";
    WiFi.scannedEncryption = WIFI_AUTH_WPA2_PSK;
    const auto previousLayout = core.settings.frontButtonLayout;
    core.settings.frontButtonLayout = layout;
    ui::setFrontButtonLayout(layout);
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Down);
    press(state, Button::Down);
    press(state, Button::Down);
    press(state, Button::Center);
    press(state, Button::Center);
    const bool lrbc = layout == papyrix::Settings::FrontLRBC;
    if (lrbc) {
      I18N.setOverride("SHOW_PASSWORD", "Show the password that I just entered");
      I18N.setOverride("HIDE_PASSWORD", "Hide the password that I just entered");
    }
    capture(state, lrbc ? "password-lrbc.pbm" : "password-bclr.pbm");

    const auto tap = [&](ui::touch::Rect bounds) {
      pushTap(bounds);
      state.update(core);
    };
    const auto tapKey = [&](int row, int column) {
      tap(ui::KeyboardView{}.keyBounds(row, column, renderer.getScreenWidth(), THEME.screenMarginSide));
    };
    const auto left = ui::buttonBarButtonBounds(renderer, lrbc ? 0 : 2);
    const auto right = ui::buttonBarButtonBounds(renderer, lrbc ? 1 : 3);
    const auto select = ui::buttonBarButtonBounds(renderer, lrbc ? 3 : 1);
    tapKey(1, 1);
    tap(left);
    tap(select);
    tap(right);
    tap(right);
    tap(select);
    tapKey(0, 5);
    capture(state, lrbc ? "visible-lrbc.pbm" : "visible-bclr.pbm");
    if (lrbc) I18N.resetToDefaults();
    tapKey(0, 8);
    if (!store.loadFromFile()) return 1;
    const auto* credential = store.findCredential("Secured");
    runner.expectTrue(credential && std::string(credential->password) == "bac" && store.getCount() == 8 &&
                          !store.hasSavedCredential("Second") && credential == store.getCredentials(),
                      lrbc ? "LRBC keyboard footer enters the selected characters"
                           : "BCLR keyboard footer enters the selected characters");

    state.exit(core);
    core.settings.frontButtonLayout = previousLayout;
    ui::setFrontButtonLayout(previousLayout);
  }
  for (const auto purpose : {SyncMode::CalibreWireless, SyncMode::PrinterSetup}) {
    prepare(purpose);
    WiFi.scanCount = 1;
    WiFi.scannedSsid = "First";
    papyrix::NetworkState state(renderer);
    state.enter(core);
    press(state, Button::Down);
    press(state, Button::Down);
    press(state, Button::Center);
    press(state, Button::Center);
    runner.expectTrue(core.wifi.isConnected(), "station connects before the handoff");

    push(papyrix::Event::buttonPress(Button::Center));
    push(papyrix::Event::buttonPress(Button::Back));
    const auto next = state.update(core).next;
    const auto destination = purpose == SyncMode::CalibreWireless ? StateId::CalibreSync : StateId::AppLauncher;
    runner.expectTrue(next == destination, "Done commits the selected WiFi handoff before queued Back");
    state.exit(core);
    runner.expectTrue(core.events.empty(), "queued input cannot reach the destination state");
    runner.expectTrue(core.wifi.isConnected() && WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED,
                      "the destination inherits a live station after queued Done and Back");
    core.wifi.shutdown();
  }
  testManualMillisEnabled = false;
  return runner.allPassed() ? 0 : 1;
}

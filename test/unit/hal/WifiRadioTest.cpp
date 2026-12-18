#include <WiFi.h>

#include "hal/WifiRadio.h"
#include "test_utils.h"

namespace {
uint32_t abortAt = 0;
bool abortConnection() { return static_cast<uint32_t>(millis()) >= abortAt; }
}  // namespace

int main() {
  TestUtils::TestRunner runner("WiFi radio lifecycle");
  testSetManualMillis(0);

  {
    WiFi.reset();
    WiFi.failMode = true;
    papyrix::hal::WifiRadio radio;
    runner.expectFalse(radio.init().ok(), "failed STA startup returns an error");
    runner.expectFalse(radio.isInitialized(), "failed STA startup does not publish initialized state");
  }
  {
    WiFi.reset();
    WiFi.failTxPower = true;
    papyrix::hal::WifiRadio radio;
    runner.expectTrue(radio.startConnect("fixture", "password").err == papyrix::Error::NetworkFailed &&
                          WiFi.getMode() == WIFI_OFF && WiFi.attemptedSsids.empty(),
                      "Sticky rejects a connection without a transmit limit");
    runner.expectTrue(radio.startAP("fixture-ap").err == papyrix::Error::NetworkFailed &&
                          WiFi.getMode() == WIFI_OFF && WiFi.apStarts == 0,
                      "Sticky rejects a hotspot without a transmit limit");
    WiFi.failOff = true;
    runner.expectTrue(!radio.startScan().ok() && WiFi.getMode() == WIFI_STA, "failed cleanup retains the station");
    runner.expectFalse(radio.startScan().ok(), "a retained station cannot scan without the limit");
    WiFi.failOff = false;
    WiFi.failTxPower = false;
    runner.expectTrue(radio.startScan().ok() && WiFi.txPower == 68, "Sticky limits station scans after recovery");
    radio.shutdown();
  }
  {
    WiFi.reset();
    WiFi.failAP = true;
    papyrix::hal::WifiRadio radio;
    runner.expectFalse(radio.startAP("fixture-ap").ok(), "failed AP configuration returns an error");
    radio.shutdown();
    runner.expectEq(WIFI_OFF, WiFi.getMode(), "failed first AP startup releases the radio");
    runner.expectFalse(radio.isInitialized() || radio.isAPMode(), "failed AP startup clears HAL state");
  }
  {
    WiFi.reset();
    WiFi.failBandwidth = true;
    papyrix::hal::WifiRadio radio;
    const auto result = radio.startAP("fixture-ap");
    runner.expectTrue(result.err == papyrix::Error::NetworkFailed, "AP bandwidth failure returns a network error");
    runner.expectEq(WIFI_OFF, WiFi.getMode(), "AP bandwidth failure releases the radio");
    runner.expectFalse(radio.isInitialized() || radio.isAPMode(), "AP bandwidth failure clears HAL state");
    WiFi.failBandwidth = false;
    runner.expectTrue(radio.startAP("fixture-ap").ok(), "AP can start after a bandwidth failure");
    runner.expectTrue(radio.isAPMode(), "recovered AP publishes ownership");
    radio.shutdown();
  }
  {
    WiFi.reset();
    WiFi.failBegin = true;
    papyrix::hal::WifiRadio radio;
    const uint32_t started = millis();
    const auto result = radio.connect("fixture", "fixture-password", 15000, nullptr);
    runner.expectTrue(result.err == papyrix::Error::NetworkFailed, "immediate SDK rejection is not a timeout");
    runner.expectTrue(millis() - started < 1000, "immediate SDK rejection does not wait for the deadline");
    runner.expectEq(WIFI_OFF, WiFi.getMode(), "failed connection releases the radio");
  }
  {
    WiFi.reset();
    WiFi.connectDelayMs = 20000;
    papyrix::hal::WifiRadio radio;
    const auto result = radio.connect("fixture", "fixture-password", 1000, nullptr);
    runner.expectTrue(result.err == papyrix::Error::Timeout, "pending connection reaches its deadline");
    delay(25000);
    runner.expectTrue(!radio.isConnected() && WiFi.status() != WL_CONNECTED,
                      "timed-out attempt cannot acquire a late connection");
    runner.expectEq(WIFI_OFF, WiFi.getMode(), "timeout releases the driver");
  }
  {
    WiFi.reset();
    WiFi.connectDelayMs = 20000;
    papyrix::hal::WifiRadio radio;
    abortAt = millis() + 250;
    const auto result = radio.connect("fixture", "fixture-password", 15000, abortConnection);
    runner.expectTrue(result.err == papyrix::Error::InvalidOperation, "abort cancels the pending attempt");
    runner.expectTrue(millis() <= abortAt + 20, "abort stays within one polling interval");
    runner.expectEq(WIFI_OFF, WiFi.getMode(), "abort releases the driver");
  }
  {
    WiFi.reset();
    WiFi.connectDelayMs = 60;
    papyrix::hal::WifiRadio radio;
    runner.expectTrue(radio.connect("fixture", "fixture-password", 1000, nullptr).ok(),
                      "station can connect after earlier failures");
    runner.expectTrue(radio.isConnected(), "successful station connection publishes ownership");
    runner.expectTrue(WiFi.txPower == 68, "Sticky limits station transmit power to 17 dBm");
    runner.expectTrue(radio.startAP("fixture-ap").ok(), "station can switch to hotspot mode");
    runner.expectTrue(radio.isAPMode() && !radio.isConnected(), "hotspot replaces station ownership");
    runner.expectTrue(WiFi.txPower == 68, "Sticky reapplies the limit after a hotspot restart");
    radio.shutdown();
    runner.expectEq(WIFI_OFF, WiFi.getMode(), "successful hotspot shutdown releases the radio");
  }
  for (bool securedFirst : {false, true}) {
    for (bool securedStronger : {false, true}) {
      WiFi.reset();
      WiFi.scanCount = 2;
      const TestWifi::ScanEntry secured{"shared", securedStronger ? -30 : -70, WIFI_AUTH_WPA2_PSK};
      const TestWifi::ScanEntry open{"shared", securedStronger ? -70 : -30, WIFI_AUTH_OPEN};
      WiFi.scanEntries = securedFirst ? std::vector<TestWifi::ScanEntry>{secured, open}
                                      : std::vector<TestWifi::ScanEntry>{open, secured};
      papyrix::hal::WifiRadio radio;
      runner.expectTrue(radio.startScan().ok(), "duplicate SSID scan starts");
      papyrix::hal::WifiNetwork result[2]{};
      const auto count = radio.pollScan(result, 2);
      runner.expectTrue(count.ok() && *count == 1 && result[0].secured && result[0].rssi == -30,
                        "any protected access point protects the shared SSID regardless of scan order");
      radio.shutdown();
    }
  }
  {
    WiFi.reset();
    papyrix::hal::WifiRadio radio;
    radio.startScan();
    papyrix::hal::WifiNetwork result[1]{};
    const auto count = radio.pollScan(result, 1);
    runner.expectTrue(count.ok() && *count == 0, "a completed empty scan is not an error");
    runner.expectEq(1, WiFi.synchronousScans, "ordinary empty scans retain the synchronous fallback");
    radio.shutdown();
  }
  {
    WiFi.reset();
    papyrix::hal::WifiRadio radio;
    runner.expectTrue(radio.startAP("fixture-ap").ok(), "AP starts before shutdown failure");
    WiFi.failMode = true;
    radio.shutdown();
    runner.expectTrue(radio.isAPMode() && radio.isInitialized() && WiFi.getMode() == WIFI_AP,
                      "failed shutdown retains active AP ownership");
    WiFi.failMode = false;
    radio.stopAP();
    runner.expectTrue(!radio.isAPMode() && WiFi.getMode() == WIFI_OFF, "AP shutdown can be retried");
  }

  testManualMillisEnabled = false;
  return runner.allPassed() ? 0 : 1;
}

#include "WifiRadio.h"

#include <Arduino.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <vector>

#define TAG "NETWORK"

#if PAPYRIX_COOPERATIVE_WIFI_EVENT_WORKER
#include <esp_err.h>

extern "C" esp_err_t papyrix_start_default_event_worker();
extern "C" esp_err_t papyrix_stop_default_event_worker();
#endif

namespace papyrix::hal {

namespace {
Error scanFailure(uint32_t startedAt) {
  constexpr uint32_t refusalWindowMs = 5000;
  return static_cast<uint32_t>(millis() - startedAt) < refusalWindowMs ? Error::IOError : Error::Timeout;
}

bool applyTxPowerLimit() {
#if PAPYRIX_TARGET_STICKY
  const auto result = esp_wifi_set_max_tx_power(WIFI_POWER_17dBm);
  if (result != 0) {
    LOG_ERR(TAG, "Could not limit transmit power: %d", result);
    return false;
  }
#endif
  return true;
}

bool isBlankSsid(const char* ssid) {
  if (!ssid) return true;
  while (*ssid) {
    if (!isspace(static_cast<unsigned char>(*ssid))) return false;
    ++ssid;
  }
  return true;
}

}  // namespace

Result<void> WifiRadio::init() {
  if (initialized_) {
    // A failed shutdown can leave STA active without its power limit.
    if (applyTxPowerLimit()) return Ok();
    shutdown();
    return ErrVoid(Error::NetworkFailed);
  }
#if PAPYRIX_COOPERATIVE_WIFI_EVENT_WORKER
  if (papyrix_start_default_event_worker() != ESP_OK) return ErrVoid(Error::NetworkFailed);
#endif

  if (!WiFi.mode(WIFI_STA) || !applyTxPowerLimit()) {
    LOG_ERR(TAG, "Could not enable STA mode");
    shutdown();
    return ErrVoid(Error::NetworkFailed);
  }
  delay(100);
  WiFi.scanDelete();

  initialized_ = true;
  connected_ = false;
  apMode_ = false;

  LOG_INF(TAG, "WiFi initialized (STA mode)");
  return Ok();
}

void WifiRadio::shutdown() {
  if (WiFi.getMode() != WIFI_OFF && !WiFi.mode(WIFI_OFF)) {
    initialized_ = true;
    apMode_ = (WiFi.getMode() & WIFI_AP) != 0;
    LOG_ERR(TAG, "Could not stop WiFi");
    return;
  }
  WiFi.scanDelete();
  initialized_ = false;
  connected_ = false;
  apMode_ = false;
  scanInProgress_ = false;
#if PAPYRIX_COOPERATIVE_WIFI_EVENT_WORKER
  if (const auto result = papyrix_stop_default_event_worker(); result != ESP_OK) {
    LOG_ERR(TAG, "Could not stop WiFi event worker: %s", esp_err_to_name(result));
  }
#endif
  LOG_INF(TAG, "WiFi shut down");
}

Result<void> WifiRadio::startConnect(const char* ssid, const char* password) {
  shutdown();
  if (WiFi.getMode() != WIFI_OFF) return ErrVoid(Error::NetworkFailed);
  WiFi.persistent(false);
  TRY(init());
  LOG_INF(TAG, "Connecting to %s...", ssid);
  if (WiFi.begin(ssid, password) == WL_CONNECT_FAILED) {
    LOG_ERR(TAG, "SDK rejected STA connection");
    shutdown();
    return ErrVoid(Error::NetworkFailed);
  }
  return Ok();
}

bool WifiRadio::pollConnect() {
  if (!initialized_ || apMode_ || WiFi.status() != WL_CONNECTED) return false;
  if (!connected_) {
    const auto result = esp_wifi_set_ps(WIFI_PS_NONE);
    if (result != 0) LOG_ERR(TAG, "Could not disable modem sleep: %d", result);
    connected_ = true;
    LOG_INF(TAG, "Connected, IP: %s", WiFi.localIP().toString().c_str());
  }
  return true;
}

Result<void> WifiRadio::connect(const char* ssid, const char* password, uint32_t timeoutMs, bool (*abort)()) {
  const uint32_t startMs = millis();
  const auto deadline = [&]() {
    if (abort && abort()) return Error::InvalidOperation;
    return millis() - startMs >= timeoutMs ? Error::Timeout : Error::None;
  };
  if (const auto error = deadline(); error != Error::None) return ErrVoid(error);
  TRY(startConnect(ssid, password));

  for (;;) {
    if (const auto error = deadline(); error != Error::None) {
      LOG_INF(TAG, "STA connection stopped: %s", error == Error::Timeout ? "timeout" : "cancelled");
      shutdown();
      return ErrVoid(error);
    }
    if (pollConnect()) break;
    delay(std::min<uint32_t>(20, timeoutMs - std::min<uint32_t>(timeoutMs, millis() - startMs)));
  }
  return Ok();
}

void WifiRadio::disconnect() {
  if (initialized_ && !apMode_) {
    if (!WiFi.disconnect()) LOG_ERR(TAG, "Could not disconnect STA");
    uint32_t start = millis();
    while (WiFi.status() == WL_CONNECTED && millis() - start < 3000) {
      delay(10);
    }
    connected_ = false;
    LOG_INF(TAG, "Disconnected");
  }
}

int8_t WifiRadio::signalStrength() const {
  if (!connected_) {
    return 0;
  }
  return WiFi.RSSI();
}

void WifiRadio::getIpAddress(char* buffer, size_t bufferSize) const {
  if (!connected_ || bufferSize == 0) {
    if (bufferSize > 0) buffer[0] = '\0';
    return;
  }

  String ip = WiFi.localIP().toString();
  strncpy(buffer, ip.c_str(), bufferSize - 1);
  buffer[bufferSize - 1] = '\0';
}

Result<void> WifiRadio::startScan() {
  if (apMode_) {
    return ErrVoid(Error::InvalidOperation);
  }
  TRY(init());

  LOG_INF(TAG, "Starting WiFi scan...");
  WiFi.scanDelete();
  scanStartedAt_ = millis();
  scanInProgress_ = WiFi.scanNetworks(true) != WIFI_SCAN_FAILED;
  if (!scanInProgress_) {
    LOG_ERR(TAG, "Failed to start scan");
    return ErrVoid(scanFailure(scanStartedAt_));
  }
  return Ok();
}

Result<int> WifiRadio::pollScan(WifiNetwork* out, int maxCount, bool synchronousFallback) {
  if (!out || maxCount <= 0 || !scanInProgress_) return Err<int>(Error::InvalidOperation);
  int16_t result = WiFi.scanComplete();
  if (result == WIFI_SCAN_RUNNING) return Ok(WIFI_SCAN_RUNNING);

  scanInProgress_ = false;

  if (result < 0) {
    LOG_ERR(TAG, "Scan failed");
    return Err<int>(scanFailure(scanStartedAt_));
  }

  if (result == 0 && synchronousFallback) {
    LOG_INF(TAG, "Async scan returned 0 networks, retrying synchronously");
    WiFi.scanDelete();
    scanStartedAt_ = millis();
    result = WiFi.scanNetworks(false, false, false, 500);
    if (result < 0) {
      LOG_ERR(TAG, "Synchronous scan fallback failed: %d", static_cast<int>(result));
      WiFi.scanDelete();
      return Err<int>(scanFailure(scanStartedAt_));
    }
  }

  const int rawCount = static_cast<int>(result);
  std::vector<WifiNetwork> unique;
  unique.reserve(rawCount);

  for (int i = 0; i < rawCount; i++) {
    String ssid = WiFi.SSID(i);
    if (isBlankSsid(ssid.c_str())) continue;

    const int rssi = WiFi.RSSI(i);
    const bool secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;

    int existing = -1;
    for (size_t j = 0; j < unique.size(); j++) {
      if (strncmp(unique[j].ssid, ssid.c_str(), sizeof(unique[j].ssid)) == 0) {
        existing = static_cast<int>(j);
        break;
      }
    }

    if (existing >= 0) {
      if (rssi > unique[existing].rssi) unique[existing].rssi = rssi;
      unique[existing].secured = unique[existing].secured || secured;
      continue;
    }

    WifiNetwork network{};
    strncpy(network.ssid, ssid.c_str(), sizeof(network.ssid) - 1);
    network.ssid[sizeof(network.ssid) - 1] = '\0';
    network.rssi = rssi;
    network.secured = secured;
    unique.push_back(network);
  }

  std::sort(unique.begin(), unique.end(), [](const WifiNetwork& a, const WifiNetwork& b) { return a.rssi > b.rssi; });

  const int count = std::min(static_cast<int>(unique.size()), maxCount);
  for (int i = 0; i < count; i++) {
    out[i] = unique[i];
  }

  LOG_INF(TAG, "Scan found %d networks (raw=%d)", count, rawCount);
  WiFi.scanDelete();
  return Ok(count);
}

Result<void> WifiRadio::startAP(const char* ssid, const char* password) {
  shutdown();
  if (WiFi.getMode() != WIFI_OFF) return ErrVoid(Error::NetworkFailed);
#if PAPYRIX_COOPERATIVE_WIFI_EVENT_WORKER
  if (papyrix_start_default_event_worker() != ESP_OK) return ErrVoid(Error::NetworkFailed);
#endif
  WiFi.persistent(false);
  LOG_INF(TAG, "Starting AP: %s", ssid);
  if (!WiFi.mode(WIFI_AP) || !applyTxPowerLimit()) {
    LOG_ERR(TAG, "Could not enable AP mode");
    shutdown();
    return ErrVoid(Error::NetworkFailed);
  }
  const auto bandwidthResult = esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
  if (bandwidthResult != 0) {
    LOG_ERR(TAG, "Could not set AP bandwidth to HT20: %d", bandwidthResult);
    shutdown();
    return ErrVoid(Error::NetworkFailed);
  }

  bool success;
  if (password && strlen(password) >= 8) {
    success = WiFi.softAP(ssid, password);
  } else {
    success = WiFi.softAP(ssid);
  }

  if (!success) {
    LOG_ERR(TAG, "Failed to start AP");
    shutdown();
    return ErrVoid(Error::IOError);
  }

  initialized_ = true;
  apMode_ = true;
  LOG_INF(TAG, "AP started, IP: %s", WiFi.softAPIP().toString().c_str());
  return Ok();
}

void WifiRadio::stopAP() {
  if (apMode_) {
    shutdown();
  }
}

void WifiRadio::getAPIP(char* buffer, size_t bufferSize) const {
  if (!apMode_ || bufferSize == 0) {
    if (bufferSize > 0) buffer[0] = '\0';
    return;
  }

  String ip = WiFi.softAPIP().toString();
  strncpy(buffer, ip.c_str(), bufferSize - 1);
  buffer[bufferSize - 1] = '\0';
}

}  // namespace papyrix::hal

#pragma once

#include <WiFi.h>

constexpr int WIFI_IF_AP = 1;
constexpr int WIFI_BW_HT20 = 1;
constexpr int WIFI_PS_NONE = 0;
inline int esp_wifi_set_ps(int) { return 0; }
inline int esp_wifi_set_bandwidth(int, int) { return WiFi.failBandwidth ? -1 : 0; }
inline int esp_wifi_set_max_tx_power(int8_t power) {
  if (WiFi.failTxPower || WiFi.getMode() == WIFI_OFF) return -1;
  WiFi.txPower = power;
  return 0;
}

#pragma once

#include <cstddef>

namespace papyrix::wifi_setup {

struct NetworkOption {
  const char* ssid;
  bool secured;
};

const char* formStart();
size_t formatNetwork(char* out, size_t capacity, int index, const char* ssid, bool secured);
size_t formatFormEnd(char* out, size_t capacity, const char* token);
bool parseForm(const char* body, size_t length, const char* token, const NetworkOption* networks, size_t count,
               char* ssid, char* password);

}  // namespace papyrix::wifi_setup

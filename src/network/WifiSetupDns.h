#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace papyrix::wifi_setup {

// Answer one uncompressed Internet question. Discard any optional records.
inline size_t dnsResponse(uint8_t (&packet)[512], size_t length) {
  if (length < 17 || length > sizeof(packet) || (packet[2] & 0xf8) || packet[4] || packet[5] != 1) return 0;
  size_t pos = 12;
  while (pos < length && packet[pos]) {
    if (packet[pos] > 63) return 0;
    pos += 1 + packet[pos];
  }
  if (pos > 266 || pos + 5 > length || packet[pos + 3] || packet[pos + 4] != 1) return 0;
  const bool ipv4 = packet[pos + 1] == 0 && packet[pos + 2] == 1;
  pos += 5;
  packet[2] = 0x80 | (packet[2] & 1);
  packet[3] = 0x80;
  memset(packet + 6, 0, 6);
  if (!ipv4) return pos;
  packet[7] = 1;
  constexpr uint8_t answer[] = {0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, 192, 168, 4, 1};
  memcpy(packet + pos, answer, sizeof(answer));
  return pos + sizeof(answer);
}

}  // namespace papyrix::wifi_setup

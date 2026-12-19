#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

// Streaming base64 decoder for FB2 embedded binary extraction.
// Write full SD sectors so that partial writes do not evict the input sector.
class Base64Decoder {
 public:
  using WriteCallback = std::function<bool(const uint8_t* data, size_t len)>;

  void feed(const char* data, int len, const WriteCallback& write) {
    for (int i = 0; i < len && !failed_; i++) {
      char c = data[i];
      if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
      group_[groupLen_++] = c;
      if (groupLen_ == sizeof(group_)) {
        failed_ = !decodeGroup(write);
        groupLen_ = 0;
      }
    }
  }

  bool finish(const WriteCallback& write) {
    if (failed_) return false;
    failed_ = groupLen_ != 0 || (used_ && !write(output_, used_));
    used_ = 0;
    return !failed_;
  }

  bool failed() const { return failed_; }

 private:
  uint8_t output_[512];
  char group_[4];
  size_t used_ = 0;
  size_t groupLen_ = 0;
  bool failed_ = false;

  static int8_t decodeChar(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    if (c == '=') return -2;  // padding
    return -1;                // invalid
  }

  bool append(uint8_t byte, const WriteCallback& write) {
    output_[used_++] = byte;
    if (used_ < sizeof(output_)) return true;
    used_ = 0;
    return write(output_, sizeof(output_));
  }

  bool decodeGroup(const WriteCallback& write) {
    const int a = decodeChar(group_[0]);
    const int b = decodeChar(group_[1]);
    const int c = decodeChar(group_[2]);
    const int d = decodeChar(group_[3]);
    if (a < 0 || b < 0 || c == -1 || d == -1 || (c == -2 && d != -2)) return false;
    if (!append(static_cast<uint8_t>((a << 2) | (b >> 4)), write)) return false;
    if (c == -2) return true;
    if (!append(static_cast<uint8_t>((b << 4) | (c >> 2)), write)) return false;
    return d == -2 || append(static_cast<uint8_t>((c << 6) | d), write);
  }
};

#pragma once

#include <cstdint>
#include <string_view>

#include "WifiCredentialStore.h"
#include "WifiSetupForm.h"

namespace papyrix::wifi_setup {

class SetupHttp {
 public:
  enum class Result { Pending, Close, Submitted };

  SetupHttp(const NetworkOption* networks, size_t count, const char* token)
      : networks_(networks), count_(count), token_(token) {}
  void start(uint32_t now);
  Result poll(int client, uint32_t now);

  WifiCredential credential{};

 private:
  const NetworkOption* networks_;
  const size_t count_;
  const char* token_;
  uint32_t started_ = 0;
  char buffer_[2048];
  size_t used_ = 0;
  size_t bodyLength_ = 0;
  std::string_view output_;
  int nextPart_ = -1;
  bool accepted_ = false;

  void readHeaders(std::string_view headers);
  void processInput();
  void nextFormPart();
};

}  // namespace papyrix::wifi_setup

#pragma once

#include <cstdint>

namespace papyrix::sd {

enum class StartupError : uint8_t { None, Controller, NoResponse, Communication, Filesystem };

inline const char* startupMessage(StartupError error, const char* fallback = "") {
  switch (error) {
    case StartupError::NoResponse:
      return "SD card not responding";
    case StartupError::Communication:
      return "SD card I/O error";
    case StartupError::Filesystem:
      return "Cannot mount FAT/exFAT";
    case StartupError::Controller:
      return "SD controller error";
    case StartupError::None:
      return fallback;
  }
  return "SD card error";
}

}  // namespace papyrix::sd

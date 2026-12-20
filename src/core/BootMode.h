#pragma once

#include <cstdint>

#include "Types.h"

namespace papyrix {

// Boot modes for memory optimization
enum class BootMode : uint8_t {
  UI,     // Library, settings, network, and apps
  READER  // Reader, sleep, and error states with one reader font size
};

// Where to return when exiting reader mode
enum class ReturnTo : uint8_t {
  HOME,          // Return to HomeState
  FILE_MANAGER,  // Return to FileListState
  RECENT         // Return to RecentState (Books screen)
};

// Cached mode transition for the current boot.
struct ModeTransition {
  uint32_t magic;                       // 0xB007MODE - validation marker
  BootMode mode;                        // Target boot mode
  ReturnTo returnTo;                    // Where to return when exiting reader
  char bookPath[BufferSize::FilePath];  // Path to open in reader mode
  bool openingBook = false;

  static constexpr uint32_t MAGIC = 0xB007BADE;  // "BOOT BADE" validation marker

  bool isValid() const { return magic == MAGIC; }
  void invalidate() { magic = 0; }
};

// Detect which mode to boot into
// Consume a pending transition before applying the startup setting.
BootMode detectBootMode();

// Get the transition data cached by detectBootMode().
const ModeTransition& getTransition();

// Save transition data before ESP.restart()
void saveTransition(BootMode mode, const char* bookPath = nullptr, ReturnTo returnTo = ReturnTo::HOME);

// Clear transition data (called after reading to prevent stale data on next boot)
void clearTransition();

// Show a notification message on display before restart
// The e-ink display retains this message during the reboot.
void showTransitionNotification(const char* message);

}  // namespace papyrix

#pragma once

#include <cstdint>

namespace papyrix::hal {

struct PowerHeldTracker {
  unsigned long heldSinceMs = 0;
  unsigned long prevCheckMs = 0;

  enum Result { None, Sleep };

  Result update(bool pressed, unsigned long now, uint16_t requiredDuration) {
    // A long display refresh can hide a release and a new press.
    const bool gap = now - prevCheckMs > 100;
    prevCheckMs = now;
    if (!pressed) {
      heldSinceMs = 0;
    } else if (!heldSinceMs || gap) {
      heldSinceMs = now;
    } else if (now - heldSinceMs > requiredDuration) {
      heldSinceMs = 0;
      return Sleep;
    }
    return None;
  }
};

}  // namespace papyrix::hal

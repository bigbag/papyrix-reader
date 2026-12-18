#pragma once

// Arduino compatibility shim for host tests
#include <ctype.h>

#include "WString.h"
#include "platform_stubs.h"

#define HEX 16
#define PROGMEM

#if PAPYRIX_TARGET_X4PRO || PAPYRIX_TARGET_STICKY
#define IRAM_ATTR
constexpr int CHANGE = 3;
inline void (*testInterruptHandlers[64])() = {};
inline void attachInterrupt(uint8_t pin, void (*handler)(), int mode) {
  if (mode == CHANGE) testInterruptHandlers[pin] = handler;
}
inline void detachInterrupt(uint8_t pin) { testInterruptHandlers[pin] = nullptr; }
#endif

inline bool isPrintable(char c) { return std::isprint(static_cast<unsigned char>(c)); }

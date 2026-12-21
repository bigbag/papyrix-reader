#pragma once

#include <cstdint>

namespace chapter_html {

constexpr uint32_t layoutFingerprint(uint32_t source) { return source ? source ^ 0x48544D02u : 0; }

}  // namespace chapter_html

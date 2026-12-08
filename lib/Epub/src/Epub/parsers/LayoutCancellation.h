#pragma once

namespace chapter_html {
constexpr bool layoutWasAborted(bool layoutCompleted, bool batchStopRequested) {
  return !layoutCompleted && !batchStopRequested;
}
}  // namespace chapter_html

#pragma once

#include <string_view>

namespace epub {
inline bool hasToken(std::string_view values, std::string_view token) {
  constexpr auto spaces = " \t\r\n";
  for (size_t start = values.find_first_not_of(spaces); start != values.npos;) {
    const size_t end = values.find_first_of(spaces, start);
    if (values.substr(start, end - start) == token) return true;
    start = values.find_first_not_of(spaces, end);
  }
  return false;
}
}  // namespace epub

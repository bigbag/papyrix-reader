#pragma once

#include <string>
#include <string_view>

namespace epub {
inline void appendDecoded(std::string& out, std::string_view value) {
  const auto hex = [](char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '%' && i + 2 < value.size()) {
      const int high = hex(value[i + 1]);
      const int low = hex(value[i + 2]);
      if (high >= 0 && low >= 0 && (high || low)) {
        out += static_cast<char>(high * 16 + low);
        i += 2;
        continue;
      }
    }
    out += value[i];
  }
}

// The base is a ZIP name. Only the XML reference contains URL escapes.
inline std::string resolveHref(std::string_view base, std::string_view ref, std::string* anchor = nullptr) {
  const auto fragment = ref.find('#');
  if (anchor && fragment != ref.npos) appendDecoded(*anchor, ref.substr(fragment + 1));
  const auto path = ref.substr(0, ref.find_first_of("?#"));
  if (path.empty()) return ref.empty() ? std::string{} : std::string(base);
  if (path.substr(0, 2) == "//" || path.substr(0, path.find('/')).find(':') != path.npos) return {};

  base = path.front() == '/' ? std::string_view{} : base.substr(0, base.rfind('/') + 1);
  if (!base.empty() && base.front() == '/') base.remove_prefix(1);
  if (!base.empty()) base.remove_suffix(1);
  std::string result;
  result.reserve(base.size() + path.size() + 1);
  result.append(base);
  for (size_t start = 0; start < path.size();) {
    const size_t end = path.find('/', start);
    const size_t previous = result.size();
    if (previous) result += '/';
    const size_t offset = result.size();
    appendDecoded(result, path.substr(start, end - start));
    const auto part = std::string_view(result).substr(offset);
    if (part.empty() || part == ".") {
      result.resize(previous);
    } else if (part == "..") {
      result.resize(previous);
      const size_t slash = result.rfind('/');
      result.resize(slash == result.npos ? 0 : slash);
    }
    if (end == path.npos) break;
    start = end + 1;
  }
  return result;
}
}  // namespace epub

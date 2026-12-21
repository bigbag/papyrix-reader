#pragma once

#include <SDCardManager.h>

#include <string>
#include <string_view>

namespace papyrix {

inline bool removeCacheFile(const std::string& path) {
  return SdMan.isMissing(path.c_str()) || SdMan.remove(path.c_str());
}

inline bool clearBookArtwork(const std::string& dir) {
  for (const char* name : {"/cover.bmp", "/cover.bmp.part", "/thumb.bmp", "/thumb.bmp.tmp", "/thumb.bmp.tmp.part",
                           "/.cover.failed", "/.thumb.failed", "/.cover-source.tmp"}) {
    if (!removeCacheFile(dir + name)) return false;
  }
  return true;
}

inline bool isFb2SectionCopy(std::string_view name) {
  if (name.substr(0, 8) != "section_") return false;
  name.remove_prefix(8);
  const auto end = name.find_first_not_of("0123456789");
  return end != 0 && end != name.npos && name.substr(end) == ".fb2";
}

inline constexpr char kFb2ArchiveTemp[] = "/.source.fb2.tmp";
inline constexpr char kFb2ArchiveCopyPrefix[] = ".source-";

inline bool isFb2ArchiveCopy(std::string_view name) {
  constexpr size_t prefixLength = sizeof(kFb2ArchiveCopyPrefix) - 1;
  if (name.substr(0, prefixLength) != kFb2ArchiveCopyPrefix) return false;
  name.remove_prefix(prefixLength);
  const auto end = name.find_first_not_of("0123456789");
  return end != 0 && end != name.npos && name.substr(end) == ".fb2";
}

inline bool removeBookLayout(const std::string& dir, bool fb2) {
  if (fb2 && !removeCacheFile(dir + "/metrics.bin")) return false;
  return SdMan.removeMatchingFiles(dir.c_str(), [fb2](std::string_view name) {
    const auto consumeNumber = [&]() {
      const auto end = name.find_first_not_of("0123456789");
      if (name.empty() || end == 0) return false;
      name.remove_prefix(end == name.npos ? name.size() : end);
      return true;
    };
    if (fb2 && isFb2SectionCopy(name)) return true;
    if (name.substr(0, 6) != "pages_") return false;
    name.remove_prefix(6);
    if (!fb2 && !name.empty() && name.front() == '-') name.remove_prefix(1);
    if (!consumeNumber() || name.substr(0, 4) != ".bin") return false;
    name.remove_prefix(4);
    if (name.substr(0, 2) == ".g") {
      name.remove_prefix(2);
      if (!consumeNumber()) return false;
    }
    if (name.substr(0, 8) == ".anchors") name.remove_prefix(8);
    return name.empty() || name == ".tmp" || name == ".bak";
  });
}

}  // namespace papyrix

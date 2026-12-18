#pragma once

#include <SDCardManager.h>

#include <string>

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

}  // namespace papyrix

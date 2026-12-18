#pragma once

#include <SDCardManager.h>

#include <string>

namespace papyrix {

bool clearBookCache(const char* path, const char* cacheRoot);

inline bool removeCacheFile(const std::string& path) {
  if (!SdMan.exists(path.c_str()) && !SdMan.open(path.c_str())) return true;
  return SdMan.remove(path.c_str());
}

inline bool clearBookArtwork(const std::string& dir) {
  for (const char* name : {"/cover.bmp", "/cover.bmp.part", "/thumb.bmp", "/thumb.bmp.tmp", "/thumb.bmp.tmp.part",
                           "/.cover.failed", "/.thumb.failed", "/.cover-source.tmp"}) {
    if (!removeCacheFile(dir + name)) return false;
  }
  return true;
}

}  // namespace papyrix

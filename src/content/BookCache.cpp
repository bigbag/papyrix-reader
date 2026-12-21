#include "BookCache.h"

#include <BookCacheFiles.h>
#include <Epub.h>
#include <FsHelpers.h>

#include "ContentTypes.h"

namespace papyrix {

bool clearBookCache(const char* path, const char* cacheRoot) {
  const ContentType type = detectContentType(path);
  const char* prefix;
  switch (type) {
    case ContentType::Epub:
      return Epub(path, cacheRoot).clearCache();
    case ContentType::Fb2:
      prefix = "/fb2_";
      break;
    case ContentType::Markdown:
      prefix = "/md_";
      break;
    case ContentType::Html:
      prefix = "/html_";
      break;
    case ContentType::Txt:
      prefix = "/txt_";
      break;
    case ContentType::Xtc:
      prefix = "/xtc_";
      break;
    default:
      return false;
  }
  const std::string dir = std::string(cacheRoot) + prefix + std::to_string(std::hash<std::string>{}(path));
  if (!clearBookArtwork(dir)) return false;
  if (type == ContentType::Xtc) return true;
  if (type == ContentType::Markdown && !removeCacheFile(dir + "/title.txt")) return false;
  if (type == ContentType::Html && !removeCacheFile(dir + "/.norm_tmp.html")) return false;
  if (!removeBookLayout(dir, type == ContentType::Fb2)) return false;
  if (type == ContentType::Fb2) {
    if (FsHelpers::isZippedFb2File(path) &&
        (!removeCacheFile(dir + kFb2ArchiveTemp) || !SdMan.removeMatchingFiles(dir.c_str(), isFb2ArchiveCopy)))
      return false;
    for (const char* name : {"/.section_cache_v2", "/meta.bin", "/images.idx", "/images.idx.tmp"}) {
      if (!removeCacheFile(dir + name)) return false;
    }
    const auto images = dir + "/images";
    if (!SdMan.isMissing(images.c_str()) && !SdMan.removeDir(images.c_str())) return false;
  }
  return true;
}

}  // namespace papyrix

#include "BookCache.h"

#include <BookCacheFiles.h>
#include <Epub.h>

#include <string_view>

#include "ContentTypes.h"

namespace papyrix {
namespace {

bool consumeNumber(std::string_view& name) {
  const auto end = name.find_first_not_of("0123456789");
  if (name.empty() || end == 0) return false;
  name.remove_prefix(end == name.npos ? name.size() : end);
  return true;
}

bool generatedFile(std::string_view name, ContentType type) {
  if (type == ContentType::Fb2 && name.substr(0, 8) == "section_") {
    name.remove_prefix(8);
    return consumeNumber(name) && name == ".fb2";
  }
  if (name.substr(0, 6) != "pages_") return false;
  name.remove_prefix(6);
  if (type != ContentType::Fb2 && !name.empty() && name.front() == '-') name.remove_prefix(1);
  if (!consumeNumber(name) || name.substr(0, 4) != ".bin") return false;
  name.remove_prefix(4);
  if (name.substr(0, 2) == ".g") {
    name.remove_prefix(2);
    if (!consumeNumber(name)) return false;
  }
  if (name.substr(0, 8) == ".anchors") name.remove_prefix(8);
  return name.empty() || name == ".tmp" || name == ".bak";
}

}  // namespace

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
  if (type == ContentType::Fb2 && (!removeCacheFile(dir + "/.section_cache_v2") ||
                                   !removeCacheFile(dir + "/meta.bin") || !removeCacheFile(dir + "/metrics.bin")))
    return false;
  return SdMan.removeMatchingFiles(dir.c_str(), [type](const char* name) { return generatedFile(name, type); });
}

}  // namespace papyrix

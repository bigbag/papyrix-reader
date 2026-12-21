#pragma once
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

class FsHelpers {
 public:
  static std::string normalisePath(const std::string& path);
  // Compares ASCII case-insensitively with natural digit runs. Non-ASCII UTF-8
  // bytes use deterministic byte order; this is not locale-aware collation.
  // Null pointers sort before non-null pointers.
  static int naturalCompare(const char* a, const char* b);

  static inline bool toParentDir(char* path, char* child, size_t childSize) {
    if (!path || path[0] != '/' || !child || childSize == 0) return false;
    if (path[1] == '\0') return false;

    size_t len = strlen(path);
    while (len > 1 && path[len - 1] == '/') {
      path[--len] = '\0';
    }

    char* lastSlash = strrchr(path, '/');
    if (!lastSlash || lastSlash[1] == '\0') return false;

    strncpy(child, lastSlash + 1, childSize - 1);
    child[childSize - 1] = '\0';

    if (lastSlash == path) {
      path[1] = '\0';
    } else {
      *lastSlash = '\0';
    }
    return true;
  }

  // Check if a filename should be hidden from file browsers
  // Note: Does NOT check for "." prefix - caller should check that separately
  static bool isHiddenFsItem(const char* name);

  // Case-insensitive extension check. Extension must include dot (e.g., ".epub").
  static inline bool hasExtension(const char* path, const char* ext) {
    if (!path || !ext) return false;
    const char* pathExt = strrchr(path, '.');
    if (!pathExt) return false;
    return strcasecmp(pathExt, ext) == 0;
  }

  static inline bool hasExtension(const std::string& path, const char* ext) { return hasExtension(path.c_str(), ext); }

  static inline const char* filenameExtension(std::string_view name) {
    if (const char* zipped = zippedFb2Extension(name)) return zipped;
    const auto dot = name.rfind('.');
    return dot == name.npos ? nullptr : name.data() + dot;
  }

  // Image formats
  static inline bool isJpegFile(const char* path) { return hasExtension(path, ".jpg") || hasExtension(path, ".jpeg"); }
  static inline bool isJpegFile(const std::string& path) { return isJpegFile(path.c_str()); }

  static inline bool isPngFile(const char* path) { return hasExtension(path, ".png"); }
  static inline bool isPngFile(const std::string& path) { return isPngFile(path.c_str()); }

  static inline bool isBmpFile(const char* path) { return hasExtension(path, ".bmp"); }
  static inline bool isBmpFile(const std::string& path) { return isBmpFile(path.c_str()); }

  static inline bool isImageFile(const char* path) { return isJpegFile(path) || isPngFile(path) || isBmpFile(path); }
  static inline bool isImageFile(const std::string& path) { return isImageFile(path.c_str()); }

  // Book formats
  static inline bool isEpubFile(const char* path) { return hasExtension(path, ".epub"); }
  static inline bool isEpubFile(const std::string& path) { return isEpubFile(path.c_str()); }

  static inline bool isXtcFile(const char* path) {
    return hasExtension(path, ".xtc") || hasExtension(path, ".xtch") || hasExtension(path, ".xtg") ||
           hasExtension(path, ".xth");
  }
  static inline bool isXtcFile(const std::string& path) { return isXtcFile(path.c_str()); }

  static inline bool isTxtFile(const char* path) { return hasExtension(path, ".txt") || hasExtension(path, ".text"); }
  static inline bool isTxtFile(const std::string& path) { return isTxtFile(path.c_str()); }

  static inline bool isMarkdownFile(const char* path) {
    return hasExtension(path, ".md") || hasExtension(path, ".markdown");
  }
  static inline bool isMarkdownFile(const std::string& path) { return isMarkdownFile(path.c_str()); }

  static inline bool isZippedFb2File(const char* path) { return path && zippedFb2Extension(path); }
  static inline bool isFb2File(const char* path) { return hasExtension(path, ".fb2") || isZippedFb2File(path); }
  static inline bool isFb2File(const std::string& path) { return isFb2File(path.c_str()); }

  static inline bool isHtmlFile(const char* path) { return hasExtension(path, ".html") || hasExtension(path, ".htm"); }
  static inline bool isHtmlFile(const std::string& path) { return isHtmlFile(path.c_str()); }

  static inline bool isSupportedBookFile(const char* path) {
    return isEpubFile(path) || isXtcFile(path) || isTxtFile(path) || isMarkdownFile(path) || isFb2File(path) ||
           isHtmlFile(path);
  }
  static inline bool isSupportedBookFile(const std::string& path) { return isSupportedBookFile(path.c_str()); }

 private:
  static inline const char* zippedFb2Extension(std::string_view name) {
    constexpr char suffix[] = ".fb2.zip";
    constexpr size_t size = sizeof(suffix) - 1;
    if (name.size() < size) return nullptr;
    const char* tail = name.data() + name.size() - size;
    return strncasecmp(tail, suffix, size) == 0 ? tail : nullptr;
  }
};

#include "BookmarkManager.h"

#include <Arduino.h>
#include <Logging.h>
#include <SdFat.h>

#include <cstdio>
#include <cstring>

#include "../hal/SavedFile.h"
#include "../hal/Storage.h"

#define TAG "BOOKMARK"

namespace papyrix {

bool BookmarkManager::save(hal::Storage& storage, const char* cacheDir, ContentType type, const Bookmark* bookmarks,
                           int count) {
  if (!storage.isMounted() || !cacheDir || !*cacheDir) return false;
  if (count < 0 || count > MAX_BOOKMARKS) return false;

  char path[280];
  snprintf(path, sizeof(path), "%s/bookmarks.bin", cacheDir);
  const bool saved = hal::SavedFile(path).save([&](FsFile& file) {
    const uint8_t cnt = static_cast<uint8_t>(count);
    const size_t bytes = static_cast<size_t>(count) * sizeof(Bookmark);
    return file.write(&cnt, 1) == 1 &&
           (!bytes || file.write(reinterpret_cast<const uint8_t*>(bookmarks), bytes) == bytes) &&
           file.position() == 1 + bytes && file.sync();
  });
  if (!saved) {
    LOG_ERR(TAG, "Failed to save bookmarks");
    return false;
  }

  // Human-readable export is non-critical; direct write is acceptable.
  snprintf(path, sizeof(path), "%s/bookmarks.txt", cacheDir);
  FsFile file;
  if (!storage.openWrite(path, file).ok()) {
    LOG_ERR(TAG, "Failed to export bookmarks.txt");
    return true;
  }

  char line[128];
  for (int i = 0; i < count; i++) {
    const Bookmark& b = bookmarks[i];
    int len = 0;
    if (type == ContentType::Epub || type == ContentType::Fb2) {
      len = snprintf(line, sizeof(line), "Ch %d, Page %d: %s\n", b.spineIndex + 1, b.sectionPage + 1, b.label);
    } else if (type == ContentType::Xtc) {
      len = snprintf(line, sizeof(line), "Page %u: %s\n", static_cast<unsigned>(b.flatPage + 1), b.label);
    } else {
      len = snprintf(line, sizeof(line), "Page %d: %s\n", b.sectionPage + 1, b.label);
    }
    if (len > 0) {
      file.write(reinterpret_cast<const uint8_t*>(line), static_cast<size_t>(len));
    }
  }
  file.close();

  return true;
}

int BookmarkManager::load(hal::Storage& storage, const char* cacheDir, Bookmark* bookmarks, int maxCount) {
  if (!storage.isMounted() || !cacheDir || !*cacheDir) return -1;

  char path[280];
  snprintf(path, sizeof(path), "%s/bookmarks.bin", cacheDir);

  FsFile file;
  const hal::SavedFile saved(path);
  if (!saved.openRead(file)) return saved.missing() ? 0 : -1;

  if (saved.size(file) < 1) {
    LOG_ERR(TAG, "Corrupted bookmarks file (too small)");
    file.close();
    return -1;
  }

  uint8_t cnt;
  if (file.read(&cnt, 1) != 1) {
    LOG_ERR(TAG, "Failed to read bookmark count");
    file.close();
    return -1;
  }

  int toLoad = cnt;
  if (toLoad > maxCount) toLoad = maxCount;
  if (toLoad > MAX_BOOKMARKS) toLoad = MAX_BOOKMARKS;

  if (toLoad > 0) {
    size_t expected = static_cast<size_t>(toLoad) * sizeof(Bookmark);
    if (saved.size(file) - 1 < expected) {
      LOG_ERR(TAG, "Corrupted bookmarks file (truncated)");
      file.close();
      return -1;
    }
    int bytesRead = file.read(reinterpret_cast<uint8_t*>(bookmarks), expected);
    if (bytesRead != static_cast<int>(expected)) {
      LOG_ERR(TAG, "Failed to read bookmarks data");
      file.close();
      return -1;
    }
    for (int i = 0; i < toLoad; i++) {
      bookmarks[i].label[sizeof(bookmarks[i].label) - 1] = '\0';
    }
  }

  if (!file.close()) return -1;
  LOG_DBG(TAG, "Loaded %d bookmarks", toLoad);
  return toLoad;
}

int BookmarkManager::findAt(const Bookmark* bookmarks, int count, ContentType type, int spineIndex, int sectionPage,
                            uint32_t flatPage) {
  for (int i = 0; i < count; i++) {
    if (type == ContentType::Epub || type == ContentType::Fb2) {
      if (bookmarks[i].spineIndex == spineIndex && bookmarks[i].sectionPage == sectionPage) {
        return i;
      }
    } else if (type == ContentType::Xtc) {
      if (bookmarks[i].flatPage == flatPage) {
        return i;
      }
    } else {
      if (bookmarks[i].sectionPage == sectionPage) {
        return i;
      }
    }
  }
  return -1;
}

}  // namespace papyrix

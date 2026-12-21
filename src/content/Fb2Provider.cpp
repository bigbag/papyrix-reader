#include "Fb2Provider.h"

#include <Utf8.h>

#include <cstring>

#include "../core/StorageLimits.h"

namespace papyrix {

Result<void> Fb2Provider::open(const char* path, const char* cacheDir, const std::function<bool()>& shouldAbort) {
  close();

  fb2.reset(new Fb2(path, cacheDir));

  bool cancelled = false;
  std::function<bool()> abort;
  if (shouldAbort) abort = [&] { return cancelled || (cancelled = shouldAbort()); };
  if (!fb2->load(abort, kMinOpenBookFreeBytes)) {
    const auto error = fb2->cacheFull() ? Error::CacheFull : Error::ParseFailed;
    fb2.reset();
    return ErrVoid(cancelled ? Error::Cancelled : error);
  }

  // Populate metadata
  meta.clear();
  meta.type = ContentType::Fb2;

  const std::string& title = fb2->getTitle();
  utf8SafeCopy(meta.title, sizeof(meta.title), title.c_str());

  const std::string& author = fb2->getAuthor();
  utf8SafeCopy(meta.author, sizeof(meta.author), author.c_str());

  const std::string& cachePath = fb2->getCachePath();
  strncpy(meta.cachePath, cachePath.c_str(), sizeof(meta.cachePath) - 1);
  meta.cachePath[sizeof(meta.cachePath) - 1] = '\0';

  // Cover path
  std::string coverPath = fb2->getCoverBmpPath();
  strncpy(meta.coverPath, coverPath.c_str(), sizeof(meta.coverPath) - 1);
  meta.coverPath[sizeof(meta.coverPath) - 1] = '\0';

  // FB2 uses file size, not pages (pages calculated during rendering)
  meta.totalPages = 1;  // The reader updates this value
  meta.currentPage = 0;
  meta.progressPercent = 0;

  return Ok();
}

void Fb2Provider::close() {
  fb2.reset();
  meta.clear();
}

uint32_t Fb2Provider::pageCount() const {
  if (!fb2) return 0;

  // Estimate pages based on file size
  constexpr size_t BYTES_PER_PAGE = 2048;
  size_t fileSize = fb2->getFileSize();
  return (fileSize + BYTES_PER_PAGE - 1) / BYTES_PER_PAGE;
}

uint16_t Fb2Provider::tocCount() const {
  if (!fb2) return 0;
  return fb2->tocCount();
}

Result<TocEntry> Fb2Provider::getTocEntry(uint16_t index) const {
  if (!fb2 || index >= fb2->tocCount()) {
    return Err<TocEntry>(Error::InvalidState);
  }

  const Fb2::TocItem item = fb2->getTocItem(index);

  TocEntry entry;
  utf8SafeCopy(entry.title, sizeof(entry.title), item.title.c_str());
  entry.pageIndex = item.sectionIndex;
  entry.depth = 0;

  return Ok(entry);
}

int Fb2Provider::getSectionCount() const {
  if (!fb2) return 0;
  return fb2->getSectionCount();
}

std::string Fb2Provider::getSectionCachePath(int sectionIndex) const {
  if (!fb2) return "";
  return fb2->getCachePath() + "/pages_" + std::to_string(sectionIndex) + ".bin";
}

int Fb2Provider::getSectionForTocEntry(int tocIndex) const {
  if (!fb2) return 0;
  return fb2->getSectionForTocEntry(tocIndex);
}

}  // namespace papyrix

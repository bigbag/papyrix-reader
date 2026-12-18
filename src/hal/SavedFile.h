#pragma once

#include <SDCardManager.h>

#include <string>

namespace papyrix::hal {

class SavedFile {
 public:
  explicit SavedFile(const char* path) : target_(path) {
    const size_t nameStart = target_.find_last_of('/') + 1;
    while (target_.size() - nameStart + 4 <= 255) {
      FsFile current = SdMan.open(target_.c_str());
      const bool live = current || SdMan.exists(target_.c_str());
      const std::string backup = target_ + ".bak";
      const bool backedUp = present(backup);
      if (live && !current && !SdMan.openFileForRead("SAVE", target_, current)) {
        readable_ = target_;
        target_.clear();
        return;
      }
      if (live && (current.size() || (!backedUp && readable_.empty()))) {
        readable_ = target_;
      } else if (backedUp) {
        readable_ = backup;
      }
      // After an interrupted FAT rename two names can share a cluster chain.
      // Keep both names intact. Write the next record in a separate slot.
      if (!(live && backedUp) && !present(target_ + ".tmp")) return;
      target_ += ".r";
    }
    target_.clear();
  }

  bool exists() const { return !readable_.empty(); }
  bool openRead(FsFile& file) const { return exists() && SdMan.openFileForRead("SAVE", readable_, file); }

  template <typename Write>
  bool save(Write write) const {
    if (target_.empty()) return false;
    const std::string backup = target_ + ".bak";
    const std::string tmp = target_ + ".tmp";
    FsFile file = SdMan.open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL);
    if (!file) return false;
    const bool written = write(file);
    if (!file.close() || !written) {
      SdMan.remove(tmp.c_str());
      return false;
    }
    const char* path = target_.c_str();
    if (present(target_) && !SdMan.rename(path, backup.c_str())) {
      if (!present(target_)) SdMan.rename(backup.c_str(), path);
      SdMan.remove(tmp.c_str());
      return false;
    }
    if (!SdMan.rename(tmp.c_str(), path)) {
      if (!present(target_)) {
        SdMan.rename(backup.c_str(), path);
        SdMan.remove(tmp.c_str());
      }
      return false;
    }
    SdMan.remove(backup.c_str());
    return true;
  }

 private:
  std::string target_;
  std::string readable_;

  static bool present(const std::string& path) { return SdMan.open(path.c_str()) || SdMan.exists(path.c_str()); }
};

}  // namespace papyrix::hal

#pragma once

#include <SDCardManager.h>

#include <string>

namespace papyrix::hal {

class SavedFile {
 public:
  explicit SavedFile(const char* path) : target_(path) {
    std::string slot = target_;
    const size_t nameStart = slot.find_last_of('/') + 1;
    while (slot.size() - nameStart + 4 <= 255) {
      FsFile current, backup, tmp;
      if (!probe(slot, current) || !probe(slot + ".bak", backup) || !probe(slot + ".tmp", tmp)) return;
      // exFAT syncs an empty destination before it links the first saved record.
      if (current && !current.size() && !backup && tmp && readable_.empty()) {
        readable_ = slot + ".tmp";
      } else if (current && (current.size() || (!backup && readable_.empty()))) {
        readable_ = slot;
      } else if (backup && (backup.size() || readable_.empty())) {
        readable_ = slot + ".bak";
      }
      if (!tmp && !(current && backup)) {
        if (!recovery_) live_ = current;
        break;
      }
      if (!recovery_) {
        // Interrupted FAT renames can leave two names for one cluster chain.
        // Leave these names intact. Only switch between independent files.
        recovery_ = true;
        FsFile marker, active;
        if (!probe(target_ + ".alt", marker)) return;
        alternate_ = marker;
        const std::string selected = target_ + (alternate_ ? ".r1" : ".r0");
        if (!probe(selected, active) || (alternate_ && !active)) return;
        if (active) {
          if (active.size() < sizeof(length_) || !active.seekSet(active.size() - sizeof(length_)) ||
              active.read(&length_, sizeof(length_)) != sizeof(length_) || !length_ ||
              length_ > active.size() - sizeof(length_))
            return;
          readable_ = selected;
          break;
        }
      }
      // Read older recovery chains. New saves never extend them.
      slot += ".r";
    }
    valid_ = true;
  }

  bool missing() const { return valid_ && readable_.empty(); }
  size_t size(FsFile& file) const { return length_ ? length_ : file.size(); }
  bool openRead(FsFile& file) const {
    return valid_ && !readable_.empty() && SdMan.openFileForRead("SAVE", readable_, file);
  }

  template <typename Write>
  bool save(Write write) const {
    if (!valid_) return false;
    if (recovery_) {
      const std::string inactive = target_ + (alternate_ ? ".r0" : ".r1");
      // Do not free the inactive chain before publication. Store the payload length at the end.
      FsFile file = SdMan.open(inactive.c_str(), O_WRONLY | O_CREAT);
      if (!file) return false;
      const bool written = write(file);
      const uint32_t length = file.position();
      const bool complete =
          written && (file.size() <= length + sizeof(length) || file.seekSet(file.size() - sizeof(length))) &&
          file.write(reinterpret_cast<const uint8_t*>(&length), sizeof(length)) == sizeof(length) && file.sync();
      if (!file.close() || !complete) return false;
      const std::string marker = target_ + ".alt";
      if (alternate_) return SdMan.remove(marker.c_str());
      FsFile select = SdMan.open(marker.c_str(), O_WRONLY | O_CREAT | O_EXCL);
      if (!select) return false;
      const bool synced = select.sync();
      return select.close() && synced;
    }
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
    if (live_ && !SdMan.rename(path, backup.c_str())) {
      if (SdMan.isMissing(path)) SdMan.rename(backup.c_str(), path);
      SdMan.remove(tmp.c_str());
      return false;
    }
    if (!SdMan.rename(tmp.c_str(), path)) {
      if (SdMan.isMissing(path)) {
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
  uint32_t length_ = 0;

  bool valid_ = false;
  bool live_ = false;
  bool recovery_ = false;
  bool alternate_ = false;

  static bool probe(const std::string& path, FsFile& file) {
    file = SdMan.open(path.c_str());
    return file || (!SdMan.exists(path.c_str()) && SdMan.isMissing(path.c_str())) ||
           SdMan.openFileForRead("SAVE", path, file) || SdMan.isMissing(path.c_str());
  }
};

}  // namespace papyrix::hal

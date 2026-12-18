#pragma once

#include <SDStartupError.h>
#include <SdFat.h>
#include <TargetConfig.h>
#include <WString.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class SDCardManager {
 public:
  SDCardManager();
  bool begin();
  papyrix::sd::StartupError startupError() const { return startupError_; }
  void end();
  bool ready() const;
  std::vector<String> listFiles(const char* path = "/", int maxFiles = 200);
  // Read the entire file at `path` into a String. Returns empty string on failure.
  String readFile(const char* path);
  // Low-memory helpers:
  // Stream the file contents to a `Print` (e.g. `Serial`, or any `Print`-derived object).
  // Returns true on success, false on failure.
  bool readFileToStream(const char* path, Print& out, size_t chunkSize = 1024);
  // Read up to `bufferSize-1` bytes into `buffer`, null-terminating it. Returns bytes read.
  size_t readFileToBuffer(const char* path, char* buffer, size_t bufferSize, size_t maxBytes = 0);
  // Write a string to `path` on the SD card. Overwrites existing file.
  // Returns true on success.
  bool writeFile(const char* path, const String& content);
  // Ensure a directory exists, creating it if necessary. Returns true on success.
  bool ensureDirectoryExists(const char* path);

  FsFile open(const char* path, oflag_t oflag = O_RDONLY);
  bool mkdir(const char* path, const bool pFlag = true) { return sd.mkdir(path, pFlag); }
  bool exists(const char* path);
  // Return true only if a directory lookup confirms that the path is absent.
  bool isMissing(const char* path);
  // Free space in bytes. Returns 0 when the card is not initialized or the
  // query fails. Read-only: safe to call before any write.
  uint64_t freeBytes();
  bool remove(const char* path) { return sd.remove(path); }
  bool rmdir(const char* path) { return sd.rmdir(path); }
  bool rename(const char* path, const char* newPath) { return sd.rename(path, newPath); }

  // Replace finalPath with tmpPath's contents. SdFat's rename() opens the
  // destination with O_EXCL and fails if it exists, so the target is removed
  // first. A power loss between remove and rename leaves no file rather than a
  // partial one, so readers see a complete file or none (defaults on load).
  bool commitFile(const char* tmpPath, const char* finalPath) {
    remove(finalPath);  // ignore failure: target may not exist on first write
    return rename(tmpPath, finalPath);
  }

  bool openFileForRead(const char* moduleName, const char* path, FsFile& file);
  bool openFileForRead(const char* moduleName, const std::string& path, FsFile& file);
  bool openFileForRead(const char* moduleName, const String& path, FsFile& file);
  bool openFileForWrite(const char* moduleName, const char* path, FsFile& file);
  bool openFileForWrite(const char* moduleName, const std::string& path, FsFile& file);
  bool openFileForWrite(const char* moduleName, const String& path, FsFile& file);
  bool removeMatchingFiles(const char* path, const std::function<bool(const char*)>& matches);
  using RemoveDirProgress = std::function<void(int filesDeleted)>;
  bool removeDir(const char* path, RemoveDirProgress progress = nullptr);

  static SDCardManager& getInstance() { return instance; }

 private:
  // Fallback for files whose names start with whitespace.
  // SdFat's parsePathName() strips leading spaces, so sd.open() can't find them.
  // This method opens the parent directory and scans entries with openNext()/getName()
  // which bypass parsePathName() and match the exact LFN on disk.
  bool openByDirScan(const char* path, oflag_t oflag, FsFile& file);

  static SDCardManager instance;

  bool initialized = false;
  papyrix::sd::StartupError startupError_ = papyrix::sd::StartupError::None;
#if PAPYRIX_CAP_SDMMC
  FsVolume sd;
#else
  SdFat sd;
#endif
};

#define SdMan SDCardManager::getInstance()

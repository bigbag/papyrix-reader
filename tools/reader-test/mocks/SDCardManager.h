#pragma once

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "SdFat.h"

class SDCardManager {
 public:
  SDCardManager() = default;
  bool begin() { return true; }
  bool ready() const { return true; }

  bool exists(const char* path) { return access(path, F_OK) == 0; }
  bool isMissing(const char* path) { return access(path, F_OK) != 0 && errno == ENOENT; }
  void setStoragePath(const std::string& path) { storagePath_ = path; }
  uint64_t freeBytes(uint64_t = 0) {
    std::error_code error;
    const auto space = std::filesystem::space(storagePath_, error);
    return error ? 0 : space.available;
  }

  FsFile open(const char* path, int mode = O_RDONLY) {
    FsFile file;
    file.open(path, mode);
    return file;
  }

  bool openFileForRead(const char* moduleName, const char* path, FsFile& file) {
    (void)moduleName;
    return file.open(path, O_RDONLY);
  }

  bool openFileForRead(const char* moduleName, const std::string& path, FsFile& file) {
    return openFileForRead(moduleName, path.c_str(), file);
  }

  bool openFileForWrite(const char* moduleName, const char* path, FsFile& file) {
    (void)moduleName;
    return file.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  }

  bool openFileForWrite(const char* moduleName, const std::string& path, FsFile& file) {
    return openFileForWrite(moduleName, path.c_str(), file);
  }

  bool remove(const char* path) { return ::remove(path) == 0; }

  bool rename(const char* oldPath, const char* newPath) { return ::rename(oldPath, newPath) == 0; }

  bool commitFile(const char* tmpPath, const char* finalPath) {
    remove(finalPath);
    return rename(tmpPath, finalPath);
  }

  using RemoveDirProgress = std::function<void(int filesDeleted)>;
  bool removeMatchingFiles(const char* path, const std::function<bool(const char*)>& matches) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) return !error;
    std::filesystem::directory_iterator it(path, error);
    for (; !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
      if (it->is_regular_file(error) && matches(it->path().filename().string().c_str()) &&
          !std::filesystem::remove(it->path(), error)) return false;
      if (error) return false;
    }
    return !error;
  }

  bool removeDir(const char* path, RemoveDirProgress progress = nullptr) {
    (void)progress;
    std::error_code error;
    std::filesystem::remove_all(path, error);
    return !error;
  }

  bool mkdir(const char* path) {
    struct stat st;
    if (stat(path, &st) == 0) return true;
    return ::mkdir(path, 0755) == 0;
  }

  bool ensureDirectoryExists(const char* path) { return mkdir(path); }

  static SDCardManager& getInstance() {
    static SDCardManager instance;
    return instance;
  }

 private:
  std::string storagePath_ = ".";
};

#define SdMan SDCardManager::getInstance()

#!/usr/bin/env python3
"""Check SDMMC volume mounts with the repository SdFat sources."""

import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

SPI_HARNESS = r'''
#include <cassert>
#include <BoardProfiles.h>
#include <SDStartupError.h>
#define LOG_INF(...)
#define LOG_ERR(...)
namespace papyrix::board {
struct HardwareIdentity {
  static HardwareIdentity instance() { return {}; }
  const auto& profile() const { return bootProfile(); }
};
}
using papyrix::sd::StartupError;
constexpr int SD_CARD_ERROR_CMD0 = 1, SD_CARD_ERROR_INVALID_CARD_CONFIG = 9, SHARED_SPI = 0;
struct {
  bool fail = true, active = false;
  bool begin(int sck, int miso, int mosi, int cs) {
    const auto& p = papyrix::board::bootProfile();
    assert(sck == p.display.sclk && miso == p.storage.spiMiso && mosi == p.display.mosi && cs == p.display.cs);
    active = true;
    return !fail;
  }
  void end() { active = false; }
} SPI;
struct SdSpiConfig {
  SdSpiConfig(int pin, int mode, uint32_t hz) {
    assert(pin == papyrix::board::bootProfile().storage.spiCs && mode == SHARED_SPI && hz == EXPECT_HZ);
  }
};
struct SDCardManager {
  bool initialized = false;
  StartupError startupError_ = StartupError::None;
  bool begin();
  void end();
  struct {
    int code = 0;
    bool card = false, volume = false;
    bool cardBegin(SdSpiConfig) { assert(SPI.active && !SPI.fail); return card; }
    bool volumeBegin() { assert(card); return volume; }
    int sdErrorCode() { return code; }
    void end() {}
  } sd;
};
@MOUNT@
int main() {
  SDCardManager m;
  auto fail = [&](int code, StartupError expected) {
    m.sd.code = code;
    assert(!m.begin() && m.startupError_ == expected);
  };
  fail(0, StartupError::Controller);
  assert(!SPI.active);
  SPI.fail = false;
  fail(SD_CARD_ERROR_CMD0, StartupError::NoResponse);
  fail(3, StartupError::Communication);
  m.sd.card = true;
  fail(3, StartupError::Communication);
  fail(0, StartupError::Filesystem);
  m.sd.volume = true;
  m.sd.code = 3;
  assert(m.begin() && m.startupError_ == StartupError::None);
}
'''

HARNESS = r'''
#include <SDStartupError.h>
#include <SdFreeSpace.h>
#include <core/StorageLimits.h>
using papyrix::sd::StartupError;
#include <FsLib/FsVolume.h>
#include <FsLib/FsFile.h>
#include <FatLib/FatFormatter.h>
#include <ExFatLib/ExFatLib.h>
#include <array>
#include <cassert>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <string>
#include <functional>
#include <WString.h>
void delay(unsigned) {}
#define PAPYRIX_CAP_SDMMC 1
#define LOG_INF(...)
#define LOG_ERR(...)
namespace papyrix::board {
struct HardwareIdentity {
  struct Profile { int storage = 0; } value;
  static HardwareIdentity& instance() { static HardwareIdentity identity; return identity; }
  const Profile& profile() const { return value; }
};
}
class Disk : public FsBlockDeviceInterface {
 public:
  std::array<uint8_t, 512> boot{};
  bool partitioned = false;
  bool formatted = true;
  bool generated = false;
  size_t writes = 0;
  size_t reads = 0;
  Sector_t blockedSector = ~Sector_t{0};
  unsigned allowedReads = 0;
  Sector_t lastRead = 0;
  std::unordered_map<Sector_t, std::array<uint8_t, 512>> image;
  Disk() {
    boot[0] = 0xEB; boot[1] = 0x3C; boot[2] = 0x90;
    std::memcpy(boot.data() + 3, "MSDOS5.0", 8);
    boot[11] = 0; boot[12] = 2; boot[13] = 2;
    boot[14] = 1; boot[16] = 2;
    boot[17] = 0; boot[18] = 2;
    boot[19] = 0; boot[20] = 64;
    boot[21] = 0xF8; boot[22] = 32;
    boot[24] = 32; boot[26] = 64;
    boot[36] = 0x80; boot[38] = 0x29;
    std::memcpy(boot.data() + 43, "TEST       ", 11);
    std::memcpy(boot.data() + 54, "FAT16   ", 8);
    boot[510] = 0x55; boot[511] = 0xAA;
  }
  StartupError failure = StartupError::None;
  bool invalidPartition = false;
  bool begin(int) { failure = StartupError::None; return true; }
  StartupError error() const { return failure; }
  bool isBusy() override { return false; }
  bool syncDevice() override { return true; }
  Sector_t sectorCount() override { return generated ? 0x800000 : 16385; }
  bool readSector(Sector_t sector, uint8_t* dst) override {
    ++reads;
    lastRead = sector;
    if (sector == blockedSector) {
      if (!allowedReads) { failure = StartupError::Communication; return false; }
      --allowedReads;
    }
    if (sector >= sectorCount()) return false;
    std::memset(dst, 0, 512);
    if (generated) {
      const auto found = image.find(sector);
      if (found != image.end()) std::memcpy(dst, found->second.data(), 512);
      return true;
    }
    if (!formatted) return true;
    const Sector_t start = partitioned ? 1 : 0;
    if (sector == start) {
      std::memcpy(dst, boot.data(), 512);
      dst[28] = start;
    }
    if (sector == start + 1 || sector == start + 33) {
      dst[0] = 0xF8;
      dst[1] = dst[2] = dst[3] = 0xFF;
    }
    if (partitioned && sector == 0) {
      dst[446 + 4] = 0x06; dst[446 + 8] = 1;
      if (invalidPartition) dst[446 + 9] = 64;
      dst[446 + 13] = 64;
      dst[510] = 0x55; dst[511] = 0xAA;
    }
    return true;
  }
  bool readSectors(Sector_t sector, uint8_t* dst, size_t n) override {
    for (size_t i = 0; i < n; ++i) {
      if (!readSector(sector + i, dst + 512 * i)) return false;
    }
    return true;
  }
  bool writeSector(Sector_t sector, const uint8_t* src) override {
    ++writes;
    if (!generated || sector >= sectorCount()) return false;
    assert(image.size() < 65536);
    std::memcpy(image[sector].data(), src, 512);
    return true;
  }
  bool writeSectors(Sector_t sector, const uint8_t* src, size_t count) override {
    for (size_t i = 0; i < count; ++i)
      if (!writeSector(sector + i, src + i * 512)) return false;
    return true;
  }
};
Disk sdmmc;
class SDCardManager {
 public:
  FsVolume sd;
  bool initialized = false;
  StartupError startupError_ = StartupError::None;
  bool begin();
  void end();
  bool isMissing(const char* path);
  uint64_t freeBytes(uint64_t stopAfterBytes = 0);
  FsFile open(const char* path) { return sd.open(path); }
  using RemoveDirProgress = std::function<void(int)>;
  bool removeDir(const char* path, RemoveDirProgress progress = nullptr);
  bool removeMatchingFiles(const char* path, const std::function<bool(const char*)>& matches);
};
@MOUNT@
@MISSING@
@CLEANUP@
struct Core {
  struct Storage {
    FsVolume& volume;
    struct Result { bool value; bool ok() const { return value; } };
    Result openDir(const char* path, FsFile& file) {
      return {file.open(&volume, path, O_RDONLY)};
    }
  } storage;
};
@SETTINGS_READER@

void checkSpaceBoundary(SDCardManager& manager, bool exfat) {
  constexpr uint64_t minimum = papyrix::kMinOpenBookFreeBytes;
  const auto base = exfat ? manager.sd.dataStartSector() : manager.sd.fatStartSector();
  const auto count = manager.sd.clusterCount();
  const auto clusterBytes = uint64_t{512} * manager.sd.sectorsPerCluster();
  const auto needed = minimum / clusterBytes;
  manager.end();
  assert(!manager.freeBytes(minimum));
  const unsigned perSector = exfat ? 4096 : 128;
  for (unsigned i = 0; i < (count + (exfat ? 0 : 2) + perSector - 1) / perSector; ++i)
    sdmmc.image[base + i].fill(0xff);
  const auto release = [&](uint32_t index) {
    if (exfat) {
      sdmmc.image[base + index / 4096][index % 4096 / 8] &= ~(1u << (index % 8));
    } else {
      const auto entry = index + 2;
      setLe32(sdmmc.image[base + entry / 128].data() + 4 * (entry % 128), 0);
    }
  };
  // Leave one cluster less than required. Split the space across both ends.
  release(64);
  for (unsigned i = 0; i < needed - 2; ++i) release(count - 1 - i);
  assert(manager.begin());
  assert(manager.freeBytes(minimum) == minimum - clusterBytes);
  manager.end();
  release(65);
  assert(manager.begin());
  assert(manager.freeBytes(minimum) == minimum);
  assert(manager.freeBytes() == minimum);
  manager.end();
  sdmmc.blockedSector = base + 1;
  assert(manager.begin());
  assert(manager.freeBytes(minimum + 1) == 0);
  sdmmc.blockedSector = ~Sector_t{0};
  assert(manager.freeBytes(minimum + 1) == minimum);
  manager.end();
}

int main() {
  SDCardManager manager;
  assert(manager.begin());
  assert(manager.sd.fatType() == 16);
  assert(manager.freeBytes(512) >= 512);
  assert(manager.freeBytes(papyrix::kMinOpenBookFreeBytes) == uint64_t{8143} * 1024);
  manager.end();
  sdmmc.partitioned = true;
  assert(manager.begin());
  manager.end();
  sdmmc.blockedSector = 1;
  assert(!manager.begin() && manager.startupError_ == StartupError::Communication);
  sdmmc.blockedSector = ~Sector_t{0};
  sdmmc.invalidPartition = true;
  assert(!manager.begin() && manager.startupError_ == StartupError::Filesystem);
  sdmmc.invalidPartition = false;
  sdmmc.formatted = false;
  const auto writes = sdmmc.writes;
  assert(!manager.begin());
  assert(manager.startupError_ == StartupError::Filesystem);
  assert(sdmmc.writes == writes);
  sdmmc.formatted = true;
  assert(manager.begin() && manager.startupError_ == StartupError::None);
  manager.end();
  for (bool exfat : {false, true}) {
    sdmmc.generated = true;
    sdmmc.image.clear();
    std::array<uint8_t, 512> scratch{};
    if (exfat) assert(ExFatFormatter{}.format(&sdmmc, scratch.data()));
    else assert(FatFormatter{}.format(&sdmmc, scratch.data()));
    assert(manager.begin());
    assert(manager.sd.fatType() == (exfat ? 64 : 32));
    const auto readsBefore = sdmmc.reads;
    sdmmc.blockedSector = (exfat ? manager.sd.dataStartSector() : manager.sd.fatStartSector()) + 1;
    const auto writesBefore = sdmmc.writes;
    assert(papyrix::openBookAllowed(manager.freeBytes(papyrix::kMinOpenBookFreeBytes)));
    assert(sdmmc.writes == writesBefore);
    assert(sdmmc.reads - readsBefore <= 12);
    sdmmc.blockedSector = ~Sector_t{0};
    assert(manager.freeBytes() > papyrix::kMinOpenBookFreeBytes);
    Core core{{manager.sd}};
    const char* settingsPath = "/.papyrix/apps/image-viewer.0";
    uint8_t settings[13] = {};
    size_t length = 0;
    assert(readSettingsFile(core, settingsPath, settings, sizeof(settings), length) == SettingsRead::Missing);
    assert(manager.isMissing(settingsPath));
    assert(manager.sd.mkdir("/.papyrix/apps", true));
    FsFile record;
    const uint8_t savedSettings[13] = {'I', 'V', 'S', '1', 1, 0, 0, 0, 2, 3, 4, 5, 6};
    assert(record.open(&manager.sd, settingsPath, O_CREAT | O_RDWR));
    assert(record.write(savedSettings, sizeof(savedSettings)) == sizeof(savedSettings));
    assert(record.close());
    for (const char* parent : {"/", "/.papyrix", "/.papyrix/apps"}) {
      manager.end();
      assert(manager.begin());
      FsFile directory;
      assert(directory.open(&manager.sd, parent, O_RDONLY));
      uint8_t entry;
      assert(directory.read(&entry, 1) == 1);
      const auto blocked = sdmmc.lastRead;
      assert(directory.close());
      manager.end();
      assert(manager.begin());
      sdmmc.blockedSector = blocked;
      const auto writesBeforeProbe = sdmmc.writes;
      assert(!manager.sd.exists(settingsPath));
      assert(!manager.isMissing(settingsPath));
      assert(readSettingsFile(core, settingsPath, settings, sizeof(settings), length) == SettingsRead::IOError);
      assert(sdmmc.writes == writesBeforeProbe);
      sdmmc.blockedSector = ~Sector_t{0};
      manager.end();
      assert(manager.begin());
      assert(readSettingsFile(core, settingsPath, settings, sizeof(settings), length) == SettingsRead::Valid);
      assert(length == sizeof(savedSettings) && !std::memcmp(settings, savedSettings, length));
    }
    assert(readSettingsFile(core, "/.papyrix/apps/missing", settings, sizeof(settings), length) == SettingsRead::Missing);
    assert(manager.isMissing("/.papyrix/apps/missing"));
    assert(!manager.isMissing(settingsPath));
    if (!exfat) {
      assert(manager.sd.mkdir("/long"));
      for (int i = 0; i < 13; ++i) {
        const std::string path = "/long/F" + std::to_string(i);
        assert(record.open(&manager.sd, path.c_str(), O_CREAT | O_RDWR) && record.close());
      }
      const char* marker = "/long/reading-stats.bin.alt";
      assert(record.open(&manager.sd, marker, O_CREAT | O_RDWR));
      assert(record.dirIndex() == 17 && record.close());
      FsFile directory;
      assert(directory.open(&manager.sd, "/long", O_RDONLY));
      uint8_t byte;
      assert(directory.read(&byte, 1) == 1);
      sdmmc.blockedSector = sdmmc.lastRead;
      sdmmc.allowedReads = 1;
      assert(directory.close());
      manager.end();
      assert(manager.begin());
      assert(!manager.isMissing(marker));
      assert(!sdmmc.allowedReads);
      manager.end();
      assert(manager.begin());
      sdmmc.allowedReads = 1;
      auto match = [](const char* name) { return !strcmp(name, "reading-stats.bin.alt"); };
      assert(!manager.removeMatchingFiles("/long", match));
      manager.end();
      assert(manager.begin());
      sdmmc.allowedReads = 1;
      assert(!manager.isMissing("/long/ missing.epub"));
      sdmmc.blockedSector = ~Sector_t{0};
      assert(manager.isMissing("/long/ missing.epub"));
      assert(manager.isMissing("/long/ F0"));
      assert(manager.sd.exists(marker));
      assert(manager.removeMatchingFiles("/long", match));
      assert(!manager.sd.exists(marker) && manager.sd.exists("/long/F0"));

      assert(manager.sd.mkdir("/images"));
      for (int i = 0; i < 4097; ++i) {
        const std::string path = "/images/I" + std::to_string(i);
        assert(record.open(&manager.sd, path.c_str(), O_CREAT | O_RDWR) && record.close());
      }
      int deleted = 0;
      assert(manager.removeDir("/images", [&](int n) { deleted = n; }));
      assert(deleted == 4097 && !manager.sd.exists("/images"));
    }
    std::array<uint8_t, 6000> written{}, readback{};
    for (size_t i = 0; i < written.size(); ++i) written[i] = uint8_t(i * 37 + i / 512);
    FsFile file;
    assert(file.open(&manager.sd, "round-trip.txt", O_CREAT | O_RDWR | O_TRUNC));
    assert(file.write(written.data(), written.size()) == written.size());
    assert(file.close());
    manager.end();
    assert(manager.begin());
    assert(file.open(&manager.sd, "round-trip.txt", O_RDONLY));
    assert(file.read(readback.data(), readback.size()) == int(readback.size()));
    assert(readback == written && file.read() == -1);
    assert(file.close());
    checkSpaceBoundary(manager, exfat);
  }
}
'''


def main():
    sdfat = ROOT / "lib/SdFat/src"
    sources = {
        "FatLib": "FatFile FatFileLFN FatFilePrint FatFileSFN FatName FatPartition FatVolume FatFormatter",
        "ExFatLib": "ExFatFile ExFatFilePrint ExFatFileWrite ExFatName ExFatPartition ExFatVolume ExFatFormatter",
        "FsLib": "FsFile FsNew FsVolume",
        "common": "FmtNumber FsCache FsDateTime FsName FsStructs FsUtf PrintBasic upcase",
    }
    source = (ROOT / "lib/SDCardManager/src/SDCardManager.cpp").read_text()
    start = source.index("bool SDCardManager::begin()")
    mount = source[start:source.index("bool SDCardManager::ready()", start)]
    missing = source[source.index("static bool lookupExactName("):source.index("bool SDCardManager::openByDirScan(")]
    cleanup = source[source.index("bool SDCardManager::removeMatchingFiles("):]
    image = (ROOT / "src/apps/ImageViewerApp.cpp").read_text()
    settings_reader = image[image.index("enum class SettingsRead"):image.index("static uint32_t settingsChecksum")]
    with tempfile.TemporaryDirectory(prefix="papyrix-sdmmc-mount-") as directory:
        path = Path(directory)
        frequency = next(line for line in source.splitlines() if line.startswith("constexpr uint32_t SPI_FQ"))
        (path / "spi.cpp").write_text(SPI_HARNESS.replace("@MOUNT@", frequency + "\n" + mount))
        for target, hz in (("STICKY", 20000000), ("XTEINK_C3", 40000000)):
            subprocess.run([
                os.environ.get("CXX", "c++"), "-std=c++17", f"-DPAPYRIX_TARGET_{target}=1",
                f"-DEXPECT_HZ={hz}", "-Ilib/BoardSupport/include", "-Ilib/EInkDisplay/include",
                "-Ilib/BatteryMonitor/include", "-Ilib/SDCardManager/include",
                "lib/BoardSupport/src/BoardProfiles.cpp", str(path / "spi.cpp"), "-o", str(path / "spi"),
            ], cwd=ROOT, check=True)
            subprocess.run([str(path / "spi")], check=True)
        (path / "mount.cpp").write_text(
            HARNESS.replace("@MOUNT@", mount).replace("@MISSING@", missing)
            .replace("@CLEANUP@", cleanup).replace("@SETTINGS_READER@", settings_reader))
        (path / "host.h").write_text(
            "#pragma once\nclass __FlashStringHelper;\ninline unsigned long millis() { return 0; }\n")
        command = [
            os.environ.get("CXX", "c++"), "-std=c++17", "-ffunction-sections", "-fdata-sections",
            "-DENABLE_ARDUINO_FEATURES=0", "-DENABLE_ARDUINO_SERIAL=0", "-DENABLE_ARDUINO_STRING=0",
            "-DUSE_BLOCK_DEVICE_INTERFACE=1", "-DSPI_DRIVER_SELECT=3", "-DUSE_UTF8_LONG_NAMES=1",
            "-DDESTRUCTOR_CLOSES_FILE=1", "-O1", f"-I{ROOT / 'test/mocks'}",
            f"-I{ROOT / 'lib/SDCardManager/include'}",
            f"-I{ROOT / 'src'}",
            "-include", str(path / "host.h"), f"-I{sdfat}", str(path / "mount.cpp"),
        ]
        command += [str(sdfat / folder / (name + ".cpp"))
                    for folder, names in sources.items() for name in names.split()]
        command += ["-Wl,--gc-sections", "-o", str(path / "mount")]
        subprocess.run(command, check=True)
        subprocess.run([str(path / "mount")], check=True)
    print("PASS: SD mounts, error-aware lookups, and cache cleanup with 4097 files")


if __name__ == "__main__":
    main()

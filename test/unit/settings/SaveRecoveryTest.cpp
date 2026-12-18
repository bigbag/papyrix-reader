#include <SDCardManager.h>

#include <cassert>

#include "MurphyM4SettingsFixture.h"
#include "config.h"
#include "content/ProgressManager.h"

using namespace papyrix;

int main() {
  assert(core.storage.init().ok());
  for (bool early : {false, true}) {
    SdMan.reset();
    Settings settings;
    auto save = [&] { return early ? settings.saveToFile() : settings.save(core.storage).ok(); };
    auto read = [&] {
      Settings saved;
      assert(early ? saved.load(core.storage).ok() : saved.loadFromFile());
      return saved.orientation;
    };
    settings.orientation = Settings::LandscapeCW;
    assert(save());
    settings.orientation = Settings::Inverted;
    SdMan.setWriteLimit(32);
    assert(!save() && read() == Settings::LandscapeCW);
    SdMan.setWriteLimit(65536);
    SdMan.setSyncResult(false);
    assert(!save() && read() == Settings::LandscapeCW);
    SdMan.setSyncResult(true);
    SdMan.setCloseResult(false);
    assert(!save() && read() == Settings::LandscapeCW);
    SdMan.setCloseResult(true);
    SdMan.setRenameFailOnCall(2);
    SdMan.queueRenameFailure(3, RenameFailMode::FailBeforeMutation);
    assert(!save() && read() == Settings::LandscapeCW);
    assert(save() && read() == Settings::Inverted);
    assert(!SdMan.exists(PAPYRIX_SETTINGS_FILE ".bak"));
  }

  constexpr char path[] = "/book/progress.bin";
  ProgressManager::Progress progress{3, 42, 0};
  auto save = [&] { return ProgressManager::save(core, "/book", ContentType::Epub, progress); };
  auto page = [&] { return ProgressManager::load(core, "/book", ContentType::Epub).sectionPage; };
  for (size_t step : {1, 2}) {
    for (auto mode : {RenameFailMode::FailBeforeMutation, RenameFailMode::FailAfterMutation}) {
      SdMan.reset();
      progress.sectionPage = 42;
      assert(save());
      progress.sectionPage = 55;
      SdMan.queueRenameFailure(step + 1, mode);
      const bool ok = save();
      if (step == 2 && mode == RenameFailMode::FailAfterMutation) {
        assert(page() == 55);
      } else {
        assert(!ok && page() == 42);
      }
      assert(save() && page() == 55);
    }
  }
  SdMan.reset();
  SdMan.registerFile("/book/progress.bin.bak", std::string("\3\0\12\0", 4));
  SdMan.registerFile(path, "");
  SdMan.setOpenFailCount(1);
  assert(page() == 10);
  SdMan.remove(path);
  SdMan.registerFile("/book/progress.bin.tmp", "short");
  assert(page() == 10);
  assert(save() && page() == 55);
  SdMan.reset();
  assert(save());
  SdMan.aliasFile(path, "/book/progress.bin.tmp");
  progress.sectionPage = 99;
  SdMan.failNextExists("/book/progress.bin.tmp");
  assert(save() && page() == 99);
  progress.sectionPage = 101;
  std::string interrupted = std::string(path) + ".r";
  for (int i = 0; i < 10; ++i) {
    SdMan.registerFile(interrupted + ".tmp", "short");
    interrupted += ".r";
  }
  assert(page() == 99);
  assert(save() && page() == 101);
  SdMan.reset();
  assert(save());
  SdMan.aliasFile(path, "/book/progress.bin.bak");
  progress.sectionPage = 100;
  assert(save() && page() == 100);
  SdMan.reset();
  Settings settings;
  assert(settings.saveToFile());
  SdMan.aliasFile(PAPYRIX_SETTINGS_FILE, PAPYRIX_SETTINGS_FILE ".bak");
  settings.pendingTransition = 2;
  assert(settings.saveToFile());
  Settings rebooted;
  assert(rebooted.loadFromFile() && rebooted.pendingTransition == 2);
  rebooted.pendingTransition = 1;
  assert(rebooted.saveToFile() && settings.loadFromFile() && settings.pendingTransition == 1);
}

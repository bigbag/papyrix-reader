#include "FileListState.h"

#include <Arduino.h>
#include <Display.h>
#include <FileIndex.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <SDCardManager.h>
#include <Utf8.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>
#include <new>

#include "../content/RecentBooksStore.h"
#include "../core/BootMode.h"
#include "../core/Core.h"
#include "../core/TrashPaths.h"
#include "../ui/Elements.h"
#include "../ui/ImageFileView.h"
#include "ThemeManager.h"

#define TAG "FILELIST"

namespace papyrix {

FileListState::FileListState(GfxRenderer& renderer)
    : renderer_(renderer),
      selectedIndex_(0),
      needsRender_(true),
      goRecent_(false),
      firstRender_(true),
      currentScreen_(Screen::Browse) {
  strcpy(currentDir_, "/");
  selectedPath_[0] = '\0';
}

FileListState::~FileListState() = default;

void FileListState::setDirectory(const char* dir) {
  if (dir && dir[0] != '\0') {
    strncpy(currentDir_, dir, sizeof(currentDir_) - 1);
    currentDir_[sizeof(currentDir_) - 1] = '\0';
  } else {
    strcpy(currentDir_, "/");
  }
}

void FileListState::enter(Core& core) {
  // An app can request a start directory (for example, /printouts from Printer)
  const bool requestedDir = core.pendingDirectory[0] != '\0';
  if (requestedDir) {
    setDirectory(core.pendingDirectory);
    core.pendingDirectory[0] = '\0';
  }
  LOG_INF(TAG, "Entering, dir: %s", currentDir_);

  // Preserve position when returning from Reader via boot transition
  const auto& transition = getTransition();
  const bool preservePosition = !requestedDir && transition.isValid() && transition.returnTo == ReturnTo::FILE_MANAGER;

  if (preservePosition) {
    // Restore directory from settings
    strncpy(currentDir_, core.settings.fileListDir, sizeof(currentDir_) - 1);
    currentDir_[sizeof(currentDir_) - 1] = '\0';
  }

  needsRender_ = true;
  goRecent_ = false;
  firstRender_ = true;
  currentScreen_ = Screen::Browse;
  selectedPath_[0] = '\0';

  loadFiles(core);

  const size_t count = entryCount();
  if (preservePosition && count > 0) {
    selectedIndex_ = std::min<size_t>(core.settings.fileListSelectedIndex, count - 1);

    FileEntryView selected{};
    if (!entryAt(selectedIndex_, selected) || strcasecmp(selected.name, core.settings.fileListSelectedName) != 0) {
      const size_t restoredIndex = findEntryByName(core.settings.fileListSelectedName);
      if (restoredIndex < count) selectedIndex_ = restoredIndex;
    }
  } else {
    selectedIndex_ = 0;
  }
}

void FileListState::exit(Core& core) {
  LOG_INF(TAG, "Exiting");
  fileIndex_.reset();
  std::vector<FileEntry>().swap(files_);
}

void FileListState::loadFiles(Core& core) {
  fileIndex_.reset();
  files_.clear();

  const auto canBufferEntries = [&] {
    return files_.capacity() >= IN_MEMORY_ENTRY_LIMIT ||
           IN_MEMORY_ENTRY_LIMIT * sizeof(FileEntry) <= heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) * 80 / 100;
  };

  listingResult_ = ListingResult::ReadError;
  if (canBufferEntries()) {
    files_.reserve(IN_MEMORY_ENTRY_LIMIT);
    listingResult_ = scanFiles(core);
  }

  if (listingResult_ != ListingResult::Complete) {
    std::vector<FileEntry>().swap(files_);
    fileIndex_.reset(new (std::nothrow) FileIndex());
    if (fileIndex_ && fileIndex_->open(currentDir_, acceptEntry)) {
      listingResult_ = fileIndex_->partial() ? ListingResult::Partial : ListingResult::Complete;
      LOG_INF(TAG, "Loaded %zu indexed entries", fileIndex_->size());
      return;
    }
    fileIndex_.reset();

    if (!canBufferEntries()) {
      listingResult_ = ListingResult::ReadError;
      LOG_ERR(TAG, "Insufficient heap to list %s", currentDir_);
      return;
    }

    files_.reserve(IN_MEMORY_ENTRY_LIMIT);
    listingResult_ = scanFiles(core);
    if (listingResult_ == ListingResult::ReadError) return;
    if (listingResult_ == ListingResult::Partial) {
      LOG_ERR(TAG, "Index failed for %s; showing only %zu entries", currentDir_, files_.size());
    }
  }

  std::sort(files_.begin(), files_.end(), [](const FileEntry& a, const FileEntry& b) {
    if (a.isDir != b.isDir) return a.isDir;
    return FsHelpers::naturalCompare(a.name.c_str(), b.name.c_str()) < 0;
  });
  LOG_INF(TAG, "Loaded %zu entries", files_.size());
}

FileListState::ListingResult FileListState::scanFiles(Core& core) {
  FsFile directory;
  const auto result = core.storage.openDir(currentDir_, directory);
  if (!result.ok() || !directory.isDirectory()) {
    LOG_ERR(TAG, "Failed to open dir: %s", currentDir_);
    directory.close();
    return ListingResult::ReadError;
  }

  char name[FileIndex::MAX_NAME + 1];
  bool nameReadFailed = false;
  while (true) {
    FsFile entry = directory.openNextFile();
    if (!entry) break;

    entry.getName(name, sizeof(name));
    const bool isDirectory = entry.isDirectory();
    entry.close();
    if (!name[0]) {
      nameReadFailed = true;
      continue;
    }
    if (!acceptEntry(name, isDirectory)) continue;

    if (files_.size() == IN_MEMORY_ENTRY_LIMIT) {
      directory.close();
      return ListingResult::Partial;
    }
    files_.push_back({name, isDirectory});
  }
  const bool complete = !nameReadFailed && directory.getError() == 0;
  directory.close();
  if (complete) return ListingResult::Complete;
  LOG_ERR(TAG, "Cannot read directory %s", currentDir_);
  return files_.empty() ? ListingResult::ReadError : ListingResult::Partial;
}

size_t FileListState::entryCount() const { return fileIndex_ ? fileIndex_->size() : files_.size(); }

bool FileListState::entryAt(size_t index, FileEntryView& out) {
  if (!fileIndex_) {
    if (index >= files_.size()) return false;
    out = {files_[index].name.c_str(), files_[index].isDir};
    return true;
  }

  if (!fileIndex_->entryAt(index, indexedEntry_)) return false;
  out = {indexedEntry_.name, indexedEntry_.isDir};
  return true;
}

size_t FileListState::findEntryByName(const char* name) {
  if (!name) return entryCount();
  if (fileIndex_) {
    const size_t row = fileIndex_->findRowByName(name);
    return row == SIZE_MAX ? entryCount() : row;
  }

  for (size_t i = 0; i < files_.size(); i++) {
    if (strcasecmp(files_[i].name.c_str(), name) == 0) return i;
  }
  return files_.size();
}

bool FileListState::acceptEntry(const char* name, bool isDir) {
  return name && !isHidden(name) && (isDir || isSupportedFile(name));
}

bool FileListState::isHidden(const char* name) {
  if (name[0] == '.') return true;
  if (FsHelpers::isHiddenFsItem(name)) return true;
  if (strncmp(name, "FOUND.", 6) == 0) return true;
  return false;
}

bool FileListState::isSupportedFile(const char* name) {
  if (FsHelpers::isImageFile(name)) return true;

  const char* ext = strrchr(name, '.');
  if (!ext) return false;
  ext++;  // Skip the dot

  // Case-insensitive extension check (matches ContentTypes.cpp)
  if (strcasecmp(ext, "epub") == 0) return true;
  if (strcasecmp(ext, "xtc") == 0) return true;
  if (strcasecmp(ext, "xtch") == 0) return true;
  if (strcasecmp(ext, "xtg") == 0) return true;
  if (strcasecmp(ext, "xth") == 0) return true;
  if (strcasecmp(ext, "txt") == 0) return true;
  if (strcasecmp(ext, "md") == 0) return true;
  if (strcasecmp(ext, "markdown") == 0) return true;
  if (strcasecmp(ext, "fb2") == 0) return true;
  if (strcasecmp(ext, "html") == 0) return true;
  if (strcasecmp(ext, "htm") == 0) return true;
  return false;
}

bool FileListState::isTrashDirectory() const { return trash::isPath(currentDir_); }

bool FileListState::isTrashRootEntry() {
  FileEntryView entry{};
  return isAtRoot() && entryAt(selectedIndex_, entry) && entry.isDir && trash::isDirectoryName(entry.name);
}

bool FileListState::buildSelectedPath(char* path, size_t pathSize) {
  FileEntryView entry{};
  if (!entryAt(selectedIndex_, entry) || currentDir_[0] == '\0') return false;

  const size_t dirLen = strlen(currentDir_);
  const char* separator = currentDir_[dirLen - 1] == '/' ? "" : "/";
  const int written = snprintf(path, pathSize, "%s%s%s", currentDir_, separator, entry.name);
  return written >= 0 && static_cast<size_t>(written) < pathSize;
}

bool FileListState::findVacantPath(Core& core, const char* directory, const char* filename, char* path,
                                   size_t pathSize) const {
  return trash::findVacantPath(path, pathSize, directory, filename, [&](const char* candidate) {
    auto exists = core.storage.exists(candidate);
    if (!exists.ok()) return trash::PathProbe::Failed;
    return *exists ? trash::PathProbe::Occupied : trash::PathProbe::Vacant;
  });
}

void FileListState::setupFileConfirm(Screen screen, const char* title, const char* question) {
  FileEntryView entry{};
  if (!entryAt(selectedIndex_, entry)) return;

  char line[ui::ConfirmDialogView::MAX_LINE_LEN];
  const size_t nameLength = strlen(entry.name);
  size_t length = utf8SafeCopy(line, sizeof(line) - 4, entry.name);
  if (length < nameLength) {
    line[length++] = '.';
    line[length++] = '.';
    line[length++] = '.';
  }
  line[length] = '\0';

  confirmView_.setup(title, question, line);
  currentScreen_ = screen;
  needsRender_ = true;
}

void FileListState::promptMoveToTrash() {
  setupFileConfirm(Screen::ConfirmMoveToTrash, tr(CONFIRM_TRASH), tr(MOVE_TO_TRASH_Q));
}

void FileListState::promptRestore() {
  setupFileConfirm(Screen::ConfirmRestore, tr(CONFIRM_RESTORE), tr(RESTORE_FILE_Q));
}

void FileListState::promptPermanentDelete() {
  setupFileConfirm(Screen::ConfirmPermanentDelete, tr(CONFIRM_DELETE), tr(DELETE_PERMANENTLY_Q));
}

void FileListState::promptDeleteDirectory() {
  setupFileConfirm(Screen::ConfirmDeleteDirectory, tr(CONFIRM_DELETE), tr(DELETE_FOLDER_Q));
}

void FileListState::executeConfirmedAction(Core& core) {
  const size_t sourcePathSize = isTrashDirectory() ? BufferSize::TrashPath : BufferSize::FilePath;
  if (!buildSelectedPath(selectedPath_, sourcePathSize)) {
    const char* failed = tr(DELETE_FAILED);
    if (currentScreen_ == Screen::ConfirmMoveToTrash) failed = tr(MOVE_TO_TRASH_FAILED);
    if (currentScreen_ == Screen::ConfirmRestore) failed = tr(RESTORE_FAILED);
    ui::centeredMessage(renderer_, THEME, THEME.uiFontId, failed);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    currentScreen_ = Screen::Browse;
    needsRender_ = true;
    return;
  }

  FileEntryView entry{};
  if (!entryAt(selectedIndex_, entry)) {
    currentScreen_ = Screen::Browse;
    needsRender_ = true;
    return;
  }

  const bool deletesDirectory = currentScreen_ == Screen::ConfirmDeleteDirectory;
  const bool destructive = currentScreen_ == Screen::ConfirmMoveToTrash ||
                           currentScreen_ == Screen::ConfirmPermanentDelete || deletesDirectory;
  const bool deletesActiveBook = core.settings.lastBookPath[0] != '\0' &&
                                 (deletesDirectory ? trash::containsPath(selectedPath_, core.settings.lastBookPath)
                                                   : strcmp(selectedPath_, core.settings.lastBookPath) == 0);
  if (destructive && deletesActiveBook) {
    ui::centeredMessage(renderer_, THEME, THEME.uiFontId, tr(CANNOT_DELETE_ACTIVE));
    vTaskDelay(1500 / portTICK_PERIOD_MS);
  } else {
    bool success = false;
    const char* status = tr(DELETE_FAILED);

    if (currentScreen_ == Screen::ConfirmMoveToTrash) {
      bool trashReady = false;
      if (trash::buildTrashParent(currentDir_, sizeof(currentDir_), selectedPath_)) {
        const auto exists = core.storage.exists(currentDir_);
        trashReady = exists.ok() && (*exists || core.storage.mkdir(currentDir_).ok());
      }

      if (trashReady && findVacantPath(core, currentDir_, entry.name, actionDestination_, sizeof(actionDestination_))) {
        ui::centeredMessage(renderer_, THEME, THEME.uiFontId, tr(MOVING_TO_TRASH));
        success = core.storage.rename(selectedPath_, actionDestination_).ok();
      }
      status = success ? tr(MOVED_TO_TRASH) : tr(MOVE_TO_TRASH_FAILED);
      if (success) {
        RecentBooksStore::instance().remove(selectedPath_);
      }
    } else if (currentScreen_ == Screen::ConfirmRestore) {
      const bool targetFound = trash::findRestorePath(
          actionDestination_, sizeof(actionDestination_), currentDir_, sizeof(currentDir_), selectedPath_, entry.name,
          [&](const char* parent) {
            if (strcmp(parent, "/") == 0) return true;
            const auto exists = core.storage.exists(parent);
            if (!exists.ok()) return false;
            if (*exists) {
              const auto directory = core.storage.isDirectory(parent);
              return directory.ok() && *directory;
            }
            return core.storage.mkdir(parent).ok();
          },
          [&](const char* candidate) {
            const auto exists = core.storage.exists(candidate);
            if (!exists.ok()) return trash::PathProbe::Failed;
            return *exists ? trash::PathProbe::Occupied : trash::PathProbe::Vacant;
          });
      if (targetFound) {
        ui::centeredMessage(renderer_, THEME, THEME.uiFontId, tr(RESTORING));
        success = core.storage.rename(selectedPath_, actionDestination_).ok();
      }
      status = success ? tr(RESTORED) : tr(RESTORE_FAILED);
    } else if (currentScreen_ == Screen::ConfirmPermanentDelete) {
      ui::centeredMessage(renderer_, THEME, THEME.uiFontId, tr(DELETING));
      success = core.storage.remove(selectedPath_).ok();
      status = success ? tr(DELETED) : tr(DELETE_FAILED);
      if (success) {
        RecentBooksStore::instance().remove(selectedPath_);
      }
    } else if (currentScreen_ == Screen::ConfirmDeleteDirectory) {
      ui::centeredMessage(renderer_, THEME, THEME.uiFontId, tr(DELETING));
      success = core.storage.rmdir(selectedPath_).ok();
      status = success ? tr(DELETED) : tr(DELETE_FAILED);
    }
    if (success && !deletesDirectory && FsHelpers::isImageFile(entry.name)) {
      ui::removeImageCache(selectedPath_);
    }

    ui::centeredMessage(renderer_, THEME, THEME.uiFontId, status);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
  }

  if (!trash::buildSourceParent(currentDir_, sizeof(currentDir_), selectedPath_)) {
    strcpy(currentDir_, "/");
  }
  loadFiles(core);
  const size_t count = entryCount();
  if (selectedIndex_ >= count) selectedIndex_ = count == 0 ? 0 : count - 1;
  currentScreen_ = Screen::Browse;
  needsRender_ = true;
}

void FileListState::deleteSelected(Core& core) {
  FileEntryView entry{};
  if (!entryAt(selectedIndex_, entry)) return;
  if (isTrashRootEntry()) {
    ui::centeredMessage(renderer_, THEME, THEME.uiFontId, tr(CANNOT_DELETE_TRASH));
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    needsRender_ = true;
    return;
  }
  switch (trash::deleteAction(entry.isDir, isTrashDirectory(), core.settings.recycleBinEnabled != 0)) {
    case trash::DeleteAction::MoveToTrash:
      promptMoveToTrash();
      break;
    case trash::DeleteAction::PermanentlyDelete:
      promptPermanentDelete();
      break;
    case trash::DeleteAction::PermanentlyDeleteDirectory:
      promptDeleteDirectory();
      break;
  }
}

StateTransition FileListState::update(Core& core) {
  Event e;
  while (core.events.pop(e)) {
    if (e.type == EventType::Tap) {
      if (currentScreen_ == Screen::ImageView) {
        const int action = ui::touch::semanticButtonBarIndex({e.touch.x, e.touch.y}, renderer_.getScreenWidth(),
                                                             renderer_.getScreenHeight(),
                                                             core.settings.frontButtonLayout == Settings::FrontLRBC);
        if (action == 0) {
          exitImageView(core);
        } else if (action == 2) {
          stepImage(core, -1);
        } else if (action == 3) {
          stepImage(core, 1);
        } else if (action < 0) {
          stepImage(core, e.touch.x < renderer_.getScreenWidth() / 2 ? -1 : 1);
        }
        continue;
      }

      if (currentScreen_ != Screen::Browse) {
        const auto layout = ui::confirmDialogBounds(renderer_, THEME, confirmView_);
        const auto hit = confirmView_.hitTest({e.touch.x, e.touch.y}, layout,
                                              core.settings.frontButtonLayout == Settings::FrontLRBC);
        if (hit == ui::ConfirmDialogView::Hit::Yes) {
          confirmView_.selection = 0;
          executeConfirmedAction(core);
        } else if (hit == ui::ConfirmDialogView::Hit::No || hit == ui::ConfirmDialogView::Hit::Back) {
          confirmView_.selection = 1;
          currentScreen_ = Screen::Browse;
          needsRender_ = true;
        } else if (hit == ui::ConfirmDialogView::Hit::Select) {
          if (confirmView_.isYesSelected()) {
            executeConfirmedAction(core);
          } else {
            currentScreen_ = Screen::Browse;
            needsRender_ = true;
          }
        }
        continue;
      }

      const int pageStart = getPageStartIndex();
      const int visibleCount =
          std::max(0, std::min(pageStart + getPageItems(), static_cast<int>(entryCount())) - pageStart);
      const auto hit = ui::fileListHitTest({e.touch.x, e.touch.y}, renderer_.getScreenWidth(),
                                           renderer_.getScreenHeight(), THEME.itemHeight + THEME.itemSpacing, pageStart,
                                           visibleCount, core.settings.frontButtonLayout == Settings::FrontLRBC);
      if (hit.type == ui::FileListHit::Type::Entry) {
        selectedIndex_ = static_cast<size_t>(hit.index);
        needsRender_ = true;
        openSelected(core);
      } else if (hit.type == ui::FileListHit::Type::Open) {
        openSelected(core);
      } else if (hit.type == ui::FileListHit::Type::Delete) {
        deleteSelected(core);
      } else if (hit.type == ui::FileListHit::Type::Back) {
        goBack(core);
      }
      continue;
    }
    switch (e.type) {
      case EventType::ButtonRepeat:
        if (currentScreen_ == Screen::ImageView) {
          if (e.button == Button::Up || e.button == Button::Left)
            stepImage(core, -1);
          else if (e.button == Button::Down || e.button == Button::Right)
            stepImage(core, 1);
        } else if (currentScreen_ == Screen::Browse) {
          if (e.button == Button::Up)
            navigateUp(core);
          else if (e.button == Button::Down)
            navigateDown(core);
        }
        break;

      case EventType::ButtonPress:
        if (currentScreen_ == Screen::ImageView) {
          switch (e.button) {
            case Button::Back:
              exitImageView(core);
              break;
            case Button::Left:
            case Button::Up:
              stepImage(core, -1);
              break;
            case Button::Right:
            case Button::Down:
              stepImage(core, 1);
              break;
            default:
              break;
          }
        } else if (currentScreen_ != Screen::Browse) {
          switch (e.button) {
            case Button::Up:
            case Button::Down:
            case Button::Left:
            case Button::Right:
              confirmView_.toggleSelection();
              needsRender_ = true;
              break;
            case Button::Center:
              if (confirmView_.isYesSelected()) {
                executeConfirmedAction(core);
              } else {
                currentScreen_ = Screen::Browse;
                needsRender_ = true;
              }
              break;
            case Button::Back:
              currentScreen_ = Screen::Browse;
              needsRender_ = true;
              break;
            default:
              break;
          }
        } else {
          switch (e.button) {
            case Button::Up:
              navigateUp(core);
              break;
            case Button::Down:
              navigateDown(core);
              break;
            case Button::Left:
              break;
            case Button::Right:
              deleteSelected(core);
              break;
            case Button::Center:
              openSelected(core);
              break;
            case Button::Back:
              goBack(core);
              break;
            case Button::Power:
              break;
          }
        }
        break;

      default:
        break;
    }
  }

  if (goRecent_) {
    goRecent_ = false;
    strcpy(currentDir_, "/");
    return StateTransition::to(core.settings.showRecents ? StateId::Recent : StateId::Home);
  }

  return StateTransition::stay(StateId::FileList);
}

void FileListState::render(Core& core) {
  if (!needsRender_) {
    return;
  }

  Theme& theme = THEME_MANAGER.mutableCurrent();

  if (currentScreen_ == Screen::ImageView) {
    renderImageView(core);
    needsRender_ = false;
    return;
  }

  if (currentScreen_ != Screen::Browse) {
    ui::render(renderer_, theme, confirmView_);
    confirmView_.needsRender = false;
    needsRender_ = false;
    return;
  }

  renderer_.clearScreen(theme.backgroundColor);

  // Title with page indicator
  const size_t count = entryCount();
  const bool partial = count && listingResult_ == ListingResult::Partial;
  const char* label = partial ? tr(PARTIAL_LIST) : tr(FILES);
  char title[48];
  if (getTotalPages() > 1) {
    snprintf(title, sizeof(title), "%s (%d/%d)", label, getCurrentPage(), getTotalPages());
  } else {
    strncpy(title, label, sizeof(title) - 1);
    title[sizeof(title) - 1] = '\0';
  }
  renderer_.drawCenteredText(partial ? theme.uiFontId : theme.readerFontId, 10, title, theme.primaryTextBlack, BOLD);

  // Empty state
  if (count == 0) {
    const char* message = listingResult_ == ListingResult::Complete ? tr(NO_FILES_FOUND) : tr(FOLDER_READ_ERROR);
    renderer_.drawText(theme.uiFontId, 20, 60, message, theme.primaryTextBlack);
    const char* backLabel = isAtRoot() ? (core.settings.showRecents ? tr(BOOKS) : tr(HOME)) : tr(BACK);
    ui::buttonBar(renderer_, theme, backLabel, "", "", "");
    renderer_.displayBuffer();
    needsRender_ = false;
    return;
  }

  // Draw current page of items
  constexpr int listStartY = ui::FileListHit::LIST_START_Y;
  const int itemHeight = theme.itemHeight + theme.itemSpacing;
  const int pageItems = getPageItems();
  const int pageStart = getPageStartIndex();
  const int pageEnd = std::min(pageStart + pageItems, static_cast<int>(count));

  for (int i = pageStart; i < pageEnd; i++) {
    FileEntryView entry{};
    if (!entryAt(static_cast<size_t>(i), entry)) continue;
    const int y = listStartY + (i - pageStart) * itemHeight;
    ui::fileEntry(renderer_, theme, y, entry.name, entry.isDir, static_cast<size_t>(i) == selectedIndex_);
  }

  FileEntryView selected{};
  const bool hasSelected = entryAt(selectedIndex_, selected);
  const char* backLabel = isAtRoot() ? (core.settings.showRecents ? tr(BOOKS) : tr(HOME)) : tr(BACK);
  const bool restoreSelected = hasSelected && isTrashDirectory() && !selected.isDir;
  ui::buttonBar(renderer_, theme, backLabel, restoreSelected ? tr(RESTORE) : tr(OPEN), "", tr(DELETE_BTN));

  if (firstRender_) {
    renderer_.displayBuffer(papyrix::hal::Display::HALF_REFRESH);
    firstRender_ = false;
  } else {
    renderer_.displayBuffer();
  }
  needsRender_ = false;
}

void FileListState::navigateUp(Core& core) {
  const size_t count = entryCount();
  if (count == 0) return;

  if (selectedIndex_ > 0) {
    selectedIndex_--;
  } else {
    selectedIndex_ = count - 1;  // Wrap to last item
  }
  needsRender_ = true;
}

void FileListState::navigateDown(Core& core) {
  const size_t count = entryCount();
  if (count == 0) return;

  if (selectedIndex_ + 1 < count) {
    selectedIndex_++;
  } else {
    selectedIndex_ = 0;  // Wrap to first item
  }
  needsRender_ = true;
}

void FileListState::openSelected(Core& core) {
  FileEntryView entry{};
  if (!entryAt(selectedIndex_, entry)) return;

  const size_t pathSize = isTrashDirectory() ? BufferSize::TrashPath : BufferSize::FilePath;
  if (!buildSelectedPath(selectedPath_, pathSize)) {
    return;
  }

  if (entry.isDir) {
    // Enter directory
    strncpy(currentDir_, selectedPath_, sizeof(currentDir_) - 1);
    currentDir_[sizeof(currentDir_) - 1] = '\0';
    selectedIndex_ = 0;
    loadFiles(core);
    needsRender_ = true;

    // Save directory for return after mode switch
    strncpy(core.settings.fileListDir, currentDir_, sizeof(core.settings.fileListDir) - 1);
    core.settings.fileListDir[sizeof(core.settings.fileListDir) - 1] = '\0';
    core.settings.fileListSelectedName[0] = '\0';
    core.settings.fileListSelectedIndex = 0;
  } else {
    if (isTrashDirectory()) {
      promptRestore();
      return;
    }

    if (FsHelpers::isImageFile(entry.name)) {
      currentScreen_ = Screen::ImageView;
      needsRender_ = true;
      return;
    }

    // Save position for return
    strncpy(core.settings.fileListDir, currentDir_, sizeof(core.settings.fileListDir) - 1);
    core.settings.fileListDir[sizeof(core.settings.fileListDir) - 1] = '\0';
    strncpy(core.settings.fileListSelectedName, entry.name, sizeof(core.settings.fileListSelectedName) - 1);
    core.settings.fileListSelectedName[sizeof(core.settings.fileListSelectedName) - 1] = '\0';
    core.settings.fileListSelectedIndex = static_cast<uint16_t>(std::min<size_t>(selectedIndex_, UINT16_MAX));

    // Select file - transition to Reader mode via restart
    LOG_INF(TAG, "Selected: %s", selectedPath_);
    showTransitionNotification(tr(OPENING_BOOK));
    saveTransition(BootMode::READER, selectedPath_, ReturnTo::FILE_MANAGER);
    vTaskDelay(50 / portTICK_PERIOD_MS);
    ESP.restart();
  }
}

void FileListState::goBack(Core& core) {
  if (strcmp(currentDir_, "/") == 0) {
    goRecent_ = true;
    return;
  }

  char child[FileIndex::MAX_NAME + 1] = {};
  if (!FsHelpers::toParentDir(currentDir_, child, sizeof(child))) {
    strcpy(currentDir_, "/");
  }

  loadFiles(core);
  const size_t count = entryCount();
  const size_t restored = child[0] ? findEntryByName(child) : count;
  selectedIndex_ = restored < count ? restored : 0;
  needsRender_ = true;
}

void FileListState::stepImage(Core&, int delta) {
  const int count = static_cast<int>(entryCount());
  if (count == 0) return;

  for (int step = 1; step <= count; step++) {
    const int index = ((static_cast<int>(selectedIndex_) + step * delta) % count + count) % count;
    if (index == static_cast<int>(selectedIndex_)) return;  // Only one image in the list

    FileEntryView entry{};
    if (!entryAt(static_cast<size_t>(index), entry) || entry.isDir) continue;
    if (!FsHelpers::isImageFile(entry.name)) continue;

    selectedIndex_ = static_cast<size_t>(index);
    needsRender_ = true;
    return;
  }
}

void FileListState::exitImageView(Core&) {
  currentScreen_ = Screen::Browse;
  firstRender_ = true;  // HALF_REFRESH clears image ghosting
  needsRender_ = true;
}

void FileListState::renderImageView(Core&) {
  const Theme& theme = THEME;
  const int viewportH = renderer_.getScreenHeight() - ui::IMAGE_VIEW_BUTTON_BAR_HEIGHT;
  const ui::ButtonBar buttons(tr(BACK), "", "<", ">");

  FileEntryView entry{};
  if (!entryAt(selectedIndex_, entry) || entry.isDir || !buildSelectedPath(selectedPath_, sizeof(selectedPath_))) {
    renderer_.clearScreen(theme.backgroundColor);
    ui::drawImageError(renderer_, theme, tr(IMAGE_OPEN_FAILED), buttons);
    renderer_.displayBuffer();
    return;
  }

  const std::string sourcePath = selectedPath_;
  if (ui::needsBmpConversion(sourcePath)) {
    ui::centeredMessage(renderer_, theme, theme.uiFontId, tr(CONVERTING));
  }

  const std::string bmpPath = ui::ensureRenderableBmp(sourcePath, renderer_.getScreenWidth(), viewportH, TAG);
  if (bmpPath.empty()) {
    renderer_.clearScreen(theme.backgroundColor);
    ui::drawImageError(renderer_, theme, tr(CONVERSION_FAILED), buttons);
    renderer_.displayBuffer();
    return;
  }

  if (!ui::renderImageFile(renderer_, theme, bmpPath, viewportH, buttons)) {
    renderer_.displayBuffer();
  }
}

int FileListState::getPageItems() const {
  const Theme& theme = THEME_MANAGER.current();
  constexpr int listStartY = ui::FileListHit::LIST_START_Y;
  constexpr int bottomMargin = 70;
  const int availableHeight = renderer_.getScreenHeight() - listStartY - bottomMargin;
  const int itemHeight = theme.itemHeight + theme.itemSpacing;
  return std::max(1, availableHeight / itemHeight);
}

int FileListState::getTotalPages() const {
  const size_t count = entryCount();
  if (count == 0) return 1;
  const int pageItems = getPageItems();
  return (static_cast<int>(count) + pageItems - 1) / pageItems;
}

int FileListState::getCurrentPage() const {
  const size_t pageItems = static_cast<size_t>(getPageItems());
  return static_cast<int>(selectedIndex_ / pageItems) + 1;
}

int FileListState::getPageStartIndex() const {
  const size_t pageItems = static_cast<size_t>(getPageItems());
  return static_cast<int>((selectedIndex_ / pageItems) * pageItems);
}

}  // namespace papyrix

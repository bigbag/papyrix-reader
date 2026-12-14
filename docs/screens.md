# UI Screens

These screenshots use the firmware View code, GfxRenderer, built-in fonts, and English text.
They use fixed sample data. They are not device photographs.

[User guide](user_guide.md) · [Project overview](../README.md)

## Generate the screens

```sh
make screens
python3 tools/screens/generate.py --check
python3 tools/screens/test_screens.py
```

The generator needs Linux, CMake, a C++17 compiler, and Python 3.8 or later.
It does not need a device or PlatformIO packages.
If QRCode is not installed in the firmware dependencies, the first configuration downloads its pinned release.
That download requires network access.
The first command builds the host capture tool and updates this page and its PNG files.
The second command renders them again and fails if the saved output differs.

Scene data lives in `tools/screens/ReaderScenes.cpp` and `tools/screens/SettingsScenes.cpp`.
Add a scene there when a View gains a new visible state, then run `make screens`.
Commit the scene change and its pictures together.
Both commands reject unexpected PNG files. Remove obsolete pictures after you remove or rename a scene.

The View components section also shows views that the current reader does not call.
The main book-page screenshot uses the current reader status bar and viewport margins.

## Layout profiles

The gallery shows each screen once. A touch example appears beside it only when the rendered pixels differ.
The main examples use the 480 by 800 button layout. Touch examples include their actual controls and reader edge markers.

The generator also checks the native 528 by 792 X3 layout. It does not save another copy of each screen for X3.
Redundant copies of registered scenes are removed when the gallery is generated.
Unknown files are not removed.

The captures do not test e-ink refresh, ghosting, physical buttons, or network services.

## Home and library

### Home

<img src="images/screens/x4/home.png" alt="Home" width="240">

`HomeView`

### Home without a book

<img src="images/screens/x4/home-empty.png" alt="Home without a book" width="240">

`HomeView`

### Files

<img src="images/screens/x4/files.png" alt="Files" width="240">

`FileListView`

### Empty folder

<img src="images/screens/x4/files-empty.png" alt="Empty folder" width="240">

`FileListView`

## Reader

### Chapters

<img src="images/screens/x4/chapters.png" alt="Chapters" width="240">

`ChapterListView`

### Bookmarks

<img src="images/screens/x4/bookmarks.png" alt="Bookmarks" width="240">

`BookmarkListView`

### Empty bookmarks

<img src="images/screens/x4/bookmarks-empty.png" alt="Empty bookmarks" width="240">

`BookmarkListView`

### Empty chapters

<img src="images/screens/x4/chapters-empty.png" alt="Empty chapters" width="240">

`ChapterListView`

### Book page

<img src="images/screens/x4/reader.png" alt="Book page" width="240">

Touch:

<img src="images/screens/touch/reader.png" alt="Book page with touch controls" width="240">

`Page + readerStatusBar`

### Reader menu

<img src="images/screens/x4/reader-menu.png" alt="Reader menu" width="240">

Touch:

<img src="images/screens/touch/reader-menu.png" alt="Reader menu with touch controls" width="240">

`ReaderMenuView`

### Book statistics

<img src="images/screens/x4/book-stats.png" alt="Book statistics" width="240">

`BookStatsView`

## View components

### ReaderStatusView component

<img src="images/screens/x4/reader-status-component.png" alt="ReaderStatusView component" width="240">

Touch:

<img src="images/screens/touch/reader-status-component.png" alt="ReaderStatusView component with touch controls" width="240">

`ReaderStatusView`

### CoverPageView component

<img src="images/screens/x4/cover.png" alt="CoverPageView component" width="240">

`CoverPageView`

## Apps and games

### Apps

<img src="images/screens/x4/apps.png" alt="Apps" width="240">

`AppMenuView`

### 2048

<img src="images/screens/x4/game-2048.png" alt="2048" width="240">

Touch:

<img src="images/screens/touch/game-2048.png" alt="2048 with touch controls" width="240">

`renderGame2048`

### Go

<img src="images/screens/x4/game-go.png" alt="Go" width="240">

Touch:

<img src="images/screens/touch/game-go.png" alt="Go with touch controls" width="240">

`renderGo`

### Lights Out

<img src="images/screens/x4/game-lights-out.png" alt="Lights Out" width="240">

Touch:

<img src="images/screens/touch/game-lights-out.png" alt="Lights Out with touch controls" width="240">

`renderLightsOut`

### Sokoban

<img src="images/screens/x4/game-sokoban.png" alt="Sokoban" width="240">

Touch:

<img src="images/screens/touch/game-sokoban.png" alt="Sokoban with touch controls" width="240">

`renderSokoban`

## Boot and sleep

### Starting

<img src="images/screens/x4/boot.png" alt="Starting" width="240">

`BootView`

### Sleep

<img src="images/screens/x4/sleep.png" alt="Sleep" width="240">

`SleepView`

### Sleep dark

<img src="images/screens/x4/sleep-dark.png" alt="Sleep dark" width="240">

`SleepView`

## Settings

### Settings

<img src="images/screens/x4/settings.png" alt="Settings" width="240">

`SettingsMenuView`

### Cleanup

<img src="images/screens/x4/settings-cleanup.png" alt="Cleanup" width="240">

`CleanupMenuView`

### System information

<img src="images/screens/x4/settings-system-info.png" alt="System information" width="240">

Touch:

<img src="images/screens/touch/settings-system-info.png" alt="System information with touch controls" width="240">

`SystemInfoView`

### Reader settings

<img src="images/screens/x4/settings-reader.png" alt="Reader settings" width="240">

Touch:

<img src="images/screens/touch/settings-reader.png" alt="Reader settings with touch controls" width="240">

`ReaderSettingsView`

### Screen settings

<img src="images/screens/x4/settings-screen.png" alt="Screen settings" width="240">

Touch:

<img src="images/screens/touch/settings-screen.png" alt="Screen settings with touch controls" width="240">

`ScreenSettingsView`

### Sleep images

<img src="images/screens/x4/settings-sleep-images.png" alt="Sleep images" width="240">

`SleepImageView`

### Device settings

<img src="images/screens/x4/settings-device.png" alt="Device settings" width="240">

`DeviceSettingsView`

### Settings confirmation

<img src="images/screens/x4/settings-confirm.png" alt="Settings confirmation" width="240">

`ConfirmDialogView`

### Firmware update progress

<img src="images/screens/x4/settings-firmware-progress.png" alt="Firmware update progress" width="240">

`FirmwareUpdateView`

## Utilities

### Message

<img src="images/screens/x4/message.png" alt="Message" width="240">

`MessageView`

### Confirmation

<img src="images/screens/x4/confirm.png" alt="Confirmation" width="240">

`ConfirmView`

### Keyboard

<img src="images/screens/x4/keyboard.png" alt="Keyboard" width="240">

`KeyboardView`

### Visible password

<img src="images/screens/x4/keyboard-visible.png" alt="Visible password" width="240">

`KeyboardView`

## Network

### Network mode

<img src="images/screens/x4/network-mode.png" alt="Network mode" width="240">

`NetworkModeView`

### Phone setup scan

<img src="images/screens/x4/wifi-phone-scanning.png" alt="Phone setup scan" width="240">

`WifiListView`

### Phone setup

<img src="images/screens/x4/wifi-phone.png" alt="Phone setup" width="240">

`WifiSetupView`

### Phone connected

<img src="images/screens/x4/wifi-phone-joined.png" alt="Phone connected" width="240">

`WifiSetupView`

### Hotspot shutdown failed

<img src="images/screens/x4/wifi-phone-stop-failed.png" alt="Hotspot shutdown failed" width="240">

`WifiSetupView`

### Saved networks

<img src="images/screens/x4/wifi-saved.png" alt="Saved networks" width="240">

`WifiMenuView`

### WiFi networks

<img src="images/screens/x4/wifi.png" alt="WiFi networks" width="240">

`WifiListView`

### Scanning for networks

<img src="images/screens/x4/wifi-scanning.png" alt="Scanning for networks" width="240">

`WifiListView`

### No networks found

<img src="images/screens/x4/wifi-empty.png" alt="No networks found" width="240">

`WifiListView`

### Connecting to WiFi

<img src="images/screens/x4/wifi-connecting.png" alt="Connecting to WiFi" width="240">

`WifiConnectingView`

### WiFi connection failed

<img src="images/screens/x4/wifi-failed.png" alt="WiFi connection failed" width="240">

`WifiConnectingView`

### WiFi connected

<img src="images/screens/x4/wifi-connected.png" alt="WiFi connected" width="240">

`WifiConnectingView`

### Web server

<img src="images/screens/x4/web-server.png" alt="Web server" width="240">

`WebServerView`

### Calibre transfer

<img src="images/screens/x4/calibre-transfer.png" alt="Calibre transfer" width="240">

`CalibreView`

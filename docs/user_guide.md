# PapyriX User Guide

This guide describes controls, navigation, and reading features for supported PapyriX devices.

See the [screen gallery](screens.md) for generated UI pictures and distinct touch layouts.

## 1. Hardware Overview

Use the firmware file for the device:

- X3/X4: `papyrix-xteink-c3.bin`
- X4 Pro: `papyrix-x4pro.bin`
- X4 v2 Classic: `papyrix-x4c.bin`
- Sticky: `papyrix-sticky.bin` for app updates
- Murphy M4: `papyrix-murphy-m4.bin` for app updates

X3, the original X4, and X4 v2 Classic have no touch input. X4 Pro, Sticky, and Murphy M4 have touch input. X4 Pro and M4 have a front light. Pro, Classic, Sticky, and M4 firmware images are not interchangeable.

For first installation, follow the [Sticky guide](sticky-specifications.md#installation) or the [Murphy M4 guide](murphy-m4-specifications.md#installation).

### Button and Touch Layout

X3/X4 bottom buttons are Back, Confirm, Left, and Right. The side controls are Power, Up, and Down. X4 v2 Classic has the same seven button actions.

X4 Pro has three physical buttons: Up, Down, and Power. X4 Pro has no physical Back, Confirm, Left, or Right buttons. Its capacitive Home key sends Back when released.

Sticky has Up, Down, and Power/AI buttons. It has no capacitive Home key. Touch supplies the other controls on Pro and Sticky. The Sticky Power/AI button uses the existing Power-button preferences.

M4 has Up1, Down2, and Power0 buttons with no physical Confirm or Home key. Its touch screen supplies menu and keyboard actions. The M4 Power button also uses the existing Power-button preferences.

X4 Pro, Sticky, and Murphy M4 use the same five active regions on the reading page:

![Reading page and five touch regions, with an inactive bottom center](images/reader-touch-zones.svg)

- **Previous / Next:** Tap a side region above the bottom strip to turn the page.
- **Menu:** Tap the center region above the bottom strip to open Reader Menu.
- **Back:** Tap the bottom-left corner to close the book and return to its source screen.
- **Confirm:** Tap the bottom-right corner to open Reader Menu.
- **Bottom center:** A tap has no action while the reading page is visible.

Four small edge tabs show the page-turn and bottom-corner controls. The tabs do not change the page layout or touch regions. The colored regions and labels appear only in this guide. The regions stay in the same positions when the status bar is hidden.

The side-button preference reverses Previous and Next only. Menus, lists, dialogs, the keyboard, and reader overlays accept direct taps. Full-screen reader overlays keep their own visible button bars. Swipe gestures work only on the 2048 game board. Reader and Settings use taps.

---

## 2. Power & Startup

### Power On / Off

To start or stop the device, **press and hold the Power button for half a second**. In **Settings** you can set the power button to start on a short press, not a long press.

### First Launch

When you start the device the first time, you see the **Home** screen.

> **Note:** On later restarts, the firmware opens the last book that you read (you can set this with **Startup Behavior** in Settings).

---

## 3. Screens

These generated examples use fixed sample data. See [Home and library](screens.md#home-and-library) in the full gallery for more screens.

<img src="images/screens/x4/home.png" alt="Generated Home screen" width="240">
<img src="images/screens/x4/files.png" alt="Generated file browser" width="240">

### 3.1 Home Screen

With cover:

![Home Screen: With cover](images/device.jpg)

Without cover:

![Home Screen: Without Cover](images/home-no-cover.jpg)

Empty:

![Home Screen: Empty](images/home-screen.jpg)


The Home Screen shows the title "PapyriX" at the top with a **battery indicator** in the top-right corner.

#### Book Display
The center of the screen shows the cover of the book that is open. The book title and author are below it.
- **No book open:** Shows "No book open"

#### Bottom Bar
Four buttons at the bottom of the screen:
- **Read** — Continue reading the current book
- **Books** — Open the Books screen (books that you opened before, with access to the file browser)
- **Apps** — Launcher for file transfer (WiFi/Calibre sync), the printer, and other apps
- **Settings** — Device settings

**Navigation:**
* Use **Left/Right** or **Volume Up/Down** to move between buttons
* Press **Confirm** to select

#### Apps

Apps lists three groups in this order:

1. File transfer: **WiFi Transfer**, **Calibre Sync**, **LocalSend**, **Printer**.
2. Common apps: **Image Viewer**, **Pomodoro**, **Clock**.
3. Games: **2048**, **Go**, **Lights Out**, **Sokoban**.

Two dashed lines separate the groups. Direction buttons select apps, not separator lines. Taps on the separator lines do nothing.

The menu reduces row height and spacing as needed to fit above the bottom actions.

### 3.2 Books (Recent) & File Selection

From the Home screen, press **Books** to open the Books screen.

#### Books (Recent)

The Books screen keeps a maximum of ten books that you opened before. It shows as many as fit on one screen. It orders them with the most recent first. Each row shows the title and author plus reading progress and collected reading time when this data is available.

- **Back:** Go back to the Home screen.
- **Open / Confirm:** Continue the selected book at its saved reading position.
- **Files / Left:** Open the file browser (below).
- **Info / Right:** Open Book Stats for the selected book. This shows Progress, Time read, and Sessions.
- **Cache / Left:** In Book Stats, select **Cache** and confirm. The reader rebuilds the cache when you open this book again. It keeps your reading position and bookmarks.
- Missing files are removed from the list.
- **Remove:** On Book Stats, select **Remove** and confirm **Remove from recent?**. This removes the book from Recent only. The book file and reading progress stay. Open the book again to add the entry.
- After you read a book that you opened from here, you go back to the Books screen.

#### File Browser

![File Browser](images/file-browser.jpg)

The Files screen is a folder and file browser.

- **Navigate:** Use **Up** and **Down** to move through folders and files.
- **Open:** Press **Confirm** to open the selected folder or book.

**Delete a file or folder**

Deleting a folder permanently removes all its contents. Files move to `/trash` by default. When **Settings → Device → Recycle bin** is off, file deletion is permanent. The browser protects the active book and folders that contain it.

1. Select the item.
2. Press **Right**.
3. Confirm the deletion.

**Restore a book**

The recycle bin keeps the book's original folder structure.

1. Open the book's folder inside `/trash`.
2. Select the book.
3. Press **Confirm**.
4. Confirm the restore action.

The device restores the book to its original folder. If it cannot recreate that folder, it restores the book to the SD card root.

**Delete a trashed book permanently**

You cannot restore the book after deletion.

1. Select the book inside `/trash`.
2. Press **Right**.
3. Confirm the deletion.

The browser protects the root `trash` folder. **Empty Trash** in the Cleanup menu permanently deletes its contents.

The reader supports FAT32 and exFAT SD cards. See [format behavior](#format-behavior) for supported file formats and limits.

> **Tip:** The device file browser does not support CJK filenames. Use exFAT for deep folder trees with supported non-Latin names. Back up the SD card before formatting it. See [Unicode filenames](webserver.md#unicode-filenames) for naming rules.

> **Note:** These folders are hidden from the file browser:
> - `System Volume Information`, `LOST.DIR`, `$RECYCLE.BIN` — OS system folders
> - `config` — PapyriX configuration files
> - `XTCache` — XTC format cache
> - `sleep` — Custom sleep screen images
> - `.papyrix` — Internal cache (dot-prefix hidden by default)

> **Note:** The reader uses an SD index for large folders. **Partial list** means that some entries are missing from the screen. **Folder read error** means that the reader cannot list the folder. Check the SD card and reopen the folder to try again.


### 3.3 Reading Screen

Text:

![Reading View: Text](images/reading-text.jpg)

Images:

![Reading View: Image](images/reading-image.jpg)

Arabic (RTL):

![Reading View: Arabic](images/reading-arabic.jpg)

Landscape:

![Reading View: Landscape](images/reading-landscape.jpg)

See [4. Reading Mode](#4-reading-mode) below for more data.

### 3.4 File Transfer (Sync)

You get file transfer from the Home screen. Open **Apps** and select **File Transfer**. This lets you upload new e-books to the device through WiFi or connect to Calibre.

When you go into the screen, the device asks you to select a network mode:

* **Recent:** Try saved networks in their saved order.
* **Setup via phone:** Use your phone to enter the WiFi network name and password.
* **Join Network:** Scan for available WiFi networks. Enter a password when required. The device uses a saved password if one exists.
* **Create Hotspot:** The device makes its own WiFi network. You can connect to it from your computer or phone.

The hotspot uses a 20 MHz channel. This limit does not apply when the reader joins a router.

Press **Back** (**Cancel**) during "Connecting..." to stop the attempt. **Recent** returns to network mode selection. Each saved network has a 15-second connection limit.

To set up WiFi from your phone:

1. Select **Setup via phone**. Scan the QR code or join **PapyriX-Setup** with the password on the reader.
2. Stay connected if the phone reports no internet access. If the setup page does not open, scan the second QR code or open `http://192.168.4.1/`.
3. Select a network or enter its name. Leave the password blank only for an open network. If a saved network changes from protected to open, forget it on the reader first.
4. Submit the form. The reader stops the hotspot and tries to connect. Check the result on the reader. Select **Retry** to start again or **Back** to cancel.
5. In **File Transfer**, choose whether to save a new or changed password. Select **No** or press **Back** to keep the previous password. In **Settings**, the reader saves the network after it connects.

The reader keeps up to eight networks. Each new network goes to the top of **Recent**. If the list is full, the new network replaces the last network in the list. This rule applies to all methods of adding a network. Phone setup saves open networks automatically.

On the reader, select **Show** to check a new password. Select **Hide** to hide it again. The reader does not show a saved password. Delete all of its characters to enable **Show** for a replacement. On the phone, use **Show password**.

![On-screen Keyboard](images/screens/x4/keyboard.png)

After the connection, your X4 starts a web server. See the [webserver docs](webserver.md) for how to connect and upload files.

> **Note:** When you exit File Transfer, the device restarts to get memory back that WiFi used.

### 3.5 Settings

The Settings screen has six categories in the same order on all supported devices. Reader, Screen, and Device are separate entries on the same level. Missing translations use the English fallback. Use the [locale examples](examples/locale/) for translated labels.

Reader, Screen, and Device settings use dashed lines between related groups. Unsupported settings stay hidden. Use **Up** and **Down** to move between settings. Group separators are not selectable.

#### Reader

Text and reading settings, in menu order:

- **Font Size** (default: Small)
  - Options: XSmall (12pt), Small (14pt), Normal (16pt), Large (18pt)
  - Text size for reading

- **Text Layout** (default: Standard)
  - Options: Compact, Standard, Large
  - Controls first-line indent and paragraph spacing:
    - **Compact:** No indent, no extra spacing (dense text)
    - **Standard:** Usual indent (em-space), small spacing between paragraphs
    - **Large:** Large indent, full line spacing between paragraphs

- **Line Spacing** (default: Normal)
  - Options: Compact, Normal, Relaxed, Large
  - Controls vertical spacing between lines in paragraphs:
    - **Compact:** Tighter line spacing (0.85×)
    - **Normal:** Standard line spacing (0.95×)
    - **Relaxed:** More space between lines (1.10×)
    - **Large:** Maximum line spacing (1.20×)
  - A change of line spacing can increase readability for different fonts and preferences

- **Paragraph Alignment** (default: Justified)
  - Options: Justified, Left, Center, Right
  - Text alignment for paragraphs (headers stay centered)

- **Hyphenation** (default: ON)
  - The reader uses Liang-pattern hyphenation for German, English, Spanish, French, Italian, Russian, and Ukrainian.
  - EPUB metadata selects the language.
  - The reader also uses soft hyphens in EPUB content.
  - It splits words that are too wide for a line at character boundaries.

- **Show Images** (default: ON)
  - Show book covers and embedded images in EPUB and FB2 books.
  - Turn this off to skip FB2 illustrations. EPUB can show [image placeholders](images.md#show-images) instead.

- **Status Bar** (default: Title)
  - Options: None, Title, Chapter, Filename.
  - **Title:** Shows the book title, battery, and page number.
  - **Chapter:** Shows the current chapter when available. Otherwise, it shows the book title.
  - **Filename:** Shows the file name on the SD card, including its extension.
  - **None:** Hides the status bar to give more space for book text.
  - Long titles and file names are shortened to fit the status bar.
  - The page indicator marks estimated totals with `~`. See [Status Bar](#status-bar).

- **Touch page turns** (X4 Pro, Sticky, and M4, default: ON)
  - Enable or disable taps in the previous-page and next-page zones.
  - Menu, Back, Confirm, and overlay controls stay active.
  - X3, X4, and X4 v2 Classic hide this setting.
  - Physical buttons stay active.

- **Hold to change chapter** (default: OFF)
  - Press or hold a page button to turn one page when you release it.
  - Enable this setting to change chapters with a held page button.
  - This setting starts off after an upgrade from an older version.
  - Menu controls, power-button actions, and cache preparation do not change.

- **Full Book Process** (default: OFF)
  - Prepare the whole book before reading. The reader reuses completed sections. XTC and XTCH do not need this step.
  - Press **Back** to cancel indexing and return to the previous screen without opening the book.
  - The [status bar](#status-bar) shows an exact total only when the reader knows the page count for every section.
  - All books require at least [20 MiB of free space](troubleshooting.md#full-sd-card) on the SD card, even with this setting off.

#### Screen

Display settings, in menu order:

- **Theme** (default: light)
  - Select from available themes (light, dark, or custom themes from the SD card)
  - Themes control colors, layout, and fonts
  - See [Customization Guide](customization.md) to make custom themes

- **Reading Orientation** (default: Portrait)
  - Options: Portrait, Landscape CW, Inverted, Landscape CCW
  - Screen orientation for reading

- **Text Anti-Aliasing** (default: OFF)
  - Turn this on for smoother text edges. BOE panels on X4 Pro and X4 v2 Classic use monochrome text even with this setting on.
  - Operates with builtin fonts and custom fonts converted with `--2bit`
  - Set to off for faster page turns and to remove the short "thick text" flash during transitions

- **Brightness** (X4 Pro and M4)
  - Adjust front-light brightness from 0 to 100 percent in steps of 5.
  - Zero turns the front light off.
  - A button press or tap does not restore a manually selected zero brightness.

- **Warmth** (X4 Pro and M4)
  - Adjust the cool/warm light mix from 0 to 100 percent in steps of 5.

- **Light timer** (default: OFF; X4 Pro and M4)
  - Options: Off, 30 seconds, 1 minute, 2 minutes, and 5 minutes.
  - Turn the light off after this period without button or touch activity.
  - Keep the selected brightness and warmth.
  - A button press or tap restores the light after a timeout.
  - The same input also performs its normal action.
  - This timer is separate from Auto Sleep. Wi-Fi activity does not reset it.

- **Smooth light** (default: OFF; X4 Pro and M4)
  - Fade the light on or off over approximately 0.5 seconds.
  - Apply this behavior at startup, timeout, input restore, manual on/off, and normal sleep.
  - Changes between nonzero brightness levels remain immediate when no fade is active.
  - Warmth changes remain immediate when no fade is active.
  - Very low brightness can change in steps.

These options apply in both Reader mode and UI mode. X3, X4, X4 v2 Classic, and Sticky hide all four front-light settings.

- **Pages Per Refresh** (default: 15)
  - Options: 1, 5, 10, 15, 30
  - Number of pages to turn before a full e-paper refresh (clears ghosting)

- **Sunlight Fading Fix** (default: OFF)
  - Powers down the display after each page refresh
  - Prevents screen fade in bright sunlight (UV exposure causes the SSD1677 driver IC to fade to white)
  - Adds approximately 100-200ms overhead for each page turn
  - Recommended for white X4 devices that you use outdoors

- **Sleep Screen** (default: Dark)
  - Options: Dark, Light, Custom, Cover, Keep Page
  - Which image to show when the device sleeps

- **Sleep Image** (default: Random; Custom mode only)
  - Open a full-screen list of valid BMP files in `/sleep/`.
  - Select a filename to use the same image each time the device sleeps.
  - Select **Random** to choose an image each time.

#### Device

Controls and device behavior, in menu order:

- **WiFi**
  - Open **Saved networks** to add or edit an SSID and password without a connection. If you already have eight networks, a new network replaces the last network in **Recent**. An edit does not remove another network.
  - Select a saved network to connect, edit, or forget it. Press **Left** or **Right** on the saved list to move it up or down.
  - **Recent** tries saved networks in the list order. A successful connection moves that network to the first position. You can change the order again.
  - **Setup via phone** opens [phone setup](#34-file-transfer-sync). The temporary hotspot does not give access to files.
  - **Join Network** scans for a network. **Create Hotspot** starts a WiFi access point.
  - A connection starts the file-transfer server. Leave the screen to stop WiFi.

- **Front Buttons** (default: B/C/L/R)
  - Options: B/C/L/R, L/R/B/C
  - **B/C/L/R:** Back, Confirm, Left, Right (default layout)
  - **L/R/B/C:** Left, Right, Back, Confirm (changed layout)

- **Side Buttons** (default: Prev/Next)
  - Options: Prev/Next, Next/Prev
  - **Prev/Next:** Volume Up = previous page, Volume Down = next page
  - **Next/Prev:** Volume Up = next page, Volume Down = previous page

- **Short Power Button** (default: Ignore)
  - Options: Ignore, Sleep, Page Turn, Bookmark
  - **Ignore:** Short press does nothing (long press for sleep)
  - **Sleep:** Short press puts the device to sleep
  - **Page Turn:** Short press goes to the next page while you read (useful for one-handed reading)
  - **Bookmark:** Short press bookmarks the current page while you read (shows a short notification)

- **Hardware batch** (M4 only, default: Batch 2)
  - Select the batch that matches the device.
  - The same choice controls touch calibration and the display temperature preset.
  - Confirm saves pending PapyriX settings, saves the batch, and restarts.
  - Cancel keeps the current batch and other pending settings.
  - If either save fails, an error appears and the device does not restart or apply the batch.
  - See the [M4 batch contract](murphy-m4-specifications.md#hardware-batches).

- **Startup Behavior** (default: Last Document)
  - Options: Last Document, Home
  - **Last Document:** Continue the last opened book on start
  - **Home:** Always start at the Home screen

- **Show Recents** (default: ON)
  - Options: OFF, ON
  - **ON:** The Home screen shows a **Books** button that opens the books that you opened before (with a **Files** button to browse the SD card).
  - **OFF:** The Home screen shows a **Files** button that opens the file browser. The device still records opened books. Enable this setting to show the history again. Book Stats remains available from the Reader Menu.

- **Auto Sleep Timeout** (default: 10 min)
  - Options: 5 min, 10 min, 15 min, 30 min, Never
  - Time with no activity before the device sleeps

- **Recycle bin** (default: ON)
  - Options: OFF, ON
  - **ON:** If you delete a file from the Files screen, the device moves it to `/trash`. You can restore it or delete it permanently.
  - **OFF:** If you delete a file from the Files screen, the device removes it permanently. Recovery is not available.
  - Folders are always deleted permanently with all their contents, for all values of this setting.

#### Cleanup

Maintenance actions for the device:

- **Clear Book Cache** — Delete all book caches, reading positions, and bookmarks on the card. To keep your positions and bookmarks, [clear one book instead](#books-recent).
- **Clear recent books** — Clear the Books history only. Book files, reading progress, bookmarks, caches, and reading statistics stay.
- **Empty Trash** — Permanently delete all contents of the recycle bin (`/trash`)
- **Clear Device Storage** — Erase internal flash storage (needs a restart)
- **Factory Reset** — Erase ALL data (caches, settings, WiFi credentials, fonts) and restart the device

#### Firmware Update

Use this procedure only to update an existing compatible PapyriX installation. Select the app image for the correct board and partition layout.

See [update compatibility](device-support-matrix.md#firmware-update-compatibility) for validation limits.

> **Do not switch off the device during an update.**
> **Do not remove the SD card during an update.**

You can use the **Firmware** tab in the [web server](webserver.md) instead of copying the image to the card.

1. Copy the correct app image to the SD card root as `/firmware.bin`.
2. Put the SD card in the device if you removed it.
3. Open **Settings → Firmware Update**.
4. Press **Run**.
5. Wait for the update to finish.

The device restarts after a successful update.

For a device that cannot open the UI, see [emergency recovery](troubleshooting.md#firmware-recovery). Do not remove power or the SD card during recovery.

#### System Info

See device data: firmware version, uptime, WiFi status, MAC address, free memory, internal disk use, SD card use

### 3.6 Calibre Wireless

Calibre Wireless lets you send books from **Calibre** (ebook management software) to your PapyriX Reader through WiFi.

#### Prerequisites

- [Calibre](https://calibre-ebook.com/) installed on your computer
- The two devices on the same WiFi network

#### Connecting to Calibre

1. From the Home screen, open **Apps** and select **Calibre Sync**
2. Connect to your WiFi network (the same as your computer)
3. The device shows its IP address and port (for example, `192.168.1.42:9090`)
4. The screen shows "Waiting for Calibre..."

#### In Calibre Desktop

1. Click **Connect/Share** in the toolbar
2. Select **Start wireless device connection**
3. Calibre finds your PapyriX Reader
4. Your device shows as "PapyriX Reader" (or your custom name)

#### Sending Books

After the connection:
1. Right-click a book in Calibre
2. Select **Send to device > Send to main memory**
3. The book transfers through WiFi to the `/Books/` folder of your reader

#### Bidirectional Sync

Calibre can also:
- **See your library** - See books that are already on your device
- **Delete books** - Remove books from the device from Calibre

#### Configuration

Change settings through `/config/calibre.ini` on your SD card:

```ini
[Settings]
device_name = PapyriX Reader
password =
```

- **device_name**: How your device shows in Calibre
- **password**: Optional password (must match the Calibre wireless device password)

For the full procedure, see the [Calibre Wireless Guide](calibre.md).

> **Note:** When you exit Calibre Wireless, the device restarts to get memory back that WiFi used.

### 3.7 Sleep Screen

![Sleep Screen](images/sleep-screen.jpg)

You can change the sleep screen. Put custom images in specified locations on the SD card:

- **Single Image:** Put a file named `sleep.bmp` in the root directory.
- **Multiple Images:** Make a `sleep` directory in the root of the SD card and put `.bmp` images in it. Valid images in this directory have priority over the `sleep.bmp` file. The default **Random** option selects an image each time the device sleeps.

> [!NOTE]
> You must set the **Sleep Screen** setting to **Custom** to use these images.

To select an image without Wi-Fi:

1. Open **Settings → Screen → Sleep Image**.
2. Use Up and Down to move between entries. Use Left and Right to change pages.
3. Press **Select**, or tap a filename, to save the choice and return.

The list shows eight entries per page. The first entry is **Random**. An asterisk marks the saved choice. **Back** returns without changing it. The list uses directory order. It excludes hidden files, subdirectories, and invalid BMP files.

All valid images remain available across pages. Large directories can take longer to load.

The device saves the filename across restarts. If the selected file is missing or invalid, the device selects a random valid image from `/sleep/`. If none is available, it tries `/sleep.bmp`, then shows the default sleep screen.

#### Image Parameters

- **Resolution:** 480 × 800 pixels for X4, 528 × 792 pixels for X3 (portrait mode)
- **Color depth:** 1-bit monochrome; 2- or 8-bit indexed color; 24- or 32-bit color
- **Format:** Uncompressed BMP (`BI_RGB`). The 32-bit format also accepts `BI_BITFIELDS`.
- **Unsupported:** 4-bit BMP
- **Display levels:** 4 grayscale (black, dark gray, light gray, white)

> [!TIP]
> - Use 8-bit grayscale images.
> - Larger images are scaled down. Aspect ratio stays the same.
> - All color images are converted to 4-level grayscale on the e-ink display.

> [!TIP]
> The **Cover** sleep screen option shows the cover of the book that is open when the device sleeps.

Cover mode:

![Sleep Screen: Cover](images/sleep-screen-cover.jpg)

> [!TIP]
> The **Keep Page** sleep screen option keeps the current book page visible while the device sleeps. It does not show a sleep screen. It is only available while you read. If you are not in a book, it uses the Light sleep screen.

### 3.8 Clock

Open **Apps → Clock**. If the device has valid time, Clock opens without a WiFi connection. If time is not set, Clock opens WiFi setup. Connect to a network to synchronize the time. Press **Back** in WiFi setup to return to Apps without synchronization.

Open **Menu** to change the clock face, time zone, time format, date format, NTP interval, or power mode. The available faces are **Big**, **Analog**, **Retro**, **Flip**, and **Day & Night**. Each face shows the date at the top and centers the clock in the usable screen area. **Day & Night** shows the sun below the time from 06:00 through 17:59 local time. At night, it shows the current lunar phase below the time and the phase name below the moon.

New installations use **Big**. Existing Clock settings keep **Retro** until you select another face.

Settings use a full-screen list. Each setting shows its current value on the right. The settings menu does not show the clock face or battery indicator. Press **Right** to select the next value. Press **Left** to select the previous value. Press **Back** to apply and save changes.

Saving settings does not request synchronization.

On touch devices, tap a setting row to select it. Tap `<` or `>` to change its value. Tap **Back** to save and return to the clock face. If a save fails, Clock keeps settings open and stops automatic standby. Check the SD card and press **Back** to try again. The previous saved settings remain intact.

Select **Sync Now** and press **Right** to synchronize immediately, even when the NTP interval is **Off**. The right button shows **Sync** on this row. Other settings show `<` and `>`. If no WiFi network is saved, Clock opens WiFi setup. Connect to a network to complete the synchronization.

**Mode** has two values:

- **Normal** keeps fast button and touch response. This is the default mode.
- **Power saving** saves settings and enters deep sleep after 15 seconds without input. The timeout also closes the settings menu. The clock wakes for each minute update.

In Power saving standby, press **Power** briefly to return to Clock controls. Other buttons and touch do not wake Clock. Touch and the front light are off during standby. The controls restore the normal light settings. USB does not change the selected mode.

Press **Back** to leave Clock. A normal restart does not reopen Clock automatically.

Automatic synchronization pauses while the settings menu is open. In Power saving mode, a due attempt runs after the menu closes for standby. Clock skips automatic synchronization when no WiFi network is saved. The **Off** NTP interval disables periodic synchronization. An unattended attempt allows up to 15 seconds for all connection attempts and 10 seconds for NTP. Success or failure schedules the next attempt at the selected interval.

While controls are open, the settings menu keeps panel power on and the CPU at full speed. Clock turns off panel power after each face update and synchronization status message. The image remains visible. Battery runtime has no verified rating. See the [device support matrix](device-support-matrix.md#clock-power-modes) for verification coverage.

### 3.9 Printer

Open **Apps → Printer**. The device becomes a driverless network printer.

If a WiFi network is saved, the app connects without asking. If no network is saved, or every saved network fails, the app opens the WiFi picker. The picker shows saved networks, a scan for new networks, and the hotspot option. The hotspot starts a WiFi access point named **PapyriX**.

After the app connects, the waiting screen shows the network name, the IP address, and the printer URI. Print from a computer or phone on the same network:

- **macOS**: Select **PapyriX** in the print dialog. You do not need a driver.
- **Windows 10/11**: Add the printer in **Settings → Printers & scanners**.
- **Linux**: The printer appears in CUPS. Add it manually with `lpadmin -p PapyriX -E -v ipp://<device-ip>:631/ipp/print -m everywhere`.
- **iPhone/iPad**: The printer appears in the print share sheet.
- **Android**: Use a print service that supports IPP Everywhere, for example the Mopria Print Service.

Each printed page saves to the `/printouts` directory on the SD card. Browse earlier printouts with **Left** and **Right** on the waiting screen. Printouts also appear in the **Image Viewer** app. One page prints per job. The maximum job size is 8 MB.

Press **Back** to stop the printer and shut the WiFi down.

### 3.10 LocalSend

Open **Apps → LocalSend**. The device becomes a LocalSend receiver.

LocalSend tries saved networks in order. Press **Back** during connection to [choose another network](localsend.md#start-the-receiver). If you join manually, select **Done** after the connection succeeds.

Send files or books from the LocalSend app on your computer or phone:

- Turn **Encryption** off in the LocalSend settings on the sender. The device uses plain HTTP.
- Select the device named **PapyriX** in the LocalSend app and send.

Received files save to the `/received` directory on the SD card. If a file with the same name exists, the new file gets a number suffix.

Press **Back** to stop the receiver and shut the WiFi down.

---

### 3.11 Pomodoro

Open **Apps → Pomodoro**. The screen shows the remaining minutes for the current period.

Press **Start** to begin a 25 minute focus period. Press **Pause** to stop the countdown. Press **Resume** to continue. Press **Reset** to return to a new focus period.

A short break lasts 5 minutes. A long break lasts 15 minutes. The long break follows every fourth completed focus period. Press **Skip** during a break to end that break. Manual then waits for **Start**. Auto starts the next period.

Open **Menu** to select **Manual** or **Auto**. Manual waits for **Start** at the end of each period. Auto starts the next period. Auto is the default. The device saves this choice.

The book cat marks a focus period. The cup cat marks a break. The colors follow the current theme.

Press **Back** to leave the app. The device discards the current timer. The timer does not run while you read or while the device sleeps.

### 3.12 2048

Open **Apps → 2048**. Merge equal tiles on the 4 by 4 board to reach 2048. Each move adds one tile only when the board changes. The score increases by the value of each merged tile. Select **Continue** at 2048 to keep playing.

On X3, X4, and X4 v2 Classic, press the direction buttons to move. On X4 Pro, Sticky, and Murphy M4, swipe from inside the board or tap an arrow below it. Available physical direction buttons also work. A held direction button does not repeat a move.

Use one finger and release it to make one move. Start the swipe inside the board. Swipes that start outside the board do not move tiles or leave the game. Wait for the screen update to finish before the next swipe.

**Back** leaves the game and returns to Apps. **Menu** opens **Resume** and **New game**. Press Up or Down to select a row, then Confirm to open it. Touch devices also accept row taps. Back closes the menu. New game requires confirmation before it replaces the current game.

The game requests a full screen refresh when it opens. Moves and New game use fast refresh requests. The game does not request a full refresh after a fixed number of moves. If old tile outlines remain visible, leave the game with Back and open it again.

The device keeps one unfinished game. It saves the board and score when you leave the app or when the device sleeps. Moves and menu changes do not write to the SD card. Opening 2048 restores the saved game. New game and game over remove the old save.

The game uses the configured Auto Sleep timeout. It does not change the startup screen. On touch devices, the game keeps the CPU active while the board is open to detect short swipes.

If a save fails, the game stays open. **Retry** tries again and completes the requested exit or sleep. **Cancel** keeps the current game open. **Discard changes** leaves without saving the latest moves. An old save can remain if a write or removal fails. A sudden power loss can lose all moves since the last exit or sleep.

### 3.13 Go

Open **Apps → Go**. You play Black on a 9 by 9 board. The device plays White. White receives 7.5 points of komi.

In the dark theme, a white outline marks Black stones.

On button-only devices, use the four direction buttons to select an intersection. Press and release **Confirm** to place a stone. Hold Confirm to open the menu without placing a stone. Press **Back** to return to Apps. A held direction button moves the cursor.

On touch devices, tap an intersection to select it. Tap **Place** to commit the move. Tap **Menu** to open the menu. Tap **Back** to return to Apps.

The menu provides **Resume**, **Pass**, **Resign**, **New game**, and **Save and exit**. Pass is available only on your turn. New game and Resign require confirmation. After a result, Confirm also opens the New game confirmation. Back returns to Apps from the result screen.

The game uses Tromp–Taylor play-out rules. A move captures opposing groups without a liberty. Suicide is permitted only when the resulting board does not repeat an earlier position. The repetition check includes the full saved game and the initial empty board.

Two consecutive passes end the game. Capture disputed stones before you pass. Each stone counts as one point. Each empty intersection reached by only one color also counts for that color. Captured stones do not add points. The device does not estimate or remove dead stones.

The app requires a writable SD card. It saves each completed move and pass with the full position history. Opening Go restores that game. If White has the turn, the device starts the opponent again. Opening the menu or entering sleep stops the current search.

Go requests fast screen refreshes, including on entry. The display driver can require a stronger refresh after startup or display recovery.

The opponent checks a five-second search budget between complete simulations. SD history reads, the last simulation, saving, and screen refresh can make a reply take longer. Slower devices analyze fewer continuations.

If a move cannot be saved, **Retry** tries the same move again. **Cancel** retains the previous complete position. An invalid save does not start a new game without confirmation. Select New game to replace it.

If the opponent cannot start, select **Retry**. Go keeps the saved position. You can also press **Back** to leave Go or put the device to sleep.

If a stop takes too long, **Cancel** keeps the game open. When the board is active, Go resumes White's turn after the old task stops.

### 3.14 Lights Out

Open **Apps → Lights Out**. Turn off every cell on the 5 by 5 board. Filled cells are on. Empty cells are off.

A move changes the selected cell and its neighbours above, below, left, and right. Every new board has a solution.

On button-only devices, use the direction buttons to move the cursor. The cursor stops at board edges. Press and release **Confirm** to toggle the selected cell. Hold Confirm to open the menu without a move. A held direction button moves the cursor.

On touch devices, tap a cell to select it. Tap **Toggle** to make the move. The bottom row provides **Back**, **Menu**, and **Toggle**. Swipes do nothing.

**Back** saves the game and returns to Apps. **Menu** or a held Confirm opens **Resume**, **New game**, and **Save and exit**. Back closes the menu. New game requires confirmation before it removes the previous save.

The device saves the board, cursor, and move count on exit or sleep. Moves stay in RAM until then. A solved board stays solved when you open it again. After a win, Confirm or the **New game** touch button asks to start another game.

The game uses the configured Auto Sleep timeout. If saving fails, **Retry** completes the requested exit or sleep. **Cancel** keeps the current game open. **Discard changes** leaves the previous save unchanged. A sudden power loss can lose moves since the last save.

Lights Out requests fast screen refreshes, including on entry. The display driver can require a stronger refresh after startup or display recovery.

### 3.15 Sokoban

Open **Apps → Sokoban**. Move the cat to push every box onto a target. You can push one box at a time. You cannot pull boxes or push through walls. A box with an X is not on a target. A box with a small square is on a target. A border around the cat marks a target under it.

The board uses square cells. It is centered in the available width and uses up to two thirds of the screen height.

The game includes 12 levels from Papwick under the [MIT license](../src/apps/PAPWICK_LICENSE). The levels use two to five boxes. All levels are available through **Choose level**.

On button-only devices, press a direction button to move one cell. Held buttons and swipes do not make extra moves. Press and release **Confirm** to undo. Hold Confirm to open the menu without undo.

On touch devices, use the four arrow buttons. Tap **Undo** to reverse a move. Tap **Menu** to open the menu. **Back** saves the game and returns to Apps on all devices.

The menu provides **Resume**, **Undo**, **Restart level**, **Choose level**, and **Save and exit**. Back closes the menu. Restart and changing an unfinished level require confirmation. No is selected by default.

The level picker shows four levels per page. Select **&lt;** or **&gt;** to change pages. Use the direction buttons and Confirm, or tap a row.

After a win, direction controls do not move the player. Confirm or **Next** starts the next level. After level 12, this action opens the level picker. Use **Undo** in the menu to reverse the winning move.

The device saves the current level, position, move count, push count, and up to 128 undo moves on exit or sleep. Undo history survives reopening the app. Moves stay in RAM until a save. A sudden power loss can lose progress since the last save.

Sokoban uses the configured Auto Sleep timeout. If saving fails, **Retry** completes the requested exit or sleep. **Cancel** retains the current game. **Discard changes** leaves without saving the latest moves. An unreadable save stays unchanged until you confirm its replacement.

Saves from the previous level pack cannot load in this version. On the load-error screen, select **Choose level** and confirm a replacement to start the new pack. Back and Retry keep the old save unchanged.

Sokoban requests fast screen refreshes, including on entry. The display driver can require a stronger refresh after startup or display recovery.

---

## 4. Reading Mode

See the [book page](screens.md#book-page) and [reader menu](screens.md#reader-menu) in the gallery for button and touch layouts. The touch example includes the reader edge markers.

<img src="images/screens/touch/reader.png" alt="Reading page with touch edge markers and an image placeholder" width="240">
<img src="images/screens/x4/reader-menu.png" alt="Reader menu over the book page" width="240">

Use the controls for your device. X3, X4, and X4 v2 Classic use buttons only. X4 Pro, Sticky, and Murphy M4 use touch and their physical page buttons.

| Action | Button devices: X3, X4, X4 v2 Classic | Touch devices: X4 Pro, Sticky, Murphy M4 |
|---|---|---|
| Previous page | Press **Left** or **Up** | Tap the left page zone or press **Up** |
| Next page | Press **Right** or **Down** | Tap the right page zone or press **Down** |
| Previous chapter (setting ON) | Hold **Left** or **Up** | Hold **Up** |
| Next chapter (setting ON) | Hold **Right** or **Down** | Hold **Down** |
| Open Reader Menu | Press **Confirm** | Tap the center menu zone or the bottom-right **Confirm** corner |
| Select a menu item | Use **Up/Down**, then press **Confirm** | Tap the item, or tap **Confirm** to select the highlighted item |
| Dismiss Reader Menu | Press **Back** | Tap **Back** or another point outside the popup, except **Confirm** |
| Close the book | Press **Back**, or select **Back** in Reader Menu | Tap the bottom-left **Back** corner while reading. X4 Pro also supports **Home**. |

The table shows the default page-button layout. The side-button preference can reverse the page actions. See [Button and Touch Layout](#button-and-touch-layout) for the touch zones.

**Hold to change chapter** is off by default in **Settings → Reader**. A held page button turns one page on release. Enable the setting to use the chapter shortcuts in the table. Normal page turns still cross chapter boundaries. Page buttons stay blocked while the reader prepares a missing page.

When you select a book from Home, Files, or Books, the reader shows **Opening book...**. With **Full Book Process** off, you can start reading before the reader prepares the whole book. Later, **Indexing...** can appear when you reach a page that is not ready.

X4 Pro also has a capacitive Home key. Release it to send the Back action. Sticky and Murphy M4 have no Home key, physical Back button, or physical Confirm button. Use the on-screen controls on these devices.

When **Touch page turns** is off, the page zones do not turn pages. Menu, Back, Confirm, and overlay controls stay active. This setting does not disable physical page buttons.

When **Short Power Button** is **Page Turn**, a short Power press goes to the next page. When it is **Bookmark**, a short Power press adds a bookmark.

### Status Bar

When **Settings → Reader → Status Bar** is not **None**, the bottom of the reading screen shows the battery, the selected title, chapter, or file name, and the page indicator on the right. The page indicator has three forms:

- **`123/456`** — the reader knows the exact total.
- **`123/456~`** — the reader estimates the total. The estimate can change as the reader prepares more pages.
- **`123/-`** — unknown. Content is still loading. Temporary.

EPUB and FB2 use a separate cache for each section. Finishing one chapter does not make the book total exact. **Book stats** shows **100%** only when the reader confirms the last readable page.

On touch devices, the left corner includes the battery and acts as **Back**. The right corner includes the page number and acts as **Confirm**. The center of the bottom strip has no action while reading. Hiding the status bar does not change these regions or the four control marks.

### 4.1 Reader Menu

On button devices, press **Confirm** to open Reader Menu. On touch devices, tap the center menu zone or the bottom-right **Confirm** corner. The menu is available on covers, text pages, and XTC/XTCH pages.

- **Chapters** — Open the Table of Contents / Chapter Selection screen
- **Bookmarks** — Open the Bookmarks overlay for the current book
- **Book stats** — Show Progress, total Time read, and Sessions for the current book
- **Back** (button devices only) — Close the book and return to the screen that opened it

Book Stats stays available here when **Show Recents** is off. On button devices, use **Up/Down** to highlight an item and **Confirm** to select it. On touch devices, tap the item or use the bottom-right **Confirm** corner to select the highlighted item.

The physical **Back** button closes the menu and returns to reading. The X4 Pro Home key does the same. On all touch devices, the bottom-left **Back** corner closes the menu. Tap another point outside the popup to return to reading, except the **Confirm** corner. These dismissal actions do not turn the page or close the book. To close the book, tap **Back** when the reading page is visible.

Back does not mean previous page, and Confirm does not mean next page.

X4 Pro and Murphy M4 show front-light controls above the navigation items:

- Tap the **Brightness** or **Warmth** bar to select a level from 0 to 100 percent. Tap **−** or **+** to change the level by 5 percentage points. Dragging is not supported.
- Brightness zero turns the light off. A warmth change does not turn an off light on.

Light changes keep the menu open. The timeout and smooth on/off options in **Settings > Screen** also apply here.

### 4.2 Bookmarks

The Bookmarks overlay lists all saved bookmarks for the current book, sorted by page position.

#### Controls

- **Back** — Close the bookmarks overlay
- **Go** — Go to the page of the selected bookmark
- **Add** — Bookmark the current page
- **Del** — Remove the selected bookmark

On button devices, use **Up/Down** to select a bookmark and **Confirm** to open it. **Left** adds a bookmark. **Right** deletes the selected bookmark. On touch devices, tap a bookmark to open it, or tap an on-screen action.

#### Details

- Each book can have up to **50 bookmarks**. The reader tells you if the list is full or the page already has a bookmark.
- Bookmark labels include the chapter title and page number (for example, "Chapter 1, p.42").
- You can also add bookmarks with the **Power button** when **Short Power Button** is set to **Bookmark** in Settings.
- The reader saves bookmarks on the SD card. If you see **Bookmarks not saved**, the changes are in memory only. The reader tries again when you close the book or put the device to sleep. If the warning appears again, the changes do not survive a restart.
- If the reader shows **Can't read bookmarks**, it leaves the saved list unchanged.
- Each book has its own set of bookmarks.

---

## 5. Chapter Selection Screen

This generated example shows a selected chapter. See the [chapter gallery](screens.md#chapters) for the full-size picture.

<img src="images/screens/x4/chapters.png" alt="Chapter list with the current selection" width="240">

![Table of Contents](images/table-of-contents.jpg)

Arabic (RTL):

![Table of Contents: Arabic](images/table-of-contents-arabic.jpg)

Available from the Reader Menu if you select **Chapters**. The screen header shows the book title.

1.  Use **Up** or **Down** (Volume Up / Volume Down) to highlight the chapter that you want.
2.  Use **Left** or **Right** to page up or page down through the list.
3.  Press **Confirm** to go to the selected chapter.
4.  *Or press **Back** to cancel and go back to your current page.*

---

## 6. Unsupported Content

### Format behavior

- EPUB 2 and EPUB 3 files (`.epub`) can contain two tables of contents. The reader uses NCX if it covers more sections than the EPUB navigation document. The chapter list supports up to 500 entries.
- The reader parses CSS `text-align`, `font-style`, `font-weight`, `text-indent`, margins, and `direction`. It does not support all CSS.
- The reader shows `<pre>`, `<code>`, `<tt>`, `<kbd>`, and `<samp>` in italic. The firmware has no monospace font.
- FB2 (`.fb2`) supports metadata, chapter navigation, text formatting, and embedded images. Books that exceed the [FB2 section limit](file-formats.md#supported-fb2-features) do not open.
- A `.fb2.zip` archive must contain one FB2 file, up to 64 MiB after extraction. Leave at least 20 MiB free on the SD card in addition to the extracted file size. Press **Back** or tap the bottom-left corner to cancel extraction.
- HTML (`.html`, `.htm`) shows standalone documents.
- Markdown (`.md`, `.markdown`) supports headings, bold, italic, and lists.
- Plain text uses `.txt` or `.text` files.
- XTC (`.xtc`) and XTCH (`.xtch`) contain pre-rendered pages.
- CJK fonts support book text only, not the UI. See [CJK fonts](fonts.md#cjk-fonts-chinesejapanesekorean).
- See [image formats and limits](images.md#supported-formats) for image restrictions.

* **Tables:** The reader shows EPUB, HTML and FB2 cell text in reading order without a grid.
* **Image formats:** EPUB and FB2 support JPEG, PNG, and BMP images. FB2 does not load external illustrations.

---

## 7. Customization

For the full procedure to make custom themes and add custom fonts, see the [Customization Guide](customization.md).

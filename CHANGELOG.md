

## v1.40.0 (2026-12-20)

*  Protect settings and reading records during interrupted SD saves [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Recognize BOE panels on X4 Pro and Classic without unverified grayscale waveforms [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Use a half refresh before grayscale images in Image Viewer and Files [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Refresh replaced EPUBs and let readers clear one book’s cache [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Limit SD SPI speed and Wi-Fi transmit power on Sticky [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Retry refused Wi-Fi scans before listing networks or starting phone setup [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Protect unread SD records and bound recovery after interrupted renames [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reject stale EPUB caches and report incomplete SD cleanup [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Recover the first SD save interrupted during exFAT rename [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Distinguish SD startup failures and display readable boot errors [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Shorten idle reader waits on GT911 touch interrupts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reserve 100% reading progress for the last confirmed book page [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Render embedded images in FB2 books [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Preserve SD startup diagnostics through Clock and display recovery [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bound GT911 retries while waiting for a ready touch report [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Tie book completion to the rendered layout and confirmed empty sections [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Preserve FB2 illustrations and reading progress across cache recovery [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Prevent a reader panic when cancelling FB2 image layout [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reuse FB2 chapter titles and read the list in one pass [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Clear the indexing message before a fast image refresh [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Read FB2 chapters directly from the book instead of copying them to SD [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep WiFi Transfer responsive during slow uploads and downloads [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep LocalSend responsive while connecting to saved WiFi networks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Index FB2 chapters and images during the metadata scan [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Write embedded FB2 images in full SD sectors [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Restore previous-page access to the cover after resuming FB2 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Target the EPUB anchor recovery test at the failed write [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Respect the FB2 declaration when an ASCII prefix hides legacy text [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reuse the FB2 encoding sample for the first XML block [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Stream EPUB entries without reopening the archive after sizing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Resolve EPUB chapter titles and menu selection in one TOC pass [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Skip a second foreground cache load only on confirmed absence [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bound EPUB indexing without a separate ZIP size lookup [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reject incomplete EPUB manifests before caching chapter order [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep EPUB books readable when navigation exceeds 500 entries [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Verify FB2 metadata and artwork against the current book [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Retry FB2 cover generation after temporary failures [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Sort and restore FB2 bookmarks by chapter and page [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep the first EPUB chapter when leaving the cover [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Preserve spaced XHTML assignments across read boundaries [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Adopt MITNC-1.0 for original PapyriX work [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Skip hidden HTML objects before extracting images or laying out pages [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Restore inherited text direction after nested HTML elements [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Cache EPUB illustrations by reading area size [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Resolve EPUB resource links relative to their source documents [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Match complete navigation tokens in EPUB attributes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Read EPUB archives with long ZIP comments [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep UTF-8 characters intact across FB2 word buffers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reject incomplete FB2 caches after layout cancellation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Paginate long FB2 paragraphs in bounded windows [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Read FB2 table cells in row order [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep FB2 introductions with the first child section [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Select each FB2 chapter once when XML entities share offsets [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Read FB2 middle names and pen names [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Select FB2 covers by filename before folder and embedded artwork [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Restore the displayed page behind reader overlays after background parsing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reduce per-pixel division in PNG decoding [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Build firmware and host tests from the local optimized pngle decoder [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Stop scanning the SD card once a book has enough free space [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Avoid rereading the EPUB spine for each contents link [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Write EPUB metadata in full SD sectors [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Batch EPUB spine writes during OPF parsing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Batch EPUB contents writes while resolving chapter links [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep the opening notification until the first reader frame [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Distinguish cancelled ZIP and image work from I/O failures [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Keep page cache cancellation distinct from parser failure [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.39.0 (2026-12-14)

*  main: Release app working memory on exit [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Release the ESP-NETIF timer when C3 Wi-Fi stops [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Stop the C3 event worker between Wi-Fi sessions [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Stop the Wi-Fi event worker on X4 Pro [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Correct Wi-Fi restart and settings size checks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Preserve readable pages when images fail [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Preserve reading position during EPUB cache recovery [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Add Wi-Fi setup by phone and manage recent networks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.38.2 (2026-11-24)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Stop the reset pin from powering Sticky's display in sleep [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Set Sticky GT911 bus to 400 kHz before reset to stop USB phantoms [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.38.1 (2026-11-19)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Add USB installation and update commands for Sticky [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.38.0 (2026-11-15)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Add Lights Out with saved games [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Sokoban game [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.37.2 (2026-11-12)

*  Add chapter jumps on hold. Issue #174 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add settings groups with dashed separators [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Correct WiFi transfer connections and HTTP parsing. Issue #177 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.37.1 (2026-11-09)

*  Correct WiFi transfer stalls and memory leaks. Issue #177 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.37.0 (2026-11-07)

*  Fix docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Move mini-app lifecycle into a shared library [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  feature/go-9x9: Add offline 9x9 Go against the device [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Correct RTC pulls for S3 power-button wake [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.36.0 (2026-11-01)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Clock power modes on all supported boards [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add a sleep image picker with saved selection. Issue #157 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  feat: Add 2048 game with touch controls and resume [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.35.0 (2026-10-27)

*  Add front-light controls and tap dismiss to Reader Menu [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Add touch reader controls and edge tabs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Add front light timeout and smooth transitions [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Accept compatible firmware without board tags [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Replace X3 detection with the FreeInk stock probe [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.34.0 (2026-10-26)

*  Keep the last book when another book fails to open [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Stop saves after failed loads to keep reading history [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add recovery for missing EPUB tables of contents [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add browser caching for the web page [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Correct bit depth detection to read legacy XTC books [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add progressive JPEG support on S3 devices [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add EPUB cover discovery with cover page image selection [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add reTerminal Sticky device support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Murphy M4 support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Correct indexing on cached backward chapter jumps [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  fix/epub-continuous-chapters: Replace virtual EPUB sections [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  fix/reader-cache-wait: Keep reader responsive during cache preparation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  fix/epub-css-rule-cache: Add a cache for parsed EPUB CSS rules [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Correct EPUB bounds and touch reader navigation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.33.2 (2026-10-21)

*  Refuse to open a book when SD space is low. Issue #171 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add the BQ27220 design-capacity load for X3 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Enable bulk SPI transfers for SD card reads [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Skip HTML hidden attribute content in EPUB parser [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  POWER_ON only after real panel power-off on X3 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Vendor patched SdFat and add cache-invalidation test [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Return no bitmap for glyph with zero bytes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Stop data loss in uploads and paginated books [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.33.1 (2026-10-05)

*  Add manual removal from recent books. Issue #161 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add PSRAM caches for S3 readers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Pomodoro mini app [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add USB port selector for X4 Classic flash target [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Set Pomodoro default startMode to Auto and throttle CPU in overlay [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  USB, input, and Calibre fixes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.33.0 (2026-09-27)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  fix/upload-memory-compatibility: Stream uploads and limit RAM [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add original filename to the reader status bar. Issue #169 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.32.1 (2026-09-23)

*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.32.0 (2026-09-23)

*  Add X4 v2 Classic support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix button presses during display refresh [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add saved Wi-Fi network management with edit, reorder, and forget [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.31.0 (2026-09-18)

*  Set cover size limits for each display [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add driverless network printer app [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add the LocalSend receiver app for file transfer [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add LocalSend and Printer logos [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add image viewing with cached conversion to the file manager [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add a FileManager support on UI for Printer and LocalSend [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  main: Stop ZIP underflow and rejected sleep loops [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Correct FileList Back to select the previous folder [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump bersion [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.30.0 (2026-09-13)

*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add clock themes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add new logo and simplify boot/sleep screens [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Correct the Day and Night Moon display [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.29.0 (2026-09-08)

*  Add support for X3 UC8279. Issue #160 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  X3: Add UC8253 half-refresh scrub waveform [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Block menu on the cover page [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Log render time on grayscale display [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  X3: Use full-frame refresh for window updates [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add shared hardware support for X3, X4, and X4 Pr [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add SDMMC fallback for whole-device FAT16 and reset idle timer on sleep failure [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Defer Clock settings save and NTP sync to Back button [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Use fast refresh for Clock app [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Correct Clock power and sync behavior [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.28.2 (2026-08-25)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.28.1 (2026-08-25)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bookmarks: Increase per-book limit to 50. Issue 159 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.28.0 (2026-08-21)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix firmware input and task safety [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix cache and transition safety. Fix persistence and ZIP validation issues. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix parser, cache, and reading-state failure paths [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Files: Restore recursive deletion and add recycle-bin toggle [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Logging: Stabilize USB serial startup [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Fix page caching and add persistent Home thumbnails [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  XTC: Stream page planes with bounded memory [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  XTC: Stream cover generation with bounded memory and retryable failures [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ImageConverter: Convert BMP sidecars to canonical 1-bit covers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Cpu: Serialize throttle transitions with performance locks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Tests: Harden storage mock and cover ReaderState/ContentHandle paths [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Cleanup: Untrack bytecode and make reader-test thumbnail mock configurable [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  XTC: Balance cover grayscale threshold to keep scanned backgrounds white [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  XTC: Restore original cover threshold and regenerate stale 2-bit artifacts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Correct decoder, cache and stats file errors [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  fix: check decoder data, web paths, and settings writes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Rewrite README and guides in STE100 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.27.0 (2026-08-05)

*  Add recycle bin. Issue #151 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix state registry capacity for error state. Issue #156 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Harden fixed capacities against enum drift [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix untrusted parsers and clear status-bar ~ for empty sections [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix XTC parsing and page metric regressions [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add per-book reading statistics [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix localized text overflow [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add SD-backed indexing for large directories [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Reuse framebuffer memory for EPUB and FB2 parsing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Support Unicode filenames in Web UI. Issue #155 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.26.2 (2026-07-21)

*  ImageViewer: Add 2-bit grayscale rendering. Issue #149 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  XTC: Force base refresh before grayscale pages [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.26.0 (2026-07-14)

*  Add Recent Books. Issue #141 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeView: Fix tr() macro expansion with ternary operator [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Fix TOC skipped permanently on low heap. Issue #148 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  AppLauncher: Ignore ButtonRepeat in app and overlay modes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.25.0 (2026-07-13)

*  Add Sleep 'Keep Page' mode. Issue #145 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.24.4 (2026-07-13)

*  Stability: Atomic SD writes and OOM-safe image paths [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Apply CSS block-level margins and padding to page layout. Issue #139 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add script for generate test books [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Bump loopTask stack to 12KB to fix PNG convert crash [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.24.3 (2026-06-16)

*  Network: Fix Recent auto-connect routing and add regression test [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.24.2 (2026-06-16)

*  Network: Add Recent quick-connect option to WiFi mode select. Issue #123 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.24.1 (2026-06-05)

*  Reader: Fix reboot on large text paragraphs. Issue #137 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Detect partial spines so full-book process finishes. Issue #136 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.24.0 (2026-05-29)

*  Fix cache corruption when device runs low on memory during parsing. Issue #126 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  TXT: Join lines within paragraphs, break only on blank lines. Issue #129 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix text loss at batch boundaries in Markdown and TXT parsers. Issue #133 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Split oversized spine items into smaller sections for constrained RAM. Issue #132 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix sparse pages at batch boundaries in Markdown and TXT parsers. Issue #133 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Fix crash when opening books with large chapters. Issue #132 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Reduce home screen load time by avoiding full book parse for metadata [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Reduce memory usage and skip metadata on crash recovery. Issue #131 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Fix cover ghosting with black/white clearing sequence. Issue #125 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Fix infinite loop in Full Book Process for split-spine books [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Reduce home screen load time by avoiding full book parse for metadata [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Html5: Expand normalizer for XML safety — escape < in attrs, normalize bare attributes. Issue #130 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  SDCardManager: Add directory scan fallback for filenames with leading spaces. Issue #135 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HtmlSplitter: Add byte-offset HTML splitting with tag tracking and optimize cache LUT for large books [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Replace per-section files with single body file and byte-range index [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Home: Add battery-only partial refresh and fix sleep screen ghost artifacts. Issue #134 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  InputManager: Fix ADC crosstalk with dummy reads and increase debounce to 20ms [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.23.4 (2026-05-21)

*  Poll battery state on Home screen to update charging icon. Issue #128. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix text loss at page boundaries during cold cache extend. Issue #126. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.23.3 (2026-05-20)

*  Clear screen after indexing completes or fails to avoid stale display. Issue #125. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Clear screen before drawing cover to prevent stale content artifacts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.23.2 (2026-05-16)

*  Add bookmark as short power button action with page-number labels [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.23.1 (2026-05-16)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Apply timezone on clock app entry. Issue #118 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.23.0 (2026-05-16)

*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add firmware update from SD card with validation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.22.6 (2026-05-16)

*  ReaderState: Save overlay to metrics.bin so next open hits fast path with accurate counts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  picojpeg: Add grayscale-only decode mode, skip chroma IDCT and RGB conversion [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Batch spine item size lookups into single ZIP pass [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.22.5 (2026-05-15)

*  Utf8: Add utf8SafeCopy and replace strncpy in all content providers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add resumable FB2 parsing, chunked indexing, and fix resume indent bug. Issue #106 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ClockApp: Fix timezone offset using TZ env var. Issue #118 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Batch monolithic spines and only chunk large ones during full-book indexing. Issue #106 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  SDCardManager: Replace recursive removeDir with iterative and add progress callback [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Cache page metrics to SD to avoid slow directory scan on book open [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Bump metrics.bin to v2 with byteSize, skip directory scan on fast-path [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.22.4 (2026-05-12)

*  Increase path buffers to 512 bytes for long UTF-8 file paths: Issue #106 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.22.3 (2026-05-11)

*  Fb2: Filter nested sections to leaf-only, add WDT resets and abort propagation across parsers . Issue #106 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Detect RTL from word content instead of initial buffer peek [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Markdown, Txt: Detect RTL from word content instead of initial buffer peek [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.22.2 (2026-05-11)

*  PageCache: Preserve partial cache when extend fails instead of deleting it [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Optimize bitmap rendering: bulk I/O, fixed-point scaling, identity palette fast path, downscale-only [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  JpegToBmpConverter: Add heap pre-check and abort support during decode [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix LRU counter overflow, CSS bold/italic flush, UTF-8-safe TOC truncation, and removeDir safety guards [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  XtcPageRenderer: Sync hardware RAMs after grayscale render to fix stale RED RAM on page turn [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add fsync, SD card retry loops, heap checks before caching, and fix state rollback on LUT write failure [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Flush word buffer at style tag boundaries to fix last-word style loss. Issue #114 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.22.1 (2026-05-10)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Switch battery percentage to hardware-reported readPercentage(). Issue #100 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add full book pre-processing to index all pages before reading, Issue #106 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.22.0 (2026-05-08)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add I18n localization system with SD card locale overrides, Issue #111 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.21.0 (2026-05-07)

*  PageCache: Estimate total pages while partial via parser byte progress. Issue #106 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  FB2: Add per-section caching with EPUB-style navigation, progress, and bookmarks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix memory leaks, optimize font map lookups, and add ISO 639-2 hyphenation mapping [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ZipFile: early exit in fillUncompressedSizes after all targets matched [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ZipFile: add poison-trailing-entry test to prove fillUncompressedSizes early exit [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: null-guard currentPage in addLineToPage to prevent crash on 750-word split [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader hardening: CSS/hyphenation memory, battery UI, EPUB3 cover [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: EPUB guide cover, image upscaling support, USB cold-boot sleep [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add support for Xteink X3. Issue #100 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Anchor section copy on tag bytes and paginate per section in reader-test [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeView: Fit longer UTF-8 titles, wrap up to 4 lines [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Eliminate ~0.5s dead sleep per chapter on first open [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Optimize fillRect with direct framebuffer writes and byte-level memset [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Increase I/O buffer sizes across Epub parser, HTML normalizer, and SD card reads [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Replace per-pixel drawPixel with direct framebuffer writes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EInkDisplay: Batch SPI transactions for per-row plane transfers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add IRAM_ATTR to render-path hot functions, switch to -O2/80MHz flash, and add Off pages-per-refresh option [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add crash debug, optimize text layout, and harden ZIP streaming [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add drive-all refresh mode and NFC-normalize uploaded filenames [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Optimize for size (-Oz), fix WiFi scan and GfxRenderer edge cases, and reduce heap allocations [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Cache chapter title by page range and re-resolve on unresolved anchors [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add per-page glyph warming to pre-load streaming and CJK font caches before render [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Show whole-book page numbers for EPUB and FB2 via section cache probing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EInkDisplay: Add turbo LUTs and LUT caching for faster X3 page turns [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Compute button bar positions dynamically from screen width [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.20.3 (2026-04-29)

*  Skip RTL detection on non-UTF-8 files to fix false Arabic in CP1251/KOI8-R. Issue #107 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Use PageCache for non-EPUB status bar total pages instead of file-size heuristic. Issue #106 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.20.2 (2026-04-27)

*  FontManager: Log diagnostics when custom font load fail [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2Parser: Support poem, stanza, verse, cite, epigraph, and annotation tags. Issue #104 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EpdFont: Add Letterlike Symbols, Number Forms, Latin Ligatures, and Cyrillic Supplement to font ranges. Issue #105 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.20.1 (2026-04-21)

*  ScriptDetector: Exclude U+FEFF (BOM) from Arabic codepoint range. Issue #99 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ArabicShaper: Mirror bracket/guillemet glyphs in RTL context and keep Arabic-Indic digits LTR. Issue #103 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.20.0 (2026-04-20)

*  Fb2: Add Windows-1251 and KOI8-R encoding support for Russian FB2 files. Issue #99 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Extract encoding handling into shared lib and add auto-detection to all parsers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Auto-detect UTF-8 to override stale encoding declarations and reboot to UI on reader-mode errors. Issue #99 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EPUB/FB2: Render code/tt/kbd/samp as italic and preserve <pre> whitespace. Issue #94 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.19.1 (2026-04-08)

*  Add IBM Plex Sans Arabic font theme for Arabic readers [[Fouad](mailto:Fouad@hey.com)]
*  fix: prevent text loss at page boundaries during incremental parsing [[Fouad](mailto:Fouad@hey.com)]
*  Add ParsedText abort/resume tests and fix Markdown paragraph spacing on page overflow [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Add embedded cover extraction, language parsing, and hyphenation support. Issue #93 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.19.0 (2026-03-23)

*  Add mini-apps framework with Clock and Image Viewer apps [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add CPU driver and use it in reader mode and Clock app [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ImageViewer: Add JPEG/PNG support with auto-conversion to BMP [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.18.0 (2026-03-13)

*  Fix power button page turn on long-press sleep (#88) [[Niklas Arnitz](mailto:niklas.arnitz@icloud.com)]
*  Add tests for power button timing guard (PR #88) [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  feat: render HTML list items with bullet/number prefixes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix batch suspend during post-XML content flush in EPUB parser. Issue #87 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  TOC: Always reset power button timestamp on release [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.17.1 (2026-03-11)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Input: Prevent auto-sleep while WiFi is active. Issue 86 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.17.0 (2026-03-08)

*  SDCardManager: Fix file descriptor leaks in listFiles and removeDir [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Replace substr comparison with compare(); reader-test: Use FsHelpers::hasExtension for file type detection [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  InputManager: Replace GPIO hold with explicit pull-up/pull-down disable for lower deep-sleep current [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  FileListState: Add Left/Right toggle for delete confirmation dialog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Use swap idiom for tocLut_; add ZipFile error path tests [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add support for books in html format [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.16.2 (2026-03-06)

*  Move page turn from ButtonPress to ButtonRelease to prevent short+long press double-action. Issue #81 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.16.1 (2026-03-05)

*  Add chapter navigation via button hold (long-press next/prev chapter) for EPUB reader. Issue #81 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Extend chapter navigation (long-press next/prev) to XTC format with flat page-based TOC lookup. Issue #81 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.16.0 (2026-03-05)

*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Replace multi-page web UI with single-page tab-based app, add font/theme upload and file download/rename [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## fontconvert-bin-v0.1.0 (2026-03-04)



## v1.15.0 (2026-03-04)

*  Fix deep sleep current draw by powering down SD, LittleFS, and SPI before sleep [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add CJK font toolchain, external font rendering priority, and UTF-8 safe word splitting. Issue #77. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2, Xtc: Replace in-memory TOC and page tables with lazy file-backed lookups. Issue #80 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix grayscale-to-BW display transition for 2-bit XTC pages [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.14.0 (2026-03-01)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update Readme [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add bookmark system with save/load, jump-to-page, and reader menu UI. Issue #44 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.13.1 (2026-02-27)

*  Fix XTC books always opening to cover page on enter. Issue #79 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Network: Disable WiFi power save and fix STA mode server startup. Issues #76 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.13.0 (2026-02-25)

*  Fix combining mark rendering and diacritic-aware hyphenation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ZipFile: Replace miniz with uzlib and streaming InflateReader [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Refactor library structure [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Migrate to pioarduino platform and simplify ADC battery reading [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add structured logging system with LOG_ERR/INF/DBG macros and lazy reader font initialization [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix empty header center alignment bleeding into subsequent sibling blocks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add max allocatable block size to periodic heap debug log [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix soft-hyphen split word fragments persisting across interrupted greedy layout passes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix displayWindow orientation transform and status bar ghosting in grayscale mode [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.12.2 (2026-02-23)

*  Fix RTL flag not propagating to reused empty text blocks. Issue #64 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.12.1 (2026-02-23)

*  Fix status bar ghosting with grayscale refresh; use UTF-8 safe title truncation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.12.0 (2026-02-22)

*  Enable anti-aliasing for custom fonts; fix sleep screen grayscale ghosting. Issue #68 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update external fonts, rebuild with 2 bit [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.11.3 (2026-02-21)

*  Fix. CPU throttling only activating in reader mode. Issue #70 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.11.2 (2026-02-21)

*  Update device images [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update readme [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  PageImage: Clear background in dark mode; SleepState: Use fixed colors. Issue #67 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.11.1 (2026-02-21)

*  Fix code style and update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Add chapter title mode to status bar. Issue #38 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EpdFont: Add Vietnamese fallback to UI fonts via Noto Sans [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.11.0 (2026-02-21)

*  Page: Add image-aware display refresh and idle CPU frequency scaling [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Input: Add ButtonRepeat event for continuous navigation with directional buttons [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EpdFont, PageCache: Add SD card I/O retry logic for transient read failures [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EpdFont: Update builtin fonts for add Arabic support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.10.0 (2026-02-20)

*  CSS: Add text-align inheritance and handle inherit keyword [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Liang-pattern hyphenation library with language detection from EPUB metadata. Issue #65 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.9.1 (2026-02-19)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  TOC: Increase max chapters to 256 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.9.0 (2026-02-18)

*  Fix ui font. Issue #61 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix battery icon vertical alignment in status bar and home view [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Web server: Add sleep screen management page. Issue #58 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Web server: Support all book and image formats for file upload [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  UI: Remove Left button as back navigation in Network/Settings/Sync states [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.8.0 (2026-02-18)

*  Add base support for FB2 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Add metadata cache for faster reloads [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fb2: Fix metadata extraction from title-info and add TOC navigation support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.7.4 (2026-02-17)

*  GfxRenderer+HomeState: Fix bitmap rendering in dark mode and orientation. Issue #56 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.7.3 (2026-02-16)

*  Settings: Add left/right navigation to confirmation dialog. Issue #54 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Simplify bitmap row reading by flipping screen placement for bottom-up BMPs. Issue #55 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Replace toggle with enumValue for unified setting rendering [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.7.2 (2026-02-16)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix codestyle [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Xtc: Extract cover helper and add thumbnail support for XTC format. Issue #52 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add multi-author support with comma-separated dc:creator fields [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add portable shebang and clang-format availability check [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Image: Fix bitmap scaling artifacts with inverse mapping and 450x750 containment. Issue #53 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.7.1 (2026-02-16)

*  Increase status bar margin from 19 to 23px, update viewport height. Issue #51. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add dynamic viewport height based on status bar visibility setting [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.7.0 (2026-02-16)

*  Add UTF-8 NFC normalization and extend builtin font coverage with Vietnamese, Thai and Greek [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Elements: Fix reader status bar vertical alignment [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix FileListState NFC normalization, add EpdFontFamily external style index   tests [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update CHANGELOG.md [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.6.5 (2026-02-16)

*  SlimParser: Fix text loss at batch boundaries; reader-test uses real font metrics  . Issue #48 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ParsedText: Skip paragraph indentation for center-aligned text. Issue #50 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Centralize external font style mapping and lazy-load bold variant on text width/draw. Issue #49 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.6.4 (2026-02-15)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Free cache capacity on clear; fix addrinfo leak on DNS failure [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  SlimParser: Drop unknown entities and non-content XML in default handler [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.6.3 (2026-02-15)

*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add HTML entity resolution for undeclared entities [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Increase idle loop delay for power saving after 3s inactivity [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  WebServer: Gzip-compress HTML assets for smaller flash footprint [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Skip background caching for XTC content. Issue #45 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Sleep: Show immediate Sleeping... feedback before rendering sleep screen. Issue #37 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bumv version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.6.2 (2026-02-14)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader TOC: Add page-up/page-down navigation with Left/Right buttons. Issue #26 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Sleep: Check lastBookPath instead of content.isOpen() for cover sleep screen [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Flush part word buffer before page layout. Issue #48 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add reader-test [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.6.1 (2026-02-14)

*  EPUB: Silently skip unsupported image formats instead of showing placeholder [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EPUB: Preserve overflow line on page-break abort and check abort during layout. Issue #47 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.6.0 (2026-02-13)

*  EPUB: Add anchor-based TOC navigation for intra-spine positioning. Issue #41 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Simplify thumbnail generation and retry caching if interrupted [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.5.0 (2026-02-13)

*  Add pytrhon reqs for platformio [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Remove cover dithering option, always use 1-bit; skip anti-aliasing for custom fonts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  CSS: Remove text-indent and margin parsing, reduce max file size to 64KB [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ZipFile: Reduce memory fragmentation and allocation sizes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fonts: Remove italic support, reduce cache sizes for memory optimization [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Clear screen before rendering cached pages [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeView: Remove card borders and simplify book info layout. Issue #42 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Use external font for TOC only when one is configured [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Force full refresh after cover page to clear residual image [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeView: Use external font for book title and author on home screen [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.4.3 (2026-02-11)

*  Reader: Fix backward navigation by fully caching chapter for last-page lookup. Issue #41 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Raise decorative image skip threshold from 3px to 20px [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.4.2 (2026-02-10)

*  Docs: Add soft-brick recovery troubleshooting guide [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Font: Fix Latin character spacing with CJK external font loaded [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  PageCache: Add incremental (hot) extend for EPUB parser resume. Issue #41 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Fix SPI bus conflict by stopping cache task during TOC overlay [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.4.1 (2026-02-09)

*  Update CHANGELOG.md [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add CSS parser safety limits and low-memory CSS skip [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Network: Fix WiFi scan reliability and add scan retry logic. Issue #39 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Network: Move Scan button to rightmost position in WiFi list [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.4.0 (2026-02-09)

*  Add Arabic text support with shaping, RTL layout, and CSS direction. Issue #33 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  TOC: Use current reader font instead of theme default for chapter list [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Fix crash on exitToUI when background cache task times out [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Fix data URI buffer sizing, parse error recovery, and add no-progress guard. Issue #34 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Skip tiny decorative images (≤3px) during chapter parsing. Issue #34 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add abort support to image converters and increase cache task stack [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## monitor-v0.1.0 (2026-02-08)

*  Add CI workflow and docs for serial monitor tool [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.3.1 (2026-02-08)

*  ThemeManager: Validate theme filenames to reject special characters [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.3.0 (2026-02-08)

*  Epub: Give tall images dedicated pages with vertical centering. Issue #30 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  FileList: Add natural sort for file and directory names [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  WebServer: Buffer file uploads with 4KB write coalescing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.2.3 (2026-02-08)

*  Change default font size from Small to Normal [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Track parser abort state to correctly resume partially parsed chapters. Issue #34 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Cache framebuffer pointer and make rotateCoordinates static [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update tests [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.2.2 (2026-02-08)

*  Fix wakeup verification after full power cycle by loading settings before button check. Issue #17 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Defer emergency text split outside XML callback to prevent stack overflow. Issue #35 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.2.1 (2026-02-07)

*  Fix power button held-time tracking across slow loops and add short-press page turn. Issue #32 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.2.0 (2026-02-07)

*  Move front button layout from theme to settings, add side button settings UI. Issue #31, #24 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix power button wakeup detection for USB-connected and standalone modes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add side button remapping and defer button layout changes until settings exit [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.13 (2026-02-06)

*  Add XSmall (12pt) font size option with settings migration. Issue #15. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  JpegToBmpConverter: Switch to contain-mode scaling and add tests. Issue #30 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  TOC: Use reader font for non-XTC content to support non-Latin glyphs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ChapterHtmlSlimParser: Skip aria-hidden anchors and add parsing tests [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ParsedText: Attach punctuation to preceding word without extra spacing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Enable LTO for smaller binary size [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  SettingsViews: Fix font size option count from 3 to 4 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix XSmall default font [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Rewrite font conversion from Node.js to Python, standardize font naming, and update example fonts/themes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.11 (2026-02-05)

*  Add line spacing setting with compact/normal/relaxed/large presets. Issue #23. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Add multi-style support for streaming fonts. Issue #15 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Skip custom font loading for XTC content to save memory. Issue #21 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Strip embedded data URIs from EPUB HTML to prevent expat OOM. Issue #28 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.10 (2026-02-04)

*  Add XTC flatPage navigation path and unit tests for ReaderNavigation. Fix issue #20. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*   Add streaming font system with LRU cache for memory efficient custom fonts. Fix issue #21. [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.9 (2026-02-02)

*  Fix coverDithering option and expand sunlightFadingFix range [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add unit tests [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Use BT.601 coefficients for RGB to grayscale conversion [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add quick cover preview mode with LUT-based RGB-to-gray conversion [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  JpegToBmp: Add detection for arithmetic-coded JPEG (SOF9) [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  BitmapHelpers: Add 1-bit BMP support for thumbnail scaling [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Restore HTML pages for web-based file manager interface [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Hide 'sleep' folder from file browser [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix short power button press ignored on wake-up [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.8 (2026-01-31)

*  Add AsyncTask lib with BackgroundTask for safe FreeRTOS task cancellation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add heuristic cover detection for common file paths [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.7 (2026-02-01)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Remove cumulative size tracking for page-based progress [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix reader state transitions and improve error handling for content loading and settings parsing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Add magic signature and bounds checks for corrupted files [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.6 (2026-01-31)

*  Epub: Add better deserialization with checked reads and truncation limits [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix code style [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.5 (2026-01-31)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Html5Normalizer: Strip void element closing tags and handle EOF state [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.4 (2026-01-31)

*  SettingsViews: Fix status bar enum value count from 3 to 2 [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  EpdFont: Add size limits and memory validation for custom fonts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ThemeManager: Add theme limit (16) and skip invalid themes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  IniParser: Fix EOF handling with proper int return type [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.3 (2026-01-31)

*  ReaderState: Use mutex timeout to prevent deadlock after force-deleted task [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Reset pageCache on creation failure and recreate mutex after force-delete [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.2 (2026-01-31)

*  FileListState: Add pagination and persist directory position [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.1 (2026-01-30)

*  FileListState: Add file/folder delete with confirmation dialog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ContentHandle: Add getCoverPath method and move thumbnail generation to ReaderState [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix background caching start [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.1.0 (2026-01-30)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix Settings menu freeze on first entry (#8) [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update documentation images with new device photos [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update documentation images with new device photos [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Refactor: Use unique_ptr for server, add explicit, extract epub locals [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update fonts samples and fonts converter [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix off-by-one in ZipFile nameLen bounds check [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add sunlight fading fix setting to prevent UV-induced screen fade on SSD1677 displays [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v1.0.0 (2026-01-29)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Validate enum values on load to prevent crashes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  System and UI refactoring [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Rewrite font manager for CJK and Thai [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add boot mode system for memory-optimized Reader mode [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Extract cache helpers to reduce code duplication [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Skip boot splash when returning from Reader mode to UI mode [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix off-by-one validation bounds for transition settings [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add NetworkState with WiFi scanning, AP mode, and web file transfer [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeView: Replace menu navigation with direct button shortcuts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeView: Move title/author block below book cover [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  SyncState: Store selected sync mode in Core before network transition [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  PageCache: Fix stack overflow when caching EPUB images [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ImageConverter: Extract unified image conversion with factory pattern [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Elements: Add bookPlaceholder for missing book covers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Markdown: Extract title from ATX headers with SD caching [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeView: Extract cover area calculation and fix placeholder rendering [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  StatusBar: Simplify to 2 modes and fix null cache display [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Markdown: Replace md4c with streaming line-based parser [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add bounds checking and defensive guards across parsers and utilities [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add memory safety guards and compress HomeState cover thumbnail [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ZipFile: Add batch size lookup for large EPUBs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ReaderState: Use EPUB guide text-start for initial content navigation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  XTC: Add author metadata parsing and display [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ChapterHtmlSlimParser: Extract flushPartWordBuffer and add null guards [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Calibre wireless sync support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix sync screens to navigate back to Sync menu instead of Settings [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Calibre: Implement wireless book sync with Calibre desktop [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  UI: Redesign book placeholder with new layout and bookmark ribbon [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add ButtonBar struct and integrate into UI views for consistent button hints [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Remove OPDS catalog support and related views [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.18.2 (2026-01-23)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Cache themes for instant switching and defer font loading [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Optimize section creation with word width cache and greedy line breaking [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Fall back to space width for missing typographic spaces [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.18.1 (2026-01-22)

*  BitmapHelpers: Increase contrast and make gamma correction optional [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeActivity: Generate cover thumbnails asynchronously [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Restructure flat list into category-based sub-UIs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix USB boot detection by releasing GPIO hold after deep sleep [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeActivity: Fix white-on-white cover fallback and add atomic thumbnail generation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Generate thumbnails from cached cover.bmp when available [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.18.0 (2026-01-22)

*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Markdown format support with MD4C parser [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Scripts: Add variable font support and preview to font converter [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add CSS parser for stylesheet-based text styling [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Text: Replace line breaking with Knuth-Plass algorithm [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Settings: Add cover dithering toggle for 1-bit BMP output [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Covers: Add PNG support, case-insensitive extensions, shared helpers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  FsHelpers: Consolidate file type helpers from StringUtils and CoverHelpers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix LittleFS/SdFat FILE_READ macro redefinition warnings [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.17.0 (2026-01-21)

*  Update CHANGELOG.md [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add glyph cache and enable image gamma/contrast enhancement [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Optimize spine-to-TOC mapping from O(n²) to O(n) [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Text Layout presets for paragraph indentation and spacing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Refactor rendering parameters into RenderConfig struct [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add startup behavior setting to choose between home screen and last document [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.16.0 (2026-01-21)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Group5 compression and ordered dithering from bb_epaper. Xtc: Fix misleading comment about 1-bit polarity [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.15.0 (2026-01-21)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add inline image support with PNG and JPEG rendering [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ImageBlock: Add [Image] placeholder fallback for failed renders [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Store power button duration in RTC memory [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add GPIO hold during deep sleep to keep X4 LDO enabled [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Skip long press requirement after flashing firmware [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Remove OTA firmware update functionality [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  SystemInfo: Add battery state display with percentage and voltage [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Show Images setting to toggle inline images and covers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.14.0 (2026-01-17)

*  GfxRenderer: Add clearArea for partial framebuffer clearing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add CJK font support with memory-optimized single-style loading [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Remove bold_italic fonts to save ~234KB flash, use bold fallback instead [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Add HTML5 void element normalizer to fix parsing errors [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Replace Python build scripts with Node.js for faster CJK font conversion [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Settings menu with Cleanup and System Info screens [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Home: Add book cover thumbnail display with 1-bit BMP conversion [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add text wrapping with hyphenation and multi-line chapter titles [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.13.0 (2026-01-15)

*  Update CHANGELOG.md [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix code style [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Nix shell for reproducible dev environment and CI builds [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Store PlatformIO packages in local project directory [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add System Info screen and display MAC address on WiFi selection [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add UTF-8 safe string truncation to prevent corrupting multi-byte characters [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Skip BOM characters in HTML parser to prevent rendering as question marks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Show table omitted placeholder instead of silently dropping content [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Show image alt text as placeholder instead of skipping silently [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add explicit author prefixes to library dependencies [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Bump version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.12.0 (2026-01-13)

*  Settings: Add Clear Cache option to delete all book caches [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ClearCache: Use styled buttons matching main UI [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  StatusBar: Use dynamic margin for chapter title when battery hidden [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reader: Preserve page refresh counter across chapter boundaries [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  HomeActivity: Increase task stack size to prevent crashes [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Epub: Fix TOC navigation when nav file is in subdirectory [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix signed/unsigned mismatches, unaligned memory access, and add defensive checks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.11.0 (2026-01-13)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  TOC: Use theme item height for consistent long-press navigation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add theme font support with example light themes and refactored font converter [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.10.0 (2026-01-13)

*  Fix BMP rendering gamma/brightness (#302) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Add page turn on power button press (#286) [[David Fischer](mailto:85546373+fischer-hub@users.noreply.github.com)]
*  Update documentation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  ContentOpfParser: Use hash map for O(1) manifest item lookup [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Add font grayscale support check for anti-aliasing [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  GfxRenderer: Add diagonal line support with Bresenham's algorithm [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  BookMetadataCache: Use hash map for O(1) TOC-to-spine lookup [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.9.0 (2026-01-07)

*  Update changelog [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add soft hyphen support for improved text layout [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add text anti-aliasing toggle setting [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  dd plain text (.txt) file reading support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Optimize EPUB indexing and XTC rendering performance [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add plain text (.txt, .text) file reading support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update version [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add "Never" option to auto-sleep timeout setting [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add case-insensitive file extension checks [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Support up to 500 character file names [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix conflicts after master merge [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Consolidate file type checks into StringUtils (DRY/KISS) [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Remove authentication type from hotspot QR code (#235) [[Dave Allie](mailto:dave@daveallie.com)]
*  Remove HTML entity parsing (#274) [[Dave Allie](mailto:dave@daveallie.com)]


## v0.8.0 (2026-01-04)

*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Calibre wireless device connection support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Rename system directory from .crosspoint to .papyrix [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Consolidate calibre.ini, opds.ini, themes/, and fonts/ under /config/.   Hide /config from file browsers [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.7.3 (2026-01-04)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.7.2 (2026-01-04)

*  Fix OPDS crash on large feeds by streaming HTTP to parser [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add OPDS catalog search by keyword [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.7.0 (2026-01-03)



## v0.7.1 (2026-01-03)

*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix keyboard view [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix keyboard view [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Net Library (OPDS) for browsing and downloading books [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Refactor: Add FsHelpers::isHiddenFsItem() to consolidate duplicate logic [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix OPDS: match Settings UI style, fix URL building, improve SSL timeout [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix OPDS server list: display on first load, correct initial selection [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add selection indicator to OPDS server list [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix Settings navigation: return to correct view and preserve selection [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Show Back instead of Home in file browser when in subdirectory [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.6.0 (2026-01-02)

*  Filter system directories from book browser [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update CHANGELOG [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update images [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Optimize ePub chapter loading speed [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Remove redundant inTocNav variable from TocNavParser [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix race condition causing screen freeze after WiFi password entry [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix battery display always showing 100% on invalid readings [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.5.0 (2026-01-01)

*  Update readme [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Prevent device sleep during webserver and OTA activity [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix text overlap in File Transfer UI [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix memory error after WiFi use by auto-restarting device [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix keyboard entry UI to use standard button hints [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Redesign on-screen keyboard with full character grid layout [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.4.0 (2026-01-01)

*  Fix string termination, navigation wrap, and error handling [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Redesign home screen with book card template [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.3.0 (2025-12-31)

*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Optimize memory usage and fix static analysis warnings [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add EPUB 3 nav.xhtml TOC support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add configurable pages per refresh setting [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix settings freeze and logic errors [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reorganize settings by category [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add paragraph alignment setting [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add battery indicator to home screen [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.2.0 (2025-12-31)

*  Add theming system with custom fonts and dark mode support [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update reader fonts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Cherry-pick EPUB parsing improvements from master [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix file browser navigation for non-ASCII folder names (#178) [[Eunchurn Park](mailto:eunchurn.park@gmail.com)]
*  Hide "System Volume Information" folder (#184) [[Dave Allie](mailto:dave@daveallie.com)]
*  Show book title instead of "Select Chapter". (#169) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Remove duplicate USE_UTF8_LONG_NAMES flag from platformio.ini [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Reduce section.bin cache size with memory optimizations [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add book metadata display and theme display names [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.1.2 (2025-12-31)

*  Update Readme [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add command for release [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add information about xteink-epub-optimizer in README [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update README [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix critical bugs: version parsing crash, modulo by zero, buffer overflow [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix buffer overflow vulnerability in ZipFile [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix high priority bugs: render failure handling, string truncation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Prevent memory crash on large EPUBs with entry count check [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.1.1 (2025-12-30)

*  Add UTF-8 filename support and papyrix-flasher docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


## v0.1.0 (2025-12-30)

*  Public release [[Dave Allie](mailto:dave@daveallie.com)]
*  Add web flashing instructions [[Dave Allie](mailto:dave@daveallie.com)]
*  Remove debug lines [[Dave Allie](mailto:dave@daveallie.com)]
*  Handle nested navpoint elements in nxc TOC [[Dave Allie](mailto:dave@daveallie.com)]
*  Use correct current page on reader screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Add file selection screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Adjust input button thresholds to support more devices [[Dave Allie](mailto:dave@daveallie.com)]
*  Support left and right buttons in reader and file picker [[Dave Allie](mailto:dave@daveallie.com)]
*  Update README.md features [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix hold to wake logic [[Dave Allie](mailto:dave@daveallie.com)]
*  Speedup boot by not waiting for Serial [[Dave Allie](mailto:dave@daveallie.com)]
*  Avoid ghosting on sleep screen by doing a full screen update [[Dave Allie](mailto:dave@daveallie.com)]
*  Show indexing text when indexing [[Dave Allie](mailto:dave@daveallie.com)]
*  Upgrade open-x4-sdk [[Dave Allie](mailto:dave@daveallie.com)]
*  Add directory picking to home screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Full screen refresh of EpubReaderScreen every 10 renders [[Dave Allie](mailto:dave@daveallie.com)]
*  Wrap up multiple font styles into EpdFontFamily [[Dave Allie](mailto:dave@daveallie.com)]
*  Add new boot logo screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Add UI font [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix memory leak with Epub object getting orphaned [[Dave Allie](mailto:dave@daveallie.com)]
*  Avoid leaving screens mid-display update [[Dave Allie](mailto:dave@daveallie.com)]
*  Update sleep screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Update README.md with checkout instructions [[Dave Allie](mailto:dave@daveallie.com)]
*  Use InputManager from community-sdk [[Dave Allie](mailto:dave@daveallie.com)]
*  Use reference passing for EpdRenderer [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix bug with selectin epubs inside of folders [[Dave Allie](mailto:dave@daveallie.com)]
*  Sort items on FileSelectionScreen [[Dave Allie](mailto:dave@daveallie.com)]
*  Add image to README [[Dave Allie](mailto:dave@daveallie.com)]
*  More pass by reference changes [[Dave Allie](mailto:dave@daveallie.com)]
*  Small cleanup [[Dave Allie](mailto:dave@daveallie.com)]
*  Add expat and swap out EPUB HTML parser (#2) [[Dave Allie](mailto:dave@daveallie.com)]
*  Version section bin files [[Dave Allie](mailto:dave@daveallie.com)]
*  Reduce number of full screen refreshes to once every 20 pages [[Dave Allie](mailto:dave@daveallie.com)]
*  Build and use 1-bit font, saves a good amount of space [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix 1-bit font pixel alignment of last byte [[Dave Allie](mailto:dave@daveallie.com)]
*  Sort directories first in file picker [[Dave Allie](mailto:dave@daveallie.com)]
*  Stream inflated EPUB HTMLs down to disk instead of inflating in memory (#4) [[Dave Allie](mailto:dave@daveallie.com)]
*  Move to SDK EInkDisplay and enable anti-aliased 2-bit text (#5) [[Dave Allie](mailto:dave@daveallie.com)]
*  Remove EpdRenderer and create new GfxRenderer [[Dave Allie](mailto:dave@daveallie.com)]
*  Cleanup serial output [[Dave Allie](mailto:dave@daveallie.com)]
*  Add drawCenteredText to GfxRenderer [[Dave Allie](mailto:dave@daveallie.com)]
*  Add version string to boot screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Cut release 0.3.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Add section in readme on flashing via xteink.dve.al [[Dave Allie](mailto:dave@daveallie.com)]
*  Restructure readme [[Dave Allie](mailto:dave@daveallie.com)]
*  Move to smart pointers and split out ParsedText class (#6) [[Dave Allie](mailto:dave@daveallie.com)]
*  Swap out babyblue font for pixelarial14 [[Dave Allie](mailto:dave@daveallie.com)]
*  Bump page file version [[Dave Allie](mailto:dave@daveallie.com)]
*  Show clearer indexing string [[Dave Allie](mailto:dave@daveallie.com)]
*  Cut release 0.4.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Remove tinyxml2 dependency replace with expat parsers (#9) [[Dave Allie](mailto:dave@daveallie.com)]
*  Process lines into pages as they are built [[Dave Allie](mailto:dave@daveallie.com)]
*  Show end of book screen when navigating past last page [[Dave Allie](mailto:dave@daveallie.com)]
*  Cut release 0.5.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Return -1 from getTocIndexForSpineIndex if TOC item does not exist [[Dave Allie](mailto:dave@daveallie.com)]
*  Add chapter selection screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Add user guide [[Dave Allie](mailto:dave@daveallie.com)]
*  Cut release 0.5.1 [[Dave Allie](mailto:dave@daveallie.com)]
*  Update contribution instructions [[Dave Allie](mailto:dave@daveallie.com)]
*  Add comparison images [[Dave Allie](mailto:dave@daveallie.com)]
*  Add Github templates [[Dave Allie](mailto:dave@daveallie.com)]
*  Add cppcheck and formatter to CI (#19) [[Dave Allie](mailto:dave@daveallie.com)]
*  Add Github Action to build release firmware on tag (#20) [[Dave Allie](mailto:dave@daveallie.com)]
*  Upgrade open-x4-sdk to fix white streaks on sleep screen (#21) [[Dave Allie](mailto:dave@daveallie.com)]
*  Settings Screen and first 2 settings (#18) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Fix formatting [[Dave Allie](mailto:dave@daveallie.com)]
*  Run CI action on PR as well as push [[Dave Allie](mailto:dave@daveallie.com)]
*  Fixed light gray text rendering [[Dave Allie](mailto:dave@daveallie.com)]
*  Parse cover image path from content.opf file (#24) [[Dave Allie](mailto:dave@daveallie.com)]
*  Feature/auto poweroff (#32) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Add Cyrillic range to fonts (#27) [[Arthur Tazhitdinov](mailto:lisnake@gmail.com)]
*  Wrap-around navigation in Settings. (#31) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Improve indent (#28) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Cut release 0.6.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Use single buffer mode for EInkDisplay (#34) [[Dave Allie](mailto:dave@daveallie.com)]
*  Use 6x8kB chunks instead of 1x48kB chunk for secondary display buffer (#36) [[Dave Allie](mailto:dave@daveallie.com)]
*  TOC location fix (#25) [[Arthur Tazhitdinov](mailto:lisnake@gmail.com)]
*  Add home screen (#42) [[Dave Allie](mailto:dave@daveallie.com)]
*  Calculate the progress in the book by file sizes of each chapter. (#38) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Rename Screens to Activities and restructure files (#44) [[Dave Allie](mailto:dave@daveallie.com)]
*  Bugfix for #46: don't look at previous chapters if in chapter 0. (#48) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Fix font readability by expanding blacks and trimming whites (#55) [[Dave Allie](mailto:dave@daveallie.com)]
*  Rendering "Indexing..." on white screen to avoid partial update [[Dave Allie](mailto:dave@daveallie.com)]
*  Caching of spine item sizes for faster book loading (saves 1-4 seconds). (#54) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Cut release 0.7.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Skip pagebreak blocks when parsing epub file (#58) [[Dave Allie](mailto:dave@daveallie.com)]
*  Custom sleep screen support with BMP reading (#57) [[Dave Allie](mailto:dave@daveallie.com)]
*  Bugfix/word spacing indented (#59) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Add bounds checking for TOC/spine array access (#64) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  Fix title truncation crash for short titles (#63) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  Check SD card initialization and show error on failure (#65) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  Validate file handle when reading progress.bin (#66) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  Handle empty spine in getBookSize() and calculateProgress() (#67) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  Add NULL checks after fopen() in ZipFile (#68) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  Option to short-press power button. (#56) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Randomly load Sleep Screen from /sleep/*bmp (if exists). (#71) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Cleanup indexing layout string [[Dave Allie](mailto:dave@daveallie.com)]
*  Add connect to Wifi and File Manager Webserver (#41) [[Brendan O'Leary](mailto:github@olearycrew.com)]
*  Replace cover.jpg [[Dave Allie](mailto:dave@daveallie.com)]
*  Update user guide [[Dave Allie](mailto:dave@daveallie.com)]
*  fix: add NULL checks for frameBuffer in GfxRenderer (#79) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  fix: add NULL check after malloc in readFileToMemory() (#81) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  fix: add bounds checks to Epub getter functions (#82) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  fix: add NULL checks after malloc in drawBmp() (#80) [[IFAKA](mailto:99131130+IFAKA@users.noreply.github.com)]
*  Build out lines when parsing html and holding >750 words in buffer (#73) [[Dave Allie](mailto:dave@daveallie.com)]
*  Keep ZipFile open to speed up getting file stats. (#76) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Allow any file to be uploaded (#84) [[Dave Allie](mailto:dave@daveallie.com)]
*  Small code cleanup (#83) [[Dave Allie](mailto:dave@daveallie.com)]
*  Extract EPUB TOC into temp file before parsing (#85) [[Dave Allie](mailto:dave@daveallie.com)]
*  Paginate book list and avoid out of bounds rendering (#86) [[Dave Allie](mailto:dave@daveallie.com)]
*  Add JPG image support (#23) [[Dave Allie](mailto:dave@daveallie.com)]
*  Add info about sleep screen customisation to user guide (#88) [[Sam Davis](mailto:sam@sjd.co)]
*  Prevent boot loop if last open epub crashes on load (#87) [[Dave Allie](mailto:dave@daveallie.com)]
*  Book cover sleep screen (#89) [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix incorrect justification of last line in paragraph (#90) [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix: restores cyrillic glyphs to Pixel Arial font (#70) [[Arthur Tazhitdinov](mailto:lisnake@gmail.com)]
*  Cut release 0.8.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Start power off sequence as soon as hold duration for the power button is reached (#93) [[Dave Allie](mailto:dave@daveallie.com)]
*  Give activities names and log when entering and exiting them (#92) [[Dave Allie](mailto:dave@daveallie.com)]
*  Cleanup of activities [[Dave Allie](mailto:dave@daveallie.com)]
*  Improve power button hold measurement for boot (#95) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Stream CrossPointWebServer data over JSON APIs (#97) [[Dave Allie](mailto:dave@daveallie.com)]
*  Cut release 0.8.1 [[Dave Allie](mailto:dave@daveallie.com)]
*  Thoroughly deinitialise expat parsers before freeing them (#103) [[Dave Allie](mailto:dave@daveallie.com)]
*  OTA updates (#96) [[Dave Allie](mailto:dave@daveallie.com)]
*  Add AP mode option for file transfers (#98) [[Brendan O'Leary](mailto:brendan@olearycrew.com)]
*  Pin espressif32 platform version [[Dave Allie](mailto:dave@daveallie.com)]
*  Standardize File handling with FsHelpers (#110) [[Dave Allie](mailto:dave@daveallie.com)]
*  Handle 16x16 MCU blocks in JPEG decoding (#120) [[Dave Allie](mailto:dave@daveallie.com)]
*  Add support for blockquote, strong, and em tags (#121) [[Dave Allie](mailto:dave@daveallie.com)]
*  Prevent SD card error causing boot loop (#122) [[Dave Allie](mailto:dave@daveallie.com)]
*  New book.bin spine and table of contents cache (#104) [[Dave Allie](mailto:dave@daveallie.com)]
*  Cut release 0.9.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Optimize glyph lookup with binary search (#125) [[Eunchurn Park](mailto:eunchurn.park@gmail.com)]
*  Normalize button hints (#130) [[Brendan O'Leary](mailto:brendan@olearycrew.com)]
*  Add Continue Reading menu and remember last book folder (#129) [[Eunchurn Park](mailto:eunchurn.park@gmail.com)]
*  Network details QR code (#113) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Fix QRCode import [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix QRCode import attempt 2 [[Dave Allie](mailto:dave@daveallie.com)]
*  fix(parser): remove MAX_LINES limit that truncates long chapters (#132) [[Eunchurn Park](mailto:eunchurn.park@gmail.com)]
*  Add 'Open' button hint to File Selection page (#136) [[Brendan O'Leary](mailto:brendan@olearycrew.com)]
*  Improve EPUB cover image quality with pre-scaling and Atkinson dithering (#116) [[Eunchurn Park](mailto:eunchurn.park@gmail.com)]
*  Add setting to enable status bar display options (#111) [[1991AcuraLegend](mailto:nz8q492bdb@privaterelay.appleid.com)]
*  Add retry logic and progress bar for chapter indexing (#128) [[Eunchurn Park](mailto:eunchurn.park@gmail.com)]
*  Fix issue where pressing back from chapter select would leave book (#137) [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix underscore on keyboard and standardize activity (#138) [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix exiting WifiSelectionActivity renderer early [[Dave Allie](mailto:dave@daveallie.com)]
*  Rotation Support (#77) [[Tannay](mailto:Tannay.chandhok@gmail.com)]
*  Allow entering into chapter select screen correctly [[Dave Allie](mailto:dave@daveallie.com)]
*  Fix rendering issue with entering keyboard from wifi screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Use font ascender height for baseline offset (#139) [[Dave Allie](mailto:dave@daveallie.com)]
*  Avoid jumping straight into chapter selection screen [[Dave Allie](mailto:dave@daveallie.com)]
*  Add XTC/XTCH ebook format support (#135) [[Eunchurn Park](mailto:eunchurn.park@gmail.com)]
*  Use confirmation release on home screen to detect action [[Dave Allie](mailto:dave@daveallie.com)]
*  Add font size setting (Small/Medium/Large) [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Use a JSON filter to avoid crashes when checking for updates (#141) [[Dave Allie](mailto:dave@daveallie.com)]
*  Cut release 0.10.0 [[Dave Allie](mailto:dave@daveallie.com)]
*  Redesign home screen with 2x2 grid layout [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update UI font from Ubuntu 10pt to 12pt [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Consolidate chapter page data into single file (#144) [[Dave Allie](mailto:dave@daveallie.com)]
*  Support swapping the functionality of the front buttons (#133) [[dangson](mailto:dangson@gmail.com)]
*  Change default font size to 16pt Normal [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add Makefile [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add reqs config for python scripts [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Change project name [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update User documentation [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix button layout text overlap in Settings UI [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Remove usused module [[Dave Allie](mailto:dave@daveallie.com)]
*  Add side button layout configuration while on reader (#147) [[Yona](mailto:yonatanrodriguezmartin7@gmail.com)]
*  Custom zip parsing (#140) [[Dave Allie](mailto:dave@daveallie.com)]
*  Add sleep screen image converter script [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Replace boot/sleep logo with Papyrix papyrus scroll [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Recalibrated power button duration, decreased long setting slightly. (#149) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Improvement/settings selection by inversion (#152) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Shorten continueLabel to actual screen width. (#151) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Add book cover display when reading EPUBs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update docs [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add configurable sleep timeout setting [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update Readme [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Add chapter select support to XTC files (#145) [[Sam Davis](mailto:sam@sjd.co)]
*  Accept big endian version in XTC files (#159) [[Dave Allie](mailto:dave@daveallie.com)]
*  Update readme [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Split XTC file version into major minor bytes (#161) [[Dave Allie](mailto:dave@daveallie.com)]
*  Add option to apply format fix only on changed files (much faster) (#153) [[Jonas Diemer](mailto:jonasdiemer@gmail.com)]
*  Add exFAT support (#150) [[Dave Allie](mailto:dave@daveallie.com)]
*  Update Makefile [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Update readme [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]
*  Fix after merge [[Pavel Liashkov](mailto:pavel.liashkov@protonmail.com)]


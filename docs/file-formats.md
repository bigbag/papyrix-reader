# File Formats

PapyriX stores EPUB, TXT, Markdown, FB2, and HTML page caches in binary files.

`<device-cache>` is the device-specific cache directory listed in [Device Specifications](device-specifications.md#storage).

Cover conversion keeps the aspect ratio. It reduces covers to 528×792 on X3 or 480×800 on X4, X4 Pro, X4 v2 Classic, and Sticky. It does not enlarge smaller covers.

## Reading History

`/.papyrix/reading-stats.bin` stores up to 64 statistics records. `/.papyrix/recent.bin` stores up to ten recent books.

If a history file is missing, PapyriX starts an empty history. A read, data, or memory error leaves the saved file unchanged. PapyriX retries the load before the next change. A failed reload keeps the last valid recent-books list in memory.

The stores check temporary-file writes and synchronization before replacement. Replacement is not power-loss atomic.

## Reading Progress

`ProgressManager` saves `progress.bin` for all supported content types. Current records use 14 bytes with little-endian integers.

| Offset | Size | Field |
|---|---|---|
| `0x00` | 4 bytes | Magic `0x47525050` (`PPRG`) |
| `0x04` | 1 byte | Version `1` |
| `0x05` | 1 byte | `ContentType` value |
| `0x06` | 4 bytes | Signed spine or section index |
| `0x0A` | 4 bytes | Unsigned page number |

EPUB and FB2 use the index and a page within that section. XTC uses a flat page number. TXT, Markdown, and HTML use the page number without the index. The loader also accepts legacy 4-byte records. New saves use the current format.

## TXT Cache Files

TXT files use a simple cache format in `<device-cache>/txt_<hash>/`.

### `progress.bin`

Uses the shared [reading progress format](#reading-progress).

### `index.bin`

Stores the page index. These are byte offsets where each page starts in the source file. The index is not valid and is built again when file size, viewport width, or lines-per-page changes.

```
Offset  Size        Description
0x00    4           File size (uint32_t) - for cache validation
0x04    4           Viewport width (int32_t) - for cache validation
0x08    4           Lines per page (int32_t) - for cache validation
0x0C    4           Page count (uint32_t)
0x10    4 * count   Page offsets (uint32_t[]) - byte offset in file where each page starts
```

### `cover.bmp`

Optional cover image. Found by a search for (case-insensitive):
1. `<filename>.jpg`, `<filename>.jpeg`, `<filename>.png`, or `<filename>.bmp` (matching the TXT filename)
2. `cover.jpg`, `cover.jpeg`, `cover.png`, or `cover.bmp` in the same directory

The image is converted to 1-bit dithered BMP format for display.

---

## Markdown Cache Files

Markdown files (`.md`, `.markdown`) use a cache format in `<device-cache>/md_<hash>/`.

### `progress.bin`

Uses the shared [reading progress format](#reading-progress).

### `section.bin`

Stores the parsed pages after layout. The format is almost the same as EPUB section files, but the header is simpler.

#### Version 1

```
Offset  Size        Description
0x00    1           Version (uint8_t) - version 1
0x01    4           Font ID (int32_t)
0x05    4           Line compression (float)
0x09    1           Indent level (uint8_t)
0x0A    1           Spacing level (uint8_t)
0x0B    1           Paragraph alignment (uint8_t)
0x0C    1           Hyphenation enabled (bool)
0x0D    1           Show images (bool)
0x0E    2           Viewport width (uint16_t)
0x10    2           Viewport height (uint16_t)
0x12    2           Page count (uint16_t)
0x14    4           LUT offset (uint32_t)
0x18    ...         Page data (same format as EPUB sections)
LUT     4 * count   Page offsets (uint32_t[])
```

The page data uses the same `Page` structure as EPUB section files (see below).

### `cover.bmp`

Optional cover image. Found by a search for (case-insensitive):
1. `<filename>.jpg`, `<filename>.jpeg`, `<filename>.png`, or `<filename>.bmp` (matching the Markdown filename)
2. `cover.jpg`, `cover.jpeg`, `cover.png`, or `cover.bmp` in the same directory

The image is converted to 1-bit dithered BMP format for display.

### Supported Markdown Features

- **Headers** (`#`, `##`, and more) - Shown bold and centered
- **Bold** (`**text**`) - Bold font style
- **Italic** (`*text*`) - Italic font style
- **Lists** (`-`, `*`, `1.`) - Bulleted with `•` prefix
- **Blockquotes** (`>`) - Shown in italic
- **Inline code** (`` `code` ``) - Shown in italic
- **Horizontal rules** (`---`) - Shown as a centered line
- **Links** - Text shown (URL not shown)
- **Images** - Placeholder `[Image]` shown
- **Code blocks** - Placeholder `[Code: ...]` shown
- **Tables** - Placeholder `[Table omitted]` shown

---

## FB2 Cache Files

FB2 (FictionBook 2.0) files use a cache format in `<device-cache>/fb2_<hash>/`.

### `meta.bin`

Caches parsed metadata (title, author, cover reference, TOC). This prevents a new parse of the full XML on later loads. Not valid after version changes.

```
Offset  Size        Description
0x00    1           Version (uint8_t) — version 2
0x01    4+N         Title (length-prefixed UTF-8 string)
...     4+N         Author (length-prefixed UTF-8 string)
...     4+N         Cover path (length-prefixed UTF-8 string)
...     4           File size (uint32_t)
...     2           Section count (uint16_t)
...     2           TOC item count (uint16_t)
...     [repeating] TOC items:
          4+N         Title (length-prefixed UTF-8 string)
          2           Section index (int16_t, 0-based)
```

### `progress.bin`

Uses the shared [reading progress format](#reading-progress).

### `sections/`

Cached chapter pages, same format as EPUB section files. Files named by section index (`0.bin`, `1.bin`, and more).

### `cover.bmp`

Optional cover image. Found by a search for (case-insensitive):
1. `<filename>.jpg`, `<filename>.jpeg`, `<filename>.png`, or `<filename>.bmp` (matching the FB2 filename)
2. `cover.jpg`, `cover.jpeg`, `cover.png`, or `cover.bmp` in the same directory

The image is converted to 1-bit dithered BMP format for display.

### Supported FB2 Features

- **Metadata** — Title from `<book-title>`, author from `<first-name>` + `<last-name>` (from `<title-info>` only)
- **Sections** — `<section>` elements used as chapters with page breaks between them
- **Titles/Subtitles** — Shown bold and centered
- **Paragraphs** (`<p>`) — Standard paragraph layout with alignment that you can set
- **Emphasis** (`<emphasis>`) — Italic font style
- **Code** (`<code>`) — Italic font style (no monospace font is included; same as `<emphasis>`)
- **Strong** (`<strong>`) — Bold font style
- **Empty lines** (`<empty-line>`) — Vertical spacing
- **Poetry** (`<poem>`, `<stanza>`, `<v>`) — Verse lines shown left-aligned with spacing between stanzas
- **Text attribution** (`<text-author>`) — Author attribution lines
- **Quotations** (`<cite>`) — Block quotations with visual spacing
- **Epigraphs** (`<epigraph>`) — Epigraph blocks with visual spacing
- **Annotations** (`<annotation>`) — Annotation blocks with visual spacing
- **TOC navigation** — Built from section titles. Supports jump to sections
- **RTL detection** — Arabic text found from the first chunk. Enables RTL layout
- **Namespace handling** — Removes XML namespace prefixes for compatibility
- **Binary skip** — `<binary>` tags (embedded images) skipped to save memory
- **Images** — Not supported (inline images are skipped)

---

## HTML Cache Files

HTML files (`.html`, `.htm`) use a cache format in `<device-cache>/html_<hash>/`. HTML uses the same parse pipeline as EPUB chapters (HTML5 normalization → Expat XML → page layout).

### `progress.bin`

Uses the shared [reading progress format](#reading-progress).

### `pages_<fontId>.bin`

Stores the parsed pages after layout (same section format as Markdown and FB2). The filename includes the font ID hash. The cache is not valid when the font changes.

### `cover.bmp`

Optional cover image. Found by a search for (case-insensitive):
1. `<filename>.jpg`, `<filename>.jpeg`, `<filename>.png`, or `<filename>.bmp` (matching the HTML filename)
2. `cover.jpg`, `cover.jpeg`, `cover.png`, or `cover.bmp` in the same directory

The image is converted to 1-bit dithered BMP format for display.

### Supported HTML Features

- **Title** — From the `<title>` tag (uses filename if there is no title)
- **Headings** (`<h1>`–`<h6>`) — Shown bold and centered
- **Paragraphs** (`<p>`) — Standard paragraph layout with alignment that you can set
- **Bold** (`<b>`, `<strong>`) — Bold font style
- **Italic** (`<i>`, `<em>`, `<code>`, `<tt>`, `<kbd>`, `<samp>`) — Italic font style (no monospace font is included; code-like inline tags show italic)
- **Preformatted** (`<pre>`) — Block element, forced left-align. Line breaks stay. Tabs expand to 4 spaces. Runs of spaces stay through non-breaking spaces
- **List items** (`<li>`) — Shown as block elements (list containers `<ul>`/`<ol>` are used as inline)
- **Blockquotes** (`<blockquote>`) — Indented block style
- **Divs** (`<div>`) — Block-level grouping
- **Line breaks** (`<br>`) — Inline line breaks
- **HTML entities** — Standard entities (`&amp;`, `&lt;`, `&gt;`, numeric character references)
- **Images** — Not supported (standalone HTML, no image extraction)

---

## EPUB Cache Files

EPUB files use a more complex cache format in `<device-cache>/epub_<hash>/`. The metadata builder accepts up to 500 spine items. It rejects an extra item before TOC processing and does not publish a metadata cache for the unsupported book.

### Image Cache (`images/` subdirectory)

Inline images are converted to BMP and cached:
- `<hash>.bmp` — Converted image (FNV-1a hash of resolved image path)
- `<hash>.failed` — One-byte permanent failure marker. Legacy untyped markers are removed and retried.

Marker read or write failures request a section rebuild. They do not establish a permanent image failure.

### Prepared Chapters (`chapters/` subdirectory)

EPUB chapters larger than 64 KiB use complete normalized XHTML files on the SD card. The file name is `<sourceFingerprint>_<spineIndex>.xhtml`. The parser reads the file in blocks. It does not load the complete chapter into RAM. Preparation writes temporary files and checks all reads, writes, and synchronization before it publishes the result. Cancellation or a detected failure removes the temporary output.

A zero source fingerprint disables reuse. Old virtual-section files and indexes are not used.

## `styles.bin`

### Version 1

This EPUB cache stores parsed external CSS rules. PapyriX prepares it when a chapter first needs layout. A compatible page-cache read does not load CSS. Later layout work loads these rules instead of extracting and parsing the source stylesheets.

All multi-byte fields use little-endian order. The header contains:

| Offset | Size | Field |
|---|---|---|
| `0x00` | 4 bytes | Magic `0x53435850` (`PXCS`) |
| `0x04` | 1 byte | Version `1` |
| `0x05` | 4 bytes | Source fingerprint (`uint32_t`) |
| `0x09` | 2 bytes | Rule count (`uint16_t`, at most 512) |
| `0x0B` | Variable | Rule records |
| End − 4 | 4 bytes | CRC32 of all preceding bytes |

Each rule contains a `uint32_t` selector byte length, 1–256 selector bytes, and 47 style bytes. The style bytes contain a `uint16_t` property mask, five enum bytes, and eight length records. Each length record contains a 32-bit float and one unit byte.

Mask bits 0–12 represent text alignment, font style, font weight, direction, four margins, four paddings, and display. Margins and paddings use top, bottom, left, right order. The five enum bytes represent text alignment, font style, font weight, direction, and display. Their values match `CssStyle.h`.

Length units are `0` for pixels, `1` for `em`, `2` for `rem`, `3` for points, and `4` for percent. The cache keeps relative values and explicit zero properties. Font and viewport changes do not require source CSS parsing. CRC32 uses initial value `0xFFFFFFFF` and final XOR `0xFFFFFFFF`.

A zero-rule cache is valid. A zero source fingerprint disables persistent rule reuse and publication. A missing, outdated, or corrupt cache requires source preparation. The loader rejects truncated records, invalid field values, duplicate selectors, extra bytes, and checksum errors. Each source CSS file remains limited to 64 KiB.

Preparation writes `styles.bin.tmp`, checks each write, synchronizes and closes the file, then publishes only if every step succeeds. Failure before publication keeps the previous cache. Replacement removes the previous file before rename. A publication failure can leave no cache; the next preparation builds it again.

A CSS preparation failure does not publish new pages with incomplete styles. Failure to save complete rules can leave those rules usable in memory. Reading progress and bookmarks use separate files and do not change.

## `book.bin`

### Version 8

This version stores the original EPUB spine order. PapyriX rebuilds older metadata without a migration step. It keeps the source book, settings, progress, and bookmarks. Page numbers can change after the layout rebuild.

ImHex Pattern:

```c++
import std.mem;
import std.string;
import std.core;

// === Configuration ===
#define EXPECTED_VERSION 8
#define MAX_STRING_LENGTH 65535

// === String Structure ===

struct String {
    u32 length [[hidden, comment("String byte length")]];
    if (length > MAX_STRING_LENGTH) {
        std::warning(std::format("Unusually large string length: {} bytes", length));
    }
    char data[length] [[comment("UTF-8 string data")]];
} [[sealed, format("format_string"), comment("Length-prefixed UTF-8 string")]];

fn format_string(String s) {
    return s.data;
};

// === Metadata Structure ===

struct Metadata {
    String title [[comment("Book title")]];
    String author [[comment("Book author")]];
    String language [[comment("Book language tag")]];
    String coverItemHref [[comment("Path to cover image")]];
    String textReferenceHref [[comment("Path to guided first text reference")]];
} [[comment("Book metadata information")]];

// === Spine Entry Structure ===

struct SpineEntry {
    String href [[comment("Resource path")]];
    s16 tocIndex [[comment("Index into TOC (-1 if none)"), color("4ECDC4")]];
} [[comment("Spine entry defining reading order")]];

// === TOC Entry Structure ===

struct TocEntry {
    String title [[comment("Chapter/section title")]];
    String href [[comment("Resource path")]];
    String anchor [[comment("Fragment identifier")]];
    u8 level [[comment("Nesting level (0-255)"), color("95E1D3")]];
    s16 spineIndex [[comment("Index into spine (-1 if none)"), color("F38181")]];
} [[comment("Table of contents entry")]];

// === Book Bin Structure ===

struct BookBin {
    // Header
    u8 version [[comment("Format version"), color("FFD93D")]];

    // Version validation
    if (version != EXPECTED_VERSION) {
        std::error(std::format("Unsupported version: {} (expected {})", version, EXPECTED_VERSION));
    }

    u32 lutOffset [[comment("Offset to lookup tables"), color("6BCB77")]];
    u16 spineCount [[comment("Number of spine entries"), color("4D96FF")]];
    u16 tocCount [[comment("Number of TOC entries"), color("FF6B9D")]];

    // Metadata section
    Metadata metadata [[comment("Book metadata")]];

    // Validate LUT offset alignment
    u32 currentOffset = $;
    if (currentOffset != lutOffset) {
        std::warning(std::format("LUT offset mismatch: expected 0x{:X}, got 0x{:X}", lutOffset, currentOffset));
    }

    // Lookup Tables
    u32 spineLut[spineCount] [[comment("Spine entry offsets"), color("4D96FF")]];
    u32 tocLut[tocCount] [[comment("TOC entry offsets"), color("FF6B9D")]];

    // Data Entries
    SpineEntry spines[spineCount] [[comment("Spine entries (reading order)")]];
    TocEntry toc[tocCount] [[comment("Table of contents entries")]];
};

// === File Parsing ===

BookBin book @ 0x00;

// Validate we've consumed the entire file
u32 fileSize = std::mem::size();
u32 parsedSize = $;

if (parsedSize != fileSize) {
    std::warning(std::format("Unparsed data detected: {} bytes remaining at offset 0x{:X}", fileSize - parsedSize, parsedSize));
}
```

### Related Files

- `toc.retry` — One-byte recovery state. Values from `0` to `3` record the number of recovery attempts. `0xFF` means no declared table of contents.
- `book.bin.new` — Replacement metadata in the `book.bin` format.
- `book.bin.bak` — Previous metadata in the `book.bin` format.

## `section.bin`

### Version 30

PapyriX rebuilds section caches with an unsupported format version when it opens the book. This version adds an image-retry flag for temporary image failures. A section with `imageRetry = 1` keeps its readable pages while PapyriX retries from the section start. A failed or cancelled retry keeps the committed cache. A successful retry replaces the pages and anchor map. Background work defers the retry for a section that is already displayed. If its parser cannot resume, a request for an uncached page starts a rebuild. PapyriX keeps saved reading progress, bookmarks, and usable image BMPs. Page numbers can change after layout.

The page-count index (`metrics.bin`) uses version 10. Anchor maps (`.anchors`) use version 9. PapyriX rejects indexes with an unsupported version before it uses their page counts or anchor positions.

An anchor map contains these fields in order:

1. Magic `0x48434E41` (`uint32_t`).
2. Version (`uint8_t`).
3. Committed LUT offset (`uint32_t`).
4. Entry count (`uint16_t`).
5. For each entry: identifier length (`uint32_t`), identifier bytes, and page number (`uint32_t`).

Integer fields use little-endian byte order. The LUT offset must match the selected cache snapshot. A missing map, an invalid header, or a different LUT offset causes a rebuild when PapyriX needs the anchors. A valid empty anchor map does not cause a rebuild.

Before an extension replaces a valid map, PapyriX keeps it in `.anchors.bak`. The reader checks the current layout and the selected LUT offset before it uses either map. It rejects a map with missing or extra entries.

The logical section path contains an append-only publication log. A legacy version 30 payload can precede the log. New payloads use `<section-path>.g<offset>`, where the decimal offset identifies the pending log record. Anchor maps use the selected payload path followed by `.anchors`.

Log records start at multiples of 36 bytes. The writer pads an incomplete tail before it appends a record. Each record contains nine little-endian `uint32_t` values: magic `0x474C4350`, generation offset, type, page count, LUT offset, bytes consumed, total bytes, flags, and checksum. Types `0x10001`, `0x10002`, and `0x10003` mean pending, committed, and clear. Flag bit 0 means partial and bit 1 means image retry. The checksum is FNV-1a over the first 32 bytes.

For EPUB chapters, the bytes consumed field records the source position at the end of the last published page. A page break inside a word counts only the part on the page. Empty pages do not reset the position. Each image contributes one position, including placeholders and decorative images. The total bytes field stays zero.

The last valid committed record selects the payload and supplies its current page count and LUT offset. A clear record masks earlier records and legacy files. Pending records and damaged tails do not select a payload. The payload header and page format are version 30. Extensions append pages and a LUT to the selected payload, then publish a new record. Therefore, a payload header can contain an older page count and LUT offset.

After a rebuild, PapyriX keeps the preceding generation and its anchors. If the last commit record is damaged, the reader can use that generation. The next successful rebuild removes the older generation.

If a publication write or synchronization reports failure after the complete record reaches storage, the next load can select either the old or the new complete payload. Neither case selects a partial payload. On a page turn, the reader uses the new page number only if recovery selects the new layout. Legacy `.bak` and `.tmp` files are not removed during recovery.

The following ImHex pattern describes a selected payload, not the publication log. Use the committed log record for the current page count and LUT offset.

ImHex Pattern:

```c++
import std.mem;
import std.string;
import std.core;

// === Configuration ===
#define EXPECTED_VERSION 30
#define MAX_STRING_LENGTH 65535

// === String Structure ===

struct String {
    u32 length [[hidden, comment("String byte length")]];
    if (length > MAX_STRING_LENGTH) {
        std::warning(std::format("Unusually large string length: {} bytes", length));
    }
    char data[length] [[comment("UTF-8 string data")]];
} [[sealed, format("format_string"), comment("Length-prefixed UTF-8 string")]];

fn format_string(String s) {
    return s.data;
};

// === Page Structure ===

enum StorageType : u8 {
    PageLine = 1,
    PageImage = 2
};

enum WordStyle : u8 {
    REGULAR = 0,
    BOLD = 1,
    ITALIC = 2,
    BOLD_ITALIC = 3
};

enum BlockStyle : u8 {
    JUSTIFIED = 0,
    LEFT_ALIGN = 1,
    CENTER_ALIGN = 2,
    RIGHT_ALIGN = 3,
};

struct PageLine {
  s16 xPos;
  s16 yPos;
  u16 wordCount;
  String words[wordCount];
  u16 wordXPos[wordCount];
  WordStyle wordStyle[wordCount];
  BlockStyle blockStyle;
};

struct PageImage {
  s16 xPos;
  s16 yPos;
  String cachedBmpPath;  // Path to cached BMP on SD card
  u16 width;
  u16 height;
};

struct PageElement {
    u8 pageElementType;
    if (pageElementType == 1) {
        PageLine pageLine [[inline]];
    } else if (pageElementType == 2) {
        PageImage pageImage [[inline]];
    } else {
        std::error(std::format("Unknown page element type: {}", pageElementType));
    }
};

struct Page {
    u16 elementCount;
    PageElement elements[elementCount] [[inline]];
};

// === Section Bin Structure ===

struct SectionBin {
    // Header
    u8 version [[comment("Format version"), color("FFD93D")]];

    // Version validation
    if (version != EXPECTED_VERSION) {
        std::error(std::format("Unsupported version: {} (expected {})", version, EXPECTED_VERSION));
    }

    // Cache busting parameters
    s32 fontId;
    float lineCompression;
    u8 indentLevel;
    u8 spacingLevel;
    u8 paragraphAlignment;
    bool hyphenation;
    bool showImages;
    u16 viewportWidth;
    u16 viewportHeight;
    u32 pageCount;
    u8 isPartial;
    u32 lutOffset;
    u32 bytesConsumed;
    u32 totalBytes;
    u32 sourceFingerprint;
    u32 fontFingerprint;
    u8 imageRetry [[comment("1: retry images with a new section layout")]];

    Page page[pageCount];

    // Validate LUT offset alignment
    u32 currentOffset = $;
    if (currentOffset != lutOffset) {
        std::warning(std::format("LUT offset mismatch: expected 0x{:X}, got 0x{:X}", lutOffset, currentOffset));
    }

    // Lookup Tables
    u32 lut[pageCount];
};

// === File Parsing ===

SectionBin book @ 0x00;

// Validate we've consumed the entire file
u32 fileSize = std::mem::size();
u32 parsedSize = $;

if (parsedSize != fileSize) {
    std::warning(std::format("Unparsed data detected: {} bytes remaining at offset 0x{:X}", fileSize - parsedSize, parsedSize));
}
```

---

## Bookmarks

### `bookmarks.bin`

Stores saved bookmarks. Present in all cache directories (EPUB, FB2, HTML, TXT, Markdown, XTC).

```
Offset  Size             Description
0x00    1                Bookmark count (uint8_t, firmware maximum 50)
0x01    72 * count       Bookmark entries
```

Each bookmark entry (72 bytes):

```
Offset  Size  Description
0x00    2     Spine index (int16_t) — chapter index for EPUB/FB2, unused for other formats
0x02    2     Section page (int16_t) — page in the chapter/section
0x04    4     Flat page (uint32_t) — absolute page number (used by TXT/Markdown/XTC formats)
0x08    64    Label (char[64]) — null-terminated bookmark title
```

Firmware that supports a maximum of 20 bookmarks loads only the first 20 entries. If this firmware saves the file, the save operation deletes the other entries.

### `bookmarks.txt`

Human-readable companion file exported with `bookmarks.bin`. Contains one line for each bookmark with the label and page position. This file is for user reference only. The firmware does not read it again.

## Go Game

`/.papyrix/apps/go.bin` stores one 9 by 9 game and its full position history.
All multi-byte integers use little-endian order.
The file contains a 24-byte header and one 22-byte record per turn.

| Offset | Bytes | Field |
|---|---|---|
| 0 | 4 | Magic: `PXGO` |
| 4 | 1 | Format version: `1` |
| 5 | 1 | Board side: `9` |
| 6 | 1 | Rules: `1`, Tromp–Taylor with positional superko |
| 7 | 1 | Komi in half-points: `15` |
| 8 | 4 | Opponent seed |
| 12 | 4 | Turn count |
| 16 | 1 | Outcome: `0` playing, `1` scored, `2` Black resigns, `3` White resigns |
| 17 | 3 | Reserved: zero |
| 20 | 4 | CRC32 |

Each turn record starts with a move byte.
Values `0` through `80` identify intersections in row-major order.
Value `81` identifies a pass.
The next 21 bytes contain the resulting board key.
Resignation changes the header outcome without adding a turn record.

The key uses two bits per intersection.
Intersection `i` occupies bits `2 * (i % 4)` in byte `i / 4`.
Values are `0` empty, `1` Black, and `2` White.
Value `3` is invalid.
The unused upper six bits of the last byte are zero.

CRC32 starts at `0xffffffff`.
It covers header bytes 0 through 19, then every turn record.
The stored value is the complement of the result.
The CRC field does not participate in the calculation.

Loading replays every turn and checks its stored key.
It checks positional superko against the full history, including the initial empty board.
File size must equal `24 + turn count * 22`.

Writes use `go.bin.tmp` and `go.bin.bak` through `CheckedFile.h`.
The temporary file must pass write, sync, and close checks before publication.
A failed publication retains the previous complete game.
Loading can recover a valid backup when the main file is invalid or absent.
Replacement does not guarantee recovery from a physical power loss during SD writes.

## Lights Out Game

`/.papyrix/apps/lightsout.bin` stores one 5 by 5 game in 14 bytes.
Multi-byte integers use little-endian order.

| Offset | Bytes | Field |
|---|---|---|
| 0 | 4 | Magic: `PXLO` |
| 4 | 1 | Format version: `1` |
| 5 | 4 | Lights: bits 0 through 24 in row-major order; upper bits are zero |
| 9 | 4 | Move count; stops at `0xffffffff` |
| 13 | 1 | Cursor: cell 0 through 24 in row-major order |

A set bit marks a light that is on. A zero board marks a solved game.
Loading checks the size, magic, version, unused bits, and cursor.
It retains solved games.
Writes use `lightsout.bin.tmp` and `lightsout.bin.bak` through `CheckedFile.h`.
Loading can recover a valid backup when the main file is invalid or absent.
The app does not save each move. Exit and sleep save the current state.

## Sokoban Game

`/.papyrix/apps/sokoban.bin` stores one game in 410 bytes.
Multi-byte integers use little-endian order.
Level indices refer to the 12 built-in levels.
Cell indices use the selected level width and row-major order.

| Offset | Bytes | Field |
|---|---|---|
| 0 | 4 | Magic: `PXSK` |
| 4 | 1 | Format version: `2` |
| 5 | 1 | Level: `0` through `11` |
| 6 | 1 | Player cell |
| 7 | 1 | Box count: `1` through `8`; matches the selected level |
| 8 | 8 | Box cells; the box count selects the active entries |
| 16 | 4 | Move count; stops at `0xffffffff` |
| 20 | 4 | Push count; stops at `0xffffffff` |
| 24 | 1 | Undo count: `0` through `128` |
| 25 | 1 | Next circular undo slot: `0` through `127` |
| 26 | 384 | 128 undo entries; three bytes each |

Each undo entry stores the previous player cell, the pushed box index, and flags.
Box index `255` marks a move without a push.
Flag bit 0 records an increase in the move count.
Flag bit 1 records an increase in the push count.
The remaining flag bits are zero.
Undo decreases a counter only when the move increases it.

Loading checks the record size, magic, version, positions, counters, and circular buffer bounds.
It reverses every active undo entry to check the saved history.
Failed loading leaves the caller's game unchanged.
Writes use `sokoban.bin.tmp` and `sokoban.bin.bak` through `CheckedFile.h`.
Loading can recover a valid backup when the main file is invalid or absent.
Exit and sleep save the game.
Ordinary moves do not write to the SD card.

Version 2 identifies the Papwick level pack. Version 1 uses different levels and cannot load in this version. The app keeps old saves until the user confirms a replacement. Increase the format version when the built-in level maps change.

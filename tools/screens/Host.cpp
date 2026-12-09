#include "Host.h"

#include <GfxRenderer.h>
#include <builtinFonts/reader_2b.h>
#include <builtinFonts/reader_bold_2b.h>
#include <builtinFonts/reader_italic_2b.h>
#include <builtinFonts/reader_large_2b.h>
#include <builtinFonts/reader_large_bold_2b.h>
#include <builtinFonts/reader_large_italic_2b.h>
#include <builtinFonts/reader_medium_2b.h>
#include <builtinFonts/reader_medium_bold_2b.h>
#include <builtinFonts/reader_medium_italic_2b.h>
#include <builtinFonts/reader_xsmall_bold_2b.h>
#include <builtinFonts/reader_xsmall_italic_2b.h>
#include <builtinFonts/reader_xsmall_regular_2b.h>
#include <builtinFonts/small14.h>
#include <builtinFonts/ui_12.h>
#include <builtinFonts/ui_bold_12.h>

#include "config.h"

const EpdFont& screens::readerFont() {
  static EpdFont font(&reader_2b);
  return font;
}

namespace screens {
void initializeFonts(GfxRenderer& renderer) {
  static EpdFont small(&small14), ui(&ui_12), uiBold(&ui_bold_12);
  static EpdFont xs(&reader_xsmall_regular_2b), xsBold(&reader_xsmall_bold_2b), xsItalic(&reader_xsmall_italic_2b);
  static EpdFont bold(&reader_bold_2b), italic(&reader_italic_2b);
  static EpdFont medium(&reader_medium_2b), mediumBold(&reader_medium_bold_2b), mediumItalic(&reader_medium_italic_2b);
  static EpdFont large(&reader_large_2b), largeBold(&reader_large_bold_2b), largeItalic(&reader_large_italic_2b);
  renderer.insertFont(SMALL_FONT_ID, EpdFontFamily(&small));
  renderer.insertFont(UI_FONT_ID, EpdFontFamily(&ui, &uiBold));
  renderer.insertFont(READER_FONT_ID_XSMALL, EpdFontFamily(&xs, &xsBold, &xsItalic, &xsBold));
  renderer.insertFont(READER_FONT_ID, EpdFontFamily(&readerFont(), &bold, &italic, &bold));
  renderer.insertFont(READER_FONT_ID_MEDIUM, EpdFontFamily(&medium, &mediumBold, &mediumItalic, &mediumBold));
  renderer.insertFont(READER_FONT_ID_LARGE, EpdFontFamily(&large, &largeBold, &largeItalic, &largeBold));
  renderer.excludeExternalFont(UI_FONT_ID);
  renderer.excludeExternalFont(SMALL_FONT_ID);
}
}  // namespace screens

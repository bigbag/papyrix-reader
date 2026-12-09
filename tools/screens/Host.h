#pragma once

class GfxRenderer;
class EpdFont;

namespace screens {
const EpdFont& readerFont();
void initializeFonts(GfxRenderer& renderer);
}  // namespace screens

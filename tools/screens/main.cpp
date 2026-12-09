#include <Display.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Theme.h>
#include <TouchTransform.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "Host.h"
#include "Scenes.h"
#include "config.h"
#include "ui/views/ReaderViews.h"

namespace {

bool writePgm(std::ostream& out, const papyrix::hal::Display& display, const GfxRenderer& renderer, bool gray) {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const auto& lsb = display.grayscaleLsb();
  const auto& msb = display.grayscaleMsb();
  if (gray && (lsb.size() != display.getBufferSize() || msb.size() != display.getBufferSize())) return false;
  out << "P5\n" << width << ' ' << height << "\n255\n";
  std::vector<char> row(width);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      papyrix::board::PanelPoint point{};
      if (!papyrix::board::panelFromLogical(static_cast<papyrix::board::DisplayOrientation>(renderer.getOrientation()),
                                            display.getDisplayWidth(), display.getDisplayHeight(), x, y, point))
        return false;
      const size_t index = static_cast<size_t>(point.y) * display.getDisplayWidthBytes() + point.x / 8;
      const uint8_t mask = 0x80 >> (point.x % 8);
      unsigned value = (display.getFrameBuffer()[index] & mask) ? 255 : 0;
      if (gray) {
        const bool lo = lsb[index] & mask;
        const bool hi = msb[index] & mask;
        if (hi) value = lo ? 85 : 170;
      }
      row[x] = static_cast<char>(value);
    }
    out.write(row.data(), row.size());
  }
  return static_cast<bool>(out);
}

bool selfTest() {
  for (bool x3 : {false, true}) {
    papyrix::hal::Display display;
    if (x3) display.setDisplayX3();
    GfxRenderer renderer(display);
    renderer.begin();
    renderer.clearScreen();
    renderer.drawPixel(3, 7);
    renderer.drawPixel(20, 11);
    std::ostringstream out(std::ios::binary);
    if (!writePgm(out, display, renderer, false)) return false;
    const std::string image = out.str();
    const int width = x3 ? 528 : 480;
    const int height = x3 ? 792 : 800;
    const std::string header = "P5\n" + std::to_string(width) + " " + std::to_string(height) + "\n255\n";
    if (image.size() != header.size() + width * height || image.compare(0, header.size(), header) != 0 ||
        image[header.size() + 7 * width + 3] != 0 || image[header.size() + 11 * width + 20] != 0 ||
        static_cast<unsigned char>(image[header.size() + 3 * width + 7]) != 255)
      return false;
    std::ostringstream failed;
    failed.setstate(std::ios::badbit);
    if (writePgm(failed, display, renderer, false)) return false;

    renderer.clearScreen();
    const uint8_t bitmap[] = {0x7f, 0xbf};
    renderer.drawImage(bitmap, 20, 10, 8, 2);
    std::ostringstream bitmapOutput(std::ios::binary);
    if (!writePgm(bitmapOutput, display, renderer, false)) return false;
    const std::string bitmapImage = bitmapOutput.str();
    if (bitmapImage[header.size() + 8 * width + 20] != 0 || bitmapImage[header.size() + 9 * width + 19] != 0 ||
        static_cast<unsigned char>(bitmapImage[header.size() + 8 * width + 21]) != 255)
      return false;

    screens::initializeFonts(renderer);
    const EpdFont& font = screens::readerFont();
    const EpdGlyph* glyph = font.getGlyph('A');
    if (!glyph || !font.data->is2Bit) return false;
    renderer.clearScreen(0);
    renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
    renderer.drawText(READER_FONT_ID, 30, 30, "A");
    renderer.copyGrayscaleLsbBuffers();
    renderer.clearScreen(0);
    renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
    renderer.drawText(READER_FONT_ID, 30, 30, "A");
    renderer.copyGrayscaleMsbBuffers();
    renderer.setRenderMode(GfxRenderer::BW);
    renderer.clearScreen();
    renderer.drawText(READER_FONT_ID, 30, 30, "A");
    std::ostringstream gray(std::ios::binary);
    if (!writePgm(gray, display, renderer, true)) return false;
    const std::string grayImage = gray.str();
    bool sawLight = false, sawDark = false;
    for (int gy = 0; gy < glyph->height; ++gy) {
      for (int gx = 0; gx < glyph->width; ++gx) {
        const int pixel = gy * glyph->width + gx;
        const uint8_t packed = font.data->bitmap[glyph->dataOffset + pixel / 4];
        const unsigned ink = (packed >> (6 - 2 * (pixel % 4))) & 3;
        const int x = 30 + glyph->left + gx;
        const int y = 30 + font.data->ascender - glyph->top + gy;
        if (static_cast<unsigned char>(grayImage[header.size() + y * width + x]) != 255 - 85 * ink) return false;
        sawLight |= ink == 1;
        sawDark |= ink == 2;
      }
    }
    if (!sawLight || !sawDark) return false;

    struct CoverCase {
      int width, height;
      int drawWidths[4], drawHeights[4];
    };
    const CoverCase cases[] = {
        {240, 400, {240, 240, 192, 220}, {400, 400, 320, 368}},
        {241, 399, {241, 241, 193, 222}, {399, 399, 320, 368}},
        {480, 800, {384, 379, 192, 220}, {640, 632, 320, 368}},
    };
    for (const auto orientation : {GfxRenderer::Portrait, GfxRenderer::PortraitInverted,
                                   GfxRenderer::LandscapeClockwise, GfxRenderer::LandscapeCounterClockwise}) {
      renderer.setOrientation(orientation);
      const bool portrait = orientation == GfxRenderer::Portrait || orientation == GfxRenderer::PortraitInverted;
      const int profile = (x3 ? 1 : 0) + (portrait ? 0 : 2);
      const int outputWidth = renderer.getScreenWidth();
      const int outputHeight = renderer.getScreenHeight();
      for (const auto& fixture : cases) {
        const int stride = (fixture.width + 7) / 8;
        std::vector<uint8_t> pixels(stride * fixture.height, 0xff);
        for (int y = 0; y < fixture.height; ++y) {
          for (int x = 0; x < fixture.width; ++x) {
            if ((x < fixture.width / 3 && y < fixture.height / 3) ||
                (x >= fixture.width * 3 / 4 && y < fixture.height / 8) ||
                (x < fixture.width / 8 && y >= fixture.height * 3 / 4) ||
                (x >= fixture.width * 4 / 5 && y >= fixture.height * 2 / 3)) {
              pixels[y * stride + x / 8] &= ~(0x80 >> (x & 7));
            }
          }
        }
        ui::CoverPageView cover;
        cover.setCover(pixels.data(), fixture.width, fixture.height);
        ui::render(renderer, getBuiltinLightTheme(), cover);
        std::ostringstream coverOutput(std::ios::binary);
        if (!writePgm(coverOutput, display, renderer, false)) return false;
        const std::string coverImage = coverOutput.str();
        const std::string prefix =
            "P5\n" + std::to_string(outputWidth) + " " + std::to_string(outputHeight) + "\n255\n";
        const auto pixelAt = [&](int x, int y) {
          return static_cast<unsigned char>(coverImage[prefix.size() + y * outputWidth + x]);
        };
        const int w = fixture.drawWidths[profile], h = fixture.drawHeights[profile];
        const int x = (outputWidth - w) / 2, y = 20;
        if (pixelAt(x, y) != 0 || pixelAt(x + w - 1, y) != 0 || pixelAt(x, y + h - 1) != 0 ||
            pixelAt(x + w - 1, y + h - 1) != 0 || pixelAt(x + w / 4, y + h / 4) != 0 ||
            pixelAt(x + 3 * w / 4, y + h / 4) != 255 || pixelAt(x + w / 2, y + h / 2) != 255 ||
            pixelAt(x - 1, y) != 255 || pixelAt(x + w, y) != 255 || pixelAt(x, y - 1) != 255 ||
            pixelAt(x, y + h) != 255)
          return false;
      }
    }
  }
  return true;
}
bool capture(const std::filesystem::path& directory, const screens::Scene* scenes, size_t count, bool x3, bool touch,
             std::ostream& catalog) {
  for (size_t i = 0; i < count; ++i) {
    const auto& scene = scenes[i];
    papyrix::hal::Display display;
    if (x3) display.setDisplayX3();
    GfxRenderer renderer(display);
    renderer.begin();
    screens::initializeFonts(renderer);
    renderer.clearScreen();
    const Theme theme = getBuiltinLightTheme();
    scene.draw(renderer, theme, touch);
    const auto path = directory / (std::string(scene.id) + ".pgm");
    std::ofstream image(path, std::ios::binary);
    if (!image || !writePgm(image, display, renderer, display.displayGrayCount() > 0)) {
      std::cerr << "Cannot write " << path << '\n';
      return false;
    }
    image.close();
    if (!image) {
      std::cerr << "Cannot close " << path << '\n';
      return false;
    }
    catalog << scene.id << '\t' << scene.title << '\t' << scene.group << '\t' << scene.view << '\n';
    if (!catalog) return false;
  }
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc == 2 && std::string(argv[1]) == "--self-test") return selfTest() ? 0 : 1;
  if (argc != 3) {
    std::cerr << "Usage: papyrix-screens OUTPUT_DIR x4|x3|touch\n";
    return 1;
  }
  const std::string profile = argv[2];
  if (profile != "x4" && profile != "x3" && profile != "touch") {
    std::cerr << "Unknown profile: " << profile << '\n';
    return 1;
  }
  const std::filesystem::path directory = argv[1];
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) {
    std::cerr << "Cannot create " << directory << ": " << error.message() << '\n';
    return 1;
  }
  std::ofstream catalog(directory / "catalog.tsv", std::ios::binary);
  I18n::instance().resetToDefaults();
  const bool x3 = profile == "x3";
  const bool touch = profile == "touch";
  if (!catalog || !capture(directory, screens::readerScenes, screens::readerSceneCount, x3, touch, catalog) ||
      !capture(directory, screens::settingsScenes, screens::settingsSceneCount, x3, touch, catalog)) {
    std::cerr << "Capture failed\n";
    return 1;
  }
  catalog.close();
  if (!catalog) {
    std::cerr << "Cannot close catalog\n";
    return 1;
  }
  return 0;
}

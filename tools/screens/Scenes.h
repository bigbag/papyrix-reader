#pragma once

#include <cstddef>

class GfxRenderer;
struct Theme;

namespace screens {

struct Scene {
  const char* id;
  const char* title;
  const char* group;
  const char* view;
  void (*draw)(GfxRenderer&, const Theme&, bool touch);
};

extern const Scene readerScenes[];
extern const std::size_t readerSceneCount;
extern const Scene settingsScenes[];
extern const std::size_t settingsSceneCount;

}  // namespace screens

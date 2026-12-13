#pragma once

// Screen drawing for the three pages, kept free of Arduino/ESP-IDF includes so
// the same code renders on a host for layout checks (tools/preview.cpp).

#include <FreeInkApp.h>

namespace view {

enum class Page : unsigned char { Menu = 0, Region, OtaSlot };

// Everything the drawing code needs. The strings are owned by the caller and
// only have to outlive the draw call.
struct State {
  Page page = Page::Menu;
  int menuIndex = 0;
  int regionTarget = 2;
  const char* menuRegion = "";
  const char* menuSlot = "";
  const char* regionSubtitle = "";
  const char* slotSubtitle = "";
  const char* slotBody = "";
};

using Screen = freeink::ui::Screen<32>;

void draw(Screen& screen, const State& state);

}  // namespace view

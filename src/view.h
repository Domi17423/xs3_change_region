#pragma once

// Screen drawing for the three pages, kept free of Arduino/ESP-IDF includes so
// the same code renders on a host for layout checks (tools/preview.cpp).

#include <FreeInkApp.h>

namespace view {

enum class Page : unsigned char { Menu = 0, Region, OtaSlot };

// Tap actions. main.cpp routes ActionEvents from App::route() back into the
// same handlers the keys use, so a touch-only unit has a third way in.
using ActionId = freeink::ui::ActionId;

constexpr ActionId ACT_MENU_ROW = 1;    // value = menu index
constexpr ActionId ACT_REGION_ROW = 2;  // value = stored region value
constexpr ActionId ACT_CONFIRM = 3;
constexpr ActionId ACT_BACK = 4;

// Which physical keys the footer should name. The X4C has Confirm/Back GPIOs;
// the X4 Pro has only Power (confirm) and the GT911 capacitive Home key (back).
enum class HintKeys : unsigned char { ConfirmBack = 0, PowerHome };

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
  HintKeys keys = HintKeys::ConfirmBack;
};

using Screen = freeink::ui::Screen<32>;

void draw(Screen& screen, const State& state);

}  // namespace view

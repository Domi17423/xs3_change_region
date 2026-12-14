#include "view.h"

namespace view {
namespace {

using freeink::ui::FooterAction;
using freeink::ui::ListItem;
using freeink::ui::NO_ACTION;

void drawMenu(Screen& s, const State& st) {
  const ListItem items[] = {
      {.label = "Region", .subtitle = st.menuRegion, .actionValue = 0},
      {.label = "OTA slot", .subtitle = st.menuSlot, .actionValue = 1},
  };
  const bool powerHome = st.keys == HintKeys::PowerHome;
  const FooterAction footer[] = {
      {.label = powerHome ? "Power: open" : "Confirm: open", .action = ACT_CONFIRM},
      {.label = powerHome ? "Home: exit" : "Back: exit", .action = ACT_BACK},
  };

  s.header("xs3_change_region");
  s.footer(footer, 2);
  s.list(items, 2, st.menuIndex, ACT_MENU_ROW);
}

void drawRegion(Screen& s, const State& st) {
  const ListItem items[] = {
      {.label = "0  unset", .actionValue = 0},
      {.label = "1  CN", .actionValue = 1},
      {.label = "2  Global", .actionValue = 2},
  };
  const bool powerHome = st.keys == HintKeys::PowerHome;
  const FooterAction footer[] = {
      {.label = powerHome ? "Power: write" : "Confirm: write", .action = ACT_CONFIRM},
      {.label = powerHome ? "Home: cancel" : "Back: cancel", .action = ACT_BACK},
  };

  s.header("Region", nullptr, st.regionSubtitle);
  s.footer(footer, 2);
  s.list(items, 3, st.regionTarget, ACT_REGION_ROW);
}

void drawSlot(Screen& s, const State& st) {
  const bool powerHome = st.keys == HintKeys::PowerHome;
  const FooterAction footer[] = {
      {.label = powerHome ? "Power: switch" : "Confirm: switch", .action = ACT_CONFIRM},
      {.label = powerHome ? "Home: cancel" : "Back: cancel", .action = ACT_BACK},
  };

  s.header("OTA slot", nullptr, st.slotSubtitle);
  s.footer(footer, 2);
  s.centeredText(st.slotBody);
}

}  // namespace

void draw(Screen& s, const State& st) {
  switch (st.page) {
    case Page::Region: drawRegion(s, st); break;
    case Page::OtaSlot: drawSlot(s, st); break;
    case Page::Menu:
    default: drawMenu(s, st); break;
  }
}

}  // namespace view

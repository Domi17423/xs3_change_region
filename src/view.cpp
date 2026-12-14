#include "view.h"

namespace view {
namespace {

using freeink::ui::FooterAction;
using freeink::ui::ListItem;
using freeink::ui::NO_ACTION;

void drawMenu(Screen& s, const State& st) {
  const ListItem items[] = {
      {.label = "Region", .subtitle = st.menuRegion},
      {.label = "OTA slot", .subtitle = st.menuSlot},
  };
  const bool powerHome = st.keys == HintKeys::PowerHome;
  const FooterAction footer[] = {
      {.label = powerHome ? "Power: open" : "Confirm: open"},
      {.label = powerHome ? "Home: exit" : "Back: exit"},
  };

  s.header("xs3_change_region");
  s.footer(footer, 2);
  s.list(items, 2, st.menuIndex, NO_ACTION);
}

void drawRegion(Screen& s, const State& st) {
  const ListItem items[] = {
      {.label = "0  unset"},
      {.label = "1  CN"},
      {.label = "2  Global"},
  };
  const bool powerHome = st.keys == HintKeys::PowerHome;
  const FooterAction footer[] = {
      {.label = powerHome ? "Power: write" : "Confirm: write"},
      {.label = powerHome ? "Home: cancel" : "Back: cancel"},
  };

  s.header("Region", nullptr, st.regionSubtitle);
  s.footer(footer, 2);
  s.list(items, 3, st.regionTarget, NO_ACTION);
}

void drawSlot(Screen& s, const State& st) {
  const bool powerHome = st.keys == HintKeys::PowerHome;
  const FooterAction footer[] = {
      {.label = powerHome ? "Power: switch" : "Confirm: switch"},
      {.label = powerHome ? "Home: cancel" : "Back: cancel"},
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

// Host renderer: draws the three pages into a PBM with the real FreeInkUI
// layout code, so the screen layout can be checked without a device.
//
//   tools/preview.sh            -> build/preview-{menu,region,slot}.png

#include <FreeInkUIDisplayTarget.h>
#include <FreeInkApp.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/view.h"

namespace {

using App = freeink::ui::FreeInkApp<32, 16>;

constexpr int kPanelWidth = 800;
constexpr int kPanelHeight = 480;
constexpr int kPanelWidthBytes = kPanelWidth / 8;

void writePbm(const std::string& path, const std::vector<uint8_t>& fb) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) {
    perror(path.c_str());
    return;
  }
  fprintf(f, "P4\n%d %d\n", kPanelWidth, kPanelHeight);
  fwrite(fb.data(), 1, fb.size(), f);
  fclose(f);
}

view::State stateFor(view::Page page) {
  view::State st;
  st.page = page;
  st.menuIndex = 0;
  st.regionTarget = 2;  // matches kRegionDefault (Global)
  st.menuRegion = "hw_calib/region: 2 (Global)";
  st.menuSlot = "otadata -> app1 (bootable)";
  st.regionSubtitle = "hw_calib/region: 2 (Global)";
  st.slotSubtitle = "0x010000 -> 0x650000";
  st.slotBody = "app1 @0x650000";
  return st;
}

void render(view::Page page, const std::string& out) {
  std::vector<uint8_t> fb(size_t(kPanelWidthBytes) * kPanelHeight, 0xFF);
  freeink::ui::DisplayTarget target(fb.data(), kPanelWidth, kPanelHeight, kPanelWidthBytes);

  view::State st = stateFor(page);
  App app(target, target.deviceContext());
  app.setClearColor(freeink::ui::Color::White);
  app.setScreen(
      [](App::ScreenType& screen, void* user) { view::draw(screen, *static_cast<view::State*>(user)); }, &st);
  app.render(freeink::ui::InputSnapshot{});
  writePbm(out, fb);
  printf("%s (%dx%d logical)\n", out.c_str(), target.logicalWidth(), target.logicalHeight());
}

}  // namespace

int main(int argc, char** argv) {
  const std::string prefix = argc > 1 ? argv[1] : "preview";
  render(view::Page::Menu, prefix + "-menu.pbm");
  render(view::Page::Region, prefix + "-region.pbm");
  render(view::Page::OtaSlot, prefix + "-slot.pbm");
  return 0;
}

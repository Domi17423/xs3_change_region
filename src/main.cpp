// xs3_change_region — two utilities on an ESP32-S3 e-paper reader:
//   * read and write the firmware region (NVS hw_calib/region, u8)
//   * point otadata at the other OTA slot and restart
//
// Written from scratch on the MIT-licensed FreeInk SDK: FreeInkDisplay for the
// panel, InputManager for the keys, FreeInkUI for layout, RecoveryBoot for the
// otadata switch. See README.md and THIRD_PARTY_NOTICES.md.

#include <Arduino.h>
#include <esp_ota_ops.h>

#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <FreeInkApp.h>
#include <FreeInkUIDisplayTarget.h>
#include <InputManager.h>
#include <RecoveryBoot.h>
#include <XteinkDetect.h>

#include "view.h"

#include <esp_partition.h>
#include <nvs.h>
#include <nvs_flash.h>

namespace {

using App = freeink::ui::FreeInkApp<32, 16>;

// Values the vendor firmware stores, and the only ones it understands.
constexpr uint8_t kRegionUnset = 0;
constexpr uint8_t kRegionCN = 1;
constexpr uint8_t kRegionGlobal = 2;
// Target pre-selected on the Region screen when the field holds nothing usable:
// the operator reaching for this tool is normally on a CN unit going Global, so
// the common case is one Confirm away instead of one extra keypress.
constexpr uint8_t kRegionDefault = kRegionGlobal;

constexpr const char* kNvsNamespace = "hw_calib";
constexpr const char* kNvsKey = "region";

struct OtaSlots {
  const esp_partition_t* running = nullptr;  // esp_ota_get_running_partition()
  const esp_partition_t* other = nullptr;    // esp_ota_get_next_update_partition()
  bool otherBootable = false;
  char runningName[12] = "-";
  char otherName[12] = "-";
  char otherStamp[40] = "target holds no app image";
};

struct AppState {
  view::Page page = view::Page::Menu;
  int menuIndex = 0;

  // Region screen.
  bool regionReadable = false;  // the read attempt completed
  bool regionPresent = false;   // a u8 actually exists
  uint8_t regionValue = kRegionUnset;
  int regionTarget = kRegionDefault;
};

AppState g;
OtaSlots gSlots;
char gStatus[64] = "";
char gRegionLine[48] = "";
bool gAppConfirmed = false;

char gSlotLine[48] = "";
bool gGuardDisarmed = false;  // first input this session, see guardNoteInteraction()
char gSlotSubtitle[48] = "";
bool gDirty = true;

EInkDisplay display(BoardConfig::DEFAULT_DEVICE.display.sclk, BoardConfig::DEFAULT_DEVICE.display.mosi,
                    BoardConfig::DEFAULT_DEVICE.display.cs, BoardConfig::DEFAULT_DEVICE.display.dc,
                    BoardConfig::DEFAULT_DEVICE.display.rst, BoardConfig::DEFAULT_DEVICE.display.busy);
InputManager input;
App* gApp = nullptr;

// X4 Pro has no Confirm or Back GPIO: Power is the only action key, and the
// GT911 capacitive Home key is Back. On the X4C the real Confirm button exists,
// so Power is left inert there.
bool powerActsAsConfirm() {
  return BoardConfig::ACTIVE.input.confirm < 0 && !BoardConfig::ACTIVE.touch.synthesizeConfirm;
}

void setStatus(const char* message) {
  snprintf(gStatus, sizeof(gStatus), "%s", message);
  gDirty = true;
}

void setStatusErr(const char* what, esp_err_t err) {
  char buf[64];
  snprintf(buf, sizeof(buf), "%s: %s", what, esp_err_to_name(err));
  setStatus(buf);
}

// App::render() consumes its own hint and resets it to None, so the mode is
// passed in explicitly: reading lastRenderRefreshHint() would send None on every
// paint after the first and the panel would never flush.
void paintNow(freeink::ui::RefreshHint hint = freeink::ui::RefreshHint::Fast) {
  gApp->render(freeink::ui::InputSnapshot{});
  freeink::ui::present(display, hint);
  gDirty = false;
  // Confirm the slot only once something has actually reached the panel, so a
  // bootloader with rollback enabled still reverts an image that dies early.
  if (!gAppConfirmed) {
    esp_ota_mark_app_valid_cancel_rollback();
    gAppConfirmed = true;
  }
}

// ---------------------------------------------------------------------------
// Region (NVS)
// ---------------------------------------------------------------------------

const char* regionValueLabel(int value) {
  switch (value) {
    case kRegionUnset: return "0 (unset)";
    case kRegionCN: return "1 (CN)";
    case kRegionGlobal: return "2 (Global)";
    default: break;
  }
  // A value outside 0..2 is still worth showing as a number: on a device with no
  // console this line is the only way to see what the field actually holds.
  static char unexpected[16];
  snprintf(unexpected, sizeof(unexpected), "%d (unexpected)", value);
  return unexpected;
}

// Absent, wrong type and read error are kept apart: an absent key is normal
// (the first write creates it), a type mismatch would make that write fail, and
// a read error must not be reported as "not set".
bool loadRegion() {
  g.regionReadable = false;
  g.regionPresent = false;
  g.regionValue = kRegionUnset;

  nvs_handle_t h;
  esp_err_t err = nvs_open(kNvsNamespace, NVS_READONLY, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND) {  // namespace not created yet
    g.regionReadable = true;
    g.regionTarget = kRegionDefault;
    return true;
  }
  if (err != ESP_OK) {
    setStatusErr("nvs_open", err);
    return false;
  }

  uint8_t value = 0;
  err = nvs_get_u8(h, kNvsKey, &value);
  nvs_close(h);

  if (err == ESP_ERR_NVS_NOT_FOUND) {
    g.regionReadable = true;
    g.regionTarget = kRegionDefault;
    return true;
  }
  if (err == ESP_ERR_NVS_TYPE_MISMATCH) {
    setStatus("key has another NVS type");
    return false;
  }
  if (err != ESP_OK) {
    setStatusErr("nvs_get_u8", err);
    return false;
  }

  g.regionReadable = true;
  g.regionPresent = true;
  g.regionValue = value;
  // A stored value outside 0..2 is not something we can start from either.
  g.regionTarget = (value <= kRegionGlobal) ? value : kRegionDefault;
  return true;
}

bool writeRegion(uint8_t value) {
  nvs_handle_t h;
  esp_err_t err = nvs_open(kNvsNamespace, NVS_READWRITE, &h);
  if (err != ESP_OK) {
    setStatusErr("nvs_open", err);
    return false;
  }

  err = nvs_set_u8(h, kNvsKey, value);
  if (err == ESP_OK) err = nvs_commit(h);

  // Read back through the same handle: a write that silently did not land
  // would leave the user believing the region changed.
  uint8_t readBack = 0xFF;
  if (err == ESP_OK) {
    esp_err_t rbErr = nvs_get_u8(h, kNvsKey, &readBack);
    if (rbErr != ESP_OK) {
      err = rbErr;
    } else if (readBack != value) {
      err = ESP_ERR_INVALID_STATE;
    }
  }
  nvs_close(h);

  if (err != ESP_OK) {
    setStatusErr("write failed", err);
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// OTA slots
// ---------------------------------------------------------------------------

// A slot only counts as a target if it holds a real app image: switching
// otadata to an empty slot would just bounce the bootloader back.
// pioarduino links a prebuilt descriptor, so desc.date/time is identical in
// every image of this project; the partition offset is what distinguishes two
// slots at runtime, so that is what the screen reports.
bool describePartition(const esp_partition_t* part, char* out, size_t n) {
  esp_app_desc_t desc;
  if (!part || esp_ota_get_partition_description(part, &desc) != ESP_OK) return false;
  if (desc.magic_word != ESP_APP_DESC_MAGIC_WORD) return false;
  snprintf(out, n, "%s @0x%06x", part->label, static_cast<unsigned>(part->address));
  return true;
}

void loadSlots() {
  OtaSlots s;
  s.running = esp_ota_get_running_partition();
  s.other = esp_ota_get_next_update_partition(nullptr);

  if (s.running) snprintf(s.runningName, sizeof(s.runningName), "%s", s.running->label);
  if (s.other) {
    snprintf(s.otherName, sizeof(s.otherName), "%s", s.other->label);
    s.otherBootable = describePartition(s.other, s.otherStamp, sizeof(s.otherStamp));
  }
  gSlots = s;
}

void switchToOtherSlot() {
  loadSlots();
  if (!gSlots.other) {
    setStatus("only one OTA slot");
    return;
  }
  if (!gSlots.otherBootable) {
    setStatus("target holds no app image");
    return;
  }
  if (!freeink::recovery::switchBootPartition(gSlots.other)) {
    setStatus("otadata write failed");
    return;
  }

  char buf[48];
  snprintf(buf, sizeof(buf), "rebooting into %.11s", gSlots.otherName);
  setStatus(buf);
  paintNow(freeink::ui::RefreshHint::Full);
  delay(200);
  esp_restart();
}

// ---------------------------------------------------------------------------
// Boot guard
// ---------------------------------------------------------------------------

// A unit can end up running an image that boots and paints but never accepts
// input -- v1.0.0 on the X4 Pro did exactly that: Power fell into `default` and
// no other key reached the app. The 2nd-stage bootloader has no rollback
// support, so nothing would ever take the device out of that state. This
// counter is the app's own dead-man switch: several boots in a row with no
// input at all, and it points otadata at the other slot and restarts.
constexpr const char* kGuardNamespace = "xs3cr";
constexpr uint8_t kGuardBootLimit = 4;

uint8_t runningSlotId(const esp_partition_t* part) {
  if (!part) return 0;
  if (part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0) return 1;
  if (part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1) return 2;
  return 0;
}

// `settle` records the slot the guard itself moved into: that image is not ours
// to judge, so it suppresses one automatic switch back. Without it two
// unresponsive images would bounce the device between slots forever. Any real
// input clears it, so the guard is armed again after a session that worked.
void guardBootCheck() {
  const uint8_t slot = runningSlotId(esp_ota_get_running_partition());
  if (!slot) return;

  nvs_handle_t h;
  if (nvs_open(kGuardNamespace, NVS_READWRITE, &h) != ESP_OK) return;
  uint8_t miss = 0;
  uint8_t settle = 0;
  nvs_get_u8(h, "miss", &miss);
  nvs_get_u8(h, "settle", &settle);
  if (miss < 255) ++miss;  // a u8 wraps; a device left off for months must not forget
  // Commit before acting: if the switch or the restart then fails, the count
  // has to keep rising or the guard would never fire again.
  nvs_set_u8(h, "miss", miss);
  nvs_commit(h);
  nvs_close(h);

  if (miss < kGuardBootLimit || settle == slot) return;

  const esp_partition_t* other = esp_ota_get_next_update_partition(nullptr);
  char stamp[32];
  if (!other || !describePartition(other, stamp, sizeof(stamp))) {
    Serial.println("guard: other slot holds no app, staying put");
    return;
  }

  Serial.printf("guard: %u boots without input, switching to %s\n", miss, stamp);
  // Clearing the count is unconditional; `settle` only goes in once the switch
  // actually happened, so a failed write cannot cool the guard down for a slot
  // the device never left.
  if (nvs_open(kGuardNamespace, NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_u8(h, "miss", 0);
    nvs_commit(h);
    nvs_close(h);
  }
  if (!freeink::recovery::switchBootPartition(other)) {
    Serial.println("guard: otadata write failed, staying put");
    return;
  }
  if (nvs_open(kGuardNamespace, NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_u8(h, "settle", runningSlotId(other));
    nvs_commit(h);
    nvs_close(h);
  }
  delay(100);
  esp_restart();
}

// Any input the app actually handled proves it is usable, so the boot counter
// goes back to zero. Runs once per session.
void guardNoteInteraction() {
  if (gGuardDisarmed) return;
  gGuardDisarmed = true;
  nvs_handle_t h;
  if (nvs_open(kGuardNamespace, NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_u8(h, "miss", 0);
  nvs_set_u8(h, "settle", 0);
  nvs_commit(h);
  nvs_close(h);
}

// ---------------------------------------------------------------------------
// Screen state
// ---------------------------------------------------------------------------

view::State gView;

void fillView() {
  gView.page = g.page;
  gView.menuIndex = g.menuIndex;
  gView.regionTarget = g.regionTarget;
  gView.keys = powerActsAsConfirm() ? view::HintKeys::PowerHome : view::HintKeys::ConfirmBack;

  if (!g.regionReadable) {
    // Show the actual esp_err_t: the menu is the only place an error can be
    // read on a device with no serial console.
    gView.menuRegion = gStatus[0] ? gStatus : "hw_calib/region: unreadable";
    gView.regionSubtitle = gView.menuRegion;
  } else {
    const char* label = g.regionPresent ? regionValueLabel(g.regionValue) : "not set";
    snprintf(gRegionLine, sizeof(gRegionLine), "hw_calib/region: %s", label);
    gView.menuRegion = gRegionLine;
    gView.regionSubtitle = gStatus[0] ? gStatus : gRegionLine;
  }

  if (gSlots.other) {
    snprintf(gSlotLine, sizeof(gSlotLine), "otadata -> %s (%s)", gSlots.otherName,
             gSlots.otherBootable ? "bootable" : "empty");
  } else {
    snprintf(gSlotLine, sizeof(gSlotLine), "single OTA slot");
  }
  gView.menuSlot = gSlotLine;

  if (gSlots.running && gSlots.other) {
    snprintf(gSlotSubtitle, sizeof(gSlotSubtitle), "0x%06x -> 0x%06x",
             static_cast<unsigned>(gSlots.running->address),
             static_cast<unsigned>(gSlots.other->address));
  } else {
    snprintf(gSlotSubtitle, sizeof(gSlotSubtitle), "%s -> %s", gSlots.runningName, gSlots.otherName);
  }
  gView.slotSubtitle = gSlotSubtitle;
  gView.slotBody = gStatus[0] ? gStatus : gSlots.otherStamp;
}

void screenThunk(App::ScreenType& screen, void* user) {
  fillView();
  view::draw(screen, *static_cast<const view::State*>(user));
}

// ---------------------------------------------------------------------------
// Navigation
// ---------------------------------------------------------------------------

void goTo(view::Page next) {
  g.page = next;
  gStatus[0] = 0;
  gDirty = true;
  gApp->setScreen(screenThunk, &gView, freeink::ui::RefreshHint::Fast);
}

void onConfirm() {
  switch (g.page) {
    case view::Page::Menu:
      if (g.menuIndex == 0) {
        // goTo() clears gStatus, so the read has to happen after it for an NVS
        // error to survive into the frame.
        goTo(view::Page::Region);
        loadRegion();
      } else {
        loadSlots();
        goTo(view::Page::OtaSlot);
      }
      break;
    case view::Page::Region:
      writeRegion(static_cast<uint8_t>(g.regionTarget));
      break;
    case view::Page::OtaSlot:
      switchToOtherSlot();
      break;
  }
}

void move(int delta) {
  if (g.page == view::Page::Menu) {
    g.menuIndex = (g.menuIndex + delta + 2) % 2;
    gDirty = true;
  } else if (g.page == view::Page::Region) {
    g.regionTarget = (g.regionTarget + delta + 3) % 3;
    gDirty = true;
  }
}

void onBack() {
  if (g.page == view::Page::Menu) return;
  // goTo() clears gStatus, so reload after it: this also discards an unconfirmed
  // region target on the Region screen.
  goTo(view::Page::Menu);
  loadRegion();
  loadSlots();
}

// Taps route against the interactions the last paint registered: a row opens or
// selects, the footer acts. This is the only input path that needs no button at
// all, which matters on a unit where Power and Home are the only usable keys.
void onTap(float nx, float ny) {
  const freeink::ui::Point point = freeink::ui::touchToLogical(gApp->device(), nx, ny);
  freeink::ui::InputSnapshot snap;
  snap.touchReleased = true;
  snap.touchX = point.x;
  snap.touchY = point.y;

  const freeink::ui::ActionEvent ev = gApp->route(snap);
  if (!ev) return;
  // Only a tap that hit something counts: a GT911 phantom at power-up must not
  // keep disarming the guard.
  guardNoteInteraction();
  switch (ev.action) {
    case view::ACT_MENU_ROW:
      if (ev.value < 0 || ev.value > 1) return;
      g.menuIndex = ev.value;
      onConfirm();
      break;
    case view::ACT_REGION_ROW:
      if (ev.value < 0 || ev.value > 2) return;
      g.regionTarget = ev.value;  // selecting does not write; Confirm does
      break;
    case view::ACT_CONFIRM: onConfirm(); break;
    case view::ACT_BACK: onBack(); break;
    default: return;
  }
  gDirty = true;
  // The tapped element may no longer exist on the next screen.
  gApp->clearTapFlash();
}

}  // namespace

// Back + Down held at boot points otadata at the other slot -- the same slot the
// OTA-slot screen offers. Back + Up cannot serve here: on X4C Up is GPIO0, the
// ESP32-S3 boot strap, so holding it through reset lands in ROM download mode
// and setup() never runs at all.
//
// The X4 Pro has no Back GPIO, so the combo never fires there. Its only two
// keys that are not the GPIO0 strap are Power and Down, and Power + Down is
// what that profile uses. Left (GPIO0) is deliberately kept out of any boot
// chord.
bool otherSlotComboHeld() {
  input.begin();
  const bool noBackKey = BoardConfig::ACTIVE.input.back < 0;
  int hits = 0;
  for (int i = 0; i < 16 && hits < 5; ++i) {
    input.update();
    const bool held = noBackKey ? (input.isPressed(InputManager::BTN_POWER) && input.isPressed(InputManager::BTN_DOWN))
                                : (input.isPressed(InputManager::BTN_BACK) && input.isPressed(InputManager::BTN_DOWN));
    hits = held ? hits + 1 : 0;
    delay(6);
  }
  return hits >= 5;
}

// Nothing is written unless the other slot actually holds an app: a combo press
// on a half-written slot would otherwise cost a pointless reboot.
void bootOtherSlotIfComboHeld() {
  if (!otherSlotComboHeld()) return;
  const esp_partition_t* other = esp_ota_get_next_update_partition(nullptr);
  char stamp[32];
  if (!describePartition(other, stamp, sizeof(stamp))) {
    Serial.println("combo: other slot holds no app, staying put");
    return;
  }
  Serial.printf("combo: rebooting into %s\n", stamp);
  if (!freeink::recovery::switchBootPartition(other)) {
    Serial.println("combo: otadata write failed, staying put");
    return;
  }
  delay(50);
  esp_restart();
}

void setup() {
  // Rail latches first, then Back+Down held at boot switches to the other slot:
  // that combo is the only way back if a slot boots but the panel probe picks a
  // driver this unit cannot drive.
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  bootOtherSlotIfComboHeld();

  esp_err_t nvsErr = nvs_flash_init();
  if (nvsErr != ESP_OK) {
    // Never erase here: that would take the calibration namespace with it.
    Serial.printf("nvs_flash_init: %s\n", esp_err_to_name(nvsErr));
  }
  // Before the panel comes up: an image that cannot be driven must not cost a
  // full boot (and a repaint) each time the guard fires.
  guardBootCheck();

  // The X4 family ships several panel controllers behind one pinout; this probe
  // promotes the active profile before begin() picks a driver.
  freeink::applyXteinkDisplayController();
  display.begin();
  delay(50);  // let the panel finish powering up so the first paint isn't dropped
  input.begin();
  // Sample the keys on a background task: a blocking panel refresh is a 0.3-2 s
  // window in which a press would otherwise be lost.
  input.beginAsync();

  static freeink::ui::DisplayTarget target(display.getFrameBuffer(), display.getDisplayWidth(),
                                           display.getDisplayHeight(), display.getDisplayWidthBytes());
  static App app(target, target.deviceContext());
  gApp = &app;

  app.setClearColor(freeink::ui::Color::White);
  app.setScreen(screenThunk, &gView, freeink::ui::RefreshHint::Full);

  // Read both sources before the first paint, then paint once: painting earlier
  // shows the "unreadable" placeholder as the boot frame and leaves the truth to
  // a later diff refresh, which reads as "the region was not detected".
  loadRegion();
  loadSlots();
  fillView();
  paintNow(freeink::ui::RefreshHint::Full);
}

void loop() {
  float tapX = 0.0f;
  float tapY = 0.0f;
  while (input.popTouchTap(tapX, tapY)) onTap(tapX, tapY);

  const bool powerIsConfirm = powerActsAsConfirm();

  // GT911 capacitive Home key = Back on touch units. The tap flag is a
  // per-update one-shot owned by the async task, hence the debounce.
  static unsigned long lastHomeTap = 0;
  if (input.hasTouch() && input.wasHomeKeyTapped() && millis() - lastHomeTap > 400) {
    lastHomeTap = millis();
    onBack();
  }

  uint8_t button;
  while (input.popPress(button)) {
    guardNoteInteraction();
    switch (button) {
      case InputManager::BTN_BACK: onBack(); break;
      // X4C has no up/down keys under the panel: those four bottom keys are
      // left/right/confirm/back, and the two side keys are up/down. Accept both
      // pairs so either physical group navigates.
      case InputManager::BTN_UP:
      case InputManager::BTN_LEFT: move(-1); break;
      case InputManager::BTN_DOWN:
      case InputManager::BTN_RIGHT: move(1); break;
      case InputManager::BTN_CONFIRM: onConfirm(); break;
      case InputManager::BTN_POWER:
        if (powerIsConfirm) onConfirm();
        break;
      default: break;
    }
  }

  if (gDirty) paintNow();  // keys are routed by hand, so the UI only draws

  delay(10);
}

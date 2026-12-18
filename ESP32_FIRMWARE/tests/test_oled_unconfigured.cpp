// Host test: with unassigned OLED pins (the repository default) the driver must
// refuse to touch the bus, report NOT CONFIGURED, and let everything else run.
// No pin defines are passed to the compiler here, so both pins stay -1.

#include <cassert>
#include <cstdio>
#include <cstring>

#include "../main/oled_display.h"
#include "../main/oled_ui.h"

namespace {
int g_writes = 0;
bool begin(void*) { ++g_writes; return true; }
void end(void*) {}
bool probe(void*, uint8_t) { ++g_writes; return true; }
bool write(void*, uint8_t, bool, const uint8_t*, size_t) { ++g_writes; return true; }
void delay(void*, uint32_t) {}
}  // namespace

int main() {
  WejOledTransport t{nullptr, begin, end, probe, write, delay};
  wej_oled_set_transport(&t);

  assert(!wej_oled_configured());
  assert(!wej_oled_init());
  assert(wej_oled_status() == WEJ_OLED_NOT_CONFIGURED);
  assert(g_writes == 0);  // not one byte on the bus
  assert(wej_oled_config_hint() != nullptr);
  assert(std::strstr(wej_oled_config_hint(), "SDA") != nullptr);

  // Drawing still works (state is rendered for the serial mirror) and must not
  // crash or report success without a panel.
  WejUiState state;
  wej_ui_state_init(&state);
  state.boot_complete = true;
  state.display.status = WEJ_UI_STATUS_NOT_CONFIGURED;
  WejScreen screen;
  wej_ui_render(&state, &screen);
  wej_oled_render_screen(&screen);
  assert(!wej_oled_flush());
  assert(g_writes == 0);

  // Failing to initialise the display must leave the UI model intact.
  assert(state.master.state == WEJ_MASTER_NOT_READY);
  std::printf("ALL UNCONFIGURED-DISPLAY TESTS PASSED\n");
  return 0;
}

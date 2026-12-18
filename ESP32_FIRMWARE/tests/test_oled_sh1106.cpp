// Host test: SH1106 profile.
//
// Built with -DWEJ_OLED_PANEL_PROFILE=2. An SH1106 has 132 columns of RAM, so a
// 128-pixel wide image must be written with a 2-column offset, and the DC-DC
// enable command is 0xAD 0x8B (not the SSD1306 0x8D 0x14). This test proves the
// profile actually changes the wire format instead of being cosmetic.

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../main/oled_display.h"

namespace {

struct Xfer {
  bool is_data;
  std::vector<uint8_t> bytes;
};
std::vector<Xfer> g_log;

bool begin(void*) { return true; }
void end(void*) {}
bool probe(void*, uint8_t) { return true; }
bool write(void*, uint8_t, bool is_data, const uint8_t* data, size_t len) {
  g_log.push_back({is_data, std::vector<uint8_t>(data, data + len)});
  return true;
}
void delay(void*, uint32_t) {}

}  // namespace

int main() {
  WejOledTransport t{nullptr, begin, end, probe, write, delay};
  wej_oled_set_transport(&t);

  assert(wej_oled_init());
  assert(wej_oled_status() == WEJ_OLED_OK);
  assert(wej_oled_width() == 128 && wej_oled_height() == 64);
  assert(std::strstr(wej_oled_panel_name(), "SH1106") != nullptr);

  // DC-DC enable pair must be present.
  bool saw_ad = false, saw_8b = false;
  for (const Xfer& x : g_log) {
    if (x.is_data || x.bytes.size() != 1) continue;
    if (x.bytes[0] == 0xAD) saw_ad = true;
    if (saw_ad && x.bytes[0] == 0x8B) saw_8b = true;
  }
  assert(saw_ad && saw_8b);

  // Page addressing must use the 2-column RAM offset.
  wej_oled_text(0, 0, "OFFSET", false);
  g_log.clear();
  assert(wej_oled_flush());
  assert(!g_log.empty());
  const std::vector<uint8_t>& cmds = g_log.front().bytes;
  assert(!g_log.front().is_data);
  assert(cmds.size() == 3);
  assert(cmds[0] == 0xB0);
  assert(cmds[1] == 0x02);  // low nibble of column 2
  assert(cmds[2] == 0x10);  // high nibble of column 2
  assert(g_log[1].is_data && g_log[1].bytes.size() == 128);

  std::printf("ALL SH1106 PROFILE TESTS PASSED\n");
  return 0;
}

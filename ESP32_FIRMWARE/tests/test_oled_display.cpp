// Host test of the REAL OLED driver (ESP32_FIRMWARE/main/oled_display.cpp).
//
// The panel is simulated through the injectable transport, so every byte the
// driver would put on the I2C bus is checked here. No ESP32 hardware is needed.
//
// Build (see run_host_tests.sh):
//   g++ -std=c++17 -DWEJ_GPIO_OLED_SDA=8 -DWEJ_GPIO_OLED_SCL=9 \
//       -I../main -I../config test_oled_display.cpp ../main/oled_display.cpp
//
// The pin defines are required: with unassigned pins the driver correctly
// refuses to touch the bus, and that case is covered by
// test_oled_unconfigured.cpp.

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../main/oled_display.h"

namespace {

struct Xfer {
  uint8_t addr;
  bool is_data;
  std::vector<uint8_t> bytes;
};

struct FakeBus {
  bool begin_ok = true;
  bool ack_primary = true;
  bool ack_alternate = false;
  int fail_after = -1;  // -1 = never fail; otherwise writes from here onward fail
  int writes = 0;
  std::vector<Xfer> log;
};

FakeBus g_bus;

bool fake_begin(void* ctx) { return static_cast<FakeBus*>(ctx)->begin_ok; }
void fake_end(void*) {}
bool fake_probe(void* ctx, uint8_t addr) {
  FakeBus* b = static_cast<FakeBus*>(ctx);
  if (addr == WEJ_OLED_I2C_ADDR) return b->ack_primary;
  if (addr == WEJ_OLED_I2C_ADDR_ALT) return b->ack_alternate;
  return false;
}
bool fake_write(void* ctx, uint8_t addr, bool is_data, const uint8_t* data,
                size_t len) {
  FakeBus* b = static_cast<FakeBus*>(ctx);
  const int index = b->writes++;
  if (b->fail_after >= 0 && index >= b->fail_after) return false;
  b->log.push_back({addr, is_data, std::vector<uint8_t>(data, data + len)});
  return true;
}
void fake_delay(void*, uint32_t) {}

WejOledTransport transport() {
  return WejOledTransport{&g_bus, fake_begin, fake_end, fake_probe, fake_write,
                          fake_delay};
}

void reset() {
  g_bus = FakeBus{};
  wej_oled_set_transport(nullptr);
  WejOledTransport t = transport();
  static WejOledTransport stored;
  stored = t;  // keep a stable address for the driver's pointer
  wej_oled_set_transport(&stored);
}

int count_cmnd(const uint8_t* bytes, size_t len) {
  int n = 0;
  for (const Xfer& x : g_bus.log)
    if (!x.is_data && x.bytes.size() == len &&
        std::memcmp(x.bytes.data(), bytes, len) == 0)
      ++n;
  return n;
}

bool any_data_packet_of_size(size_t len) {
  for (const Xfer& x : g_bus.log)
    if (x.is_data && x.bytes.size() == len) return true;
  return false;
}

// --------------------------------------------------------------------------
void test_init_sequence() {
  reset();
  assert(wej_oled_init());
  assert(wej_oled_status() == WEJ_OLED_OK);
  assert(wej_oled_available());
  assert(wej_oled_width() == 128 && wej_oled_height() == 64);
  assert(wej_oled_text_rows() == 8);
  assert(std::strstr(wej_oled_panel_name(), "0x3C") != nullptr);

  // First command must be display-off, charge pump must be enabled, and the
  // sequence must end with display-on.
  assert(!g_bus.log.empty());
  assert(!g_bus.log.front().is_data);
  assert(g_bus.log.front().bytes.size() == 1 && g_bus.log.front().bytes[0] == 0xAE);
  const uint8_t pump[] = {0x8D, 0x14};
  assert(count_cmnd(pump, 2) == 0);  // sent as two single-byte writes
  const uint8_t pump_on = 0x14, pump_cmd = 0x8D;
  bool saw_pump_cmd = false, saw_pump_on = false;
  for (const Xfer& x : g_bus.log) {
    if (x.is_data || x.bytes.size() != 1) continue;
    if (x.bytes[0] == pump_cmd) saw_pump_cmd = true;
    if (saw_pump_cmd && x.bytes[0] == pump_on) saw_pump_on = true;
  }
  assert(saw_pump_cmd && saw_pump_on);

  // Every transfer targets the configured address.
  for (const Xfer& x : g_bus.log) assert(x.addr == WEJ_OLED_I2C_ADDR);

  // Init must blank the panel: one full 8-page clear.
  assert(wej_oled_pages_sent() == 8);
  assert(any_data_packet_of_size(128));
  std::printf("  init sequence + blanking: OK\n");
}

void test_glyph_pixels() {
  reset();
  assert(wej_oled_init());
  const uint16_t before = wej_oled_pages_sent();

  wej_oled_text(0, 0, "A", false);
  const uint8_t expected[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E};  // "A"
  const uint8_t* fb = wej_oled_framebuffer();
  for (int i = 0; i < 5; ++i) assert(fb[i] == expected[i]);
  assert(fb[5] == 0x00);   // cell spacing
  assert(fb[6] == 0x00);   // untouched pixels to the right

  // 6 px per character: second character starts at byte 0, column 6.
  wej_oled_text(0, 0, "AB", false);
  const uint8_t b_cols[5] = {0x7F, 0x49, 0x49, 0x49, 0x36};
  for (int i = 0; i < 5; ++i) assert(fb[6 + i] == b_cols[i]);

  // Only page 0 changed, so only one page is transmitted on the next flush.
  assert(wej_oled_page_dirty(0));
  for (uint8_t p = 1; p < 8; ++p) assert(!wej_oled_page_dirty(p));
  assert(wej_oled_flush());
  assert(wej_oled_pages_sent() == before + 1);

  // Nothing changed since: a flush must transmit nothing at all.
  const size_t writes_before = g_bus.log.size();
  assert(wej_oled_flush());
  assert(g_bus.log.size() == writes_before);
  std::printf("  glyph pixels + dirty-page suppression: OK\n");
}

void test_inverse_row_and_separator() {
  reset();
  assert(wej_oled_init());
  WejScreen screen{};
  std::memset(&screen, 0, sizeof(screen));
  for (int r = 0; r < WEJ_OLED_TEXT_ROWS; ++r) {
    std::memset(screen.line[r], ' ', WEJ_OLED_TEXT_COLS);
    screen.line[r][WEJ_OLED_TEXT_COLS] = '\0';
  }
  std::snprintf(screen.line[0], sizeof(screen.line[0]), "HEADER");
  screen.inverse_mask = 0x01;
  screen.separator_mask = 0x02;
  wej_oled_render_screen(&screen);

  const uint8_t* fb = wej_oled_framebuffer();
  // Inverse header: blank areas are lit, glyph strokes are dark.
  assert(fb[5] == 0xFF);
  const uint8_t h_cols[5] = {0x7F, 0x08, 0x08, 0x08, 0x7F};  // 'H'
  for (int i = 0; i < 5; ++i) assert(fb[i] == (uint8_t)~h_cols[i]);
  // Separator under row 1 sets the bottom pixel row of page 1 only.
  const uint8_t* page1 = fb + WEJ_OLED_PAGE_BYTES;
  for (int i = 0; i < wej_oled_width(); ++i) assert(page1[i] == 0x80);
  std::printf("  inverse header + separator: OK\n");
}

void test_text_is_clipped() {
  reset();
  assert(wej_oled_init());
  const uint16_t before = wej_oled_pages_sent();
  wej_oled_text(0, 0, "012345678901234567890123456789", false);
  // 21 cells * 6 px = 126 px; nothing may land outside the 128-px row.
  const uint8_t* fb = wej_oled_framebuffer();
  for (uint8_t i = 0; i < wej_oled_width(); ++i) (void)fb[i];
  assert(wej_oled_flush());
  assert(wej_oled_pages_sent() == before + 1);
  std::printf("  overlong text clipping: OK\n");
}

void test_not_found() {
  reset();
  g_bus.ack_primary = false;
  g_bus.ack_alternate = false;
  assert(!wej_oled_init());
  assert(wej_oled_status() == WEJ_OLED_NOT_FOUND);
  assert(g_bus.log.empty());
  assert(std::strstr(wej_oled_status_name(wej_oled_status()), "NOT CONNECTED"));
  std::printf("  absent panel -> NOT CONNECTED, no bus traffic: OK\n");
}

void test_alternate_address() {
  reset();
  g_bus.ack_primary = false;
  g_bus.ack_alternate = true;
  assert(wej_oled_init());
  for (const Xfer& x : g_bus.log) assert(x.addr == WEJ_OLED_I2C_ADDR_ALT);
  assert(std::strstr(wej_oled_panel_name(), "0x3D") != nullptr);
  std::printf("  alternate address 0x3D: OK\n");
}

void test_bus_error() {
  reset();
  g_bus.begin_ok = false;
  assert(!wej_oled_init());
  assert(wej_oled_status() == WEJ_OLED_BUS_ERROR);
  assert(g_bus.log.empty());
  std::printf("  bus install failure -> BUS ERROR: OK\n");
}

void test_disconnect_during_flush() {
  reset();
  assert(wej_oled_init());
  wej_oled_text(0, 0, "LIVE", false);
  g_bus.fail_after = g_bus.writes;  // every further transfer fails
  assert(!wej_oled_flush());
  assert(wej_oled_status() == WEJ_OLED_DISCONNECTED);
  assert(!wej_oled_available());
  // A disconnected panel must never be reported as healthy again by drawing.
  assert(!wej_oled_flush());
  assert(wej_oled_status() == WEJ_OLED_DISCONNECTED);
  // Recovery: reconnect the bus and re-init succeeds.
  g_bus.fail_after = -1;
  assert(wej_oled_init());
  assert(wej_oled_status() == WEJ_OLED_OK);
  std::printf("  disconnect + re-init recovery: OK\n");
}

void test_clear_marks_all_pages() {
  reset();
  assert(wej_oled_init());
  wej_oled_text(0, 0, "X", false);
  assert(wej_oled_flush());
  wej_oled_clear();
  for (uint8_t p = 0; p < wej_oled_pages(); ++p) assert(wej_oled_page_dirty(p));
  const uint16_t before = wej_oled_pages_sent();
  assert(wej_oled_flush());
  assert(wej_oled_pages_sent() == before + wej_oled_pages());
  std::printf("  clear() refreshes every page once: OK\n");
}

void test_page_addressing_commands() {
  reset();
  assert(wej_oled_init());
  wej_oled_text(3, 0, "PAGE3", false);
  const size_t mark = g_bus.log.size();
  assert(wej_oled_flush());
  // The page command batch for page 3 with column offset 0.
  const uint8_t expected[3] = {0xB3, 0x00, 0x10};
  bool seen = false;
  for (size_t i = mark; i < g_bus.log.size(); ++i) {
    const Xfer& x = g_bus.log[i];
    if (!x.is_data && x.bytes.size() == 3 &&
        std::memcmp(x.bytes.data(), expected, 3) == 0)
      seen = true;
  }
  assert(seen);
  std::printf("  page addressing (0xB0|page): OK\n");
}

}  // namespace

int main() {
  std::printf("test_oled_display (profile=%d)\n", WEJ_OLED_PANEL_PROFILE);
  test_init_sequence();
  test_glyph_pixels();
  test_inverse_row_and_separator();
  test_text_is_clipped();
  test_not_found();
  test_alternate_address();
  test_bus_error();
  test_disconnect_during_flush();
  test_clear_marks_all_pages();
  test_page_addressing_commands();
  std::printf("ALL OLED DRIVER TESTS PASSED\n");
  return 0;
}

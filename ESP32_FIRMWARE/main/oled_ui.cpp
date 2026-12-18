#include "oled_ui.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#if defined(ESP_PLATFORM)
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#endif

namespace {

const char* kClassLabel[] = {"WET", "DRY", "METAL", "PLASTIC"};

void put(WejScreen* s, int row, const char* fmt, ...) {
  if (!s || row < 0 || row >= WEJ_OLED_TEXT_ROWS) return;
  char* dst = s->line[row];
  va_list ap;
  va_start(ap, fmt);
  const int written = std::vsnprintf(dst, WEJ_OLED_TEXT_COLS + 1, fmt, ap);
  va_end(ap);
  // Fixed-width rows: pad with spaces so stale glyphs are always overwritten
  // and the panel never keeps pixels from a longer previous string.
  if (written < 0) {
    std::memset(dst, ' ', WEJ_OLED_TEXT_COLS);
  } else {
    int len = written;
    if (len > WEJ_OLED_TEXT_COLS) len = WEJ_OLED_TEXT_COLS;
    for (int i = len; i < WEJ_OLED_TEXT_COLS; ++i) dst[i] = ' ';
  }
  dst[WEJ_OLED_TEXT_COLS] = '\0';
}

void clear_screen(WejScreen* s) {
  if (!s) return;
  std::memset(s, 0, sizeof(*s));
  for (int r = 0; r < WEJ_OLED_TEXT_ROWS; ++r) {
    std::memset(s->line[r], ' ', WEJ_OLED_TEXT_COLS);
    s->line[r][WEJ_OLED_TEXT_COLS] = '\0';
  }
}

const char* short_status(WejUiStatus st) {
  switch (st) {
    case WEJ_UI_STATUS_NOT_CONFIGURED: return "NOT CFG";
    case WEJ_UI_STATUS_NOT_CONNECTED: return "NO LINK";
    case WEJ_UI_STATUS_INITIALIZING: return "INIT";
    case WEJ_UI_STATUS_READY: return "READY";
    case WEJ_UI_STATUS_ERROR: return "ERROR";
    case WEJ_UI_STATUS_NOT_IMPLEMENTED: return "N/A";
    default: return "UNKNOWN";
  }
}

const char* class_label(WejClass c) {
  switch (c) {
    case WEJ_CLASS_WET: return kClassLabel[0];
    case WEJ_CLASS_DRY: return kClassLabel[1];
    case WEJ_CLASS_METAL: return kClassLabel[2];
    case WEJ_CLASS_PLASTIC: return kClassLabel[3];
    default: return "UNKNOWN";
  }
}

const char* dest_short(WejDestination d) {
  switch (d) {
    case WEJ_ROUTE_WET_ORGANIC: return "WET/ORG";
    case WEJ_ROUTE_DRY_PLASTIC: return "DRY/PLASTIC";
    case WEJ_ROUTE_METAL: return "METAL";
    case WEJ_ROUTE_PAPER_OTHER: return "PAPER/OTHER";
    default: return "INVALID";
  }
}

const char* classification_short(WejClassificationStatus st) {
  switch (st) {
    case WEJ_CLASSIFY_OK: return "OK";
    case WEJ_CLASSIFY_CAMERA_COMMUNICATION: return "CAM LINK";
    case WEJ_CLASSIFY_CAPTURE_FAILED: return "CAPTURE";
    case WEJ_CLASSIFY_INVALID_IMAGE: return "BAD IMAGE";
    case WEJ_CLASSIFY_INFERENCE_FAILED: return "INFERENCE";
    case WEJ_CLASSIFY_MODEL_UNAVAILABLE: return "NO MODEL";
    case WEJ_CLASSIFY_MALFORMED_RESULT: return "BAD RESULT";
    default: return "UNKNOWN";
  }
}

const char* bin_label(int index) {
  switch (index) {
    case 0: return "WET";
    case 1: return "DRY";
    case 2: return "METAL";
    case 3: return "PAPER";
    default: return "BIN";
  }
}

int bin_index(WejDestination d) {
  switch (d) {
    case WEJ_ROUTE_WET_ORGANIC: return 0;
    case WEJ_ROUTE_DRY_PLASTIC: return 1;
    case WEJ_ROUTE_METAL: return 2;
    case WEJ_ROUTE_PAPER_OTHER: return 3;
    default: return -1;
  }
}

void format_uptime(uint32_t ms, char* buf, size_t len) {
  const uint32_t total = ms / 1000U;
  if (total >= 3600U) {
    std::snprintf(buf, len, "%lu:%02lu:%02lu", (unsigned long)(total / 3600U),
                  (unsigned long)((total / 60U) % 60U),
                  (unsigned long)(total % 60U));
  } else {
    std::snprintf(buf, len, "%02lu:%02lu", (unsigned long)(total / 60U),
                  (unsigned long)(total % 60U));
  }
}

bool error_active(const WejUiState* s) {
  if (!s) return false;
  if (s->master.state == WEJ_MASTER_NOT_READY) return true;
  if (!s->master.last_error) return false;
  return (uint32_t)(s->uptime_ms - s->master.last_error_at_ms) <
         WEJ_UI_ERROR_HOLD_MS;
}

void render_boot(const WejUiState* s, WejScreen* scr) {
  clear_screen(scr);
  scr->inverse_mask = 0x01;
  put(scr, 0, "WALL-E JUNIOR");
  put(scr, 1, "FW %s", s->firmware_version ? s->firmware_version : "?");
  put(scr, 2, "AI  : %s", short_status(s->ai.status));
  put(scr, 3, "CAM : %s", short_status(s->camera.status));
  put(scr, 4, "SENS: %s", short_status(s->fill_sensors.status));
  put(scr, 5, "DISP: %s", short_status(s->display.status));
  if (s->boot_stage) {
    put(scr, 6, "> %s", s->boot_stage);
  } else if (s->master.last_error) {
    put(scr, 6, "! %s", s->master.last_error);
  } else {
    put(scr, 6, "> SELF CHECK");
  }
  if (s->display.status == WEJ_UI_STATUS_NOT_CONFIGURED ||
      s->display.status == WEJ_UI_STATUS_NOT_CONNECTED ||
      s->display.status == WEJ_UI_STATUS_ERROR) {
    put(scr, 7, "PANEL: UNAVAILABLE");
  } else if (!s->panel_confirmed) {
    put(scr, 7, "PANEL: ASSUMED");
  } else {
    put(scr, 7, "%s", s->panel_name ? s->panel_name : "PANEL: OK");
  }
  scr->separator_mask = 0x02;
}

void render_dashboard(const WejUiState* s, WejScreen* scr) {
  clear_screen(scr);
  const char* headline = "NOT READY";
  switch (s->master.state) {
    case WEJ_MASTER_STANDBY: headline = "READY"; break;
    case WEJ_MASTER_NOT_READY: headline = "NOT READY"; break;
    case WEJ_MASTER_ERROR: headline = "FAULT"; break;
    case WEJ_MASTER_STARTUP: headline = "STARTING"; break;
    default: headline = "BUSY"; break;
  }
  scr->inverse_mask = 0x01;
  put(scr, 0, "WALL-E JR  %s", headline);
  put(scr, 1, "AI:%-5s CAM:%-5s", short_status(s->ai.status),
      short_status(s->camera.status));
  unsigned bins_ok = 0;
  for (int i = 0; i < 4; ++i)
    if (s->master.fill[i].available) ++bins_ok;
  put(scr, 2, "FILL:%u/4  MOIST:%s", bins_ok, short_status(s->moisture.status));
  put(scr, 3, "IND:%-5s IR:%-5s", short_status(s->inductive.status),
      short_status(s->ir_obstacle.status));
  put(scr, 4, "STATE:%s", wej_ui_step_label(s->master.state));
  if (s->master.classification_valid) {
    char conf[8];
    if (s->master.confidence >= 0.0f)
      std::snprintf(conf, sizeof(conf), "%.0f%%", (double)(s->master.confidence * 100.0f));
    else
      std::snprintf(conf, sizeof(conf), "N/A");
    put(scr, 5, "LAST:%-7s %s", class_label(s->master.model_class), conf);
  } else {
    put(scr, 5, "LAST:---  CONF:N/A");
  }
  if (s->master.destination != WEJ_ROUTE_INVALID)
    put(scr, 6, "SORT:%s", dest_short(s->master.destination));
  else
    put(scr, 6, "SORT:PENDING");
  char up[16];
  format_uptime(s->uptime_ms, up, sizeof(up));
  put(scr, 7, "UP %s OK%u E%u", up, (unsigned)s->master.cycles_completed,
      (unsigned)s->master.cycles_failed);
}

void render_classify(const WejUiState* s, WejScreen* scr) {
  clear_screen(scr);
  scr->inverse_mask = 0x01;
  put(scr, 0, "AI CLASSIFICATION");
  const bool have_result = s->master.classification_valid;
  if (have_result) {
    put(scr, 1, "CLASS :%s", class_label(s->master.model_class));
    put(scr, 2, "CONF  :%.1f%%", (double)(s->master.confidence * 100.0f));
  } else {
    put(scr, 1, "CLASS :---");
    put(scr, 2, "CONF  :N/A");
  }
  put(scr, 3, "RESULT:%s", classification_short(s->master.classification_status));
  if (s->moisture.status == WEJ_UI_STATUS_READY) {
    put(scr, 4, "MOIST :%s", s->moisture.detail ? s->moisture.detail : "READY");
  } else {
    put(scr, 4, "MOIST :%s", short_status(s->moisture.status));
  }
  if (s->moisture_override_possible) {
    put(scr, 5, "OVERRIDE:%s", s->moisture_override_applied ? "YES" : "NO");
  } else {
    put(scr, 5, "OVERRIDE:N/A");
  }
  if (s->master.destination != WEJ_ROUTE_INVALID)
    put(scr, 6, "FINAL :%s", dest_short(s->master.destination));
  else
    put(scr, 6, "FINAL :PENDING");
  put(scr, 7, "MODEL:LOCAL INT8");
  scr->separator_mask = 0x04;
}

void render_operation(const WejUiState* s, WejScreen* scr) {
  clear_screen(scr);
  scr->inverse_mask = 0x01;
  put(scr, 0, "SORTING:%s", dest_short(s->master.destination));
  put(scr, 1, "STEP  :%s", wej_ui_step_label(s->master.state));
  if (s->pan_cmd_sent || s->tilt_cmd_sent) {
    put(scr, 2, "CMD P%03u T%03u", (unsigned)s->pan_cmd_deg,
        (unsigned)s->tilt_cmd_deg);
  } else {
    put(scr, 2, "CMD  :---");
  }
  if (s->pan_position_confirmed || s->tilt_position_confirmed)
    put(scr, 3, "CONFIRM:PASS");
  else
    put(scr, 3, "CONFIRM:NO FB");  // no position feedback hardware exists
  const int idx = bin_index(s->master.destination);
  if (idx >= 0 && s->master.fill[idx].available) {
    put(scr, 4, "BIN %-5s:%u%%", bin_label(idx),
        (unsigned)s->master.fill[idx].fill_percent);
  } else {
    put(scr, 4, "BIN   :N/A");
  }
  put(scr, 5, "DRIVE :%s", short_status(s->drive.status));
  if (s->master.fill_sweep_done)
    put(scr, 6, "SORT  :CONFIRMED");
  else
    put(scr, 6, "SORT  :IN PROGRESS");
  put(scr, 7, "STATE :%s", wej_ui_step_label(s->master.state));
  scr->separator_mask = 0x02;
}

void render_error(const WejUiState* s, WejScreen* scr) {
  clear_screen(scr);
  scr->inverse_mask = 0x01;
  put(scr, 0, "SYSTEM ERROR");
  const char* message = s->master.last_error;
  if (!message) {
    if (s->master.state == WEJ_MASTER_NOT_READY)
      message = s->boot_stage ? s->boot_stage : "STARTUP BLOCKED";
    else if (s->camera.status == WEJ_UI_STATUS_ERROR)
      message = s->camera.detail ? s->camera.detail : "CAMERA ERROR";
    else
      message = s->last_event ? s->last_event : "UNSPECIFIED";
  }
  put(scr, 1, "%s", message);
  put(scr, 2, "AI:%s CAM:%s", short_status(s->ai.status),
      short_status(s->camera.status));
  put(scr, 3, "SENS:%s DISP:%s", short_status(s->fill_sensors.status),
      short_status(s->display.status));
  if (s->master.state == WEJ_MASTER_NOT_READY) {
    put(scr, 4, "RECOVERY:STOPPED");
  } else if (s->master.state == WEJ_MASTER_ERROR) {
    put(scr, 4, "RECOVERY:SAFE HOLD");
  } else {
    put(scr, 4, "RECOVERY:RE-ARM");
  }
  put(scr, 5, "ACTUATION:%s",
      s->master.low_confidence_fallback ? "FALLBACK" : "LOCKED");
  put(scr, 6, "SEE SERIAL LOG");
  char up[16];
  format_uptime(s->uptime_ms, up, sizeof(up));
  put(scr, 7, "UP %s", up);
  scr->separator_mask = 0x02;
}

}  // namespace

const char* wej_ui_status_name(WejUiStatus status) {
  switch (status) {
    case WEJ_UI_STATUS_NOT_CONFIGURED: return "NOT CONFIGURED";
    case WEJ_UI_STATUS_NOT_CONNECTED: return "NOT CONNECTED";
    case WEJ_UI_STATUS_INITIALIZING: return "INITIALIZING";
    case WEJ_UI_STATUS_READY: return "READY";
    case WEJ_UI_STATUS_ERROR: return "ERROR";
    case WEJ_UI_STATUS_NOT_IMPLEMENTED: return "NOT IMPLEMENTED";
    default: return "UNKNOWN";
  }
}

const char* wej_ui_step_label(WejMasterState state) {
  switch (state) {
    case WEJ_MASTER_STARTUP: return "STARTUP";
    case WEJ_MASTER_STANDBY: return "STANDBY";
    case WEJ_MASTER_SETTLING_OBJECT: return "SETTLE";
    case WEJ_MASTER_CLASSIFYING: return "AI CAPTURE";
    case WEJ_MASTER_MOVE_PAN: return "PAN MOVE";
    case WEJ_MASTER_WAIT_PAN_SETTLE: return "PAN SETTLE";
    case WEJ_MASTER_MOVE_TILT: return "TILT MOVE";
    case WEJ_MASTER_RELEASE_WAIT: return "RELEASE";
    case WEJ_MASTER_HOME_TILT: return "TILT HOME";
    case WEJ_MASTER_WAIT_TILT_HOME: return "TILT SETTLE";
    case WEJ_MASTER_HOME_PAN: return "PAN HOME";
    case WEJ_MASTER_WAIT_PAN_HOME: return "PAN SETTLE";
    case WEJ_MASTER_POST_SORT_SENSORS: return "BIN CHECK";
    case WEJ_MASTER_REARM: return "RE-ARM";
    case WEJ_MASTER_ERROR: return "ERROR";
    case WEJ_MASTER_NOT_READY: return "NOT READY";
    default: return "INVALID";
  }
}

const char* wej_ui_screen_name(WejUiScreenId id) {
  switch (id) {
    case WEJ_UI_SCREEN_BOOT: return "boot";
    case WEJ_UI_SCREEN_DASHBOARD: return "dashboard";
    case WEJ_UI_SCREEN_CLASSIFY: return "classification";
    case WEJ_UI_SCREEN_OPERATION: return "operation";
    case WEJ_UI_SCREEN_ERROR: return "error";
    default: return "invalid";
  }
}

void wej_ui_state_init(WejUiState* state) {
  if (!state) return;
  std::memset(state, 0, sizeof(*state));
  state->firmware_version = "0.2.0";
  state->ai.status = WEJ_UI_STATUS_UNKNOWN;
  state->camera.status = WEJ_UI_STATUS_UNKNOWN;
  state->fill_sensors.status = WEJ_UI_STATUS_UNKNOWN;
  state->moisture.status = WEJ_UI_STATUS_NOT_IMPLEMENTED;
  state->inductive.status = WEJ_UI_STATUS_NOT_IMPLEMENTED;
  state->ir_obstacle.status = WEJ_UI_STATUS_NOT_IMPLEMENTED;
  state->drive.status = WEJ_UI_STATUS_NOT_IMPLEMENTED;
  state->display.status = WEJ_UI_STATUS_UNKNOWN;
  state->master.state = WEJ_MASTER_NOT_READY;
  state->master.model_class = WEJ_CLASS_UNKNOWN;
  state->master.destination = WEJ_ROUTE_INVALID;
  state->master.confidence = 0.0f;
  state->master.classification_status = WEJ_CLASSIFY_OK;
  state->pan_cmd_deg = 0;
  state->tilt_cmd_deg = 0;
  state->panel_name = wej_oled_panel_name();
  state->panel_confirmed = wej_oled_panel_confirmed();
}

WejUiScreenId wej_ui_select_screen(const WejUiState* state) {
  if (!state) return WEJ_UI_SCREEN_BOOT;
  if (!state->boot_complete) return WEJ_UI_SCREEN_BOOT;
  if (error_active(state)) return WEJ_UI_SCREEN_ERROR;
  switch (state->master.state) {
    case WEJ_MASTER_SETTLING_OBJECT:
    case WEJ_MASTER_CLASSIFYING:
    case WEJ_MASTER_MOVE_PAN:
      return WEJ_UI_SCREEN_CLASSIFY;
    case WEJ_MASTER_WAIT_PAN_SETTLE:
    case WEJ_MASTER_MOVE_TILT:
    case WEJ_MASTER_RELEASE_WAIT:
    case WEJ_MASTER_HOME_TILT:
    case WEJ_MASTER_WAIT_TILT_HOME:
    case WEJ_MASTER_HOME_PAN:
    case WEJ_MASTER_WAIT_PAN_HOME:
    case WEJ_MASTER_POST_SORT_SENSORS:
      return WEJ_UI_SCREEN_OPERATION;
    default:
      return WEJ_UI_SCREEN_DASHBOARD;
  }
}

void wej_ui_render(const WejUiState* state, WejScreen* screen) {
  if (!screen) return;
  clear_screen(screen);
  if (!state) return;
  switch (wej_ui_select_screen(state)) {
    case WEJ_UI_SCREEN_BOOT: render_boot(state, screen); break;
    case WEJ_UI_SCREEN_CLASSIFY: render_classify(state, screen); break;
    case WEJ_UI_SCREEN_OPERATION: render_operation(state, screen); break;
    case WEJ_UI_SCREEN_ERROR: render_error(state, screen); break;
    case WEJ_UI_SCREEN_DASHBOARD:
    default: render_dashboard(state, screen); break;
  }
  // Separator rows draw a line on the glyph blank row; keep text rows intact.
  for (int r = 0; r < WEJ_OLED_TEXT_ROWS; ++r)
    screen->line[r][WEJ_OLED_TEXT_COLS] = '\0';
}

// ---------------------------------------------------------------------------
// Platform glue
// ---------------------------------------------------------------------------
#if defined(ESP_PLATFORM)
namespace {

SemaphoreHandle_t g_lock = nullptr;
WejUiState g_published;
bool g_have_state = false;
WejOledStatus g_logged_status = WEJ_OLED_OK;  // forces one log on first pass
bool g_status_logged = false;
char g_logged_screen[WEJ_OLED_TEXT_ROWS][WEJ_OLED_TEXT_COLS + 1];
bool g_screen_logged = false;

void lock() {
  if (!g_lock) g_lock = xSemaphoreCreateMutex();
  if (g_lock) (void)xSemaphoreTake(g_lock, portMAX_DELAY);
}
void unlock() {
  if (g_lock) (void)xSemaphoreGive(g_lock);
}

void copy_state(WejUiState* out) {
  lock();
  if (g_have_state) {
    *out = g_published;
  } else {
    wej_ui_state_init(out);
  }
  unlock();
}

void log_screen_if_changed(const WejScreen& screen) {
  bool changed = !g_screen_logged;
  for (int r = 0; r < WEJ_OLED_TEXT_ROWS && !changed; ++r)
    if (std::strncmp(g_logged_screen[r], screen.line[r], WEJ_OLED_TEXT_COLS) != 0)
      changed = true;
  if (!changed) return;
  for (int r = 0; r < WEJ_OLED_TEXT_ROWS; ++r) {
    std::memcpy(g_logged_screen[r], screen.line[r], WEJ_OLED_TEXT_COLS + 1);
    std::printf("[oled] |%s|\n", screen.line[r]);
  }
  g_screen_logged = true;
}

void ui_task(void*) {
  TickType_t last_retry = xTaskGetTickCount();
  for (;;) {
    WejUiState state;
    copy_state(&state);
    WejScreen screen;
    wej_ui_render(&state, &screen);

    if (!wej_oled_available() &&
        (xTaskGetTickCount() - last_retry) >= pdMS_TO_TICKS(WEJ_OLED_RETRY_PERIOD_MS)) {
      last_retry = xTaskGetTickCount();
      (void)wej_oled_init();
    }

    if (wej_oled_available()) {
      wej_oled_render_screen(&screen);
      (void)wej_oled_flush();
    }

    const WejOledStatus st = wej_oled_status();
    if (!g_status_logged || st != g_logged_status) {
      g_logged_status = st;
      g_status_logged = true;
      std::printf("[oled] panel status: %s (%s)\n", wej_oled_status_name(st),
                  wej_oled_config_hint() ? wej_oled_config_hint() : "-");
    }
    log_screen_if_changed(screen);
    vTaskDelay(pdMS_TO_TICKS(WEJ_OLED_UI_PERIOD_MS));
  }
}

}  // namespace

bool wej_ui_begin(void) {
  const bool ok = wej_oled_init();
  std::printf("[oled] init %s: %s%s%s\n", ok ? "ok" : "failed",
              wej_oled_status_name(wej_oled_status()),
              wej_oled_config_hint() ? " - " : "",
              wej_oled_config_hint() ? wej_oled_config_hint() : "");
  return ok;
}

void wej_ui_set_state(const WejUiState* state) {
  if (!state) return;
  lock();
  g_published = *state;
  g_have_state = true;
  unlock();
}

bool wej_ui_show_now(const WejUiState* state) {
  WejScreen screen;
  wej_ui_render(state, &screen);
  if (!wej_oled_available()) return false;
  wej_oled_render_screen(&screen);
  return wej_oled_flush();
}

void wej_ui_start_task(void) {
  xTaskCreatePinnedToCore(ui_task, "wej_oled_ui", WEJ_OLED_TASK_STACK_BYTES,
                          nullptr, WEJ_OLED_TASK_PRIORITY, nullptr,
                          WEJ_OLED_TASK_CORE);
}

#else  // host builds: the UI renderer is pure and fully testable

bool wej_ui_begin(void) { return wej_oled_init(); }
void wej_ui_set_state(const WejUiState* state) { (void)state; }
bool wej_ui_show_now(const WejUiState* state) {
  WejScreen screen;
  wej_ui_render(state, &screen);
  wej_oled_render_screen(&screen);
  return wej_oled_flush();
}
void wej_ui_start_task(void) {}

#endif  // ESP_PLATFORM

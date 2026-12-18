#include "communication_protocol.h"

#include <cstring>
#include "config/camera_board_config.h"
#include "esp_log.h"

#if defined(ESP_PLATFORM)
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#endif

namespace {
constexpr char kTag[] = "wej-link";
bool g_initialized = false;
WejLinkStatus g_status = WEJ_LINK_ERR_NOT_INITIALIZED;
WejProtoParser g_parser;
#if defined(ESP_PLATFORM)
constexpr uart_port_t kPort = (uart_port_t)WEJ_CAM_UART_PORT_NUM;
constexpr size_t kRxBufferBytes = 8192;

bool uart_pins_valid() {
  const int uart_pins[] = {WEJ_CAM_UART_TX_GPIO, WEJ_CAM_UART_RX_GPIO};
  const int camera_pins[] = {
      WEJ_CAM_PIN_PWDN, WEJ_CAM_PIN_RESET, WEJ_CAM_PIN_XCLK,
      WEJ_CAM_PIN_SCCB_SDA, WEJ_CAM_PIN_SCCB_SCL,
      WEJ_CAM_PIN_D0, WEJ_CAM_PIN_D1, WEJ_CAM_PIN_D2, WEJ_CAM_PIN_D3,
      WEJ_CAM_PIN_D4, WEJ_CAM_PIN_D5, WEJ_CAM_PIN_D6, WEJ_CAM_PIN_D7,
      WEJ_CAM_PIN_VSYNC, WEJ_CAM_PIN_HREF, WEJ_CAM_PIN_PCLK};
  for (int pin : uart_pins) {
    if (pin < 0 || pin >= GPIO_NUM_MAX) return false;
    for (int camera_pin : camera_pins) {
      if (camera_pin >= 0 && pin == camera_pin) return false;
    }
  }
  return uart_pins[0] != uart_pins[1];
}
#endif
}

bool wej_cam_link_init(void) {
  g_initialized = false;
  g_status = WEJ_LINK_ERR_NOT_INITIALIZED;
#if defined(ESP_PLATFORM)
  if (WEJ_CAM_UART_TX_GPIO < 0 || WEJ_CAM_UART_RX_GPIO < 0) {
    g_status = WEJ_LINK_ERR_PINS_UNSET;
    ESP_LOGW(kTag, "UART pins are intentionally unassigned. Candidate only: CAM TX=GPIO%d RX=GPIO%d; confirm wiring first.",
             WEJ_CAM_UART_TX_CANDIDATE, WEJ_CAM_UART_RX_CANDIDATE);
    return false;
  }
  if (!uart_pins_valid()) {
    g_status = WEJ_LINK_ERR_PINS_UNSET;
    ESP_LOGE(kTag, "invalid or camera-bus-conflicting UART GPIO assignment TX=%d RX=%d",
             WEJ_CAM_UART_TX_GPIO, WEJ_CAM_UART_RX_GPIO);
    return false;
  }

  uart_config_t cfg{};
  cfg.baud_rate = WEJ_CAM_UART_BAUD;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.rx_flow_ctrl_thresh = 0;
  cfg.source_clk = UART_SCLK_DEFAULT;
  esp_err_t err = uart_param_config(kPort, &cfg);
  if (err != ESP_OK) {
    g_status = WEJ_LINK_ERR_UART;
    ESP_LOGE(kTag, "uart_param_config failed: %s", esp_err_to_name(err));
    return false;
  }
  err = uart_driver_install(kPort, kRxBufferBytes, kRxBufferBytes, 0, nullptr, 0);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    g_status = WEJ_LINK_ERR_UART;
    ESP_LOGE(kTag, "uart_driver_install failed: %s", esp_err_to_name(err));
    return false;
  }
  err = uart_set_pin(kPort, WEJ_CAM_UART_TX_GPIO, WEJ_CAM_UART_RX_GPIO,
                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  if (err != ESP_OK) {
    g_status = WEJ_LINK_ERR_UART;
    ESP_LOGE(kTag, "uart_set_pin failed: %s", esp_err_to_name(err));
    return false;
  }
  (void)uart_flush_input(kPort);
  wej_proto_parser_init(&g_parser);
  g_initialized = true;
  g_status = WEJ_LINK_OK;
  ESP_LOGI(kTag, "UART%u ready: TX=GPIO%d RX=GPIO%d baud=%d 8N1",
           (unsigned)WEJ_CAM_UART_PORT_NUM, WEJ_CAM_UART_TX_GPIO,
           WEJ_CAM_UART_RX_GPIO, WEJ_CAM_UART_BAUD);
  return true;
#else
  g_status = WEJ_LINK_ERR_UART;
  return false;
#endif
}

void wej_cam_link_deinit(void) {
#if defined(ESP_PLATFORM)
  if (g_initialized) (void)uart_driver_delete(kPort);
#endif
  g_initialized = false;
  g_status = WEJ_LINK_ERR_NOT_INITIALIZED;
}

bool wej_cam_link_send(uint8_t type, uint16_t seq, const uint8_t* payload, uint16_t len) {
  if (!g_initialized) {
    g_status = WEJ_LINK_ERR_NOT_INITIALIZED;
    return false;
  }
#if defined(ESP_PLATFORM)
  uint8_t packet[WEJ_PROTO_MAX_FRAME_SIZE];
  const size_t packet_len = wej_proto_encode(packet, sizeof(packet), type, seq, 0, payload, len);
  if (packet_len == 0) {
    g_status = WEJ_LINK_ERR_PROTOCOL;
    return false;
  }
  const int sent = uart_write_bytes(kPort, packet, packet_len);
  if (sent != (int)packet_len || uart_wait_tx_done(kPort, pdMS_TO_TICKS(1500)) != ESP_OK) {
    g_status = WEJ_LINK_ERR_UART;
    ESP_LOGE(kTag, "UART packet write failed type=0x%02x seq=%u", type, seq);
    return false;
  }
  g_status = WEJ_LINK_OK;
  return true;
#else
  (void)type; (void)seq; (void)payload; (void)len;
  g_status = WEJ_LINK_ERR_UART;
  return false;
#endif
}

WejLinkStatus wej_cam_link_receive(uint32_t timeout_ms, WejProtoHeader* header,
                                   uint8_t* payload, uint16_t payload_capacity,
                                   uint16_t* payload_len) {
  if (!g_initialized) return g_status = WEJ_LINK_ERR_NOT_INITIALIZED;
  if (!header || !payload || !payload_len) return g_status = WEJ_LINK_ERR_PROTOCOL;
#if defined(ESP_PLATFORM)
  const int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
  while (esp_timer_get_time() < deadline) {
    uint8_t byte = 0;
    const int64_t remaining = deadline - esp_timer_get_time();
    uint32_t wait_ms = (uint32_t)((remaining + 999) / 1000);
    if (wait_ms > 10) wait_ms = 10;
    TickType_t wait_ticks = pdMS_TO_TICKS(wait_ms);
    if (wait_ms && wait_ticks == 0) wait_ticks = 1;
    const int n = uart_read_bytes(kPort, &byte, 1, wait_ticks);
    if (n != 1 || !wej_proto_parser_push(&g_parser, byte)) continue;

    const uint8_t* decoded = nullptr;
    uint16_t decoded_len = 0;
    if (!wej_proto_decode(g_parser.buf, g_parser.len, header, &decoded, &decoded_len)) {
      wej_proto_parser_init(&g_parser);
      continue;
    }
    if (decoded_len > payload_capacity) {
      wej_proto_parser_init(&g_parser);
      return g_status = WEJ_LINK_ERR_PROTOCOL;
    }
    if (decoded_len) std::memcpy(payload, decoded, decoded_len);
    *payload_len = decoded_len;
    wej_proto_parser_init(&g_parser);
    return g_status = WEJ_LINK_OK;
  }
  // Drop a partial frame at deadline so a stale prefix cannot corrupt the next command.
  wej_proto_parser_init(&g_parser);
  return g_status = WEJ_LINK_ERR_TIMEOUT;
#else
  (void)timeout_ms; (void)payload_capacity;
  return g_status = WEJ_LINK_ERR_UART;
#endif
}

WejLinkStatus wej_cam_link_last_status(void) { return g_status; }
const char* wej_cam_link_status_name(WejLinkStatus status) {
  switch (status) {
    case WEJ_LINK_OK: return "ok";
    case WEJ_LINK_ERR_NOT_INITIALIZED: return "not_initialized";
    case WEJ_LINK_ERR_PINS_UNSET: return "pins_unset";
    case WEJ_LINK_ERR_UART: return "uart";
    case WEJ_LINK_ERR_TIMEOUT: return "timeout";
    case WEJ_LINK_ERR_PROTOCOL: return "protocol";
    default: return "unknown";
  }
}

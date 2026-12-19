#include "communication_protocol.h"

#include <cstring>
#include "esp_log.h"
#include "wifi_transport.h"

#if defined(ESP_PLATFORM)
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "../../CAMERA_LINK_PROTOCOL/wifi_config.h"
#endif

namespace {
constexpr char kTag[] = "wej-link";
bool g_initialized = false;
WejLinkStatus g_status = WEJ_LINK_ERR_NOT_INITIALIZED;
WejProtoParser g_parser;
}

bool wej_cam_link_init(void) {
  g_initialized = false;
  g_status = WEJ_LINK_ERR_NOT_INITIALIZED;
#if defined(ESP_PLATFORM)
  if (!wej_wifi_transport_init()) {
    g_status = WEJ_LINK_ERR_TRANSPORT;
    ESP_LOGE(kTag, "Wi-Fi/TCP link initialization failed");
    return false;
  }
  wej_proto_parser_init(&g_parser);
  g_initialized = true;
  g_status = WEJ_LINK_OK;
  ESP_LOGI(kTag, "Wi-Fi/TCP link ready: SSID=%s S3=%s:%u",
           WEJ_WIFI_SSID, WEJ_WIFI_AP_IPV4, (unsigned)WEJ_WIFI_TCP_PORT);
  return true;
#else
  g_status = WEJ_LINK_ERR_TRANSPORT;
  return false;
#endif
}

void wej_cam_link_deinit(void) {
  wej_wifi_transport_deinit();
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
  const int sent = wej_wifi_transport_write(packet, packet_len,
                                             WEJ_WIFI_SOCKET_TIMEOUT_MS);
  if (sent != (int)packet_len) {
    g_status = WEJ_LINK_ERR_TRANSPORT;
    ESP_LOGE(kTag, "TCP packet write failed type=0x%02x seq=%u", type, seq);
    return false;
  }
  g_status = WEJ_LINK_OK;
  return true;
#else
  (void)type; (void)seq; (void)payload; (void)len;
  g_status = WEJ_LINK_ERR_TRANSPORT;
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
    const int n = wej_wifi_transport_read(&byte, 1, wait_ms);
    if (n < 0) {
      wej_proto_parser_init(&g_parser);
      return g_status = WEJ_LINK_ERR_TRANSPORT;
    }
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
  return g_status = WEJ_LINK_ERR_TRANSPORT;
#endif
}

WejLinkStatus wej_cam_link_last_status(void) { return g_status; }
const char* wej_cam_link_status_name(WejLinkStatus status) {
  switch (status) {
    case WEJ_LINK_OK: return "ok";
    case WEJ_LINK_ERR_NOT_INITIALIZED: return "not_initialized";
    case WEJ_LINK_ERR_TRANSPORT: return "wifi_tcp";
    case WEJ_LINK_ERR_TIMEOUT: return "timeout";
    case WEJ_LINK_ERR_PROTOCOL: return "protocol";
    default: return "unknown";
  }
}

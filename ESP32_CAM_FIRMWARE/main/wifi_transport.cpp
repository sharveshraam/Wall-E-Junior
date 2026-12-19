#include "wifi_transport.h"

#include <cerrno>
#include <cstring>
#include "../../CAMERA_LINK_PROTOCOL/wifi_config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "lwip/tcp.h"
#include "nvs_flash.h"

namespace {
constexpr char kTag[] = "wej-wifi";
constexpr EventBits_t kGotIpBit = BIT0;
EventGroupHandle_t g_wifi_events = nullptr;
esp_netif_t* g_station_netif = nullptr;
int g_socket = -1;
uint8_t g_rx_buffer[512];
size_t g_rx_begin = 0;
size_t g_rx_end = 0;
bool g_wifi_started = false;
esp_event_handler_instance_t g_wifi_event_instance = nullptr;
esp_event_handler_instance_t g_ip_event_instance = nullptr;

void close_socket() {
  if (g_socket >= 0) {
    (void)lwip_close(g_socket);
    g_socket = -1;
  }
  g_rx_begin = 0;
  g_rx_end = 0;
}

void wifi_event_handler(void*, esp_event_base_t event_base,
                        int32_t event_id, void*) {
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
    (void)esp_wifi_connect();
  } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
    if (g_wifi_events) xEventGroupClearBits(g_wifi_events, kGotIpBit);
    // Socket cleanup stays in the calling task; do not race socket I/O from
    // the ESP event-loop task.
    ESP_LOGW(kTag, "disconnected from S3 SoftAP; reconnecting");
    (void)esp_wifi_connect();
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    xEventGroupSetBits(g_wifi_events, kGotIpBit);
    ESP_LOGI(kTag, "associated to S3 SoftAP; got DHCP address");
  }
}

bool wait_for_ap(uint32_t timeout_ms) {
  const EventBits_t bits = xEventGroupWaitBits(
      g_wifi_events, kGotIpBit, pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms));
  return (bits & kGotIpBit) != 0;
}

bool start_station(void) {
  esp_err_t err = nvs_flash_init();
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "nvs_flash_init failed: %s", esp_err_to_name(err));
    return false;
  }
  err = esp_netif_init();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    ESP_LOGE(kTag, "esp_netif_init failed: %s", esp_err_to_name(err));
    return false;
  }
  err = esp_event_loop_create_default();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    ESP_LOGE(kTag, "default event loop init failed: %s", esp_err_to_name(err));
    return false;
  }
  if (!g_wifi_events) g_wifi_events = xEventGroupCreate();
  if (!g_wifi_events) {
    ESP_LOGE(kTag, "Wi-Fi event group allocation failed");
    return false;
  }
  g_station_netif = esp_netif_create_default_wifi_sta();
  if (!g_station_netif) {
    ESP_LOGE(kTag, "could not create default station netif");
    return false;
  }

  wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
  err = esp_wifi_init(&init_config);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "esp_wifi_init failed: %s", esp_err_to_name(err));
    return false;
  }
  err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (err == ESP_OK)
    err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               &wifi_event_handler, nullptr,
                                               &g_wifi_event_instance);
  if (err == ESP_OK)
    err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               &wifi_event_handler, nullptr,
                                               &g_ip_event_instance);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "Wi-Fi event registration failed: %s", esp_err_to_name(err));
    return false;
  }

  wifi_config_t station_config{};
  std::memcpy(station_config.sta.ssid, WEJ_WIFI_SSID,
              sizeof(WEJ_WIFI_SSID) - 1);
  std::memcpy(station_config.sta.password, WEJ_WIFI_PASSWORD,
              sizeof(WEJ_WIFI_PASSWORD) - 1);
  station_config.sta.channel = WEJ_WIFI_CHANNEL;
  station_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
  station_config.sta.pmf_cfg.capable = true;
  station_config.sta.pmf_cfg.required = false;

  err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_STA, &station_config);
  if (err == ESP_OK) err = esp_wifi_set_ps(WIFI_PS_NONE);
  if (err == ESP_OK) err = esp_wifi_start();
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "station start failed: %s", esp_err_to_name(err));
    return false;
  }
  g_wifi_started = true;
  ESP_LOGI(kTag, "joining S3 SoftAP SSID=%s channel=%u",
           WEJ_WIFI_SSID, (unsigned)WEJ_WIFI_CHANNEL);
  if (!wait_for_ap(WEJ_WIFI_ASSOC_TIMEOUT_MS)) {
    ESP_LOGE(kTag, "S3 SoftAP association timed out after %u ms",
             WEJ_WIFI_ASSOC_TIMEOUT_MS);
    return false;
  }
  return true;
}

bool connect_tcp(uint32_t timeout_ms) {
  if (g_socket >= 0 &&
      (xEventGroupGetBits(g_wifi_events) & kGotIpBit) == 0) close_socket();
  if (g_socket >= 0) return true;
  const TickType_t started = xTaskGetTickCount();
  const TickType_t max_wait = pdMS_TO_TICKS(timeout_ms);
  while ((TickType_t)(xTaskGetTickCount() - started) < max_wait) {
    if (!wait_for_ap(WEJ_WIFI_RETRY_DELAY_MS)) continue;

    const int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
      ESP_LOGW(kTag, "TCP socket create failed: errno=%d", errno);
      vTaskDelay(pdMS_TO_TICKS(WEJ_WIFI_RETRY_DELAY_MS));
      continue;
    }
    const int enabled = 1;
    timeval send_timeout{};
    send_timeout.tv_sec = 5;
    (void)lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled));
    (void)lwip_setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &enabled, sizeof(enabled));
    (void)lwip_setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO,
                          &send_timeout, sizeof(send_timeout));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(WEJ_WIFI_TCP_PORT);
    address.sin_addr.s_addr = inet_addr(WEJ_WIFI_AP_IPV4);
    if (lwip_connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
      g_socket = fd;
      ESP_LOGI(kTag, "TCP connected to S3 %s:%u",
               WEJ_WIFI_AP_IPV4, (unsigned)WEJ_WIFI_TCP_PORT);
      return true;
    }
    ESP_LOGW(kTag, "TCP connect to S3 failed: errno=%d; retrying", errno);
    (void)lwip_close(fd);
    vTaskDelay(pdMS_TO_TICKS(WEJ_WIFI_RETRY_DELAY_MS));
  }
  return false;
}

bool wait_readable(int fd, uint32_t timeout_ms) {
  fd_set read_set;
  FD_ZERO(&read_set);
  FD_SET(fd, &read_set);
  timeval timeout{};
  timeout.tv_sec = timeout_ms / 1000U;
  timeout.tv_usec = (timeout_ms % 1000U) * 1000U;
  const int result = lwip_select(fd + 1, &read_set, nullptr, nullptr, &timeout);
  return result > 0 && FD_ISSET(fd, &read_set);
}
}

bool wej_wifi_transport_init(void) {
  if (!g_wifi_started && !start_station()) return false;
  return connect_tcp(WEJ_WIFI_SOCKET_TIMEOUT_MS);
}

void wej_wifi_transport_deinit(void) {
  close_socket();
  if (g_wifi_started) {
    (void)esp_wifi_disconnect();
    (void)esp_wifi_stop();
    (void)esp_wifi_deinit();
    g_wifi_started = false;
  }
  if (g_station_netif) {
    esp_netif_destroy_default_wifi(g_station_netif);
    g_station_netif = nullptr;
  }
  if (g_wifi_event_instance) {
    (void)esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                 g_wifi_event_instance);
    g_wifi_event_instance = nullptr;
  }
  if (g_ip_event_instance) {
    (void)esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                 g_ip_event_instance);
    g_ip_event_instance = nullptr;
  }
  if (g_wifi_events) {
    vEventGroupDelete(g_wifi_events);
    g_wifi_events = nullptr;
  }
}

int wej_wifi_transport_write(const uint8_t* data, size_t len, uint32_t timeout_ms) {
  if (!data || len == 0) return 0;
  if (!connect_tcp(timeout_ms)) return -1;
  size_t sent = 0;
  while (sent < len) {
    const int result = lwip_send(g_socket, data + sent, len - sent, 0);
    if (result < 0 && errno == EINTR) continue;
    if (result <= 0) {
      ESP_LOGW(kTag, "TCP write failed: errno=%d", errno);
      close_socket();
      return -1;
    }
    sent += static_cast<size_t>(result);
  }
  return static_cast<int>(sent);
}

int wej_wifi_transport_read(uint8_t* data, size_t len, uint32_t timeout_ms) {
  if (!data || len == 0) return 0;
  if (!connect_tcp(timeout_ms)) return -1;
  if (g_rx_begin < g_rx_end) {
    const size_t count = (len < g_rx_end - g_rx_begin) ? len : g_rx_end - g_rx_begin;
    std::memcpy(data, g_rx_buffer + g_rx_begin, count);
    g_rx_begin += count;
    if (g_rx_begin == g_rx_end) g_rx_begin = g_rx_end = 0;
    return static_cast<int>(count);
  }
  if (!wait_readable(g_socket, timeout_ms)) return 0;
  const int result = lwip_recv(g_socket, g_rx_buffer, sizeof(g_rx_buffer), 0);
  if (result == 0) {
    ESP_LOGI(kTag, "S3 TCP server disconnected");
    close_socket();
    return -1;
  }
  if (result < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
    ESP_LOGW(kTag, "TCP read failed: errno=%d", errno);
    close_socket();
    return -1;
  }
  if (result <= 0) return 0;
  g_rx_begin = 0;
  g_rx_end = static_cast<size_t>(result);
  const size_t count = (len < g_rx_end) ? len : g_rx_end;
  std::memcpy(data, g_rx_buffer, count);
  g_rx_begin = count;
  if (g_rx_begin == g_rx_end) g_rx_begin = g_rx_end = 0;
  return static_cast<int>(count);
}

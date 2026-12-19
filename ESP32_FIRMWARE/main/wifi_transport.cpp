#include "wifi_transport.h"

#include <cerrno>
#include <cstring>
#include "../../CAMERA_LINK_PROTOCOL/wifi_config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "nvs_flash.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "lwip/tcp.h"

namespace {
constexpr char kTag[] = "wej-wifi";
bool g_wifi_started = false;
int g_listen_socket = -1;
int g_client_socket = -1;
uint8_t g_rx_buffer[512];
size_t g_rx_begin = 0;
size_t g_rx_end = 0;
esp_netif_t* g_ap_netif = nullptr;
esp_event_handler_instance_t g_wifi_event_instance = nullptr;

void wifi_event_handler(void*, esp_event_base_t event_base,
                        int32_t event_id, void* event_data) {
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STACONNECTED) {
    const auto* event = static_cast<const wifi_event_ap_staconnected_t*>(event_data);
    ESP_LOGI(kTag, "camera station joined AP (aid=%u, %02x:%02x:%02x:%02x:%02x:%02x)",
             (unsigned)event->aid, (unsigned)event->mac[0],
             (unsigned)event->mac[1], (unsigned)event->mac[2],
             (unsigned)event->mac[3], (unsigned)event->mac[4],
             (unsigned)event->mac[5]);
  } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STADISCONNECTED) {
    ESP_LOGW(kTag, "camera station left SoftAP");
    // The client socket is cleaned up by the transport task after I/O fails.
  }
}

void close_client() {
  if (g_client_socket >= 0) {
    (void)lwip_close(g_client_socket);
    g_client_socket = -1;
  }
  g_rx_begin = 0;
  g_rx_end = 0;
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

bool configure_socket(int fd) {
  const int enabled = 1;
  timeval send_timeout{};
  send_timeout.tv_sec = 5;
  return lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled)) == 0 &&
         lwip_setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &enabled, sizeof(enabled)) == 0 &&
         lwip_setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO,
                         &send_timeout, sizeof(send_timeout)) == 0;
}

bool start_softap() {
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
  g_ap_netif = esp_netif_create_default_wifi_ap();
  if (!g_ap_netif) {
    ESP_LOGE(kTag, "could not create default SoftAP netif");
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
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "Wi-Fi event handler registration failed: %s",
             esp_err_to_name(err));
    return false;
  }

  wifi_config_t ap_config{};
  std::memcpy(ap_config.ap.ssid, WEJ_WIFI_SSID, sizeof(WEJ_WIFI_SSID) - 1);
  std::memcpy(ap_config.ap.password, WEJ_WIFI_PASSWORD,
              sizeof(WEJ_WIFI_PASSWORD) - 1);
  ap_config.ap.ssid_len = sizeof(WEJ_WIFI_SSID) - 1;
  ap_config.ap.channel = WEJ_WIFI_CHANNEL;
  ap_config.ap.max_connection = 1;
  ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
  ap_config.ap.pmf_cfg.required = false;

  err = esp_wifi_set_mode(WIFI_MODE_AP);
  if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap_config);
  if (err == ESP_OK) err = esp_wifi_start();
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "SoftAP start failed: %s", esp_err_to_name(err));
    return false;
  }
  g_wifi_started = true;
  ESP_LOGI(kTag, "SoftAP ready: SSID=%s IPv4=%s TCP port=%u channel=%u",
           WEJ_WIFI_SSID, WEJ_WIFI_AP_IPV4,
           (unsigned)WEJ_WIFI_TCP_PORT, (unsigned)WEJ_WIFI_CHANNEL);
  return true;
}

bool accept_client(uint32_t timeout_ms) {
  if (g_client_socket >= 0) return true;
  if (g_listen_socket < 0 || !wait_readable(g_listen_socket, timeout_ms)) return false;

  sockaddr_in peer{};
  socklen_t peer_len = sizeof(peer);
  const int fd = lwip_accept(g_listen_socket,
                             reinterpret_cast<sockaddr*>(&peer), &peer_len);
  if (fd < 0) {
    ESP_LOGW(kTag, "accept failed: errno=%d", errno);
    return false;
  }
  if (!configure_socket(fd)) {
    ESP_LOGW(kTag, "could not configure accepted TCP socket");
    (void)lwip_close(fd);
    return false;
  }
  g_client_socket = fd;
  ESP_LOGI(kTag, "camera TCP client connected from %s:%u",
           inet_ntoa(peer.sin_addr), (unsigned)ntohs(peer.sin_port));
  return true;
}
}

bool wej_wifi_transport_init(void) {
  if (g_wifi_started && g_listen_socket >= 0) return true;
  if (!start_softap()) return false;

  g_listen_socket = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (g_listen_socket < 0) {
    ESP_LOGE(kTag, "TCP socket create failed: errno=%d", errno);
    return false;
  }
  const int reuse = 1;
  (void)lwip_setsockopt(g_listen_socket, SOL_SOCKET, SO_REUSEADDR,
                        &reuse, sizeof(reuse));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(WEJ_WIFI_TCP_PORT);
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  if (lwip_bind(g_listen_socket, reinterpret_cast<sockaddr*>(&address),
                sizeof(address)) != 0 || lwip_listen(g_listen_socket, 1) != 0) {
    ESP_LOGE(kTag, "TCP listen setup failed: errno=%d", errno);
    (void)lwip_close(g_listen_socket);
    g_listen_socket = -1;
    return false;
  }
  ESP_LOGI(kTag, "TCP camera listener ready on port %u", WEJ_WIFI_TCP_PORT);
  return true;
}

void wej_wifi_transport_deinit(void) {
  close_client();
  if (g_listen_socket >= 0) {
    (void)lwip_close(g_listen_socket);
    g_listen_socket = -1;
  }
  if (g_wifi_started) {
    (void)esp_wifi_stop();
    (void)esp_wifi_deinit();
    g_wifi_started = false;
  }
  if (g_wifi_event_instance) {
    (void)esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                 g_wifi_event_instance);
    g_wifi_event_instance = nullptr;
  }
  if (g_ap_netif) {
    esp_netif_destroy_default_wifi(g_ap_netif);
    g_ap_netif = nullptr;
  }
}

int wej_wifi_transport_write(const uint8_t* data, size_t len, uint32_t timeout_ms) {
  if (!data || len == 0) return 0;
  if (!accept_client(timeout_ms)) return -1;
  size_t sent = 0;
  while (sent < len) {
    const int result = lwip_send(g_client_socket, data + sent, len - sent, 0);
    if (result < 0 && errno == EINTR) continue;
    if (result <= 0) {
      ESP_LOGW(kTag, "TCP write failed: errno=%d", errno);
      close_client();
      return -1;
    }
    sent += static_cast<size_t>(result);
  }
  return static_cast<int>(sent);
}

int wej_wifi_transport_read(uint8_t* data, size_t len, uint32_t timeout_ms) {
  if (!data || len == 0) return 0;
  if (!accept_client(timeout_ms)) return 0;
  if (g_rx_begin < g_rx_end) {
    const size_t count = (len < g_rx_end - g_rx_begin) ? len : g_rx_end - g_rx_begin;
    std::memcpy(data, g_rx_buffer + g_rx_begin, count);
    g_rx_begin += count;
    if (g_rx_begin == g_rx_end) g_rx_begin = g_rx_end = 0;
    return static_cast<int>(count);
  }
  if (!wait_readable(g_client_socket, timeout_ms)) return 0;
  const int result = lwip_recv(g_client_socket, g_rx_buffer, sizeof(g_rx_buffer), 0);
  if (result == 0) {
    ESP_LOGI(kTag, "camera TCP client disconnected");
    close_client();
    return -1;
  }
  if (result < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
    ESP_LOGW(kTag, "TCP read failed: errno=%d", errno);
    close_client();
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

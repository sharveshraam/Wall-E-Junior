#pragma once

// Shared settings for the direct S3 SoftAP <-> ESP32-CAM station link.
// Change SSID and password identically for both firmware images before deployment.
#define WEJ_WIFI_SSID              "WallE-Junior-Camera"
#define WEJ_WIFI_PASSWORD          "wej-camera-link-2026"
#define WEJ_WIFI_CHANNEL           6
#define WEJ_WIFI_TCP_PORT          3333
#define WEJ_WIFI_AP_IPV4           "192.168.4.1"
#define WEJ_WIFI_ASSOC_TIMEOUT_MS  20000U
#define WEJ_WIFI_SOCKET_TIMEOUT_MS 30000U
#define WEJ_WIFI_RETRY_DELAY_MS    500U

#if defined(__cplusplus)
static_assert(sizeof(WEJ_WIFI_PASSWORD) - 1 >= 8 &&
                  sizeof(WEJ_WIFI_PASSWORD) - 1 <= 63,
              "WPA2 SoftAP password must contain 8 to 63 characters");
static_assert(sizeof(WEJ_WIFI_SSID) - 1 > 0 &&
                  sizeof(WEJ_WIFI_SSID) - 1 <= 32,
              "Wi-Fi SSID must contain 1 to 32 bytes");
static_assert(WEJ_WIFI_CHANNEL >= 1 && WEJ_WIFI_CHANNEL <= 13,
              "Wi-Fi channel must be a valid 2.4 GHz channel");
static_assert(WEJ_WIFI_TCP_PORT > 0 && WEJ_WIFI_TCP_PORT <= 65535,
              "TCP port must fit the network port field");
#endif

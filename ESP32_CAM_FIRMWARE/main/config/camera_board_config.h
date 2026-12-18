#pragma once

// Candidate camera pin map: standard AI-Thinker ESP32-CAM-compatible DVP wiring.
// User authorized this only as an explicitly unverified candidate. The PCB is
// marked ESP32-CAM V1.0.1 / ESP-32S and the sensor flex RHYX M21-45; neither the
// vendor schematic nor the actual DVP nets have been independently verified.
// Keep all board-specific settings here so another revision can replace them.
#define WEJ_CAM_BOARD_PROFILE "ESP32-CAM V1.0.1 / ESP-32S (AI-Thinker-compatible candidate; unverified)"
#define WEJ_CAM_SENSOR_MARKING "RHYX M21-45 (GC2145 is a candidate, probe required)"
#define WEJ_CAM_PIN_PROFILE_UNVERIFIED 1

#define WEJ_CAM_PIN_PWDN       32
#define WEJ_CAM_PIN_RESET      (-1)
#define WEJ_CAM_PIN_XCLK       0
#define WEJ_CAM_PIN_SCCB_SDA   26
#define WEJ_CAM_PIN_SCCB_SCL   27
#define WEJ_CAM_PIN_D0         5
#define WEJ_CAM_PIN_D1         18
#define WEJ_CAM_PIN_D2         19
#define WEJ_CAM_PIN_D3         21
#define WEJ_CAM_PIN_D4         36
#define WEJ_CAM_PIN_D5         39
#define WEJ_CAM_PIN_D6         34
#define WEJ_CAM_PIN_D7         35
#define WEJ_CAM_PIN_VSYNC      25
#define WEJ_CAM_PIN_HREF       23
#define WEJ_CAM_PIN_PCLK       22

// Candidate UART proposal only; leave disabled until the user confirms wiring.
// If approved, suggested CAM UART1 pins are GPIO13 TX and GPIO14 RX (3.3 V logic).
#define WEJ_CAM_UART_PORT_NUM  1
#define WEJ_CAM_UART_TX_GPIO   (-1)
#define WEJ_CAM_UART_RX_GPIO   (-1)
#define WEJ_CAM_UART_TX_CANDIDATE 13
#define WEJ_CAM_UART_RX_CANDIDATE 14
#define WEJ_CAM_UART_BAUD      921600

// RHYX M21-45 candidate output path: raw RGB565, no JPEG encoding assumed.
#define WEJ_CAM_CAPTURE_WIDTH  320
#define WEJ_CAM_CAPTURE_HEIGHT 240
#define WEJ_CAM_CAPTURE_BPP    2
#define WEJ_CAM_CHUNK_SIZE     (WEJ_PROTO_MAX_PAYLOAD - 4)
#define WEJ_CAM_MAX_FRAME_BYTES (524U * 524U * 3U)
#define WEJ_CAM_XCLK_HZ        20000000
#define WEJ_CAM_FRAME_BUFFERS  1
#define WEJ_CAM_REQUEST_POLL_MS 1000U
#define WEJ_CAM_PACKET_TIMEOUT_MS 1500U
#define WEJ_CAM_CHUNK_ACK_TIMEOUT_MS 1200U
#define WEJ_CAM_FRAME_TIMEOUT_MS 20000U
#define WEJ_CAM_RETRY_LIMIT 3U

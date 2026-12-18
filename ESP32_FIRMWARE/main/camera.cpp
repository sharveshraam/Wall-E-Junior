#include "camera.h"

#include <cstdlib>
#include <cstring>
#include "../config/gpio_config.h"
#include "../config/master_config.h"
#include "camera_protocol.h"
#include "image_processing.h"

#if defined(ESP_PLATFORM)
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#endif

namespace {
bool g_initialized = false;
WejCameraError g_last_error = WEJ_CAMERA_ERROR_NOT_INITIALIZED;

#if defined(ESP_PLATFORM)
uint16_t g_sequence = 0;
WejProtoParser g_parser;
constexpr uart_port_t kCameraUart = UART_NUM_1;
constexpr size_t kUartRxBufferBytes = 8192;

bool write_packet(uint8_t type, uint16_t seq, const uint8_t* payload, uint16_t len) {
  uint8_t packet[WEJ_PROTO_MAX_FRAME_SIZE];
  const size_t packet_len = wej_proto_encode(packet, sizeof(packet), type, seq, 0, payload, len);
  if (packet_len == 0) return false;
  const int sent = uart_write_bytes(kCameraUart, packet, packet_len);
  if (sent != (int)packet_len) return false;
  return uart_wait_tx_done(kCameraUart, pdMS_TO_TICKS(1000)) == ESP_OK;
}

bool read_packet(uint32_t timeout_ms, WejProtoHeader* header,
                 uint8_t payload[WEJ_PROTO_MAX_PAYLOAD], uint16_t* payload_len) {
  if (!header || !payload || !payload_len) return false;
  const int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
  while (esp_timer_get_time() < deadline) {
    uint8_t byte = 0;
    const int64_t left_us = deadline - esp_timer_get_time();
    uint32_t wait_ms = (uint32_t)((left_us + 999) / 1000);
    if (wait_ms > 10U) wait_ms = 10U;
    TickType_t wait_ticks = pdMS_TO_TICKS(wait_ms);
    if (wait_ms && wait_ticks == 0) wait_ticks = 1;
    const int got = uart_read_bytes(kCameraUart, &byte, 1, wait_ticks);
    if (got != 1) continue;
    if (!wej_proto_parser_push(&g_parser, byte)) continue;

    const uint8_t* decoded = nullptr;
    uint16_t decoded_len = 0;
    if (!wej_proto_decode(g_parser.buf, g_parser.len, header, &decoded, &decoded_len) ||
        decoded_len > WEJ_PROTO_MAX_PAYLOAD) {
      wej_proto_parser_init(&g_parser);
      continue;
    }
    if (decoded_len) std::memcpy(payload, decoded, decoded_len);
    *payload_len = decoded_len;
    wej_proto_parser_init(&g_parser);
    return true;
  }
  return false;
}

uint8_t* alloc_image(size_t bytes) {
  uint8_t* p = (uint8_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = (uint8_t*)heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
  return p;
}
#endif

void clear_frame(WejFrame* frame) {
  if (!frame) return;
  frame->data = nullptr;
  frame->width = 0;
  frame->height = 0;
  frame->bytes = 0;
  frame->format = -1;
}
}

bool wej_camera_init(void) {
  g_initialized = false;
  g_last_error = WEJ_CAMERA_ERROR_NOT_INITIALIZED;
#if defined(ESP_PLATFORM)
  if (WEJ_GPIO_CAMERA_UART_TX < 0 || WEJ_GPIO_CAMERA_UART_RX < 0 ||
      WEJ_GPIO_CAMERA_UART_TX == WEJ_GPIO_CAMERA_UART_RX) {
    g_last_error = WEJ_CAMERA_ERROR_UART;
    return false;
  }
  uart_config_t cfg = {};
  cfg.baud_rate = WEJ_CAMERA_UART_BAUD;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.rx_flow_ctrl_thresh = 0;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_param_config(kCameraUart, &cfg) != ESP_OK) {
    g_last_error = WEJ_CAMERA_ERROR_UART;
    return false;
  }
  esp_err_t install = uart_driver_install(kCameraUart, kUartRxBufferBytes, 0, 0, nullptr, 0);
  if (install != ESP_OK && install != ESP_ERR_INVALID_STATE) {
    g_last_error = WEJ_CAMERA_ERROR_UART;
    return false;
  }
  if (uart_set_pin(kCameraUart, WEJ_GPIO_CAMERA_UART_TX, WEJ_GPIO_CAMERA_UART_RX,
                   UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
    g_last_error = WEJ_CAMERA_ERROR_UART;
    return false;
  }
  wej_proto_parser_init(&g_parser);
  g_initialized = true;
  g_last_error = WEJ_CAMERA_ERROR_NONE;
  return true;
#else
  return false;
#endif
}

bool wej_camera_capture(WejFrame* frame) {
  clear_frame(frame);
  if (!frame || !g_initialized) {
    g_last_error = WEJ_CAMERA_ERROR_NOT_INITIALIZED;
    return false;
  }
#if defined(ESP_PLATFORM)
  uint8_t payload[WEJ_PROTO_MAX_PAYLOAD];
  uint16_t payload_len = 0;
  WejProtoHeader header{};
  uint16_t seq = ++g_sequence;
  if (seq == 0) seq = ++g_sequence;

  (void)uart_flush_input(kCameraUart);
  wej_proto_parser_init(&g_parser);
  if (!write_packet(WEJ_MSG_CAPTURE_REQ, seq, nullptr, 0)) {
    g_last_error = WEJ_CAMERA_ERROR_UART;
    return false;
  }

  if (!read_packet(WEJ_CAMERA_RESPONSE_TIMEOUT_MS, &header, payload, &payload_len)) {
    g_last_error = WEJ_CAMERA_ERROR_TIMEOUT;
    return false;
  }
  if (header.seq != seq) {
    g_last_error = WEJ_CAMERA_ERROR_PROTOCOL;
    return false;
  }
  if (header.type == WEJ_MSG_ERROR) {
    g_last_error = WEJ_CAMERA_ERROR_REMOTE;
    return false;
  }
  if (header.type != WEJ_MSG_FRAME_META) {
    g_last_error = WEJ_CAMERA_ERROR_PROTOCOL;
    return false;
  }

  WejFrameMeta meta{};
  if (!wej_decode_frame_meta(payload, payload_len, &meta) ||
      meta.width > WEJ_CAMERA_MAX_WIDTH || meta.height > WEJ_CAMERA_MAX_HEIGHT ||
      meta.total_bytes > WEJ_CAMERA_MAX_IMAGE_BYTES ||
      (meta.pixel_format != WEJ_PIXFMT_RGB565 && meta.pixel_format != WEJ_PIXFMT_RGB888)) {
    g_last_error = WEJ_CAMERA_ERROR_INVALID_IMAGE;
    return false;
  }
  const uint32_t bpp = meta.pixel_format == WEJ_PIXFMT_RGB565 ? 2U : 3U;
  const uint64_t expected_bytes = (uint64_t)meta.width * meta.height * bpp;
  if (expected_bytes != meta.total_bytes) {
    g_last_error = WEJ_CAMERA_ERROR_INVALID_IMAGE;
    return false;
  }

  uint8_t* image = alloc_image(meta.total_bytes);
  if (!image) {
    g_last_error = WEJ_CAMERA_ERROR_NO_MEMORY;
    return false;
  }
  const int64_t frame_deadline = esp_timer_get_time() + (int64_t)WEJ_CAMERA_FRAME_TIMEOUT_MS * 1000;
  size_t offset = 0;
  for (uint16_t expected_index = 0; expected_index < meta.chunk_count; ++expected_index) {
    const int64_t left = frame_deadline - esp_timer_get_time();
    if (left <= 0 || !read_packet((uint32_t)((left + 999) / 1000), &header, payload, &payload_len)) {
      std::free(image);
      g_last_error = WEJ_CAMERA_ERROR_TIMEOUT;
      return false;
    }
    if (header.seq != seq || header.type != WEJ_MSG_FRAME_CHUNK) {
      std::free(image);
      g_last_error = header.type == WEJ_MSG_ERROR ? WEJ_CAMERA_ERROR_REMOTE : WEJ_CAMERA_ERROR_PROTOCOL;
      return false;
    }
    uint16_t chunk_index = 0, chunk_len = 0;
    const uint8_t* chunk_data = nullptr;
    if (!wej_decode_chunk_payload(payload, payload_len, &chunk_index, &chunk_data, &chunk_len) ||
        chunk_index != expected_index || offset + chunk_len > meta.total_bytes) {
      uint8_t nack[2] = {(uint8_t)(expected_index & 0xff), (uint8_t)(expected_index >> 8)};
      (void)write_packet(WEJ_MSG_FRAME_NACK, seq, nack, sizeof(nack));
      std::free(image);
      g_last_error = WEJ_CAMERA_ERROR_PROTOCOL;
      return false;
    }
    const uint16_t expected_len = (uint16_t)(((meta.total_bytes - offset) < meta.chunk_size)
                                                 ? (meta.total_bytes - offset) : meta.chunk_size);
    if (chunk_len != expected_len) {
      uint8_t nack[2] = {(uint8_t)(expected_index & 0xff), (uint8_t)(expected_index >> 8)};
      (void)write_packet(WEJ_MSG_FRAME_NACK, seq, nack, sizeof(nack));
      std::free(image);
      g_last_error = WEJ_CAMERA_ERROR_PROTOCOL;
      return false;
    }
    std::memcpy(image + offset, chunk_data, chunk_len);
    offset += chunk_len;
    uint8_t ack[2] = {(uint8_t)(expected_index & 0xff), (uint8_t)(expected_index >> 8)};
    if (!write_packet(WEJ_MSG_FRAME_ACK, seq, ack, sizeof(ack))) {
      std::free(image);
      g_last_error = WEJ_CAMERA_ERROR_UART;
      return false;
    }
  }
  if (offset != meta.total_bytes) {
    std::free(image);
    g_last_error = WEJ_CAMERA_ERROR_INVALID_IMAGE;
    return false;
  }

  frame->data = image;
  frame->width = meta.width;
  frame->height = meta.height;
  frame->bytes = meta.total_bytes;
  frame->format = meta.pixel_format == WEJ_PIXFMT_RGB565 ? WEJ_PIXEL_RGB565 : WEJ_PIXEL_RGB888;
  g_last_error = WEJ_CAMERA_ERROR_NONE;
  return true;
#else
  g_last_error = WEJ_CAMERA_ERROR_NOT_INITIALIZED;
  return false;
#endif
}

void wej_camera_release(WejFrame* frame) {
  if (!frame) return;
  if (frame->data) std::free(frame->data);
  clear_frame(frame);
}

void wej_camera_deinit(void) {
#if defined(ESP_PLATFORM)
  if (g_initialized) (void)uart_driver_delete(kCameraUart);
#endif
  g_initialized = false;
  g_last_error = WEJ_CAMERA_ERROR_NOT_INITIALIZED;
}

WejCameraError wej_camera_last_error(void) { return g_last_error; }
const char* wej_camera_error_name(WejCameraError e) {
  switch (e) {
    case WEJ_CAMERA_ERROR_NONE: return "none";
    case WEJ_CAMERA_ERROR_NOT_INITIALIZED: return "not_initialized";
    case WEJ_CAMERA_ERROR_UART: return "uart";
    case WEJ_CAMERA_ERROR_TIMEOUT: return "timeout";
    case WEJ_CAMERA_ERROR_REMOTE: return "remote_capture";
    case WEJ_CAMERA_ERROR_PROTOCOL: return "protocol";
    case WEJ_CAMERA_ERROR_INVALID_IMAGE: return "invalid_image";
    case WEJ_CAMERA_ERROR_NO_MEMORY: return "out_of_memory";
    default: return "unknown";
  }
}

#include "camera.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include "../config/board_config.h"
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

bool send_index_packet(uint8_t type, uint16_t seq, uint16_t index) {
  uint8_t payload[2];
  wej_encode_u16_le(payload, index);
  return write_packet(type, seq, payload, sizeof(payload));
}

bool read_packet(uint32_t timeout_ms, WejProtoHeader* header,
                 uint8_t payload[WEJ_PROTO_MAX_PAYLOAD], uint16_t* payload_len) {
  if (!header || !payload || !payload_len) return false;
  const int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
  unsigned received = 0, invalid = 0;
  while (esp_timer_get_time() < deadline) {
    uint8_t byte = 0;
    const int64_t left_us = deadline - esp_timer_get_time();
    uint32_t wait_ms = (uint32_t)((left_us + 999) / 1000);
    if (wait_ms > 10U) wait_ms = 10U;
    TickType_t wait_ticks = pdMS_TO_TICKS(wait_ms);
    if (wait_ms && wait_ticks == 0) wait_ticks = 1;
    const int got = uart_read_bytes(kCameraUart, &byte, 1, wait_ticks);
    if (got != 1) continue;
    ++received;
    if (!wej_proto_parser_push(&g_parser, byte)) continue;

    const uint8_t* decoded = nullptr;
    uint16_t decoded_len = 0;
    if (!wej_proto_decode(g_parser.buf, g_parser.len, header, &decoded, &decoded_len) ||
        decoded_len > WEJ_PROTO_MAX_PAYLOAD) {
      ++invalid;
      wej_proto_parser_init(&g_parser);
      continue;
    }
    if (decoded_len) std::memcpy(payload, decoded, decoded_len);
    *payload_len = decoded_len;
    wej_proto_parser_init(&g_parser);
    return true;
  }
  std::printf("[camera-uart] receive timeout: bytes=%u invalid_frames=%u\n", received, invalid);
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
#if WEJ_CAM_UART0_CONSOLE_CONFLICT
  // GPIO1/GPIO3 at the CAM endpoint are still assigned to UART0 console and
  // programming. Never install the S3-facing UART1 link until that is resolved.
  g_last_error = WEJ_CAMERA_ERROR_UART;
  return false;
#endif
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
    if (payload_len >= 2) {
      std::printf("[camera] CAM error code=%u", (unsigned)wej_decode_u16_le(payload));
      if (payload_len >= 8) {
        const uint32_t err = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8) |
                             ((uint32_t)payload[6] << 16) | ((uint32_t)payload[7] << 24);
        std::printf(" driver_status=%u esp_error=0x%lx",
                    (unsigned)wej_decode_u16_le(payload + 2), (unsigned long)err);
      }
      std::printf("\n");
    }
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
  uint16_t expected_index = 0;
  while (expected_index < meta.chunk_count) {
    bool accepted = false;
    for (unsigned attempt = 0; attempt < WEJ_CAMERA_CHUNK_RETRY_LIMIT; ++attempt) {
      const int64_t left_us = frame_deadline - esp_timer_get_time();
      if (left_us <= 0) break;
      uint32_t timeout_ms = (uint32_t)((left_us + 999) / 1000);
      if (timeout_ms > WEJ_CAMERA_CHUNK_ACK_TIMEOUT_MS)
        timeout_ms = WEJ_CAMERA_CHUNK_ACK_TIMEOUT_MS;

      if (!read_packet(timeout_ms, &header, payload, &payload_len)) {
        (void)send_index_packet(WEJ_MSG_FRAME_NACK, seq, expected_index);
        continue;
      }
      if (header.seq != seq) {
        // Stale/out-of-transaction packets never enter the image buffer.
        (void)send_index_packet(WEJ_MSG_FRAME_NACK, seq, expected_index);
        continue;
      }
      if (header.type == WEJ_MSG_ERROR || header.type == WEJ_MSG_ABORT) {
        std::free(image);
        g_last_error = WEJ_CAMERA_ERROR_REMOTE;
        return false;
      }
      if (header.type != WEJ_MSG_FRAME_CHUNK) {
        (void)send_index_packet(WEJ_MSG_FRAME_NACK, seq, expected_index);
        continue;
      }

      uint16_t chunk_index = 0, chunk_len = 0;
      const uint8_t* chunk_data = nullptr;
      if (!wej_decode_chunk_payload(payload, payload_len, &chunk_index,
                                    &chunk_data, &chunk_len)) {
        (void)send_index_packet(WEJ_MSG_FRAME_NACK, seq, expected_index);
        continue;
      }

      // A previous ACK may have been lost. A byte-identical duplicate is ACKed
      // again, but never copied twice or counted as the next chunk.
      if (expected_index > 0 && chunk_index == (uint16_t)(expected_index - 1U)) {
        const size_t prev_offset = (size_t)chunk_index * meta.chunk_size;
        const uint16_t prev_len = (uint16_t)(((meta.total_bytes - prev_offset) < meta.chunk_size)
                                                 ? (meta.total_bytes - prev_offset) : meta.chunk_size);
        if (chunk_len == prev_len &&
            std::memcmp(image + prev_offset, chunk_data, prev_len) == 0) {
          uint8_t ack[2]; wej_encode_u16_le(ack, chunk_index);
          if (!write_packet(WEJ_MSG_FRAME_ACK, seq, ack, sizeof(ack))) {
            std::free(image); g_last_error = WEJ_CAMERA_ERROR_UART; return false;
          }
          continue;
        }
      }
      if (chunk_index != expected_index || offset + chunk_len > meta.total_bytes) {
        uint8_t nack[2]; wej_encode_u16_le(nack, expected_index);
        (void)write_packet(WEJ_MSG_FRAME_NACK, seq, nack, sizeof(nack));
        continue;
      }

      const uint16_t expected_len = (uint16_t)(((meta.total_bytes - offset) < meta.chunk_size)
                                                   ? (meta.total_bytes - offset) : meta.chunk_size);
      if (chunk_len != expected_len) {
        uint8_t nack[2]; wej_encode_u16_le(nack, expected_index);
        (void)write_packet(WEJ_MSG_FRAME_NACK, seq, nack, sizeof(nack));
        continue;
      }
      std::memcpy(image + offset, chunk_data, chunk_len);
      offset += chunk_len;
      uint8_t ack[2]; wej_encode_u16_le(ack, expected_index);
      if (!write_packet(WEJ_MSG_FRAME_ACK, seq, ack, sizeof(ack))) {
        std::free(image); g_last_error = WEJ_CAMERA_ERROR_UART; return false;
      }
      ++expected_index;
      accepted = true;
      break;
    }
    if (!accepted) {
      (void)write_packet(WEJ_MSG_ABORT, seq, nullptr, 0);
      std::free(image);
      g_last_error = esp_timer_get_time() >= frame_deadline
                         ? WEJ_CAMERA_ERROR_TIMEOUT : WEJ_CAMERA_ERROR_PROTOCOL;
      return false;
    }
  }
  if (offset != meta.total_bytes) {
    std::free(image);
    g_last_error = WEJ_CAMERA_ERROR_INVALID_IMAGE;
    return false;
  }

  // Independently validate the reassembled frame, then require a two-way
  // finalize exchange before exposing the image to the S3 classifier.
  const uint16_t frame_crc = wej_crc16(image, offset);
  bool committed = false;
  for (unsigned attempt = 0; attempt < WEJ_CAMERA_CHUNK_RETRY_LIMIT && !committed; ++attempt) {
    if (!read_packet(WEJ_CAMERA_FINALIZE_TIMEOUT_MS, &header, payload, &payload_len)) continue;
    if (header.seq != seq) continue;
    if (header.type == WEJ_MSG_ERROR || header.type == WEJ_MSG_ABORT) {
      std::free(image); g_last_error = WEJ_CAMERA_ERROR_REMOTE; return false;
    }
    if (header.type != WEJ_MSG_FRAME_DONE) continue;
    uint32_t sender_bytes = 0;
    uint16_t sender_crc = 0;
    if (!wej_decode_frame_done(payload, payload_len, &sender_bytes, &sender_crc) ||
        sender_bytes != meta.total_bytes || sender_crc != frame_crc) {
      uint8_t err[2]; wej_encode_u16_le(err, WEJ_CAM_ERR_FRAME_CRC);
      (void)write_packet(WEJ_MSG_ERROR, seq, err, sizeof(err));
      std::free(image); g_last_error = WEJ_CAMERA_ERROR_PROTOCOL; return false;
    }
    uint8_t done_ack[WEJ_FRAME_DONE_ACK_PAYLOAD_SIZE];
    wej_encode_u16_le(done_ack, frame_crc);
    if (!write_packet(WEJ_MSG_FRAME_DONE_ACK, seq, done_ack, sizeof(done_ack))) {
      std::free(image); g_last_error = WEJ_CAMERA_ERROR_UART; return false;
    }
    // The sender may retransmit FRAME_DONE if the ACK was lost; ACK it again.
    for (unsigned finalize_try = 0; finalize_try < WEJ_CAMERA_CHUNK_RETRY_LIMIT; ++finalize_try) {
      if (!read_packet(WEJ_CAMERA_FINALIZE_TIMEOUT_MS, &header, payload, &payload_len)) break;
      if (header.seq != seq) continue;
      if (header.type == WEJ_MSG_FRAME_DONE) {
        uint32_t repeated_bytes = 0; uint16_t repeated_crc = 0;
        if (wej_decode_frame_done(payload, payload_len, &repeated_bytes, &repeated_crc) &&
            repeated_bytes == meta.total_bytes && repeated_crc == frame_crc)
          (void)write_packet(WEJ_MSG_FRAME_DONE_ACK, seq, done_ack, sizeof(done_ack));
        continue;
      }
      if (header.type == WEJ_MSG_FRAME_COMMIT && payload_len == 2 &&
          wej_decode_u16_le(payload) == frame_crc) {
        committed = true;
        break;
      }
      if (header.type == WEJ_MSG_ERROR || header.type == WEJ_MSG_ABORT) break;
    }
  }
  if (!committed) {
    std::free(image);
    g_last_error = WEJ_CAMERA_ERROR_TIMEOUT;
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

bool wej_camera_ping(void) {
#if defined(ESP_PLATFORM)
  if (!g_initialized) return false;
  const uint16_t seq = ++g_sequence;
  (void)uart_flush_input(kCameraUart);
  wej_proto_parser_init(&g_parser);
  if (!write_packet(WEJ_MSG_PING, seq, nullptr, 0)) {
    std::printf("[camera-ping] TX failed\n");
    return false;
  }
  WejProtoHeader reply{};
  uint8_t payload[WEJ_PROTO_MAX_PAYLOAD];
  uint16_t len = 0;
  const bool ok = read_packet(2000, &reply, payload, &len) &&
                  reply.type == WEJ_MSG_PONG && reply.seq == seq && len == 0;
  std::printf("[camera-ping] %s\n", ok ? "PONG received" : "no valid PONG");
  return ok;
#else
  return false;
#endif
}
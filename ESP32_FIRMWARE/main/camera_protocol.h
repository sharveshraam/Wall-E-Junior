#ifndef WALL_E_JUNIOR_CAMERA_PROTOCOL_H
#define WALL_E_JUNIOR_CAMERA_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// ---------------------------------------------------------------------------
// ESP32-CAM -> ESP32-S3 image transfer protocol (byte-stream framing)
// ---------------------------------------------------------------------------
// Transport-agnostic: works over UART, TCP stream, etc.
// Designed for robustness: sync bytes, length, CRC16, sequence numbers, ACK/NACK.
//
// Default recommendation for this project (separate ESP32-CAM board + ESP32-S3):
// - UART at 921600 baud for initial bring-up (simple, wired, no Wi-Fi stack needed)
// - RGB565 or grayscale frames resized on ESP32-CAM before transfer to save RAM/time
// - JPEG only if the actual camera/driver supports it reliably
//
// Keep packet size small enough to buffer on ESP32-S3 without PSRAM pressure.
// ---------------------------------------------------------------------------

#define WEJ_PROTO_SYNC0 0xAA
#define WEJ_PROTO_SYNC1 0x55
#define WEJ_PROTO_VERSION 1
#define WEJ_PROTO_MAX_PAYLOAD 1024
#define WEJ_PROTO_HEADER_SIZE 10  // sync(2)+ver(1)+type(1)+seq(2)+len(2)+flags(1)+hdr_crc(1)
#define WEJ_PROTO_CRC_SIZE 2
#define WEJ_PROTO_MAX_FRAME_SIZE (WEJ_PROTO_HEADER_SIZE + WEJ_PROTO_MAX_PAYLOAD + WEJ_PROTO_CRC_SIZE)

typedef enum {
  WEJ_MSG_PING          = 0x01,
  WEJ_MSG_PONG          = 0x02,
  WEJ_MSG_CAPTURE_REQ   = 0x10,
  WEJ_MSG_FRAME_META    = 0x11,
  WEJ_MSG_FRAME_CHUNK   = 0x12,
  WEJ_MSG_FRAME_ACK     = 0x13,
  WEJ_MSG_FRAME_NACK    = 0x14,
  WEJ_MSG_ERROR         = 0x7F
} WejMsgType;

typedef enum {
  WEJ_PIXFMT_RGB565 = 1,
  WEJ_PIXFMT_JPEG   = 2,
  WEJ_PIXFMT_RGB888 = 3,
  WEJ_PIXFMT_GRAY   = 4
} WejProtoPixelFormat;

typedef struct {
  uint8_t version;
  uint8_t type;
  uint16_t seq;
  uint16_t payload_len;
  uint8_t flags;
} WejProtoHeader;

typedef struct {
  uint16_t width;
  uint16_t height;
  uint8_t pixel_format;  // WejProtoPixelFormat
  uint32_t total_bytes;  // total image payload bytes
  uint16_t chunk_size;   // bytes per chunk
  uint16_t chunk_count;
} WejFrameMeta;

uint16_t wej_crc16(const uint8_t* data, size_t len);

// Encode a packet into out_buf. Returns total bytes written, or 0 on error.
size_t wej_proto_encode(
    uint8_t* out_buf, size_t out_buf_size,
    uint8_t type, uint16_t seq, uint8_t flags,
    const uint8_t* payload, uint16_t payload_len);

// Decode a packet from a buffer containing exactly one frame.
// Validates sync, header, length, and CRC. Returns true on success.
bool wej_proto_decode(
    const uint8_t* buf, size_t buf_len,
    WejProtoHeader* header,
    const uint8_t** payload, uint16_t* payload_len);

// Frame-meta helpers (payload encoding/decoding)
size_t wej_encode_frame_meta(uint8_t* out, size_t out_size, const WejFrameMeta* meta);
bool wej_decode_frame_meta(const uint8_t* payload, uint16_t payload_len, WejFrameMeta* meta);

// Chunk payload: [chunk_index:u16][chunk_len:u16][data...]
size_t wej_encode_chunk_payload(uint8_t* out, size_t out_size, uint16_t chunk_index, const uint8_t* data, uint16_t data_len);
bool wej_decode_chunk_payload(const uint8_t* payload, uint16_t payload_len, uint16_t* chunk_index, const uint8_t** data, uint16_t* data_len);

// Stateless stream parser: feed bytes one by one or in blocks.
// Usage: init parser, then call wej_proto_parser_push() for each byte;
// when it returns true, a complete valid packet is in parser.frame.
typedef struct {
  uint8_t buf[WEJ_PROTO_MAX_FRAME_SIZE];
  size_t len;         // bytes accumulated
  size_t expected;    // total expected frame length once header known, else 0
} WejProtoParser;

void wej_proto_parser_init(WejProtoParser* p);
// Push one byte. Returns true when a complete valid packet is available in p->buf/p->len.
bool wej_proto_parser_push(WejProtoParser* p, uint8_t byte);

#endif  // WALL_E_JUNIOR_CAMERA_PROTOCOL_H

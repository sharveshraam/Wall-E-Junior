#include "camera_protocol.h"

#include <cstring>

// CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF)
uint16_t wej_crc16(const uint8_t* data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int b = 0; b < 8; ++b) {
      if (crc & 0x8000) crc = static_cast<uint16_t>((crc << 1) ^ 0x1021);
      else crc = static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

static void put_u16_le(uint8_t* p, uint16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF); }
static void put_u32_le(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF); p[3] = (uint8_t)((v >> 24) & 0xFF);
}
static uint16_t get_u16_le(const uint8_t* p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t get_u32_le(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

size_t wej_proto_encode(
    uint8_t* out_buf, size_t out_buf_size,
    uint8_t type, uint16_t seq, uint8_t flags,
    const uint8_t* payload, uint16_t payload_len) {
  if (out_buf == nullptr) return 0;
  if (payload_len > WEJ_PROTO_MAX_PAYLOAD) return 0;
  if (payload == nullptr && payload_len != 0) return 0;

  const size_t total = WEJ_PROTO_HEADER_SIZE + (size_t)payload_len + WEJ_PROTO_CRC_SIZE;
  if (out_buf_size < total) return 0;

  out_buf[0] = WEJ_PROTO_SYNC0;
  out_buf[1] = WEJ_PROTO_SYNC1;
  out_buf[2] = WEJ_PROTO_VERSION;
  out_buf[3] = type;
  put_u16_le(&out_buf[4], seq);
  put_u16_le(&out_buf[6], payload_len);
  out_buf[8] = flags;
  // header checksum (simple xor over first 9 bytes) for early rejection
  uint8_t hdr = 0;
  for (int i = 0; i < 9; ++i) hdr ^= out_buf[i];
  out_buf[9] = hdr;

  if (payload_len > 0) {
    std::memcpy(&out_buf[WEJ_PROTO_HEADER_SIZE], payload, payload_len);
  }

  uint16_t crc = wej_crc16(out_buf, WEJ_PROTO_HEADER_SIZE + payload_len);
  put_u16_le(&out_buf[WEJ_PROTO_HEADER_SIZE + payload_len], crc);
  return total;
}

bool wej_proto_decode(
    const uint8_t* buf, size_t buf_len,
    WejProtoHeader* header,
    const uint8_t** payload, uint16_t* payload_len) {
  if (buf == nullptr || header == nullptr || payload == nullptr || payload_len == nullptr) return false;
  if (buf_len < WEJ_PROTO_HEADER_SIZE + WEJ_PROTO_CRC_SIZE) return false;
  if (buf[0] != WEJ_PROTO_SYNC0 || buf[1] != WEJ_PROTO_SYNC1) return false;
  if (buf[2] != WEJ_PROTO_VERSION) return false;

  uint8_t hdr = 0;
  for (int i = 0; i < 9; ++i) hdr ^= buf[i];
  if (hdr != buf[9]) return false;

  uint16_t len = get_u16_le(&buf[6]);
  if (len > WEJ_PROTO_MAX_PAYLOAD) return false;
  size_t total = WEJ_PROTO_HEADER_SIZE + (size_t)len + WEJ_PROTO_CRC_SIZE;
  if (buf_len != total) return false;

  uint16_t crc_got = get_u16_le(&buf[WEJ_PROTO_HEADER_SIZE + len]);
  uint16_t crc_calc = wej_crc16(buf, WEJ_PROTO_HEADER_SIZE + len);
  if (crc_got != crc_calc) return false;

  header->version = buf[2];
  header->type = buf[3];
  header->seq = get_u16_le(&buf[4]);
  header->payload_len = len;
  header->flags = buf[8];
  *payload = &buf[WEJ_PROTO_HEADER_SIZE];
  *payload_len = len;
  return true;
}

size_t wej_encode_frame_meta(uint8_t* out, size_t out_size, const WejFrameMeta* meta) {
  if (out == nullptr || meta == nullptr) return 0;
  if (out_size < 13) return 0;
  put_u16_le(&out[0], meta->width);
  put_u16_le(&out[2], meta->height);
  out[4] = meta->pixel_format;
  put_u32_le(&out[5], meta->total_bytes);
  put_u16_le(&out[9], meta->chunk_size);
  put_u16_le(&out[11], meta->chunk_count);
  return 13;
}

bool wej_decode_frame_meta(const uint8_t* payload, uint16_t payload_len, WejFrameMeta* meta) {
  if (payload == nullptr || meta == nullptr || payload_len != 13) return false;
  meta->width = get_u16_le(&payload[0]);
  meta->height = get_u16_le(&payload[2]);
  meta->pixel_format = payload[4];
  meta->total_bytes = get_u32_le(&payload[5]);
  meta->chunk_size = get_u16_le(&payload[9]);
  meta->chunk_count = get_u16_le(&payload[11]);
  if (meta->width == 0 || meta->height == 0 || meta->total_bytes == 0 ||
      meta->chunk_size == 0 || meta->chunk_size > WEJ_PROTO_MAX_PAYLOAD - 4 ||
      meta->chunk_count == 0 ||
      (meta->pixel_format != WEJ_PIXFMT_RGB565 && meta->pixel_format != WEJ_PIXFMT_JPEG &&
       meta->pixel_format != WEJ_PIXFMT_RGB888 && meta->pixel_format != WEJ_PIXFMT_GRAY)) return false;
  const uint32_t expected_count = (meta->total_bytes - 1U) / meta->chunk_size + 1U;
  return expected_count == meta->chunk_count;
}

size_t wej_encode_chunk_payload(uint8_t* out, size_t out_size, uint16_t chunk_index, const uint8_t* data, uint16_t data_len) {
  if (out == nullptr) return 0;
  if (data == nullptr && data_len != 0) return 0;
  const size_t total = 4 + (size_t)data_len;
  if (out_size < total) return 0;
  put_u16_le(&out[0], chunk_index);
  put_u16_le(&out[2], data_len);
  if (data_len > 0) std::memcpy(&out[4], data, data_len);
  return total;
}

bool wej_decode_chunk_payload(const uint8_t* payload, uint16_t payload_len, uint16_t* chunk_index, const uint8_t** data, uint16_t* data_len) {
  if (payload == nullptr || chunk_index == nullptr || data == nullptr || data_len == nullptr) return false;
  if (payload_len < 4) return false;
  *chunk_index = get_u16_le(&payload[0]);
  *data_len = get_u16_le(&payload[2]);
  if ((size_t)4 + (size_t)(*data_len) != payload_len) return false;
  *data = &payload[4];
  return true;
}

size_t wej_encode_frame_done(uint8_t* out, size_t out_size,
                             uint32_t total_bytes, uint16_t frame_crc16) {
  if (out == nullptr || out_size < WEJ_FRAME_DONE_PAYLOAD_SIZE || total_bytes == 0) return 0;
  put_u32_le(out, total_bytes);
  put_u16_le(out + 4, frame_crc16);
  return WEJ_FRAME_DONE_PAYLOAD_SIZE;
}

bool wej_decode_frame_done(const uint8_t* payload, uint16_t payload_len,
                           uint32_t* total_bytes, uint16_t* frame_crc16) {
  if (payload == nullptr || total_bytes == nullptr || frame_crc16 == nullptr ||
      payload_len != WEJ_FRAME_DONE_PAYLOAD_SIZE) return false;
  *total_bytes = get_u32_le(payload);
  *frame_crc16 = get_u16_le(payload + 4);
  return *total_bytes != 0;
}

void wej_encode_u16_le(uint8_t out[2], uint16_t value) {
  if (out) put_u16_le(out, value);
}

uint16_t wej_decode_u16_le(const uint8_t in[2]) {
  return in ? get_u16_le(in) : 0;
}

void wej_proto_parser_init(WejProtoParser* p) {
  if (p == nullptr) return;
  p->len = 0;
  p->expected = 0;
}

static void parser_reset(WejProtoParser* p) { p->len = 0; p->expected = 0; }

bool wej_proto_parser_push(WejProtoParser* p, uint8_t byte) {
  if (p == nullptr) return false;

  // Looking for sync0
  if (p->len == 0) {
    if (byte == WEJ_PROTO_SYNC0) { p->buf[0] = byte; p->len = 1; }
    return false;
  }
  // Looking for sync1
  if (p->len == 1) {
    if (byte == WEJ_PROTO_SYNC1) { p->buf[1] = byte; p->len = 2; }
    else if (byte == WEJ_PROTO_SYNC0) { p->buf[0] = byte; p->len = 1; }
    else { parser_reset(p); }
    return false;
  }

  // Accumulate header/body
  if (p->len < WEJ_PROTO_MAX_FRAME_SIZE) {
    p->buf[p->len++] = byte;
  } else {
    // overflow, reset
    parser_reset(p);
    if (byte == WEJ_PROTO_SYNC0) { p->buf[0] = byte; p->len = 1; }
    return false;
  }

  // Once we have full header, compute expected total length.
  if (p->len == WEJ_PROTO_HEADER_SIZE) {
    // quick header sanity check
    if (p->buf[2] != WEJ_PROTO_VERSION) { parser_reset(p); return false; }
    uint8_t hdr = 0;
    for (int i = 0; i < 9; ++i) hdr ^= p->buf[i];
    if (hdr != p->buf[9]) { parser_reset(p); return false; }
    uint16_t payload_len = get_u16_le(&p->buf[6]);
    if (payload_len > WEJ_PROTO_MAX_PAYLOAD) { parser_reset(p); return false; }
    p->expected = WEJ_PROTO_HEADER_SIZE + (size_t)payload_len + WEJ_PROTO_CRC_SIZE;
  }

  if (p->expected > 0 && p->len == p->expected) {
    // Validate full frame (CRC)
    WejProtoHeader h;
    const uint8_t* payload = nullptr;
    uint16_t plen = 0;
    bool ok = wej_proto_decode(p->buf, p->len, &h, &payload, &plen);
    if (ok) {
      return true; // caller can read p->buf/p->len; caller should then init/reset parser
    } else {
      // Bad CRC or malformed; drop and resync (keep last byte if sync0)
      uint8_t last = p->buf[p->len - 1];
      parser_reset(p);
      if (last == WEJ_PROTO_SYNC0) { p->buf[0] = last; p->len = 1; }
      return false;
    }
  }

  return false;
}

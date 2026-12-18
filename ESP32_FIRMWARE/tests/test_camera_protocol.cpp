#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <cstdint>

#include "../main/camera_protocol.h"

static_assert(WEJ_CAM_ERR_FRAME_TOO_LARGE == 5,
              "shared protocol error code must remain wire-compatible");

static void test_crc16_basic() {
  const uint8_t data[] = {1,2,3,4,5};
  uint16_t a = wej_crc16(data, sizeof(data));
  uint16_t b = wej_crc16(data, sizeof(data));
  assert(a == b);
  assert(a != 0);
  // Changing one byte changes CRC
  uint8_t data2[] = {1,2,3,4,6};
  assert(wej_crc16(data2, sizeof(data2)) != a);
  std::printf("  crc16 basic: OK\n");
}

static void test_encode_decode_roundtrip() {
  uint8_t payload[5] = {10,20,30,40,50};
  uint8_t buf[WEJ_PROTO_MAX_FRAME_SIZE];
  size_t n = wej_proto_encode(buf, sizeof(buf), WEJ_MSG_FRAME_CHUNK, 42, 0x7, payload, sizeof(payload));
  assert(n > 0);

  WejProtoHeader h;
  const uint8_t* pl = nullptr;
  uint16_t plen = 0;
  bool ok = wej_proto_decode(buf, n, &h, &pl, &plen);
  assert(ok);
  assert(h.version == WEJ_PROTO_VERSION);
  assert(h.type == WEJ_MSG_FRAME_CHUNK);
  assert(h.seq == 42);
  assert(h.flags == 0x7);
  assert(plen == 5);
  assert(std::memcmp(pl, payload, 5) == 0);
  assert(!wej_proto_decode(buf, n + 1, &h, &pl, &plen)); // reject trailing bytes
  std::printf("  encode/decode roundtrip: OK\n");
}

static void test_decode_rejects_bad_crc() {
  uint8_t payload[3] = {1,2,3};
  uint8_t buf[WEJ_PROTO_MAX_FRAME_SIZE];
  size_t n = wej_proto_encode(buf, sizeof(buf), WEJ_MSG_PING, 1, 0, payload, sizeof(payload));
  assert(n > 0);
  buf[WEJ_PROTO_HEADER_SIZE] ^= 0xFF; // corrupt payload
  WejProtoHeader h; const uint8_t* pl; uint16_t plen;
  assert(!wej_proto_decode(buf, n, &h, &pl, &plen));
  std::printf("  reject bad crc: OK\n");
}

static void test_decode_rejects_bad_sync() {
  uint8_t payload[1] = {9};
  uint8_t buf[WEJ_PROTO_MAX_FRAME_SIZE];
  size_t n = wej_proto_encode(buf, sizeof(buf), WEJ_MSG_PING, 1, 0, payload, 1);
  buf[0] = 0x00;
  WejProtoHeader h; const uint8_t* pl; uint16_t plen;
  assert(!wej_proto_decode(buf, n, &h, &pl, &plen));
  std::printf("  reject bad sync: OK\n");
}

static void test_frame_meta_roundtrip() {
  WejFrameMeta m;
  m.width = 96; m.height = 96; m.pixel_format = WEJ_PIXFMT_RGB565;
  m.total_bytes = 96*96*2; m.chunk_size = 512; m.chunk_count = 36;
  uint8_t payload[32];
  size_t n = wej_encode_frame_meta(payload, sizeof(payload), &m);
  assert(n == 13);
  WejFrameMeta out;
  assert(wej_decode_frame_meta(payload, (uint16_t)n, &out));
  assert(out.width == 96 && out.height == 96);
  assert(out.pixel_format == WEJ_PIXFMT_RGB565);
  assert(out.total_bytes == 96*96*2);
  assert(out.chunk_size == 512);
  assert(out.chunk_count == 36);
  assert(!wej_decode_frame_meta(payload, 12, &out));
  assert(!wej_decode_frame_meta(payload, 14, &out));
  uint8_t malformed[13]; std::memcpy(malformed, payload, sizeof(malformed));
  malformed[11] = 1; malformed[12] = 0; // impossible chunk count for byte length
  assert(!wej_decode_frame_meta(malformed, 13, &out));
  std::printf("  frame meta roundtrip/validation: OK\n");
}

static void test_finalize_messages_roundtrip() {
  const uint8_t image[] = {0x10, 0x20, 0x30, 0x40};
  const uint16_t crc = wej_crc16(image, sizeof(image));
  uint8_t done[WEJ_FRAME_DONE_PAYLOAD_SIZE];
  assert(wej_encode_frame_done(done, sizeof(done), sizeof(image), crc) == sizeof(done));
  uint32_t bytes = 0; uint16_t got_crc = 0;
  assert(wej_decode_frame_done(done, sizeof(done), &bytes, &got_crc));
  assert(bytes == sizeof(image) && got_crc == crc);
  assert(!wej_decode_frame_done(done, sizeof(done) - 1, &bytes, &got_crc));
  uint8_t le[2]; wej_encode_u16_le(le, crc);
  assert(wej_decode_u16_le(le) == crc);
  std::printf("  frame finalize/commit payload helpers: OK\n");
}

static void test_chunk_payload_roundtrip() {
  uint8_t data[8] = {1,2,3,4,5,6,7,8};
  uint8_t buf[64];
  size_t n = wej_encode_chunk_payload(buf, sizeof(buf), 7, data, sizeof(data));
  assert(n == 12);
  uint16_t idx=0, dlen=0; const uint8_t* dptr=nullptr;
  assert(wej_decode_chunk_payload(buf, (uint16_t)n, &idx, &dptr, &dlen));
  assert(idx == 7);
  assert(dlen == 8);
  assert(std::memcmp(dptr, data, 8) == 0);
  buf[n] = 0xA5;
  assert(!wej_decode_chunk_payload(buf, (uint16_t)(n + 1), &idx, &dptr, &dlen));
  std::printf("  chunk payload roundtrip/validation: OK\n");
}

static void test_parser_byte_by_byte() {
  uint8_t payload[4] = {9,8,7,6};
  uint8_t buf[WEJ_PROTO_MAX_FRAME_SIZE];
  size_t n = wej_proto_encode(buf, sizeof(buf), WEJ_MSG_PONG, 99, 0, payload, sizeof(payload));

  WejProtoParser p;
  wej_proto_parser_init(&p);
  bool got = false;
  for (size_t i = 0; i < n; ++i) {
    got = wej_proto_parser_push(&p, buf[i]);
    if (i + 1 < n) assert(!got);
  }
  assert(got);
  WejProtoHeader h; const uint8_t* pl; uint16_t plen;
  assert(wej_proto_decode(p.buf, p.len, &h, &pl, &plen));
  assert(h.type == WEJ_MSG_PONG);
  assert(h.seq == 99);
  assert(plen == 4);
  assert(std::memcmp(pl, payload, 4) == 0);
  std::printf("  parser byte-by-byte: OK\n");
}

static void test_parser_resync_after_garbage() {
  uint8_t payload[2] = {0xAB, 0xCD};
  uint8_t buf[WEJ_PROTO_MAX_FRAME_SIZE];
  size_t n = wej_proto_encode(buf, sizeof(buf), WEJ_MSG_ERROR, 5, 0, payload, sizeof(payload));

  WejProtoParser p;
  wej_proto_parser_init(&p);
  // Feed garbage
  const uint8_t garbage[] = {0x00, 0xFF, 0x12, 0xAA, 0x01, 0x99}; // includes a false sync0
  for (uint8_t g : garbage) wej_proto_parser_push(&p, g);
  // Feed valid frame
  bool got = false;
  for (size_t i = 0; i < n; ++i) got = wej_proto_parser_push(&p, buf[i]);
  assert(got);
  WejProtoHeader h; const uint8_t* pl; uint16_t plen;
  assert(wej_proto_decode(p.buf, p.len, &h, &pl, &plen));
  assert(h.type == WEJ_MSG_ERROR);
  assert(plen == 2);
  std::printf("  parser resync after garbage: OK\n");
}

static void test_parser_rejects_corrupt_crc() {
  uint8_t payload[2] = {1,2};
  uint8_t buf[WEJ_PROTO_MAX_FRAME_SIZE];
  size_t n = wej_proto_encode(buf, sizeof(buf), WEJ_MSG_PING, 7, 0, payload, sizeof(payload));
  uint8_t corrupt = buf[n-1] ^ 0xFF;

  WejProtoParser p;
  wej_proto_parser_init(&p);
  bool got = false;
  for (size_t i = 0; i < n - 1; ++i) got = wej_proto_parser_push(&p, buf[i]);
  assert(!got);
  got = wej_proto_parser_push(&p, corrupt); // corrupted last CRC byte
  assert(!got); // parser should reject and reset, not return true

  // Now send a valid frame and ensure parser recovers
  got = false;
  for (size_t i = 0; i < n; ++i) got = wej_proto_parser_push(&p, buf[i]);
  assert(got);
  std::printf("  parser rejects corrupt crc + recovers: OK\n");
}

int main() {
  std::printf("camera_protocol tests\n");
  test_crc16_basic();
  test_encode_decode_roundtrip();
  test_decode_rejects_bad_crc();
  test_decode_rejects_bad_sync();
  test_frame_meta_roundtrip();
  test_finalize_messages_roundtrip();
  test_chunk_payload_roundtrip();
  test_parser_byte_by_byte();
  test_parser_resync_after_garbage();
  test_parser_rejects_corrupt_crc();
  std::printf("ALL CAMERA PROTOCOL TESTS PASSED\n");
  return 0;
}

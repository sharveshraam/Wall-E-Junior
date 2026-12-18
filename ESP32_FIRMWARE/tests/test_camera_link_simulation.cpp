// Host-only sender/receiver protocol simulation. This validates the shared wire
// format and transaction state machine, not UART electrical behavior or camera hardware.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../main/camera_protocol.h"

static void round_trip_packet(uint8_t type, uint16_t seq, const uint8_t* payload,
                              uint16_t length, WejProtoHeader* header,
                              std::vector<uint8_t>* decoded) {
  uint8_t wire[WEJ_PROTO_MAX_FRAME_SIZE];
  const size_t wire_len = wej_proto_encode(wire, sizeof(wire), type, seq, 0, payload, length);
  assert(wire_len != 0);
  const uint8_t* body = nullptr;
  uint16_t body_len = 0;
  assert(wej_proto_decode(wire, wire_len, header, &body, &body_len));
  decoded->assign(body, body + body_len);
  assert(header->type == type && header->seq == seq);
}

int main() {
  constexpr uint16_t seq = 73;
  constexpr uint16_t chunk_size = 128;
  std::vector<uint8_t> source(777);
  for (size_t i = 0; i < source.size(); ++i) source[i] = (uint8_t)((i * 37U + 11U) & 0xff);
  const uint16_t expected_crc = wej_crc16(source.data(), source.size());

  WejFrameMeta meta{};
  meta.width = 27; meta.height = 14; meta.pixel_format = WEJ_PIXFMT_RGB565;
  meta.total_bytes = (uint32_t)source.size(); meta.chunk_size = chunk_size;
  meta.chunk_count = (uint16_t)((source.size() + chunk_size - 1) / chunk_size);
  uint8_t meta_bytes[13];
  assert(wej_encode_frame_meta(meta_bytes, sizeof(meta_bytes), &meta) == sizeof(meta_bytes));
  WejProtoHeader h{}; std::vector<uint8_t> received;
  round_trip_packet(WEJ_MSG_FRAME_META, seq, meta_bytes, sizeof(meta_bytes), &h, &received);
  WejFrameMeta parsed{};
  assert(wej_decode_frame_meta(received.data(), (uint16_t)received.size(), &parsed));

  std::vector<uint8_t> assembled(parsed.total_bytes);
  size_t write_offset = 0;
  for (uint16_t index = 0; index < parsed.chunk_count; ++index) {
    const size_t count = (source.size() - write_offset < chunk_size)
                             ? source.size() - write_offset : chunk_size;
    uint8_t chunk_payload[WEJ_PROTO_MAX_PAYLOAD];
    const size_t chunk_len = wej_encode_chunk_payload(chunk_payload, sizeof(chunk_payload),
                                                       index, source.data() + write_offset,
                                                       (uint16_t)count);
    assert(chunk_len == count + 4);
    round_trip_packet(WEJ_MSG_FRAME_CHUNK, seq, chunk_payload,
                      (uint16_t)chunk_len, &h, &received);
    uint16_t got_index = 0, got_len = 0; const uint8_t* got_bytes = nullptr;
    assert(wej_decode_chunk_payload(received.data(), (uint16_t)received.size(),
                                    &got_index, &got_bytes, &got_len));
    assert(got_index == index && got_len == count);
    std::memcpy(assembled.data() + write_offset, got_bytes, got_len);

    // Receiver ACK response is encoded and decoded like the production link.
    uint8_t ack[2]; wej_encode_u16_le(ack, index);
    if (index == 0) {
      // Simulate a lost first ACK: sender retries the same chunk. The receiver
      // must ACK the byte-identical previous chunk without copying it twice.
      round_trip_packet(WEJ_MSG_FRAME_CHUNK, seq, chunk_payload,
                        (uint16_t)chunk_len, &h, &received);
      uint16_t duplicate_index = 0, duplicate_len = 0;
      const uint8_t* duplicate_bytes = nullptr;
      assert(wej_decode_chunk_payload(received.data(), (uint16_t)received.size(),
                                      &duplicate_index, &duplicate_bytes,
                                      &duplicate_len));
      assert(duplicate_index == index && duplicate_len == count);
      assert(std::memcmp(assembled.data() + write_offset, duplicate_bytes,
                         duplicate_len) == 0);
      // Do not advance write_offset or recopy the duplicate; only return ACK.
    }
    round_trip_packet(WEJ_MSG_FRAME_ACK, seq, ack, sizeof(ack), &h, &received);
    assert(h.type == WEJ_MSG_FRAME_ACK && received.size() == 2 &&
           wej_decode_u16_le(received.data()) == index);
    write_offset += count;
  }
  assert(write_offset == source.size());
  assert(assembled == source);
  assert(wej_crc16(assembled.data(), assembled.size()) == expected_crc);

  uint8_t done[WEJ_FRAME_DONE_PAYLOAD_SIZE];
  assert(wej_encode_frame_done(done, sizeof(done), (uint32_t)assembled.size(), expected_crc) == sizeof(done));
  round_trip_packet(WEJ_MSG_FRAME_DONE, seq, done, sizeof(done), &h, &received);
  uint32_t done_bytes = 0; uint16_t done_crc = 0;
  assert(wej_decode_frame_done(received.data(), (uint16_t)received.size(), &done_bytes, &done_crc));
  assert(done_bytes == assembled.size() && done_crc == expected_crc);

  uint8_t done_ack[2]; wej_encode_u16_le(done_ack, done_crc);
  round_trip_packet(WEJ_MSG_FRAME_DONE_ACK, seq, done_ack, sizeof(done_ack), &h, &received);
  assert(wej_decode_u16_le(received.data()) == expected_crc);
  uint8_t commit[2]; wej_encode_u16_le(commit, expected_crc);
  round_trip_packet(WEJ_MSG_FRAME_COMMIT, seq, commit, sizeof(commit), &h, &received);
  assert(wej_decode_u16_le(received.data()) == expected_crc);

  // Corrupted whole-frame checksum cannot pass finalization validation.
  uint8_t bad_done[WEJ_FRAME_DONE_PAYLOAD_SIZE];
  wej_encode_frame_done(bad_done, sizeof(bad_done), (uint32_t)assembled.size(),
                        (uint16_t)(expected_crc ^ 1U));
  round_trip_packet(WEJ_MSG_FRAME_DONE, seq, bad_done, sizeof(bad_done), &h, &received);
  assert(wej_decode_frame_done(received.data(), (uint16_t)received.size(), &done_bytes, &done_crc));
  assert(done_crc != wej_crc16(assembled.data(), assembled.size()));

  std::puts("camera link simulated transfer (meta/chunks/ACK/CRC/finalize/commit): OK");
  return 0;
}

#include "image_transfer.h"

#include <cstring>
#include "camera_protocol.h"
#include "communication_protocol.h"
#include "config/camera_board_config.h"
#include "esp_log.h"

namespace {
constexpr char kTag[] = "wej-transfer";
WejTransferStatus g_status = WEJ_TRANSFER_ERR_LINK;

bool send_index_message(uint8_t type, uint16_t seq, uint16_t index) {
  uint8_t payload[2];
  wej_encode_u16_le(payload, index);
  return wej_cam_link_send(type, seq, payload, sizeof(payload));
}

bool transfer_chunk(uint16_t seq, uint16_t index,
                    const uint8_t* data, uint16_t data_len) {
  uint8_t payload[WEJ_PROTO_MAX_PAYLOAD];
  const size_t payload_len = wej_encode_chunk_payload(
      payload, sizeof(payload), index, data, data_len);
  if (payload_len == 0) return false;

  for (unsigned attempt = 1; attempt <= WEJ_CAM_RETRY_LIMIT; ++attempt) {
    if (!wej_cam_link_send(WEJ_MSG_FRAME_CHUNK, seq, payload, (uint16_t)payload_len)) {
      ESP_LOGE(kTag, "chunk %u send failed on attempt %u", index, attempt);
      continue;
    }
    WejProtoHeader response{};
    uint8_t response_payload[WEJ_PROTO_MAX_PAYLOAD];
    uint16_t response_len = 0;
    const WejLinkStatus link = wej_cam_link_receive(
        WEJ_CAM_CHUNK_ACK_TIMEOUT_MS, &response, response_payload,
        sizeof(response_payload), &response_len);
    if (link != WEJ_LINK_OK) {
      ESP_LOGW(kTag, "chunk %u ACK wait ended: %s (attempt %u/%u)", index,
               wej_cam_link_status_name(link), attempt, WEJ_CAM_RETRY_LIMIT);
      continue;
    }
    if (response.seq != seq) {
      ESP_LOGW(kTag, "discarding stale response seq=%u while waiting for seq=%u", response.seq, seq);
      continue;
    }
    if (response.type == WEJ_MSG_ERROR || response.type == WEJ_MSG_ABORT) {
      ESP_LOGE(kTag, "S3 rejected transfer while waiting for chunk %u", index);
      return false;
    }
    if ((response.type != WEJ_MSG_FRAME_ACK && response.type != WEJ_MSG_FRAME_NACK) ||
        response_len != 2 || wej_decode_u16_le(response_payload) != index) {
      ESP_LOGW(kTag, "malformed ACK/NACK for chunk %u; retrying", index);
      continue;
    }
    if (response.type == WEJ_MSG_FRAME_ACK) return true;
    ESP_LOGW(kTag, "S3 NACK for chunk %u; retrying", index);
  }
  return false;
}

bool send_error(uint16_t seq, WejCameraProtocolError error) {
  uint8_t payload[2];
  wej_encode_u16_le(payload, (uint16_t)error);
  return wej_cam_link_send(WEJ_MSG_ERROR, seq, payload, sizeof(payload));
}
}

bool wej_cam_transfer_frame(const camera_fb_t* frame, uint16_t seq) {
  g_status = WEJ_TRANSFER_ERR_BAD_FRAME;
  if (!frame || !frame->buf || frame->format != PIXFORMAT_RGB565 ||
      frame->width == 0 || frame->height == 0 || frame->width > UINT16_MAX ||
      frame->height > UINT16_MAX || frame->len == 0) {
    ESP_LOGE(kTag, "refusing invalid/non-RGB565 camera frame");
    (void)send_error(seq, WEJ_CAM_ERR_UNSUPPORTED_FORMAT);
    return false;
  }
  const uint64_t expected_bytes = (uint64_t)frame->width * frame->height * WEJ_CAM_CAPTURE_BPP;
  if (expected_bytes != frame->len) {
    ESP_LOGE(kTag, "frame byte count mismatch: got=%u expected=%llu",
             (unsigned)frame->len, (unsigned long long)expected_bytes);
    (void)send_error(seq, WEJ_CAM_ERR_CAPTURE_FAILED);
    return false;
  }
  if (frame->len > WEJ_CAM_MAX_FRAME_BYTES || frame->len > UINT32_MAX) {
    g_status = WEJ_TRANSFER_ERR_TOO_LARGE;
    ESP_LOGE(kTag, "frame exceeds supported max %u bytes", (unsigned)WEJ_CAM_MAX_FRAME_BYTES);
    (void)send_error(seq, WEJ_CAM_ERR_FRAME_TOO_LARGE);
    return false;
  }

  WejFrameMeta meta{};
  meta.width = (uint16_t)frame->width;
  meta.height = (uint16_t)frame->height;
  meta.pixel_format = WEJ_PIXFMT_RGB565;
  meta.total_bytes = (uint32_t)frame->len;
  meta.chunk_size = WEJ_CAM_CHUNK_SIZE;
  meta.chunk_count = (uint16_t)((meta.total_bytes - 1U) / meta.chunk_size + 1U);
  uint8_t meta_payload[13];
  const size_t meta_len = wej_encode_frame_meta(meta_payload, sizeof(meta_payload), &meta);
  if (meta_len != sizeof(meta_payload) ||
      !wej_cam_link_send(WEJ_MSG_FRAME_META, seq, meta_payload, (uint16_t)meta_len)) {
    g_status = WEJ_TRANSFER_ERR_LINK;
    ESP_LOGE(kTag, "failed to send frame metadata");
    return false;
  }

  size_t offset = 0;
  for (uint16_t i = 0; i < meta.chunk_count; ++i) {
    const size_t remaining = meta.total_bytes - offset;
    const uint16_t len = (uint16_t)(remaining < meta.chunk_size ? remaining : meta.chunk_size);
    if (!transfer_chunk(seq, i, frame->buf + offset, len)) {
      g_status = WEJ_TRANSFER_ERR_RETRIES;
      ESP_LOGE(kTag, "chunk %u failed after %u total attempts", i, WEJ_CAM_RETRY_LIMIT);
      (void)send_index_message(WEJ_MSG_ABORT, seq, i);
      (void)send_error(seq, WEJ_CAM_ERR_RETRIES_EXHAUSTED);
      return false;
    }
    offset += len;
  }
  if (offset != meta.total_bytes) {
    g_status = WEJ_TRANSFER_ERR_BAD_FRAME;
    (void)send_error(seq, WEJ_CAM_ERR_INTERNAL);
    return false;
  }

  const uint16_t frame_crc = wej_crc16(frame->buf, frame->len);
  uint8_t done_payload[WEJ_FRAME_DONE_PAYLOAD_SIZE];
  if (wej_encode_frame_done(done_payload, sizeof(done_payload), meta.total_bytes,
                            frame_crc) != sizeof(done_payload)) {
    g_status = WEJ_TRANSFER_ERR_BAD_FRAME;
    return false;
  }
  bool accepted = false;
  for (unsigned attempt = 1; attempt <= WEJ_CAM_RETRY_LIMIT; ++attempt) {
    if (!wej_cam_link_send(WEJ_MSG_FRAME_DONE, seq, done_payload, sizeof(done_payload))) continue;
    WejProtoHeader response{};
    uint8_t response_payload[WEJ_PROTO_MAX_PAYLOAD];
    uint16_t response_len = 0;
    if (wej_cam_link_receive(WEJ_CAM_CHUNK_ACK_TIMEOUT_MS, &response,
                             response_payload, sizeof(response_payload),
                             &response_len) != WEJ_LINK_OK || response.seq != seq)
      continue;
    if (response.type == WEJ_MSG_FRAME_DONE_ACK && response_len == 2 &&
        wej_decode_u16_le(response_payload) == frame_crc) {
      accepted = true;
      break;
    }
    if (response.type == WEJ_MSG_ERROR || response.type == WEJ_MSG_ABORT) break;
  }
  if (!accepted) {
    g_status = WEJ_TRANSFER_ERR_FINALIZE;
    ESP_LOGE(kTag, "S3 did not acknowledge complete frame/CRC");
    (void)send_error(seq, WEJ_CAM_ERR_FRAME_CRC);
    return false;
  }

  // Commit is the camera's confirmation that it received S3's final checksum ACK.
  uint8_t commit_payload[2];
  wej_encode_u16_le(commit_payload, frame_crc);
  if (!wej_cam_link_send(WEJ_MSG_FRAME_COMMIT, seq, commit_payload, sizeof(commit_payload))) {
    g_status = WEJ_TRANSFER_ERR_LINK;
    return false;
  }
  g_status = WEJ_TRANSFER_OK;
  ESP_LOGI(kTag, "frame seq=%u delivered: %ux%u, %u bytes, %u chunks, CRC16=0x%04x",
           seq, (unsigned)frame->width, (unsigned)frame->height,
           (unsigned)frame->len, (unsigned)meta.chunk_count, frame_crc);
  return true;
}

WejTransferStatus wej_cam_transfer_last_status(void) { return g_status; }
const char* wej_cam_transfer_status_name(WejTransferStatus status) {
  switch (status) {
    case WEJ_TRANSFER_OK: return "ok";
    case WEJ_TRANSFER_ERR_BAD_FRAME: return "bad_frame";
    case WEJ_TRANSFER_ERR_TOO_LARGE: return "too_large";
    case WEJ_TRANSFER_ERR_LINK: return "link";
    case WEJ_TRANSFER_ERR_RETRIES: return "retries_exhausted";
    case WEJ_TRANSFER_ERR_FINALIZE: return "finalize_crc_ack";
    default: return "unknown";
  }
}

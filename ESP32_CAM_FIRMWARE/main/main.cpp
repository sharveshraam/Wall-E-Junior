#include <cstdio>
#include "camera_init.h"
#include "communication_protocol.h"
#include "image_capture.h"
#include "image_transfer.h"
#include "camera_protocol.h"
#include "config/camera_board_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr char kTag[] = "wej-cam-main";
void send_error(uint16_t seq, uint16_t code) {
  uint8_t payload[2];
  wej_encode_u16_le(payload, code);
  if (!wej_cam_link_send(WEJ_MSG_ERROR, seq, payload, sizeof(payload)))
    ESP_LOGE(kTag, "could not send error code %u for seq=%u", code, seq);
}

void handle_request(const WejProtoHeader& request, uint16_t payload_len,
                    bool camera_ready) {
  if (request.type == WEJ_MSG_PING && payload_len == 0) {
    (void)wej_cam_link_send(WEJ_MSG_PONG, request.seq, nullptr, 0);
    return;
  }
  if (request.type != WEJ_MSG_CAPTURE_REQ || payload_len != 0) {
    ESP_LOGW(kTag, "unsupported request type=0x%02x payload=%u seq=%u",
             request.type, payload_len, request.seq);
    send_error(request.seq, WEJ_CAM_ERR_BAD_REQUEST);
    return;
  }
  if (!camera_ready) {
    ESP_LOGE(kTag, "capture requested while camera unavailable (%s)",
             wej_cam_status_name(wej_cam_last_status()));
    send_error(request.seq, WEJ_CAM_ERR_INIT_FAILED);
    return;
  }

  WejCapturedFrame captured{};
  if (!wej_cam_capture_frame(&captured)) {
    ESP_LOGE(kTag, "capture failed: %s", wej_cam_status_name(captured.status));
    const uint16_t code = captured.status == WEJ_CAM_STATUS_FRAME_TOO_LARGE
                              ? WEJ_CAM_ERR_FRAME_TOO_LARGE
                              : WEJ_CAM_ERR_CAPTURE_FAILED;
    send_error(request.seq, code);
    return;
  }

  const bool sent = wej_cam_transfer_frame(captured.fb, request.seq);
  if (!sent) {
    ESP_LOGE(kTag, "image transfer failed: %s",
             wej_cam_transfer_status_name(wej_cam_transfer_last_status()));
  }
  wej_cam_release_frame(&captured);
}
}

extern "C" void app_main(void) {
  ESP_LOGI(kTag, "Wall-E Junior ESP32-CAM firmware starting; motors/servos are not controlled here");
  const bool camera_ready = wej_cam_camera_init();
  if (!camera_ready) {
    ESP_LOGE(kTag, "camera init unavailable: %s (ESP error 0x%x)",
             wej_cam_status_name(wej_cam_last_status()),
             (unsigned)wej_cam_last_esp_error());
  }
  bool link_ready = false;
  while (!link_ready) {
    link_ready = wej_cam_link_init();
    if (!link_ready) {
      ESP_LOGE(kTag, "Wi-Fi/TCP link unavailable: %s; retrying in 5 seconds",
               wej_cam_link_status_name(wej_cam_link_last_status()));
      vTaskDelay(pdMS_TO_TICKS(5000));
    }
  }

  ESP_LOGI(kTag, "Wi-Fi/TCP request loop ready; waiting for S3 CAPTURE_REQ");
  uint8_t payload[WEJ_PROTO_MAX_PAYLOAD];
  for (;;) {
    WejProtoHeader request{};
    uint16_t payload_len = 0;
    const WejLinkStatus status = wej_cam_link_receive(
        WEJ_CAM_REQUEST_POLL_MS, &request, payload, sizeof(payload), &payload_len);
    if (status == WEJ_LINK_ERR_TIMEOUT) continue;
    if (status != WEJ_LINK_OK) {
      ESP_LOGW(kTag, "packet receive failed: %s", wej_cam_link_status_name(status));
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    handle_request(request, payload_len, camera_ready);
  }
}

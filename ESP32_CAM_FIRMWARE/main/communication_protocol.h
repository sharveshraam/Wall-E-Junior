#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "camera_protocol.h"

typedef enum {
  WEJ_LINK_OK = 0,
  WEJ_LINK_ERR_NOT_INITIALIZED,
  WEJ_LINK_ERR_PINS_UNSET,
  WEJ_LINK_ERR_UART,
  WEJ_LINK_ERR_TIMEOUT,
  WEJ_LINK_ERR_PROTOCOL
} WejLinkStatus;

bool wej_cam_link_init(void);
void wej_cam_link_deinit(void);
bool wej_cam_link_send(uint8_t type, uint16_t seq, const uint8_t* payload, uint16_t len);
WejLinkStatus wej_cam_link_receive(uint32_t timeout_ms, WejProtoHeader* header,
                                   uint8_t* payload, uint16_t payload_capacity,
                                   uint16_t* payload_len);
WejLinkStatus wej_cam_link_last_status(void);
const char* wej_cam_link_status_name(WejLinkStatus status);

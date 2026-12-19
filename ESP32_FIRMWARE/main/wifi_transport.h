#pragma once

#include <stddef.h>
#include <stdint.h>

// Starts the S3 SoftAP and TCP listener. The first camera client is accepted
// lazily when the protocol begins sending/receiving bytes.
bool wej_wifi_transport_init(void);
void wej_wifi_transport_deinit(void);
int wej_wifi_transport_write(const uint8_t* data, size_t len, uint32_t timeout_ms);
int wej_wifi_transport_read(uint8_t* data, size_t len, uint32_t timeout_ms);

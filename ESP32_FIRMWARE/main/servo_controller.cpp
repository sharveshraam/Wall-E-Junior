#include "servo_controller.h"

#include "../config/board_config.h"
#include "../config/gpio_config.h"
#include "../config/servo_config.h"

#if defined(ESP_PLATFORM)
#include "driver/ledc.h"
#include "esp_err.h"
#endif

namespace {
bool g_ready = false;
#if defined(ESP_PLATFORM)
constexpr ledc_mode_t kSpeedMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kTimer = LEDC_TIMER_0;
constexpr ledc_channel_t kPanChannel = LEDC_CHANNEL_0;
constexpr ledc_channel_t kTiltChannel = LEDC_CHANNEL_1;
ledc_channel_t channel_for(WejServoAxisId axis) { return axis == WEJ_SERVO_AXIS_PAN ? kPanChannel : kTiltChannel; }
#endif
}

bool wej_servo_init(void) {
  g_ready = false;
  if (WEJ_DEBUG_NO_ACTUATION || !WEJ_ENABLE_ACTUATION ||
      WEJ_GPIO_SERVO_PAN < 0 || WEJ_GPIO_SERVO_TILT < 0) return false;
#if defined(ESP_PLATFORM)
  ledc_timer_config_t timer = {};
  timer.speed_mode = kSpeedMode;
  timer.duty_resolution = LEDC_TIMER_14_BIT;
  timer.timer_num = kTimer;
  timer.freq_hz = WEJ_SERVO_FREQ_HZ;
  timer.clk_cfg = LEDC_AUTO_CLK;
  if (ledc_timer_config(&timer) != ESP_OK) return false;
  const int pins[2] = {WEJ_GPIO_SERVO_PAN, WEJ_GPIO_SERVO_TILT};
  const ledc_channel_t channels[2] = {kPanChannel, kTiltChannel};
  for (int i = 0; i < 2; ++i) {
    ledc_channel_config_t cfg = {};
    cfg.gpio_num = pins[i];
    cfg.speed_mode = kSpeedMode;
    cfg.channel = channels[i];
    cfg.intr_type = LEDC_INTR_DISABLE;
    cfg.timer_sel = kTimer;
    cfg.duty = 0;
    cfg.hpoint = 0;
    if (ledc_channel_config(&cfg) != ESP_OK) return false;
  }
  g_ready = true;
  return true;
#else
  return false;
#endif
}

bool wej_servo_write(WejServoAxisId axis, uint8_t angle_deg) {
  if (!g_ready || angle_deg > WEJ_SERVO_MAX_ANGLE_DEG ||
      (axis != WEJ_SERVO_AXIS_PAN && axis != WEJ_SERVO_AXIS_TILT)) return false;
#if defined(ESP_PLATFORM)
  const uint32_t pulse_us = WEJ_SERVO_MIN_PULSE_US +
      ((uint32_t)(WEJ_SERVO_MAX_PULSE_US - WEJ_SERVO_MIN_PULSE_US) * angle_deg) /
      WEJ_SERVO_MAX_ANGLE_DEG;
  const uint32_t max_duty = (1U << 14) - 1U;
  const uint32_t duty = (pulse_us * max_duty * WEJ_SERVO_FREQ_HZ) / 1000000U;
  const ledc_channel_t channel = channel_for(axis);
  return ledc_set_duty(kSpeedMode, channel, duty) == ESP_OK &&
         ledc_update_duty(kSpeedMode, channel) == ESP_OK;
#else
  (void)axis;
  return false;
#endif
}

bool wej_servo_confirm_position(WejServoAxisId axis, uint8_t angle_deg) {
  (void)axis;
  (void)angle_deg;
  // MG90S hobby servos accept PWM but provide no built-in position telemetry.
  // Do not infer movement from elapsed time alone.
  return false;
}

bool wej_servo_home(void) {
  const bool tilt_ok = wej_servo_write(WEJ_SERVO_AXIS_TILT, WEJ_TILT_REST_DEG);
  const bool pan_ok = wej_servo_write(WEJ_SERVO_AXIS_PAN, WEJ_PAN_REST_DEG);
  return tilt_ok && pan_ok;
}

#ifndef WALL_E_JUNIOR_SERVO_CONFIG_H
#define WALL_E_JUNIOR_SERVO_CONFIG_H

// ---------------------------------------------------------------------------
// SERVO CONFIG — MUST BE VERIFIED BEFORE ANY PHYSICAL ACTUATION
// ---------------------------------------------------------------------------
// Two servos are used by the sorting mechanism.
// Exact models, power supply, angles, and mechanical linkage are NOT confirmed.
//
// SAFETY:
// - WEJ_ENABLE_ACTUATION must remain 0 until hardware is verified.
// - WEJ_DEBUG_NO_ACTUATION must remain 1 during bring-up.
// - No physical movement on UNKNOWN / low-confidence / sensor-fault decisions.
// ---------------------------------------------------------------------------

#define WEJ_SERVO_A_PIN -1  // confirm GPIO
#define WEJ_SERVO_B_PIN -1  // confirm GPIO

// PWM parameters (typical 50 Hz servo). Confirm for your servo model.
#define WEJ_SERVO_FREQ_HZ      50
#define WEJ_SERVO_MIN_PULSE_US 500
#define WEJ_SERVO_MAX_PULSE_US 2500

// Placeholder angles — DO NOT USE AS REAL SORTING ANGLES.
#define WEJ_SERVO_HOME_A 90
#define WEJ_SERVO_HOME_B 90

// Route angles are intentionally left as placeholders.
// Define per-bin positions only after the mechanical design is confirmed.
#define WEJ_SERVO_POS_UNKNOWN_A 90
#define WEJ_SERVO_POS_UNKNOWN_B 90

#endif  // WALL_E_JUNIOR_SERVO_CONFIG_H

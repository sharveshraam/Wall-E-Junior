#ifndef WALL_E_JUNIOR_GPIO_CONFIG_H
#define WALL_E_JUNIOR_GPIO_CONFIG_H

// Confirmed ESP32-S3 signal assignments from the hardware specification.
// Verify the exact carrier/module routing before wiring or enabling actuation.
#define WEJ_GPIO_SERVO_PAN       5
#define WEJ_GPIO_SERVO_TILT      6
#define WEJ_GPIO_RCWL_INPUT      7
#define WEJ_GPIO_OLED_SDA        8
#define WEJ_GPIO_OLED_SCL        9

// S3-side UART1 direction is from the S3 perspective:
// CAM TX -> S3 RX (GPIO17), and S3 TX (GPIO18) -> CAM RX.
#define WEJ_GPIO_CAMERA_UART_RX 17
#define WEJ_GPIO_CAMERA_UART_TX 18

#define WEJ_GPIO_PARTITION_1_TRIG 10
#define WEJ_GPIO_PARTITION_1_ECHO 11
#define WEJ_GPIO_PARTITION_2_TRIG 12
#define WEJ_GPIO_PARTITION_2_ECHO 13
#define WEJ_GPIO_PARTITION_3_TRIG 14
#define WEJ_GPIO_PARTITION_3_ECHO 15
#define WEJ_GPIO_PARTITION_4_TRIG 16
#define WEJ_GPIO_PARTITION_4_ECHO 21

// Preserve the existing S3-to-UNO movement REQUEST interface. GPIO40 drives
// only the UNO request input (the existing UNO adapter uses D7); UNO owns and
// drives all motor-controller signals. This is not a motor-driver GPIO.
#define WEJ_GPIO_ROVER_MOVE_REQUEST 40

#endif // WALL_E_JUNIOR_GPIO_CONFIG_H

# Arduino rover movement-request input (integration adapter)

Repository branch inspection found no Arduino `.ino` or rover movement-controller source on the active branch, `main`, `arena/47928a00-wall-e-junior`, or `arena/52f9a5a2-wall-e-junior`. The repository documents an L298N/four-BO-motor rover, but does not contain the controller state machine to call. This directory therefore supplies only the tested, nonblocking edge/re-arm logic and Arduino pin adapter; it deliberately contains no motor commands and cannot replace or start a missing movement state machine by itself.

## Wiring contract

- ESP32-S3 GPIO40 output → Arduino digital pin 7 input.
- Common ground between both controllers.
- Active HIGH request; LOW idle; S3 pulse is 250 ms.
- Arduino adapter calls `pinMode(7, INPUT)`; use an external pull-down if the receiver board can otherwise float at reset. Do not connect the signal before verifying both boards' logic-level compatibility.

## Hook into the existing rover sketch when its source is available

Create a global `WejMovementRequestReceiver`, call `wej_movement_request_receiver_begin(&receiver)` from `setup()`, and poll `wej_movement_request_receiver_poll_pin(&receiver, movement_cycle_running)` once per `loop()`. If and only if that call returns `true`, invoke the rover's existing nonblocking movement-state-machine start entry point. Pass the existing state machine's real busy/running flag. Do not add a delay or duplicate motor-control sequence. The input logic ignores a rising edge while movement is active and only re-arms once LOW is observed while the previous cycle is idle.

The function name and busy-state expression must be connected to the actual Arduino controller; they are not present in this repository, so no actual sketch integration or movement sequence is claimed.

## Host test

```sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  ARDUINO_ROVER/tests/test_movement_request_receiver.cpp \
  ARDUINO_ROVER/movement_request_receiver.cpp \
  -o /tmp/test_movement_request_receiver && /tmp/test_movement_request_receiver
```

This verifies the portable edge/latch logic, not Arduino core compilation, GPIO electrical behavior, or motor movement.

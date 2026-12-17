# Modular Motion Controller V1

Status: platform-independent controller core and host tests. No physical motor backend is commissioned or enabled.

## Separation of responsibilities

`RobotControlDispatcher` remains the protocol/application handoff. The new
`RobotMotionController` owns the motion state machine and consumes one bounded
command per service call. It does not include STM32 HAL headers and does not
access PWM, GPIO, timers, ADC or encoder registers.

`RobotMotionPlatformOps` is the hardware boundary. A robot-specific adapter
implements three bounded, non-blocking operations:

- `read_feedback()`: platform readiness, interlock state, fault flags, measured
  body velocity and a validated stopped indication;
- `apply_body_velocity()`: accept a body-velocity setpoint in mm/s and mrad/s;
- `request_stop()`: initiate the locally commissioned stop sequence.

The platform adapter owns chassis geometry and wheel kinematics as well as
actuator/feedback details. This keeps robot dimensions and motor electrical
behavior out of the reusable controller core.

Peripheral switching is also platform-specific. On the first vacuum-robot test
adapter, the two side-brush motors are one shared actuator on one MOSFET channel;
the reusable controller core does not know about brush counts, GPIOs or MOSFET
channels. The adapter exposes only the actual hardware capability. The spare
MOSFET channel remains unassigned.

## Planned platform adapters

### First test platform: differential-drive vacuum robot

- Brushed DC motor driver / H-bridge implementation belongs in the platform adapter.
- Optical incremental encoders are decoded and converted to wheel-speed feedback
  by the adapter. Quadrature mode, counts/revolution, edge multiplication,
  gearing and wheel dimensions are commissioning inputs, not assumed constants.
- The adapter converts body velocity to left/right wheel setpoints using the
  measured chassis geometry.

### Later platform: mower

- BLDC driver / ESC / commutation implementation belongs in a separate adapter.
- Hall acquisition, BLDC/ESC commutation and electrical/rotor feedback stay inside that adapter. The mower adapter is independent of the vacuum-robot brushed-motor/MOSFET/L298N implementation.
- The same controller API is reused only if the mower exposes the same body-motion
  semantics. Blade control is a separate safety-controlled actuator and is not
  part of this traction controller interface.

The controller does not assume that optical encoder counts and BLDC Hall edges
have the same meaning, resolution, update rate or physical reference.

## State machine

- SAFE_STANDBY: remote motion authority revoked; explicit local arming required.
- READY: armed, interlocks valid, no active motion command.
- MOVING: platform accepted a valid body-velocity target.
- STOPPING: platform stop sequence requested; waiting for measured stopped state.
- STOPPED: measured stop completed; explicit new motion command may be accepted
  while the controller remains armed.
- FAULT: latched local fault; arming is rejected.

Priority is local platform fault/interlock, then link watchdog and command lease,
then queued application command. STOP remains P0 in the dispatcher.

A HEARTBEAT refreshes only the link watchdog. It never extends command lease.
A SET_MOTION lease begins in the dispatcher at command acceptance. If it expires
before application or during movement, the controller requests a local stop.

## Configuration and commissioning

No production values are supplied by this module. The caller must provide
non-zero watchdog and stop timeouts, a maximum command lease and explicit
linear/angular velocity limits. These are placeholders for measured,
platform-specific commissioning values, not defaults.

The platform adapter must define and validate:
- motor driver enable polarity and stop/brake/coast behavior;
- feedback validity and stopped thresholds;
- encoder/Hall scaling and direction convention;
- wheel radius, track width and drivetrain ratio;
- current sensing, fault mapping and interlock semantics;
- bounded callback execution time.

The current firmware integration initializes the controller in
`robot_firmware_app.c`, binds it to the `RobotMotionBench` dispatcher and the
vacuum-platform `RobotMotionPlatformOps` callbacks, and calls
`RobotMotionController_Step()` from `RobotFirmwareApp_Service()`. This is a
fail-closed cooperative runtime binding, not active motion execution:
- the adapter is not initialized;
- the controller configuration is zero and dispatcher readiness remains false;
- no runtime caller of `RobotMotionController_Arm()` or PC13 debounce path exists;
- the fixed-phase scheduler primitive is not integrated into the service loop;
- L298N/PWM outputs are not attached or started.

Host tests of the portable controller do not commission feedback or stop behavior on the
physical chassis. Runtime readiness and output activation remain blocked until the adapter,
local ARM, interlocks, measured STOP state and scheduler overrun response are qualified.

## Host tests

Compile without HAL or target hardware:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_payload_v1.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_link_v1.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_dispatcher.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_controller.c \
  docs/STM32_INTEGRATIONS/test_robot_motion_controller.c \
  -o /tmp/test_robot_motion_controller
/tmp/test_robot_motion_controller
```

# STM32F405 L298N traction adapter

## Pin and timer mapping

| Function | STM32F405 |
|---|---|
| Left bridge IN1 / IN2 | PB12 / PB13 |
| Left bridge ENA PWM | PA8 / TIM1_CH1 |
| Right bridge IN3 / IN4 | PB14 / PB15 |
| Right bridge ENB PWM | PA7 / TIM3_CH2 |

This matches the current `STM32F405_USB_CDC.ioc` and generated GPIO labels.
The adapter uses the existing map; it does not change CubeMX pin assignments.

## Driver contract

`RobotL298nDrive_Init()` binds the two independent timer instances, writes all
four direction pins low and binds both PWM outputs at compare=0. It does not
start PWM. `RobotL298nDrive_StartZero()` is the explicit start operation.

`RobotL298nDrive_SetWheel()` accepts signed permille in [-1000, 1000].
Positive and negative polarity are configurable independently because motor
lead orientation is a mechanical wiring fact, not inferable from GPIO names.

A zero command selects coast. A nonzero sign change is completed in one call:

1. Set the selected EN PWM duty to zero (bridge disabled).
2. Change the corresponding IN pair to the requested polarity.
3. Restore the requested PWM duty before returning.

There is no encoder-stop wait, no persistent EN-low state, and no requirement
for the caller to submit the same command a second time. This is a brief
electrical commutation interval, not a claim that the wheel has physically
stopped. The chassis gearbox provides its own mechanical deceleration.

`RobotL298nDrive_Coast()` sets PWM to zero and both direction inputs low.
`RobotL298nDrive_Brake()` changes both direction inputs to HIGH without first
disabling EN, retaining the current PWM duty. This selects the L298N equal-input
brake state while EN is active. If the previous duty is already zero, the
function only selects the brake input state and cannot create braking torque
from a disabled bridge. Use this operation deliberately; it is not the normal
direction-reversal path.

## Boundaries and safety

- The driver is deliberately not instantiated by `robot_firmware_app.c`.
- It does not arm the motion controller or map IMU events to motor commands.
- The PWM primitive owns each complete timer instance. TIM1 and TIM3 are
  separate instances, satisfying that constraint.
- The software transition is ordered, but is not a hardware dead-time guarantee
  or a safety-rated motor disconnect.
- L298N current, thermal, supply and motor-stall limits are not measured here.
- Wheel encoders PA0/TIM5_CH1 and PA1/TIM5_CH2 are not used to block reversal.
  They remain available for wheel-speed feedback and distance control.

## Verification still required

Run the STM32F405 CubeIDE target build, then bench-test with wheels lifted.
Verify each motor's physical forward polarity with a low duty command, set the
per-wheel inversion flags accordingly, and check coast/brake behavior. No
hardware test or target build is claimed by this source change.

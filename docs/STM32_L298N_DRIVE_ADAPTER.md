# STM32F405 L298N traction adapter

## Pin and timer mapping

| Function | STM32F405 |
|---|---|
| Left bridge IN1 / IN2 | PB12 / PB13 |
| Left bridge ENA PWM | PA8 / TIM1_CH1 |
| Right bridge IN3 / IN4 | PB14 / PB15 |
| Right bridge ENB PWM | PA7 / TIM3_CH2 |

This matches the current `STM32F405_USB_CDC.ioc` and generated GPIO labels.

## Driver contract

`RobotL298nDrive_Init()` binds the two independent timer instances, writes all
four direction pins low and binds both PWM outputs at compare=0. It does not
start PWM. `RobotL298nDrive_StartZero()` is the explicit start operation.

`RobotL298nDrive_SetWheel()` accepts signed permille in [-1000, 1000].
Positive and negative polarity are configurable independently because motor
lead orientation is a mechanical wiring fact, not inferable from GPIO names.
The driver first writes zero duty, then changes the bridge inputs, then applies
the requested magnitude. A zero command selects coast (both inputs low).

`RobotL298nDrive_Brake()` remains a low-level electrical capability but is not used by the vacuum-platform adapter. The platform's normal stop/reversal policy is COAST: PWM zero and both bridge inputs low. `RobotL298nDrive_Stop()` coasts both wheels.

## Boundaries and safety

- The driver is deliberately not instantiated by `robot_firmware_app.c`.
- It does not arm the motion controller or map IMU events to motor commands.
- The PWM primitive owns each complete timer instance. TIM1 and TIM3 are
  separate instances, satisfying that constraint.
- The zero-duty direction transition is ordered in software, but it is not a
  hardware dead-time guarantee or a safety-rated motor disconnect.
- L298N current, thermal, supply and motor-stall limits are not measured here.
- Wheel encoders PA0/TIM5_CH1 and PA1/TIM5_CH2 are not integrated in this
  change. Their current single-channel capture configuration measures pulse
  timing, not quadrature direction.

## Verification still required

Run the STM32F405 CubeIDE target build, then bench-test with wheels lifted.
Verify each motor's physical forward polarity with a low duty command, set the
per-wheel inversion flags accordingly, and check coast/brake behavior. No
hardware test or target build is claimed by this source change.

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
`RobotL298nDrive` now retains one prepared-direction token per wheel. A nonzero
`SetWheel()` requires a matching token and does not write bridge direction GPIOs.
A zero command, COAST, BRAKE or STOP clears the token. A direct polarity change while
energized first commands PWM zero and returns `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`;
the caller must then complete its coast/quiet/deadtime/prepare sequence. Repeated
`PrepareDirection()` with the same direction is safe while duty is zero, but the adapter
avoids repeating it during same-direction duty updates.

The adapter records the direction epoch only after successful preparation. The traction
service then requires another atomic encoder pair snapshot before beginning startup
acquisition and applying nonzero startup duty. Thus the pulse-count baseline cannot predate
the bridge-direction epoch.

`RobotL298nDrive_Brake()` remains a low-level electrical capability but is not used by the vacuum-platform adapter. The platform's normal stop/reversal policy is COAST: PWM zero and both bridge inputs low. `RobotL298nDrive_Stop()` coasts both wheels.

## Boundaries and safety

- The driver is deliberately not instantiated by `robot_firmware_app.c`.
- It does not arm the motion controller or map IMU events to motor commands.
- The PWM primitive owns each complete timer instance. TIM1 and TIM3 are
  separate instances, satisfying that constraint.
- The zero-duty direction transition is ordered in software, but it is not a
  hardware dead-time guarantee or a safety-rated motor disconnect.
- L298N current, thermal, supply and motor-stall limits are not measured here.
- Wheel encoders PA0/TIM5_CH1 and PA1/TIM5_CH2 are consumed by the adapter through
  the atomic pair snapshot and per-wheel pulse-period estimator. Each is a single-channel
  capture: it measures pulse timing, not quadrature direction. Direction remains inferred
  from the qualified H-bridge command epoch.

## Verification still required

Run the STM32F405 CubeIDE target build, then bench-test with wheels lifted.
Verify each motor's physical forward polarity with a low duty command, set the
per-wheel inversion flags accordingly, and check coast/brake behavior. No
hardware test or target build is claimed by this source change.


## Direction-preparation implementation update (2026-12-15)

The prepared-direction contract above is implemented in the current driver. The
implementation is exercised by `docs/STM32_INTEGRATIONS/test_robot_l298n_drive.c`,
which compiles the real `robot_l298n_drive.c` against a host GPIO/PWM shim. The
test source and CI step are committed; a source file alone is not evidence that the
latest workflow run passed. The adapter's own mock test now also models the prepared
direction token rather than accepting arbitrary signed duty.

This driver token is a software ordering interlock, not hardware deadtime, motor
current protection, a physical zero-speed detector or a safety-rated disconnect.
Physical polarity, coast/brake behavior, current and thermal limits still require
bench validation on the actual hardware.


## Coast quiet qualification

The stop qualifier requires both (1) elapsed time since the confirmed COAST transition and
(2) elapsed time since the last observed encoder pulse to reach the configured required
interval. That interval is the maximum of the caller-configured `min_coast_quiet_us` floor
and the geometry/speed-derived pulse interval:

`ceil(wheel_circumference_um * 1000 / (counts_per_revolution * max_qualified_speed_mm_s))`.

This floor is enforced by `RobotWheelStopQualifier`; it is not merely validated metadata.
A pulse observed during the quiet window restarts the pulse-age requirement. This remains
a software motion qualifier, not a sensor-backed proof of absolute physical zero speed.

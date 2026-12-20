# STM32 actuator-control implementation notes

Status: **historical implementation snapshot**. The PWM primitive remains isolated and is not connected to actuators or the application control loop. For current GPIO ownership and accepted hardware decisions, use `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md` and `docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md`.

Target: STM32F405RGT6, CubeMX project `integrations/STM32_firmware/STM32F405_USB_CDC`.
Working branch: `feature/stm32-test-platform-adapter-v1`.

This document is a historical pre-adapter/pre-controller-binding snapshot. Its statements in §§2–3 and §6 that the firmware does not instantiate or call RobotMotionController are SUPERSEDED by the current runtime binding recorded in `docs/PROJECT_STATE_AND_HANDOFF.md`. Retain this file for implementation history only. A successful build or USB/IMU bench log does not commission motor outputs.

## 1. Rollback point and verified firmware baseline

Before adding the first actuator-control code, the branch was checkpointed:

- commit: `ba1498b594ba19b53ca7b509f5b659453673d97e`
- message: `checkpoint: verified STM32F405 firmware before peripheral control`

This commit contains the exact branch tree before the PWM primitive was added.

The baseline firmware has been built and flashed to the physical STM32F405. The captured test session demonstrated the USB CDC/CZAR/IMU processing path. It did not test motor actuation, encoder scaling, current protection, speed regulation or physical stopping.

## 2. Current execution path: IMU detection is not actuator control

The current application service path is:

`USB CDC RX -> CDC ring -> CZAR parser -> RobotMotionBench_Accept()`

The accepted request is processed in main context by `RobotMotionBench_ProcessWithTrace()`, and a response is sent through the CZAR/CDC TX state machine.

For an IMU batch, the code path is:

1. `RobotMotion_DecodeImuBatch()` decodes the timestamped Android sensor records.
2. `RobotMotionDetectorV2_ProcessBatchWithTrace()` runs the adaptive detector.
3. `RobotMotionWindowClassifier_Analyze()` compares threshold-normalized XYZ window energy and selects the dominant candidate axis.
4. `RobotMotionBench` encodes `MOTION_RESULT_V2`, schedules the diagnostic LED pattern and publishes trace/diagnostic events.

The V2 event types currently defined are NONE, IMPACT, AXIS_DEVIATION and TILT. The signed `axis_id` identifies one of six axial directions (+X, +Y, +Z, -X, -Y, -Z). This is not an eight-sector XY direction classifier.

The detector result is currently diagnostic output. There is no event-to-actuator action table in the running firmware, and the IMU path does not call `RobotMotionController`, set a motor target or write a PWM/GPIO output. An IMU event must remain a candidate until it is correlated with the local motion state and independent feedback; a single acceleration peak is not a confirmed collision.

For HEARTBEAT and MOTION_COMMAND payloads, `RobotMotionBench` calls `RobotControlDispatcher_Process()`. The dispatcher implements session handling, heartbeat freshness, command ID replay protection, a P0 STOP slot and a SET_MOTION lease. Its `motion_controller_ready` gate is initialized false. In the current firmware application no `RobotMotionController_Init()`, `Arm()` or `Step()` call connects it to hardware, so incoming motion commands remain rejected rather than being sent to outputs.

## 3. Existing reusable motion-control core

`robot_motion_controller.c/.h` already defines a HAL-independent state machine:

- SAFE_STANDBY
- READY
- MOVING
- STOPPING
- STOPPED
- FAULT

It requires explicit local arming, valid platform feedback, ready/interlock status, bounded velocity requests, a separate link watchdog and command lease. It delegates hardware work through `RobotMotionPlatformOps`:

- `read_feedback()`
- `apply_body_velocity()`
- `request_stop()`

The controller has host-side tests using a fake platform. It is not yet instantiated by `robot_firmware_app.c`, and no physical platform adapter currently supplies these callbacks.

The agreed boundary remains:

`RobotControlDispatcher -> RobotMotionController -> RobotMotionPlatformOps -> platform adapter`

The reusable controller must not contain GPIO numbers, timer channels, HAL handles, L298N details, MOSFET polarity or chassis dimensions.

## 4. Current CubeMX peripheral allocation

The following is the current generated project state, not a commissioned wiring contract.

| MCU pin | CubeMX function | Current configuration |
|---|---|---|
| PA11 / PA12 | USB OTG FS DM / DP | USB device CDC |
| PB10 / PB11 | I2C2 SCL / SDA | I2C2, 100 kHz |
| PB12..PB15 | TRACTION_IN1..IN4 | GPIO push-pull outputs, initialized LOW |
| PC0 | SIDE_BRUSHES_EN | GPIO push-pull output, initialized LOW; one shared side-brush output only |
| PC1 | ESTOP_RELAY_EN | GPIO push-pull output, initialized LOW; direct 3.3 V command to Songle relay-module S input |
| PC2 | MAIN_BRUSH_EN | GPIO push-pull output, initialized LOW |
| PA8 | TIM1_CH1 | PWM, PSC=167, ARR=999, initial compare=0 |
| PA7 | TIM3_CH2 | PWM, PSC=83, ARR=999, initial compare=0 |
| PC6 | TIM8_CH1 | PWM, PSC=167, ARR=999, initial compare=0 |
| PA0 / PA1 | TIM5_CH1 / TIM5_CH2 | Input capture, falling edge, PSC=83; one pulse channel per wheel, not quadrature |
| TIM2 | Internal 32-bit counter | 1 MHz application timebase |

At the configured timer clocks, the three PWM channels nominally produce 1 kHz. This is derived from CubeMX prescaler/period values, not a measured pin waveform.

Historical pin proposals that assigned PA9/TIM1_CH2, PA6/TIM3_CH1, PB6/TIM4_CH1 or PC1 to other roles are superseded. The current CubeMX allocation is recorded in `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md`; use that file and the current hardware contract for pin ownership.

The logical traction/peripheral pin assignment is accepted in the current hardware contract. Physical connector continuity, active polarity, electrical schematic, supply isolation and load limits remain commissioning items. Do not infer the disable polarity of the L298N or opto-MOSFET board from the fact that MCU GPIO outputs initialize LOW.

TIM5 is currently input-capture configured, but the optical sensor contract is single-channel per wheel. Do not switch it into quadrature mode or claim independently measured wheel direction. A timer configuration alone is not evidence that capture counts/speed are being consumed by a completed encoder driver.

## 5. Stage 1: generic PWM output primitive

New files:

- `Core/Inc/robot_pwm_duty.h`
- `Core/Src/robot_pwm_duty.c`
- `Core/Inc/robot_stm32_pwm_output.h`
- `Core/Src/robot_stm32_pwm_output.c`

The module is deliberately not referenced from `robot_firmware_app.c` and creates no active output during initialization.

### Duty conversion

`RobotPwmDuty_ComputeCompare()` converts a duty request in permille (0..1000) to a timer compare value. It uses 64-bit intermediate arithmetic and rounding. The accepted ARR range is limited so `ARR + 1` fits a 16-bit compare register.

For the current ARR=999 PWM setup:

| Requested duty | CCR compare |
|---:|---:|
| 0‰ | 0 |
| 250‰ | 250 |
| 500‰ | 500 |
| 999‰ | 999 |
| 1000‰ | 1000 |

The 1000‰ value uses `CCR = ARR + 1`, which is the full-active compare value for the current CubeMX PWM mode 1 / active-high configuration. It does not set the PWM frequency.

### HAL output binding

`RobotStm32PwmOutput_Init()` binds an existing CubeMX-configured timer channel, records ARR and writes compare=0. It does **not** call `HAL_TIM_PWM_Start()`.

`RobotStm32PwmOutput_StartZero()` is the explicit start operation and starts at zero compare.

`RobotStm32PwmOutput_SetDutyPermille()` requires a started output, validates the requested range and rejects a timer whose ARR changed after binding.

`RobotStm32PwmOutput_Stop()` sets compare=0 before asking HAL to stop the channel.

The adapter must have exclusive ownership of the complete timer instance. Do not instantiate independent output objects on multiple channels of one timer unless timer start/stop ownership is redesigned and tested; HAL PWM stop/start can affect shared timer counter/output state.

The driver assumes the timer channel has already been configured by CubeMX for the intended PWM mode and polarity. It does not configure GPIO alternate functions, PWM frequency, motor direction, brake/coast behavior, external enable polarity or electrical interlocks.

**Stop() is a software PWM stop, not physical power isolation and not a validated emergency stop.**

### Test coverage

The host duty-conversion test is `docs/STM32_INTEGRATIONS/test_robot_pwm_duty.c`.

It covers zero/full duty, intermediate values, rounding endpoints, invalid duty, unsupported ARR and null output pointer. It was compiled with GCC C99 and strict warnings. The HAL output wrapper was additionally exercised locally against a mock HAL register/API stub; that mock is not a substitute for the STM32CubeIDE target build.

The new files have not yet been built in the user's CubeIDE workspace or tested on the physical board. Run a fresh target build before flashing or wiring any actuator.

## 6. Next implementation slices

1. Confirm the connector-level wiring, signal polarity, MOSFET module topology, L298N inputs and which of the currently allocated timer channels are physically connected. Keep USB, I2C2 and TIM2 reserved.
2. Add a low-level L298N traction driver with explicit left/right direction states and a controlled reversal sequence. Do not map channels until the physical wiring is confirmed.
3. Implement the three logical peripheral outputs: main brush, shared side-brush pair, and vacuum. Both side-brush motors are wired in parallel to one MOSFET channel and controlled by the single PC0 SIDE_BRUSHES_EN output. The pair has one command ID, one requested/applied state and one shared feedback state.
4. Implement single-channel encoder pulse acquisition and speed estimation; report direction as inferred from the commanded H-bridge state, not as measured quadrature direction.
5. Add INA226 acquisition and validity/age handling; its I2C measurement path is supervisory, not a fast short-circuit trip.
6. Implement a concrete vacuum-platform adapter for `RobotMotionPlatformOps` and a coherent feedback snapshot.
7. Instantiate and test `RobotMotionController` in the firmware service/control schedule. Keep explicit local arming, watchdog, command lease, STOP priority, interlocks and fault latching.
8. The PERIPHERAL_COMMAND (0x12) / PERIPHERAL_STATUS (0x13) application messages and generic manager are already defined and routed in the bench path. Implement and commission the physical CH1/CH2/CH3 backend before accepting real brush/vacuum actuation; the default backend must continue reporting unavailable until then.
9. Add event/action arbitration only after local motion/current/encoder context exists. IMU and vision are observations/candidates; the STM32 owns the final action and execution.
10. Commission with motor power disconnected first, then supported chassis / one actuator at a time, and with an independent physical power cutoff reachable.

CubeMX-owned source files and the `.ioc` were not changed by this stage.

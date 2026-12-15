# STM32F405 firmware baseline and GPIO map

Status: **first on-target firmware baseline verified** (2026-12-14).
Target: WeAct STM32F4 64-pin core board, STM32F405RGT6, LQFP64.
Branch: `feature/stm32-test-platform-adapter-v1`.

This document records the current repository/CubeMX configuration and the first successful physical test. It is not an approval to energize actuators. Pin allocation in the generated project is distinguished from the final commissioned electrical mapping.

## 1. Verified milestone

The firmware was built and programmed onto the physical STM32F405. The board boots and the Android/USB test path is operational.

Build result:
- Target: `STM32F405_USB_CDC.elf`
- Errors: 0
- Warnings: 0
- `.text`: 83,088 B
- `.data`: 336 B
- `.bss`: 37,824 B
- Total reported by `arm-none-eabi-size`: 121,248 B

The first on-device log is `motion_link_stm32_firmware_test.csv` (48,385 rows):
- 7,921 IMU records logged.
- 1,061 MOTION_RESULT_V2 records decoded.
- 1,061 batch diagnostics.
- 1,125 CZAR responses reported with status 0.
- 1,127 matched RX/response transactions in the final cumulative counters.
- 0 queue drops in the batch diagnostics.
- 0 rejected records in the batch diagnostics.
- STM32 processing time: median 360 us, p95 396 us, observed range 23..425 us.
- Host-observed request/response RTT: median approximately 4.531 ms, p95 approximately 5.366 ms, observed range approximately 1.447..8.417 ms.
- 64 MOTION_STATUS records were also present.

These values describe this captured session only. They are not guaranteed timing limits or a long-duration reliability claim. The log includes event_type values 0, 2 and 3; this document does not assign semantic names to those numeric values.

The successful test validates the current USB/CZAR/IMU processing path. It does **not** validate motor actuation, encoder scaling, closed-loop speed control, physical stopping distance, current protection or emergency isolation.

## 2. Current firmware structure

CubeMX-owned startup remains in `Core/Src/main.c`. Application behavior is in `Core/Src/robot_firmware_app.c/.h`, so regeneration does not require placing the application implementation back into `main.c`.

Lifecycle:
- `RobotFirmwareApp_PreInit()`: initializes the CZAR parser and `RobotMotionBench`.
- `RobotFirmwareApp_Init()`: starts TIM2, initializes the motion LED, diagnostic/LCD observer and asynchronous I2C transport.
- `RobotFirmwareApp_Service()`: non-blocking service loop for LED timing, CZAR TX state machine, CDC RX overflow/discontinuity handling, byte-stream parsing, motion-bench processing and LCD diagnostics.

Current data path:
`Android USB Host -> USB FS CDC -> CDC RX ring -> CZAR parser -> RobotMotionBench / application dispatcher -> response encoder -> CDC IN`.

The CDC interface retains the RX FIFO and statistics API:
- `CDC_Read()`
- `CDC_ReadByte()`
- `CDC_TxReady()`
- `CDC_TakeRxOverflow()`
- `CDC_GetRxStats()`

The RX FIFO capacity is 4096 bytes. An overflow is treated as a stream discontinuity and causes the parser's partial candidate to be discarded. The application TX state machine allows one response transfer in flight, tracks completion/ACK and has bounded retry behavior.

The application module also contains the existing CZAR/MotionBench diagnostic trace rings and LCD observer integration. LCD is an observer; it is not part of the motion-control authority.

## 3. GPIO and peripheral allocation currently present in CubeMX

The following table is a transcription of the current `.ioc`, generated GPIO/timer initialization and pin macros. "Allocated" means configured in the project, not necessarily wired, tested under load or commissioned.

| MCU pin | Current project signal / label | Peripheral mode | Current function / limitation |
|---|---|---|---|
| PA11 | USB_OTG_FS_DM | USB FS device | USB D- |
| PA12 | USB_OTG_FS_DP | USB FS device | USB D+ |
| PB10 | I2C2_SCL | AF open-drain | I2C2 clock, configured 100 kHz |
| PB11 | I2C2_SDA | AF open-drain | I2C2 data, configured 100 kHz; LCD2004 shares this bus |
| PB12 | TRACTION_IN1 | GPIO output PP | Traction driver input 1 |
| PB13 | TRACTION_IN2 | GPIO output PP | Traction driver input 2 |
| PB14 | TRACTION_IN3 | GPIO output PP | Traction driver input 3 |
| PB15 | TRACTION_IN4 | GPIO output PP | Traction driver input 4 |
| PC0 | SIDE_BRUSHES_EN | GPIO output PP | Shared side-brush enable label; no independent left/right output in current GPIO map |
| PC2 | MAIN_BRUSH_EN | GPIO output PP | Main-brush enable label |
| PA8 | TIM1_CH1 | AF PWM | PWM channel configured, initial compare 0 |
| PA7 | TIM3_CH2 | AF PWM | PWM channel configured, initial compare 0 |
| PC6 | TIM8_CH1 | AF PWM | PWM channel configured, initial compare 0 |
| PA0 | TIM5_CH1 | AF input capture | Falling-edge input capture |
| PA1 | TIM5_CH2 | AF input capture | Falling-edge input capture |
| PB2 | MOTION_LED | GPIO output | Motion LED; active HIGH |
| PH0 / PH1 | HSE oscillator | RCC | External high-speed oscillator |
| PC14 / PC15 | LSE oscillator | RCC | External low-speed oscillator pins |

GPIO outputs are initialized low in `MX_GPIO_Init()`. This is a reset/default level, not proof of the external driver's disabled polarity. Verify the actual driver board input truth table and wiring before connecting motor power.

### Timer configuration currently generated

| Timer | Configuration | Current purpose / note |
|---|---|---|
| TIM1 | PWM CH1, PSC=167, ARR=999 | PA8 output; compare starts at 0 |
| TIM3 | PWM CH2, PSC=83, ARR=999 | PA7 output; compare starts at 0 |
| TIM8 | PWM CH1, PSC=167, ARR=999 | PC6 output; compare starts at 0 |
| TIM5 | Input capture CH1 + CH2, PSC=83, 32-bit ARR, falling edge | PA0 and PA1; not configured as quadrature encoder |
| TIM2 | Internal 32-bit base counter, PSC=83, ARR=0xFFFFFFFF | Free-running timebase; application starts it and uses CNT as microsecond clock |

At the configured 84/168 MHz timer clocks, the three PWM configurations nominally produce 1 kHz PWM. Confirm the actual timer clock tree and pin waveform on the assembled board before treating this as a measured frequency.

TIM5 captures one edge polarity on each channel. The optical wheel sensors identified for the test chassis are single-channel sensors, not quadrature encoders. Direction therefore cannot be measured from these signals alone. Do not configure quadrature mode or report inferred direction as independently measured direction.

## 4. GPIO mapping status: configured is not commissioned

The current CubeMX allocation must not be confused with the earlier proposed hardware map in `NOTATKA_STM32_HARDWARE.md`.

The earlier note proposed, among other items:
- PC0 and PC1 as separate side-brush outputs;
- PC2 as main-brush output;
- PC6/TIM8_CH1 as vacuum PWM;
- PA8/TIM1_CH1 and PA9/TIM1_CH2 as L298N enables;
- PB12..PB15 as L298N direction inputs;
- PA6/TIM3_CH1 and PB6/TIM4_CH1 as wheel encoder inputs.

That proposal is **not the current .ioc mapping**:
- PC1, PA9, PA6, PB6 and TIM4 are not allocated as those functions in the current project.
- Current PWM outputs are PA8/TIM1_CH1, PA7/TIM3_CH2 and PC6/TIM8_CH1.
- Current input captures are PA0/TIM5_CH1 and PA1/TIM5_CH2.
- The current GPIO map exposes one shared `SIDE_BRUSHES_EN` output, not separate left/right outputs.

The hardware contract `ROBOT_TEST_PLATFORM_HARDWARE.md` intentionally states that the final traction/peripheral pin assignment is not frozen. Therefore this document records current firmware facts, but does not silently promote the old proposal or current timer allocations into a final wiring contract.

Before motor power is connected, reconcile the MCU pins with the actual L298N and MOSFET module wiring, connector pinout, active polarity, logic voltage, supply domains and physical emergency isolation. Update the hardware contract and schematic only after that verification.

## 5. Application/control functions already present

The current repository contains the protocol/dispatcher groundwork:
- CZAR V1 transport framing and parser.
- ROBOT MOTION payload V1 for IMU batch and motion result.
- ROBOT CONTROL LINK V1 message codecs for HEARTBEAT, MOTION_COMMAND and MOTION_STATUS.
- Dispatcher command slots with STOP priority over SET_MOTION.
- Session-scoped command ID freshness/replay handling.
- Separate link-heartbeat watchdog and SET_MOTION command lease.
- Dispatcher API for the future motion controller to consume the next command.

Important boundary: `RobotControlDispatcher` does not access USB, GPIO, PWM, ADC, encoder timers or HAL. Its header explicitly states that execution is disabled until a real Motion Controller marks itself ready. The current successful firmware test does not mean the dispatcher is already connected to motor outputs.

## 6. Agreed responsibility split

### Android / Exynos
- Camera, IMU and higher-level perception.
- Human test console and manual requests.
- Sending bounded body-velocity requests and peripheral requests.
- Displaying STM32 acknowledgements, state and telemetry.
- Logging/export of test sessions.

Android must not generate PWM, directly drive H-bridge/MOSFET pins, perform final direction reversal sequencing, determine physical stopped state or own emergency-stop execution.

### STM32F405
- Validate command/session/freshness/lease and operating state.
- Own the motion state machine and platform adapter.
- Generate PWM and direction signals locally.
- Acquire encoder pulses and current measurements.
- Determine physical stopped state from valid feedback.
- Enforce interlocks, local watchdogs, fault latching and stop behavior.
- Execute later event classification/recovery locally.

Loss of Android, USB, camera or YOLO must never prevent the STM32 from entering its safe stop behavior. A USB ACK or command ACCEPTED response is not proof of physical movement or physical stop.

## 7. Physical test-platform assumptions

The first physical target is the differential-drive vacuum-robot chassis, not the later mower:
- 2 x RS365S brushed DC gearmotors;
- L298N dual H-bridge for traction;
- one optical pulse channel per wheel, 15 slots per motor revolution;
- 48:1 gear ratio;
- wheel diameter 61 mm;
- nominal 720 selected-edge counts per wheel revolution, approximately 3.757 counts/mm before calibration;
- four MOSFET channels reserved for main brush, left side brush, right side brush and vacuum;
- up to two INA226 current monitors, with the documented allocation to main brush and optional vacuum.

These are hardware-contract facts/estimates, not proof that the present pin assignments or adapter are commissioned. The mower BLDC/ESC and blade actuator are a separate future adapter and must not be mixed into this vacuum-platform mapping.

## 8. Next implementation sequence

1. **Freeze the hardware adapter pin map** against the real wiring and schematic. Resolve the differences listed in section 4. Do not change reserved USB, I2C2 or TIM2 assignments.
2. Implement the reusable `RobotMotionController` state machine without GPIO numbers, timer channels, HAL handles or chassis dimensions.
3. Implement `RobotMotionPlatformOps` as the narrow hardware-independent interface between controller and platform adapter.
4. Implement the vacuum-platform adapter and low-level drivers separately: traction/L298N, peripheral MOSFET outputs, encoder pulse acquisition and INA226 measurement.
5. Connect dispatcher command consumption to the controller. STOP must have priority; validate heartbeat, command lease, feedback validity, interlocks and local faults before applying a target.
6. Implement controlled direction changes and wheel-speed regulation locally on STM32. Do not translate Android directional buttons directly into raw PWM.
7. Add coherent feedback snapshots: readiness, interlocks, faults, requested/measured velocity, encoder validity/age, current validity and physically validated stopped state.
8. Test in stages with motor power disconnected first, then chassis lifted and one motor at a time, then low-speed constrained tests. Keep a physical power cutoff reachable.
9. Document measured values and commissioning results separately from nominal assumptions.

## 9. CubeMX regeneration rule

Keep application logic in independent `.c/.h` modules. `main.c` should remain a small CubeMX lifecycle shell with calls to:
- `RobotFirmwareApp_PreInit()`
- `RobotFirmwareApp_Init()`
- `RobotFirmwareApp_Service()`

Do not move application logic into CubeMX-owned generated regions outside USER CODE markers. After any CubeMX regeneration, inspect the lifecycle braces/markers and rebuild before flashing.


## 10. Current selected test-platform map update (2026-12-15)

The current selected allocation is maintained in `docs/architecture/NOTATKA_STM32_HARDWARE.md` and `docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md`. This update supersedes earlier proposal text in this baseline that assigns PC1 to a separate side-brush output or PA9/TIM1_CH2 as a traction PWM output.

| Pin | Current selected function |
|---|---|
| PA0/TIM5_CH1 | Left wheel optical encoder |
| PA1/TIM5_CH2 | Right wheel optical encoder |
| PA8/TIM1_CH1 | L298N ENA PWM |
| PA7/TIM3_CH2 | L298N ENB PWM |
| PB12–PB15 | L298N IN1–IN4 |
| PC0 | MOSFET CH2, shared side-brush pair |
| PC1 | ESTOP_RELAY_EN, default LOW |
| PC2 | MOSFET CH1, main brush |
| PC6/TIM8_CH1 | MOSFET CH3, vacuum PWM |
| PB10/PB11 | I2C2 |
| PA11/PA12 | USB FS CDC |
| TIM2 | 1 MHz 32-bit monotonic clock |

INA226 #1 is assigned to the main-brush current path; INA226 #2 remains unassigned as a measurement channel. The hardware contract records strap variants A1=GND/A0=VS -> 7-bit 0x41 and A1=VS/A0=GND -> 7-bit 0x44. Planned device assignment is #1=0x41 and #2=0x44, conditional on physical strap verification and I2C scan.

The firmware now includes PC1 GPIO initialization and a dedicated relay-permit module. It initializes LOW and requires both local ARM and safety-interlock booleans before requesting HIGH. The active firmware still has no local ARM source, complete platform adapter, relay-contact feedback or runtime permit request, so the relay remains de-energized. The physical E-STOP contact must interrupt relay coil power independently of firmware.

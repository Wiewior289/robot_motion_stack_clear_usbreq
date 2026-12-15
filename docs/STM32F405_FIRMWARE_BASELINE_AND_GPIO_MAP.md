# STM32F405 firmware baseline and GPIO map

Status: **first on-target firmware baseline verified** (2026-12-14).
Target: WeAct STM32F4 64-pin core board, STM32F405RGT6, LQFP64.
Baseline branch: `feature/stm32-test-platform-adapter-v1`. Current contract updates are maintained on `work/repository-contract-audit-2026-12-15`.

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
| PC1 | ESTOP_RELAY_EN | GPIO output PP | 3.3 V command to external transistor stage in USB-side +5 V relay-control path; default LOW |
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
- The current GPIO map exposes one shared `SIDE_BRUSHES_EN` output, not separate left/right outputs. PC1 is allocated to `ESTOP_RELAY_EN`, not a side-brush output.

The hardware contract `ROBOT_TEST_PLATFORM_HARDWARE.md` now accepts the selected traction/peripheral GPIO assignment as the production logical map. This does not claim physical commissioning: connector-level continuity, external driver polarity, supply domains, waveforms and load limits still require bench verification. The old proposal assignments remain superseded.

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
- four MOSFET channels allocated to main brush (CH1), shared side-brush pair (CH2), vacuum (CH3) and E-STOP relay-coil switch (CH4);
- INA226 `0x41` assigned to main-brush current and INA226 `0x44` assigned to vacuum-motor current.

These are hardware-contract facts/estimates, not proof that the present pin assignments or adapter are commissioned. The mower BLDC/ESC and blade actuator are a separate future adapter and must not be mixed into this vacuum-platform mapping.

## 8. Next implementation sequence

1. **Verify the accepted hardware adapter pin map** against the real wiring and schematic. Resolve connector-level differences and electrical polarity. Do not change reserved USB, I2C2 or TIM2 assignments.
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

INA226 `0x41` (A1=GND, A0=VS) is assigned to main-brush current; INA226 `0x44` (A1=VS, A0=GND) is assigned to vacuum-motor current. Verify physical straps and I2C scan before committing firmware address constants.

The firmware includes PC1 GPIO initialization and a dedicated relay-permit module. It initializes LOW and requires both local ARM and safety-interlock booleans before requesting HIGH. The active firmware still has no local ARM source, complete platform adapter, external transistor-stage integration or runtime permit request, so the relay remains de-energized. The physical NC E-STOP contact must interrupt relay energization independently of firmware. Current block-level path: PC1 (3.3 V) -> external transistor stage -> USB-side +5 V relay-control feed -> Songle relay module onboard driver. MOSFET-module CH4 is not used. The relay NO power contact is in series with the battery feed to MAINBOARD. STM32 remains USB-powered while MAINBOARD battery power is disconnected.


## 11. Accepted production allocation update (2026-12-15)

| Resource | Accepted function |
|---|---|
| PC0 -> MOSFET CH2 | Both side-brush motors in parallel, one logical actuator |
| PC1 `ESTOP_RELAY_EN` -> external transistor stage | USB-side +5 V relay-control switch command |
| PC2 -> MOSFET CH1 | Main brush |
| PC6 / TIM8_CH1 -> MOSFET CH3 | Vacuum PWM |
| INA226 `0x41` | Main-brush current |
| INA226 `0x44` | Vacuum-motor current |

Traction mapping remains PA8/TIM1_CH1 = L298N ENA, PA7/TIM3_CH2 = L298N ENB, PB12-PB15 = L298N IN1-IN4. Encoder mapping remains PA0/TIM5_CH1 = left and PA1/TIM5_CH2 = right. I2C2 remains PB10/PB11, USB FS remains PA11/PA12, and TIM2 remains the 1 MHz 32-bit monotonic timebase.

E-STOP path: PC1 -> external transistor stage -> USB-side +5 V relay-control feed -> relay module; relay NO contact in series with battery feed to MAINBOARD; STM32 remains USB-powered. A physical NC E-STOP contact interrupts relay energization independently of firmware. No automatic re-arm. INA226 post-relay VBUS is bus-voltage feedback, not mechanical contact feedback.

SUPERSEDED inventory note: the earlier unidentified Omron relay assumption is replaced by the photographed Songle SRD-05VDC-SL-C relay module. See the current relay-control topology below; do not use the historical bare-coil path as wiring guidance.

This accepted map is a production logical allocation decision, not a claim that assembled wiring, relay DC interruption, contact feedback or motor outputs have been physically commissioned.
## 12. Relay module and post-relay voltage feedback update (2026-12-15)

The earlier description of an unidentified Omron relay and the bare-coil path PC1 -> MOSFET CH4 -> coil is superseded as the current hardware inventory. The photographed candidate is a complete single-channel relay-driver module fitted with a Songle SRD-05VDC-SL-C relay. Visible markings include 10 A at 30 VDC and 10 A at 28 VDC. The module has a 3-pin control header and onboard driver circuitry. Its control pin order, trigger polarity, supply requirements, contact terminal order and actual topology have not been verified. Do not wire it by assuming the old bare-coil topology or a generic board pinout.

The intended INA226 measurement topology is both VBUS inputs connected to the common MAINBOARD bus downstream of the relay NO contact, while both INA226 VCC/I2C logic supplies remain on the always-on STM32/USB-side rail. This is post-relay bus-voltage feedback, not mechanical relay-contact feedback. VBUS wiring, common-node continuity, VCC independence, capacitor discharge and backfeed paths remain to be verified. No bus thresholds or fault delays are defined.

These are documentation-level hardware observations and design intent only. No relay module, INA226 VBUS, E-STOP chain or battery-isolation test is claimed. The printed DC relay ratings do not by themselves establish suitability for the actual inductive battery load; verify load category, inrush/stall current, suppression and module thermal limits.
## 13. Corrected E-STOP GPIO/control mapping (2026-12-15)

PC1 remains ESTOP_RELAY_EN, but it no longer controls MOSFET-module CH4. The actuator MOSFET board is powered directly from the 4S1P pack; CH4 cannot be used as an independent relay-control supply and is removed from the E-STOP path. PC1's 3.3 V output controls a dedicated external transistor stage, which switches the +5 V relay-control feed from the STM32 USB-side supply to the Songle relay module/control circuit. The relay module's onboard driver operates its coil. A physical NC E-STOP contact interrupts relay energization independently of MCU firmware. The relay NO contact disconnects the battery feed to MAINBOARD while STM32 remains USB-powered.

The exact transistor part/pinout, switched node (module VCC feed versus another explicitly identified control node), biasing/default-off circuit, relay-module input behavior and NC-contact wiring remain schematic/bench verification items. Do not infer transistor polarity or module pin order. No firmware GPIO name change is required by this block-level correction; the relay-permit module still defaults PC1 LOW. CH4 is not allocated as E-STOP control.

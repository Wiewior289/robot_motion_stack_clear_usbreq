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
| PC1 | ESTOP_RELAY_EN | GPIO output PP | 3.3 V direct logic command to relay-module S input; default LOW |
| PC2 | MAIN_BRUSH_EN | GPIO output PP | Main-brush enable label |
| PC13 | LOCAL_ARM_BTN | GPIO input, pull-down | Onboard WeAct USER KEY; active HIGH when pressed through 330 Ω series resistor to 3.3 V; released LOW via MCU internal pull-down |
| PA8 | TIM1_CH1 | AF PWM | PWM channel configured, initial compare 0 |
| PA7 | TIM3_CH2 | AF PWM | PWM channel configured, initial compare 0 |
| PC6 | TIM8_CH1 | AF PWM | PWM channel configured, initial compare 0 |
| PA0 | TIM5_CH1 | AF input capture | Falling-edge input capture |
| PA1 | TIM5_CH2 | AF input capture | Falling-edge input capture |
| PB2 | MOTION_LED | GPIO output | Motion LED; active HIGH |
| PH0 / PH1 | HSE oscillator | RCC | External high-speed oscillator |
| PC14 / PC15 | LSE oscillator | RCC | External low-speed oscillator pins |

PC13 is configured as an input only; it is not an output and does not directly switch any actuator. The onboard USER KEY connects PC13 to VDD33 through a 330 Ω series resistor when pressed. The CubeMX input pull-down defines released as LOW and pressed as HIGH. Firmware must debounce the input and require a fresh press edge after observing a stable released state at startup.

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

An earlier hardware proposal (preserved in repository history) assigned PC1 to a separate side-brush output, PA9/TIM1_CH2 as an L298N enable and PA6/TIM3_CH1 / PB6/TIM4_CH1 as encoder inputs. Those assignments are superseded and are not the current `.ioc` mapping. The current revision of `docs/architecture/NOTATKA_STM32_HARDWARE.md` has since been updated to the accepted logical map; do not interpret its historical proposal as current wiring.

The current CubeMX allocation uses PA8/TIM1_CH1, PA7/TIM3_CH2 and PC6/TIM8_CH1 as PWM outputs, PA0/TIM5_CH1 and PA1/TIM5_CH2 as input captures, one shared `SIDE_BRUSHES_EN` output on PC0, and `ESTOP_RELAY_EN` on PC1. The hardware contract `docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md` accepts the selected traction/peripheral GPIO assignment as the production logical map. This does not claim physical commissioning: connector-level continuity, external driver polarity, supply domains, waveforms and load limits still require bench verification.

Before motor power is connected, reconcile the MCU pins with the actual L298N and MOSFET module wiring, connector pinout, active polarity, logic voltage, supply domains and physical emergency isolation. Update the hardware contract and schematic only after that verification.

## 5. Application/control functions already present

The current repository contains the protocol/dispatcher groundwork:
- CZAR V1 transport framing and parser.
- ROBOT MOTION payload V1 for IMU batch and motion result.
- ROBOT CONTROL LINK V1 codecs for HEARTBEAT, MOTION_COMMAND/MOTION_STATUS, DRIVE_PRESET and PERIPHERAL_COMMAND/PERIPHERAL_STATUS.
- Dispatcher command slots with STOP priority over SET_MOTION; peripheral messages route through the separate RobotPeripheralController manager.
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
- four-channel MOSFET module: CH1 main brush, CH2 shared side-brush pair, CH3 vacuum, CH4 unused. E-STOP uses the separate Songle relay module; PC1 drives its S input directly.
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

The firmware includes PC1 GPIO initialization and a dedicated relay-permit module. It initializes LOW and requires both local ARM and safety-interlock booleans before requesting HIGH. The Motion Controller is now bound and stepped cooperatively, but the vacuum platform adapter is not initialized, no local ARM/debounce source exists and no runtime caller invokes the relay-permit request API, so the relay remains de-energized. The physical NC E-STOP contact must interrupt relay energization independently of firmware. Current prototype path: relay-module + receives Android-host Android-host USB VBUS +5 V through the physical NC E-STOP contact; module - connects to common logic GND; PC1 (3.3 V) connects directly to module S. Onboard NPN Q1 (J3Y) drives the Songle relay coil; R1 marked 151 is 150 ohm and D1 is the flyback diode. MOSFET-module CH4 is not used. The relay NO power contact is in series with the battery feed to MAINBOARD. The STM32 logic domain is powered from independent board VCC while USB CDC remains connected to Android. On the inspected board SB3 is unpopulated and PCB reverse-current protection separates VCC from connector USB VBUS.


## 11. Accepted production allocation update (2026-12-15)

| Resource | Accepted function |
|---|---|
| PC0 -> MOSFET CH2 | Both side-brush motors in parallel, one logical actuator |
| PC1 `ESTOP_RELAY_EN` -> relay-module S | Direct 3.3 V logic command; onboard Q1 drives coil |
| PC2 -> MOSFET CH1 | Main brush |
| PC6 / TIM8_CH1 -> MOSFET CH3 | Vacuum PWM |
| INA226 `0x41` | Main-brush current |
| INA226 `0x44` | Vacuum-motor current |

Traction mapping remains PA8/TIM1_CH1 = L298N ENA, PA7/TIM3_CH2 = L298N ENB, PB12-PB15 = L298N IN1-IN4. Encoder mapping remains PA0/TIM5_CH1 = left and PA1/TIM5_CH2 = right. I2C2 remains PB10/PB11, USB FS remains PA11/PA12, and TIM2 remains the 1 MHz 32-bit monotonic timebase.

E-STOP path: Android-host Android-host USB VBUS +5 V -> physical NC E-STOP -> relay-module +; module - -> common GND; PC1 -> module S directly; onboard Q1 switches the coil. Relay NO contact is in series with battery feed to MAINBOARD; STM32 logic remains on independent board VCC while USB CDC remains connected to Android. On the inspected WeAct board SB3 is unpopulated, connector USB VBUS and VCC are separated, and reverse-current protection is present. No automatic re-arm. INA226 post-relay VBUS is bus-voltage feedback, not mechanical contact feedback.

SUPERSEDED inventory note: the earlier unidentified Omron relay assumption is replaced by the photographed Songle SRD-05VDC-SL-C relay module. See the current relay-control topology below; do not use the historical bare-coil path as wiring guidance.

This accepted map is a production logical allocation decision, not a claim that assembled wiring, relay DC interruption, contact feedback or motor outputs have been physically commissioned.
## 12. Relay module and post-relay voltage feedback update (2026-12-15)

The earlier description of an unidentified Omron relay and the bare-coil path PC1 -> MOSFET CH4 -> coil is superseded as the current hardware inventory. The photographed candidate is a complete single-channel relay-driver module fitted with a Songle SRD-05VDC-SL-C relay. Visible markings include 10 A at 30 VDC and 10 A at 28 VDC. The module has a 3-pin control header and onboard driver circuitry. Its control pin order, trigger polarity, supply requirements, contact terminal order and actual topology have not been verified. Do not wire it by assuming the old bare-coil topology or a generic board pinout.

The intended INA226 measurement topology is both VBUS inputs connected to the common MAINBOARD bus downstream of the relay NO contact, while both INA226 VCC/I2C logic supplies remain on the always-on STM32 board VCC rail (independent of USB-C connector VBUS). This is post-relay bus-voltage feedback, not mechanical relay-contact feedback. VBUS wiring, common-node continuity, VCC independence, capacitor discharge and backfeed paths remain to be verified. No bus thresholds or fault delays are defined.

These are documentation-level hardware observations and design intent only. No relay module, INA226 VBUS, E-STOP chain or battery-isolation test is claimed. The printed DC relay ratings do not by themselves establish suitability for the actual inductive battery load; verify load category, inrush/stall current, suppression and module thermal limits.
## 13. Corrected E-STOP GPIO/control mapping (2026-12-15)

PC1 remains ESTOP_RELAY_EN, but it no longer controls MOSFET-module CH4. The actuator MOSFET board is powered directly from the 4S1P pack; CH4 cannot be used as an independent relay-control supply and is removed from the E-STOP path. PC1's 3.3 V output connects directly to the module S input. The module's onboard NPN Q1 (J3Y) drives its coil; R1 marking 151 is 150 ohm and D1 is the flyback diode. Module + is powered from Android-host USB VBUS +5 V through the physical NC E-STOP; module - connects to common logic GND. A physical NC E-STOP contact interrupts relay energization independently of MCU firmware. The relay NO contact disconnects the battery feed to MAINBOARD while the STM32 logic domain remains powered from its independent always-on VCC supply.

No external transistor stage is required. The module schematic identifies its onboard NPN Q1 and direct S input. Confirm the physical + / - / S markings and COM/NO/NC terminal order during bench hookup. PC1 remains default LOW; CH4 is not allocated as E-STOP control.

## 14. PC13 CubeMX regeneration and follow-up firmware build (2026-12-15)

The CubeMX project was regenerated after assigning the onboard WeAct USER KEY to PC13. The generated repository files are committed in `ebfd3a835e5759f29d6991c4b096624883ff6346` on `work/repository-contract-audit-2026-12-15`.

Generated configuration:
- `LOCAL_ARM_BTN_Pin = GPIO_PIN_13`, `LOCAL_ARM_BTN_GPIO_Port = GPIOC`.
- PC13 is GPIO input with internal pull-down; no EXTI interrupt is configured.
- The generated initialization sets PC0, PC1, PC2 and PB12–PB15 LOW before configuring those pins as push-pull outputs.

User-reported STM32CubeIDE build:
- `STM32F405_USB_CDC.elf`: 0 errors, 1 warning.
- `.text` 88,480 B; `.data` 336 B; `.bss` 37,968 B; total 126,784 B.
- The only warning is `robot_peripheral_controller.c:71`: static function `fill_status()` is defined but not used. Repository source inspection confirms no call site. This is dead-code cleanup, not a build failure.

This milestone confirms CubeMX regeneration and compilation only. It does not confirm PC13 electrical behavior on the physical board, debounce/ARM behavior, motor control, E-STOP feedback or actuator commissioning. Firmware does not yet consume `LOCAL_ARM_BTN`.

The next implementation stage is the concrete vacuum-platform adapter: encoder pulse-age/speed estimation, validity and stale/no-pulse policy, differential-drive targets, wheel PI, L298N sequencing and coherent platform feedback. Do not mark the motion controller ready or enable outputs until those feedback and safety contracts are implemented and tested.



## 15. USB-C connector VBUS and board VCC isolation (2026-12-17)

The inspected WeAct STM32F4 64-pin CoreBoard V1.1 has SB3 unpopulated (bare solder pads),
USB-C connector VBUS separated from board VCC, and PCB reverse-current protection. The
project owner's physical inspection confirms that the intended wiring can power board VCC
from the robot pack through the logic regulator while USB CDC remains connected to the
Android Exynos host, without backfeeding the host's USB VBUS.

The board schematic maps USB-C D+ / D- to PA12 / PA11; CubeMX selects USB_OTG_FS Device_Only
and the CDC class is registered. This statement closes the board connector VBUS/VCC question
for this board, not the INA226 VBUS sense wiring. INA226 post-relay bus observation, its VCC
supply independence, relay contact feedback and relay-load qualification remain separate
items. No INA226 acquisition driver was found in the active STM32 firmware source tree.

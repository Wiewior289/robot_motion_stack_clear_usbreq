# Robot test platform hardware contract

Status: hardware allocation contract. The STM32 GPIO allocation and peripheral channel assignment described below are confirmed for the current test platform; electrical commissioning values remain subject to measurement.

This document defines the first physical test platform used to commission the modular motion stack. It does not describe the later mower drivetrain or authorize motor outputs in the current firmware.

## 1. Platform boundary

The first target is a differential-drive vacuum-robot test chassis. Its purpose is to validate the STM32 motion path, feedback, peripheral switching, telemetry and Android manual console under controlled bench conditions.

The later mower is a separate platform adapter. Its BLDC/ESC drive, Hall feedback, blade actuator and mower-specific safety interlocks must not be inferred from this vacuum platform.

The software boundary remains:

`RobotControlDispatcher -> RobotMotionController -> RobotMotionPlatformOps -> platform adapter`

The platform adapter owns:
- motor-driver electrical interface and enable polarity;
- wheel geometry and differential-drive kinematics;
- encoder acquisition, scaling, direction convention and speed estimation;
- physical stopped-state validation;
- current sensing and local actuator fault mapping;
- peripheral outputs and their local protection.

The reusable controller core must not contain GPIO numbers, timer channels, HAL handles, motor-driver assumptions or chassis dimensions.

## 2. Known hardware inventory

The following components have been identified for the test platform:

| Function | Component / observation | Contract status |
|---|---|---|
| MCU | STM32F405RGT6, LQFP64 | Confirmed by current CubeMX project |
| Android compute / HMI | Exynos-based Android board/phone | USB Host / CDC data link exercised with the WeAct STM32 board; board-side VCC/USB-C VBUS isolation is confirmed as recorded in §5 |
| Wheel drive | 2 × RS365S brushed DC gearmotors | Identified |
| Dual wheel driver | L298N dual H-bridge | Selected for independent left/right wheel direction and PWM |
| Wheel feedback | Optical IR interrupter, one channel per wheel | Identified; not quadrature |
| Wheel encoder disc | 15 slots per motor-shaft revolution | Measured |
| Gear ratio | 48:1 motor-to-wheel | Reported/measured |
| Wheel diameter | 61 mm | Measured |
| Main brush | Brushed motor with belt transmission | Identified; motor current supervision assigned to INA226 #1 |
| Side brushes | 2 × RS370S brushed DC motors, connected in parallel to one switching channel | Identified; common ON/OFF control |
| Vacuum | 12 V motor, approximately 0.5 A from its marking | Identified; PWM soft-start planned |
| Peripheral switching | Four-channel opto-isolated MOSFET module, FM3050K devices | Selected for brush and vacuum switching/PWM |
| Current monitor | Up to 2 × INA226 modules, R100 (0.1 ohm) shunts | Available; assignment described below |
| Display | LCD2004 with PCF8574, I2C address 0x27 | Existing working integration |
| USB transport | Existing STM32 USB FS CDC device integration | CDC device enumerated and used with Android USB Host; current board connector mapping is PA11/PA12 |

The four-channel MOSFET module is allocated as follows: CH1 main brush, CH2 both side brushes connected in parallel, CH3 vacuum. CH4 is not used for E-STOP. The two side brushes are one logical actuator and cannot be controlled independently. The E-STOP relay module uses Android-host USB VBUS +5 V and its onboard driver; PC1 connects directly to S. See §9. The module is not an H-bridge and does not provide direction reversal. The L298N is reserved for the two traction motors.

Do not infer the module's exact low-/high-side topology, terminal polarity or current capability from the FM3050K marking alone. Confirm the board schematic, copper, diode orientation and thermal behavior before applying motor power. Confirm that CH2 and its wiring tolerate the combined startup current of both side-brush motors.

## 3. Encoder scale and limits

For the currently measured wheel assembly:

- 15 optical slots per motor revolution;
- 48:1 reduction;
- 720 slot pulses per wheel revolution when counting one selected edge per slot;
- wheel diameter: 61 mm;
- circumference: approximately 191.64 mm;
- nominal scale: approximately 3.757 counts/mm;
- nominal distance per count: approximately 0.2662 mm/count.

These values are a geometric starting point, not a calibrated ground-distance measurement. Tire compression, wheel slip, backlash, edge selection and missed pulses affect real displacement.

The optical sensor is single-channel. It provides pulse frequency but does not independently identify rotation direction. Direction may be associated with the commanded H-bridge state for this test platform, but that is not proof that the wheel physically followed the command. The adapter must mark direction confidence/validity explicitly and must not present inferred direction as measured quadrature direction.

Do not configure the STM32 timer in quadrature Encoder Interface mode for this sensor. A one-channel external pulse counter is the applicable acquisition model. Exact timer/channel/pin selection remains subject to the final schematic and verified MCU alternate-function mapping.

## 4. Current measurement

Available INA226 modules have R100 (0.1 ohm) shunts.

Confirmed logical allocation:
- INA226 `0x41` (A1=GND, A0=VS): main-brush current measurement and software overload/jam supervision;
- INA226 `0x44` (A1=VS, A0=GND): vacuum-motor current measurement and supervision.

Verify the physical module straps and confirm both addresses with an I2C scan before committing firmware constants. No side-brush current telemetry is assigned.


For R100, the INA226 shunt-voltage measurement range of ±81.92 mV corresponds to approximately ±0.8192 A. This is a measurement-range limit, not an automatic device-damage threshold. Shunt dissipation is (P=I^2R); validate the resistor rating and board thermal behavior at the actual current.

INA226 is a supervisory measurement, not a fast hardware short-circuit trip. Main-brush jam/overload detection must include startup blanking, filtering, persistence time, sample validity/age and a latched fault. Keep branch protection and physical isolation independent of the I2C measurement path. The current R100 shunt provides a nominal INA226 shunt range of approximately ±0.8192 A; if the main-brush startup or running current exceeds this, the measurement range must be redesigned before the threshold logic is trusted.

The traction motor current path is not yet assigned to INA226 in this hardware contract. Do not imply that the three available monitors cover all motor channels.

## 5. Electrical domains and wiring rules

The final schematic must explicitly show:
- battery/source input and relay NO power contact in series with the battery feed to MAINBOARD;
- Songle relay module powered from Android-host USB VBUS +5 V; PC1 drives S directly; physical NC E-STOP contact interrupts the module +5 V feed;
- always-on STM32/INA226 logic VCC supply, independent from the relay-switched MAINBOARD battery feed;
- logic supply for STM32 and Android board;
- motor supply rail and its return path;
- any regulator outputs and their current limits;
- common reference/ground strategy between logic and driver inputs;
- the current board-specific USB-C power topology is recorded below; do not conflate connector USB VBUS with INA226 VBUS sense inputs;
- motor-current measurement insertion points and shunt polarity;
- flyback/clamp paths and connector polarity;
- fuse/current protection for each motor supply branch;
- physical emergency power isolation independent of Android application state.

Do not power motors from the STM32 logic rail. For the inspected WeAct STM32F4 CoreBoard V1.1, SB3 is unpopulated, board VCC is separated from USB-C connector VBUS, and the PCB includes reverse-current protection. The project owner's physical inspection confirms the intended use of external pack/regulator power on VCC while USB CDC is connected to the Android host without backfeeding host VBUS. Do not bridge the SB3 pads or generalize this result to a different board/revision. This is distinct from the INA226 VBUS sense wiring, which remains a separate commissioning item.

Motor wiring and switching loops should be kept physically separate from low-level encoder, I2C and MCU signal wiring. Route encoder signal with a defined return reference; document pull-up voltage and input conditioning. Verify that every signal reaching an STM32 pin is within its electrical limits.

## 6. STM32 project constraints

Current CubeMX target:
- STM32F405RGT6, LQFP64;
- USB FS: PA11 DM, PA12 DP, configured Device_Only; PA9 remains unassigned in this configuration.
- I2C2: PB10 SCL, PB11 SDA;
- TIM2: internal clock, 1 MHz free-running 32-bit counter;
- LCD2004 is already integrated on I2C2.

These existing assignments are reserved. Do not move or repurpose them as part of the platform pinout exercise.

Logical output allocation and MCU GPIO assignment below are accepted as the production logical map for this test platform. This status freezes signal ownership and pin selection in the project; it does not claim that connector-level wiring, electrical polarity, supply isolation or load behavior has been physically commissioned. The accepted map is:

| MCU pin | Function |
|---|---|
| PA0/WKUP / TIM5_CH1 | Left wheel optical encoder Input Capture |
| PA1 / TIM5_CH2 | Right wheel optical encoder Input Capture |
| PA8 / TIM1_CH1 | L298N ENA PWM |
| PA7 / TIM3_CH2 | L298N ENB PWM |
| PA9 | Unassigned / available for a future function (e.g. USART1_TX, subject to configuration) |
| PB12–PB15 | L298N IN1–IN4 GPIO |
| PC0 | Shared side-brush channel (CH2) |
| PC1 | E-STOP relay permit output (LOW=de-energized, HIGH=request permit) |
| PC13 | LOCAL_ARM_BTN input from the board's built-in USER KEY; active HIGH through 330 Ω to VDD33, internal pull-down when released |
| PC2 | Main-brush channel (CH1) |
| PC6 / TIM8_CH1 | Vacuum PWM (CH3) |

PB10/PB11, PA11/PA12 and TIM2 remain reserved as stated above. PC13 is allocated only as a local operator input; do not use it as an output. The WeAct V1.1 schematic shows the onboard USER KEY connecting PC13 to VDD33 through R5=330 Ω. Configure GPIO input with internal pull-down: released=LOW, pressed=HIGH. Firmware must debounce and require a fresh press edge after a stable released state; a button held during reset must never auto-arm the platform. PA0/PA1 are exposed on the WeAct board headers and map to TIM5_CH1/CH2 on STM32F405RGT6. The optical receiver is active-low with an external 4.7 kΩ pull-up to 3.3 V; capture falling edges with no internal pull. The proposed timer tick is 1 MHz. TIM1/TIM8 PWM frequency values are provisional commissioning settings, not final motor parameters.

Before accepting the pin map as physically commissioned:
1. complete the electrical block diagram and connector-level schematic;
2. choose the exact MCU pins from the STM32F405RGT6 LQFP64 pinout and alternate-function table;
3. check conflicts with existing USB, I2C2, TIM2, debug and oscillator assignments;
4. record timer channel, polarity, counter mode and expected input frequency for every signal;
5. review the pin map against the assembled wiring.

## 7. Required platform adapter feedback

The adapter must provide the controller with a coherent feedback snapshot:
- feedback validity;
- platform readiness;
- interlock state;
- local fault flags;
- measured body linear/angular velocity;
- stopped indication based on validated physical thresholds;
- age/validity of wheel feedback;
- current measurement validity and overload state.

A zero velocity setpoint is not proof of physical stop. The stopped indication must be derived from measured wheel behavior and a commissioned threshold/persistence rule.

For this single-channel encoder, the adapter must report the limits of direction inference. A stale or invalid encoder signal must not be converted into a plausible zero-speed measurement.

## 8. Peripheral actuator boundary

The four-channel MOSFET module has this selected logical allocation:
- CH1: main brush;
- CH2: left and right side-brush motors connected in parallel, one shared actuator;
- CH3: vacuum motor, with a software PWM duty ramp at startup;
- CH4: unused; E-STOP uses the separate Songle relay module powered from Android-host USB VBUS +5 V, with PC1 connected directly to S.

CH4 is unused and does not switch the relay coil. The separate Songle relay module's NO contact is the battery disconnect. INA226 `0x41` supervises main-brush current and INA226 `0x44` supervises vacuum-motor current. Side-brush L/P have no independent software state or current telemetry. The exact module terminal polarity, PWM limits, startup ramp and overload thresholds remain commissioning values.

The test console may request peripheral state changes only through an STM32-owned command path. Android must not drive MOSFET gate signals directly.

The vacuum platform's brush/vacuum outputs are not the mower blade actuator. Mower blade control remains a separate safety-controlled actuator in the later mower adapter and is outside this test-platform contract.

## 9. Hardware commissioning sequence

No motor output is enabled merely because the firmware compiles.

Commission in this order:
1. verify schematic, connector polarity, ground references and supply isolation with power removed;
2. power logic only and verify MCU boot, USB enumeration and LCD;
3. verify encoder sensor supply, output levels, idle state and pulse waveform with the wheel lifted;
4. verify each traction-driver input with motor power disconnected;
5. test one wheel at a time with the chassis mechanically supported and a physical power cutoff reachable;
6. verify commanded direction against actual wheel direction;
7. calibrate encoder scale and measured speed against an independent reference;
8. verify local stop behavior and physical stopped feedback;
9. test CH1 main brush, CH2 side-brush pair as one combined load, and CH3 vacuum separately; verify vacuum soft-start/PWM before enabling normal operation;
10. verify INA226 `0x41` main-brush and `0x44` vacuum channels: polarity, zero offset, shunt voltage and current against a reference instrument;
11. test overload detection and fault latching with a controlled load, not by deliberately shorting a motor;
12. only then perform low-speed integrated chassis tests in a physically constrained area.

Record actual supply voltages, current, temperatures, PWM frequencies, encoder counts and stop times in measurement files. Keep measured values separate from nominal estimates.

## 10. Items intentionally unresolved

The following require the final schematic or physical measurements and must not be guessed:
- battery chemistry, series count, voltage range and available fault current;
- regulator topology, rails and current budgets;
- exact connector pinout and cable colors;
- connector-level wiring and electrical verification of the accepted STM32 GPIO/timer-channel map;
- encoder output type, voltage, pull-up and conditioning;
- actual wheel track width and loaded rolling circumference;
- motor no-load, nominal, startup and stall current;
- L298N voltage drop and thermal margin at the selected motor load;
- MOSFET board topology, channel current rating, PWM limits and thermal margin;
- INA226 physical A0/A1 straps and calibration values; recorded strap variants are A1=GND/A0=VS (A0 jumper): 7-bit 0x41 and A1=VS/A0=GND (A1 jumper): 7-bit 0x44. Confirm which physical board is INA226 #1/#2 by continuity and I2C scan.
- validated stop mode and stop-time threshold;
- physical emergency isolation implementation.

The hardware contract is ready for schematic completion only when these values are measured or explicitly marked as not yet commissioned.


## 12. E-STOP relay permit (current update, 2026-12-15)

PC1 is assigned to `ESTOP_RELAY_EN`; it is no longer spare. LOW means relay de-energized and actuator power permission removed. HIGH requests relay energization only when local ARM and safety interlocks are valid. The MCU output drives the module S logic input directly; the module contains its own NPN coil driver and flyback diode. PC1 does not drive the coil directly.

The physical normally-closed E-STOP contact must interrupt the relay coil supply independently of STM32. The relay's normally-open power contact interrupts the actuator power feed. The contact insertion point must be checked against the actual N-MOSFET switching topology, load wiring and DC contact ratings. PC1 output state does not prove contact state. Contact feedback and welded-contact detection are not yet implemented. No automatic re-arm after STOP/E-STOP/reset/watchdog.

The INA226 address strap variants are 7-bit addresses 0x41 and 0x44. Planned logical assignment is #1 main-brush monitor=0x41 and #2 reserve=0x44, conditional on confirming the corresponding physical straps and I2C scan.


## 11. Accepted E-STOP power topology and current-monitor allocation (2026-12-15)

Superseded path: `STM32 PC1 -> MOSFET module CH4 -> relay coil`, and the intermediate proposal for a separate external transistor stage. Current accepted prototype wiring: relay-module + receives Android-host USB VBUS +5 V through the physical NC E-STOP contact; module - connects to common logic GND; STM32 PC1 (3.3 V) connects directly to module S. The module's onboard Q1 drives the coil. MOSFET-module CH4 is unused. The relay NO contact remains in series with the battery feed to MAINBOARD. A physical NC E-STOP contact interrupts relay energization independently of firmware.

SUPERSEDED inventory assumption: earlier notes described an unidentified Omron relay with a 5 V AC/DC coil. The photographed candidate is now a complete single-channel Songle SRD-05VDC-SL-C relay module; see §8. Do not treat the former PC1 -> MOSFET CH4 -> bare relay-coil wiring as the current module wiring. The de-energize-to-isolate requirement and independent physical NC E-STOP requirement remain, but the module control topology must be confirmed before wiring.

Accepted INA226 logical assignments: `0x41` (A1=GND, A0=VS) = main-brush current; `0x44` (A1=VS, A0=GND) = vacuum-motor current. Confirm the physical straps and I2C scan. INA226 remains supervisory sensing, not a fast short-circuit trip.
## 8. Post-relay bus-voltage observation and relay-module evidence (2026-12-15)

### INA226 VBUS topology

The intended wiring update is:

- Both INA226 VBUS inputs observe the common MAINBOARD supply rail downstream of the relay NO power contact.
- Both INA226 VCC pins and their I2C logic are powered from the always-on STM32 board VCC logic domain (independent of USB-C connector VBUS), not from the switched MAINBOARD battery rail.
- INA226 0x41 remains the main-brush current monitor; 0x44 remains the vacuum-current monitor. Their VBUS readings may also be used as post-relay bus-voltage feedback if the common downstream connection is physically confirmed.

This is electrical bus-voltage feedback, not mechanical relay auxiliary-contact feedback. It can detect that voltage remains on the monitored rail after a relay-OFF request, but cannot by itself prove the relay armature/contact position. MAINBOARD capacitance, discharge time, alternate supplies, backfeed paths, VBUS connection point, sensor validity/age and VCC independence must be measured before thresholds or a welded-contact diagnosis are implemented. If VCC is absent, the measurement is unavailable rather than a valid zero.

### Relay module from bench photograph

The photographed board is a single-channel relay-driver module fitted with a Songle SRD-05VDC-SL-C relay. Visible case markings include 10 A at 30 VDC and 10 A at 28 VDC as well as AC ratings. It is a complete module with a 3-pin control header and screw-terminal contact block, not a bare relay. The supplied module schematic identifies Q1 as an onboard NPN low-side coil driver (marking J3Y), D1 as the coil flyback diode, LED1 as the input indicator and R1 marked 151 (150 ohm) in the LED/base path.

Prototype wiring: module + = Android-host USB VBUS +5 V routed through the physical NC E-STOP contact; module - = common logic GND; module S = direct STM32 PC1 `ESTOP_RELAY_EN` (3.3 V). The onboard Q1 drives the relay coil; no external transistor stage is required. Respect the + / - / S silkscreen rather than inferring pin order from connector orientation. Verify COM/NO/NC screw-terminal mapping by silkscreen and continuity before connecting the battery isolation path.

The visible relay marking provides DC resistive ratings at 28/30 VDC, but it does not by itself establish the module's safe interruption capability for this robot's inductive battery/motor load. Confirm the manufacturer's load category/rating, battery voltage, measured inrush and stall current, suppression, contact life and board thermal limits. Keep the physical NC E-STOP in the relay energization path independently of MCU software. No physical relay test or commissioning is claimed.
## 9. E-STOP relay-control power domain (2026-12-15)

The four-channel MOSFET actuator board is powered directly from the 4S1P battery pack. CH4 is not used for E-STOP. The selected Songle SRD-05VDC-SL-C relay module has its own NPN low-side coil driver Q1 (J3Y), input LED, R1 marked 151 (150 ohm) and flyback diode D1.

Prototype wiring: module + receives Android-host/Android-host USB VBUS +5 V through the physical NC E-STOP contact; module - connects to common logic GND; module S connects directly to STM32 PC1 `ESTOP_RELAY_EN` (3.3 V). The onboard Q1 switches the coil. The relay NO power contact remains in series with the 4S1P battery feed to MAINBOARD. The STM32/INA226 logic domain remains on its always-on VCC supply so post-relay INA226 VBUS can still be observed. USB-C connector VBUS remains isolated from board VCC on the inspected WeAct board; do not read "USB-side" as a claim that the MCU VCC rail is tied to connector VBUS.

No external transistor stage is used. The module interface decision is closed for the prototype. At bench hookup, verify the marked + / - / S header and COM/NO/NC screw terminals, then test 3.3 V activation, NC interruption and the post-relay VBUS behavior. Load suitability remains a separate commissioning check.


## 13. STM32 board USB-C VBUS / VCC isolation (2026-12-17)

For the inspected WeAct STM32F4 64-pin CoreBoard V1.1:
- SB3 is not populated; only bare solder pads are present.
- USB-C connector VBUS and board VCC are separated.
- A PCB diode provides reverse-current protection; the board can be powered on VCC from
  the robot pack through the appropriate logic regulator while the Android USB Host remains
  connected for CDC data, without feeding voltage back to host VBUS.
- The USB-C data pins map to PA11/PA12 as documented in the firmware baseline.

This is a board-specific physical observation supplied by the project owner. The diode
reference/orientation and power-path current rating are not specified here and are not
invented. This does not close the separate INA226 VBUS/VCC wiring, post-relay bus sensing,
relay-contact feedback or relay-inductive-load commissioning.

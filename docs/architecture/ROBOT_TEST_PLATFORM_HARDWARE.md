# Robot test platform hardware contract

Status: hardware design / commissioning contract. Pin assignment and electrical schematic are intentionally not frozen.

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
| Android compute / HMI | Exynos-based Android board/phone | Exact USB host wiring and power arrangement require hardware verification |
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
| USB transport | Existing STM32 USB FS CDC device integration | Present in project; Android host operation still requires end-to-end commissioning |

The four-channel opto-isolated MOSFET module is allocated as follows: CH1 main brush, CH2 both side brushes connected in parallel, CH3 vacuum, CH4 spare/unassigned. The two side brushes are one logical actuator and cannot be controlled independently. CH4 is not assigned to battery isolation. The module is not an H-bridge and does not provide direction reversal. The L298N is reserved for the two traction motors.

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

Selected allocation for the first test stage:
- INA226 #1: main-brush current measurement and software overload/jam supervision;
- INA226 #2: unassigned reserve. No vacuum or side-brush current telemetry is claimed at this stage.


For R100, the INA226 shunt-voltage measurement range of ±81.92 mV corresponds to approximately ±0.8192 A. This is a measurement-range limit, not an automatic device-damage threshold. Shunt dissipation is (P=I^2R); validate the resistor rating and board thermal behavior at the actual current.

INA226 is a supervisory measurement, not a fast hardware short-circuit trip. Main-brush jam/overload detection must include startup blanking, filtering, persistence time, sample validity/age and a latched fault. Keep branch protection and physical isolation independent of the I2C measurement path. The current R100 shunt provides a nominal INA226 shunt range of approximately ±0.8192 A; if the main-brush startup or running current exceeds this, the measurement range must be redesigned before the threshold logic is trusted.

The traction motor current path is not yet assigned to INA226 in this hardware contract. Do not imply that the three available monitors cover all motor channels.

## 5. Electrical domains and wiring rules

The final schematic must explicitly show:
- battery/source input and main disconnect;
- logic supply for STM32 and Android board;
- motor supply rail and its return path;
- any regulator outputs and their current limits;
- common reference/ground strategy between logic and driver inputs;
- USB VBUS ownership and whether the Android host or STM32 board supplies it;
- motor-current measurement insertion points and shunt polarity;
- flyback/clamp paths and connector polarity;
- fuse/current protection for each motor supply branch;
- physical emergency power isolation independent of Android application state.

Do not power motors from the STM32 logic rail. Do not assume USB VBUS may be tied to the robot battery or another 5 V rail. The USB power arrangement must be verified against both boards before connecting the cable.

Motor wiring and switching loops should be kept physically separate from low-level encoder, I2C and MCU signal wiring. Route encoder signal with a defined return reference; document pull-up voltage and input conditioning. Verify that every signal reaching an STM32 pin is within its electrical limits.

## 6. STM32 project constraints

Current CubeMX target:
- STM32F405RGT6, LQFP64;
- USB FS: PA11 DM, PA12 DP, PA9 VBUS sensing, configured Device_Only;
- I2C2: PB10 SCL, PB11 SDA;
- TIM2: internal clock, 1 MHz free-running 32-bit counter;
- LCD2004 is already integrated on I2C2.

These existing assignments are reserved. Do not move or repurpose them as part of the platform pinout exercise.

Logical output allocation is selected, while the MCU pin map remains provisional pending assembled-board wiring verification. The current candidate map is:

| MCU pin | Function |
|---|---|
| PA0/WKUP / TIM5_CH1 | Left wheel optical encoder Input Capture |
| PA1 / TIM5_CH2 | Right wheel optical encoder Input Capture |
| PA8 / TIM1_CH1 | L298N ENA PWM |
| PA7 / TIM3_CH2 | L298N ENB PWM |
| PA9 | USB OTG FS VBUS sense input |
| PB12–PB15 | L298N IN1–IN4 GPIO |
| PC0 | Shared side-brush channel (CH2) |
| PC1 | Unassigned spare GPIO |
| PC2 | Main-brush channel (CH1) |
| PC6 / TIM8_CH1 | Vacuum PWM (CH3) |

PB10/PB11, PA11/PA12 and TIM2 remain reserved as stated above. PA0/PA1 are exposed on the WeAct board headers and map to TIM5_CH1/CH2 on STM32F405RGT6. The optical receiver is active-low with an external 4.7 kΩ pull-up to 3.3 V; capture falling edges with no internal pull. The proposed timer tick is 1 MHz. TIM1/TIM8 PWM frequency values are provisional commissioning settings, not final motor parameters.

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
- CH4: spare and unassigned.

The fourth channel is not a battery disconnect. Main-brush current supervision is assigned to INA226 #1. The second INA226 is unassigned for this stage. Side-brush L/P have no independent software state or current telemetry. The exact module terminal polarity, PWM limits, startup ramp and overload thresholds remain commissioning values.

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
10. verify INA226 polarity, zero offset, shunt voltage and current against a reference instrument;
11. test overload detection and fault latching with a controlled load, not by deliberately shorting a motor;
12. only then perform low-speed integrated chassis tests in a physically constrained area.

Record actual supply voltages, current, temperatures, PWM frequencies, encoder counts and stop times in measurement files. Keep measured values separate from nominal estimates.

## 10. Items intentionally unresolved

The following require the final schematic or physical measurements and must not be guessed:
- battery chemistry, series count, voltage range and available fault current;
- regulator topology, rails and current budgets;
- exact connector pinout and cable colors;
- final physical verification of the provisional STM32 GPIO and timer-channel map;
- encoder output type, voltage, pull-up and conditioning;
- actual wheel track width and loaded rolling circumference;
- motor no-load, nominal, startup and stall current;
- L298N voltage drop and thermal margin at the selected motor load;
- MOSFET board topology, channel current rating, PWM limits and thermal margin;
- INA226 I2C addresses, bus topology and calibration values; (Zworka na A0 (A1 = GND, A0 = VS): 0x41, Zworka na A1 (A1 = VS, A0 = GND): 0x44)
- validated stop mode and stop-time threshold;
- physical emergency isolation implementation.

The hardware contract is ready for schematic completion only when these values are measured or explicitly marked as not yet commissioned.

## USB VBUS sensing and power source

The STM32 is currently powered from the Android/PC USB host. In the later battery-powered configuration, the STM32 logic rail will be supplied by the robot battery regulator while USB remains connected for data. The USB device must therefore be configured as self-powered-capable (`USBD_SELF_POWERED=1`) and must sense host VBUS independently of its own logic supply.

PA9 is reserved exclusively for USB OTG FS VBUS sensing. It is no longer available as a timer output. Traction channel B PWM is moved to PA7/TIM3_CH2 (AF2), using APB1 timer clock 84 MHz, PSC=83 and ARR=999 for a provisional 1 kHz PWM.

**Board-level wiring caveat:** the supplied WeAct V1.1 schematic shows USB-C VBUS on the board's VBUS power net, but does not show that net connected to MCU PA9. Enabling VBUS sensing in CubeMX alone is insufficient on this board revision. Add and verify a hardware connection from USB-C VBUS to PA9 (with suitable protection/series resistance as required by the board implementation) before relying on host-present detection. Do not connect PA9 to the battery regulator or to the STM32 5 V rail. Verify the PA9 input voltage is within STM32F405 limits and confirm the exact PCB revision before soldering.

VBUS sensing reports presence/validity of host VBUS at the MCU. USB enumeration and CDC connection state remain software/protocol states; VBUS alone does not prove that the PC has enumerated the CDC interface.

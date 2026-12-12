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
| Main brush | Brushed motor | Identified |
| Side brushes | 2 brushed motors | Identified |
| Vacuum | 12 V motor, approximately 0.5 A | Observed nominal estimate; measure actual startup/running current |
| Peripheral switching | Four-channel opto-isolated MOSFET module, FM3050K devices | Selected for brush and vacuum switching/PWM |
| Current monitor | Up to 2 × INA226 modules, R100 (0.1 ohm) shunts | Available; assignment described below |
| Display | LCD2004 with PCF8574, I2C address 0x27 | Existing working integration |
| USB transport | Existing STM32 USB FS CDC device integration | Present in project; Android host operation still requires end-to-end commissioning |

The four-channel MOSFET module is a low-side/high-side switching module as provided by its actual board topology; it is not an H-bridge. It is reserved for the main brush, two side brushes and vacuum. It does not provide direction reversal. The L298N is reserved for the two traction motors.

Do not infer the MOSFET module's exact terminal polarity or current capability from the FM3050K marking alone. Confirm the board schematic, copper, diode orientation and thermal behavior before applying motor power.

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

Planned allocation:
- INA226 #1: main brush current;
- INA226 #2: vacuum current, optional;


For R100, the INA226 shunt-voltage measurement range of ±81.92 mV corresponds to approximately ±0.8192 A. This is a measurement-range limit, not an automatic device-damage threshold. Shunt dissipation is (P=I^2R); validate the resistor rating and board thermal behavior at the actual current.

INA226 is a telemetry/protection input for supervisory logic, not a fast short-circuit trip. A software overload policy must account for startup/inrush current, filtering, persistence time and a latched fault. Any fast hardware cutoff must be implemented independently of the I2C measurement path.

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
- USB FS: PA11 DM, PA12 DP, configured Device_Only;
- I2C2: PB10 SCL, PB11 SDA;
- TIM2: internal clock, 1 MHz free-running 32-bit counter;
- LCD2004 is already integrated on I2C2.

These existing assignments are reserved. Do not move or repurpose them as part of the platform pinout exercise.

No traction/peripheral GPIO or timer-channel assignment is frozen by this document. The previously discussed GPIO table was only a proposal and must not be treated as an approved pin map.

Before editing the CubeMX .ioc:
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

The four-channel MOSFET module is assigned to:
- main brush;
- side brush left, side brush right;
- vacuum motor.

The exact channel-to-output mapping, active polarity, PWM frequency, startup behavior and current limits are commissioning values and belong in the electrical schematic and adapter configuration.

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
9. test each peripheral channel separately, then its PWM behavior;
10. verify INA226 polarity, zero offset, shunt voltage and current against a reference instrument;
11. test overload detection and fault latching with a controlled load, not by deliberately shorting a motor;
12. only then perform low-speed integrated chassis tests in a physically constrained area.

Record actual supply voltages, current, temperatures, PWM frequencies, encoder counts and stop times in measurement files. Keep measured values separate from nominal estimates.

## 10. Items intentionally unresolved

The following require the final schematic or physical measurements and must not be guessed:
- battery chemistry, series count, voltage range and available fault current;
- regulator topology, rails and current budgets;
- exact connector pinout and cable colors;
- approved STM32 GPIO and timer-channel mapping;
- encoder output type, voltage, pull-up and conditioning;
- actual wheel track width and loaded rolling circumference;
- motor no-load, nominal, startup and stall current;
- L298N voltage drop and thermal margin at the selected motor load;
- MOSFET board topology, channel current rating, PWM limits and thermal margin;
- INA226 I2C addresses, bus topology and calibration values; (Zworka na A0 (A1 = GND, A0 = VS): 0x41, Zworka na A1 (A1 = VS, A0 = GND): 0x44)
- validated stop mode and stop-time threshold;
- physical emergency isolation implementation.

The hardware contract is ready for schematic completion only when these values are measured or explicitly marked as not yet commissioned.

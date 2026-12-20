# Vacuum test platform hardware contract

**Revision:** 2026-12-20  
**Status:** accepted logical allocation; electrical and safety commissioning incomplete

## 1. Scope

This contract describes the indoor differential-drive vacuum/test chassis only. It does not define the mower drivetrain, mower blade driver or mower E-STOP power architecture.

The current hardware allocation and power topology are based on the existing test-platform hardware contract and owner-provided board/module observations. A logical GPIO allocation is not proof that every wire, connector, contact and load has been electrically commissioned.

## 2. Traction

- Two brushed DC wheel motors are driven by an L298N dual H-bridge.
- One optical pulse channel is allocated per wheel.
- A single-channel encoder measures pulse count and period, not direction.
- The adapter infers direction from the applied H-bridge direction epoch.
- The firmware uses TIM5 capture inputs for the wheel channels.
- The L298N PWM interface is attached to TIM1_CH1 and TIM3_CH2 in the current firmware source.

The current source profile uses 235 mm track width, 720 selected-edge counts/revolution and 191640 µm nominal wheel circumference. These are configuration/source values and must be checked against the actual chassis and wheel before treating them as commissioned calibration.

## 2A. GPIO and timer allocation

The accepted board map records the following logical allocation:

| Pin | Peripheral / mode | Assignment |
|---|---|---|
| PA0 | TIM5_CH1 input capture | Left wheel optical encoder |
| PA1 | TIM5_CH2 input capture | Right wheel optical encoder |
| PA8 | TIM1_CH1 PWM | L298N ENA |
| PA7 | TIM3_CH2 PWM | L298N ENB |
| PB12–PB15 | GPIO outputs | L298N IN1–IN4 |
| PC0 | GPIO output | MOSFET channel 2, both side brushes in parallel |
| PC1 | GPIO output | ESTOP_RELAY_EN, direct logic request to relay-module S; safe default LOW |
| PC2 | GPIO output | MOSFET channel 1, main brush |
| PC6 | TIM8_CH1 PWM | MOSFET channel 3, vacuum motor |
| PC13 | GPIO input, pull-down | LOCAL_ARM_BTN, onboard WeAct USER KEY; active HIGH |
| PB10 / PB11 | I2C2 SCL / SDA | Shared I2C bus |
| PA11 / PA12 | USB OTG FS DM / DP | USB CDC |

The board note identifies the PC13 button path as the WeAct USER KEY connected through R5=330 Ω to VDD33. It is an ARM request input, not an E-STOP input and does not directly drive the relay. The inspected firmware runtime files contain no PC13/GPIO_PIN_13 read, debounce or local ARM state-machine path. Treat PC13 as allocated in the board configuration but NOT IMPLEMENTED in the current runtime. Android BENCH_CONTROL is the currently implemented bench ARM/DISARM request path.

The wheel sensor output is recorded as active-low with an external 4.7 kΩ pull-up to 3.3 V; the hardware note selects falling-edge capture. Confirm the cable-to-header wiring and input polarity on the assembled board before applying motor power.

## 3. Other actuators and power monitoring

The owner-defined logical output allocation is:
- CH1 / PC2: main brush ON/OFF;
- CH2 / PC0: left and right side brushes as one parallel/shared actuator;
- CH3 / PC6 / TIM8_CH1: vacuum motor PWM;
- CH4: not used for E-STOP.

INA226 address allocation in the hardware note:
- 0x41: main-brush current observation;
- 0x44: vacuum-motor current observation.

INA226 is telemetry/visualization on this test platform, not the fast primary overcurrent protection path. Physical bus-sense wiring, current scaling and any use as a diagnostic must be verified on the assembled platform.

## 4. Power domains and E-STOP topology

The accepted prototype topology separates STM32 logic supply from USB-C connector VBUS and from the actuator MAINBOARD supply. For the inspected WeAct STM32F4 CoreBoard V1.1, the owner reports SB3 unpopulated, VCC separated from USB-C VBUS and reverse-current protection present. This is a board-specific observation, not a generic STM32 property.

The test relay module is driven by PC1 on its S input. Its module supply is taken from Android-host USB VBUS through a physical normally-closed E-STOP contact; the module's onboard transistor drives the relay coil. The relay power contact is intended to isolate the battery feed to MAINBOARD. STM32 logic remains on its independent VCC domain.

PC1 is a permit request only. It is not relay-contact feedback. INA226 VBUS sense is intended to observe the post-relay MAINBOARD bus; it is not an auxiliary contact and does not by itself prove mechanical relay position.

## 5. Physical commissioning gates

Before connecting actuator power or describing the platform as commissioned, record:
- exact connector and header markings/polarity;
- battery/regulator/logic/USB power-domain voltages and backfeed behavior;
- NC E-STOP continuity and interruption under the actual relay-coil/load path;
- relay NO/NC terminal behavior and contact/load ratings;
- relay module activation from 3.3 V PC1 input;
- post-relay bus-voltage sensor connection point, discharge and backfeed behavior;
- motor direction, startup current, breakaway duty, no-load/load speed and thermal behavior;
- encoder counts, wheel circumference, track width and direction mapping;
- stop qualification against independent physical speed/stop measurement.

A software state, GPIO state, zero PWM command, no encoder edge or controller STOPPED enum is not independent physical proof.

## 6. Source-of-truth boundary

The accepted hardware allocation is documented historically in Old/docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md and Old/docs/architecture/NOTATKA_STM32_HARDWARE.md. The project owner's separate safety-policy decisions remain in docs/audit/PRODUCT_SAFETY_POLICY_DECISIONS_2026-12-19.md.

Unverified wiring or measured values must stay marked UNVERIFIED. Do not turn a planned mower ADC/shunt implementation into a test-platform fact.

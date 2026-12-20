# STM32F405 test-platform hardware note

Status: accepted production logical allocation and selected MCU GPIO map for the current vacuum-robot test platform. Physical wiring, electrical limits and safety-chain commissioning remain subject to bench verification.

## 1. Selected output allocation

The four-channel opto-isolated MOSFET module is allocated as follows:

| MOSFET channel | Load | STM32 control |
|---|---|---|
| CH1 | Main brush motor | PC2, digital ON/OFF |
| CH2 | Left + right side-brush motors connected in parallel | PC0, shared digital ON/OFF |
| CH3 | Vacuum motor, 12 V / approximately 0.5 A from its marking | PC6, TIM8_CH1 PWM with software soft-start ramp |
| CH4 | Not used for E-STOP | Actuator MOSFET module is powered directly from 4S1P; relay module receives Android-host USB VBUS +5 V and onboard driver, S is driven directly by PC1 |

The two side-brush motors are one logical and electrical actuator in this test platform. They start and stop together and, if PWM is later enabled for this channel, receive the same duty request. They are not independently addressable from STM32 or Android.

SUPERSEDED: CH4 does not switch the relay. The relay module receives Android-host USB VBUS +5 V through the physical NC E-STOP; PC1 connects directly to S. STM32 board logic remains powered from independent board VCC while USB CDC remains the data link. The onboard NPN Q1 (J3Y) is the coil driver. The relay NO power contact is in series with the battery feed to MAINBOARD. STM32 board logic remains powered from independent board VCC; USB CDC remains connected to Android as the data link. The physical NC E-STOP contact interrupts relay energization independently of MCU firmware.

The MOSFET module is not an H-bridge. Confirm the module's actual output topology and load polarity before connecting the motors. The side-brush motors must be wired in parallel to the same output channel; their mechanical mounting determines the required physical rotation directions.

## 2. Provisional STM32F405RGT6 pin map

| Pin | Peripheral / mode | Role |
|---|---|---|
| PA0/WKUP | TIM5_CH1, AF2, Input Capture | Left wheel optical encoder |
| PA1 | TIM5_CH2, AF2, Input Capture | Right wheel optical encoder |
| PA8 | TIM1_CH1, AF1, PWM | L298N ENA |
| PA7 | TIM3_CH2, AF2, PWM | L298N ENB |
| PA9 | Unassigned / available for a future function (e.g. USART1_TX, subject to configuration) |
| PB12 | GPIO output | L298N IN1 |
| PB13 | GPIO output | L298N IN2 |
| PB14 | GPIO output | L298N IN3 |
| PB15 | GPIO output | L298N IN4 |
| PC0 | GPIO output | MOSFET CH2, side brushes L+P |
| PC1 | GPIO output | ESTOP_RELAY_EN, 3.3 V direct command to relay-module S (default LOW) |
| PC2 | GPIO output | MOSFET CH1, main brush |
| PC13 | GPIO input, pull-down | `LOCAL_ARM_BTN`, onboard WeAct USER KEY; active HIGH when pressed through R5=330 Ω to VDD33 |
| PC6 | TIM8_CH1, AF3, PWM | MOSFET CH3, vacuum |
| PB10 | I2C2_SCL | Shared I2C bus |
| PB11 | I2C2_SDA | Shared I2C bus |
| PA11 | USB_OTG_FS_DM | USB CDC |
| PA12 | USB_OTG_FS_DP | USB CDC |

PA0/PA1 are selected because the WeAct 64-pin board schematic shows both signals on its edge headers and the STM32F405 alternate-function table maps them to TIM5_CH1/CH2. Verify the cable-to-header wiring on the assembled board before applying motor power.

The encoder output is active-low: the illuminated phototransistor conducts and pulls the signal to GND. Capture the falling edge. The external 4.7 kΩ pull-up to 3.3 V is present, so configure the MCU input without an internal pull-up/down.

### Timer bases

- TIM2 remains unchanged: internal clock, 1 MHz free-running 32-bit counter. It remains the existing monotonic timestamp source.
- TIM5: APB1 timer clock 84 MHz, prescaler 83, 1 MHz counter, 32-bit ARR, CH1/CH2 Input Capture. Both channels initially capture falling edges, direct input, DIV1, filter 0.
- TIM1: traction PWM on CH1/CH2. Initial CubeMX bench value 1 kHz is provisional and must be commissioned on the L298N/motors.
- TIM8: vacuum PWM on CH1. Initial CubeMX bench value 1 kHz is provisional and follows the opto-input switching assumption recorded for the MOSFET module. Verify actual module response before enabling PWM.

Do not convert TIM2 to encoder mode or reassign its counter. TIM5 is an independent timer resource.

## 2A. Local ARM input

The WeAct STM32F4 64-pin CoreBoard V1.1 schematic shows its onboard USER KEY connected between PC13 and VDD33 through R5=330 Ω. The project assigns PC13 as `LOCAL_ARM_BTN`, GPIO input with internal pull-down: released=LOW, pressed=HIGH. PC13 is input-only in this design. Firmware must debounce the signal, observe a stable released state after startup and accept only a fresh press edge. This input is not the physical E-STOP and does not directly drive the relay. The `.ioc` assignment is present; button sampling and ARM/recovery state-machine logic remain pending.

## 3. Current measurement and overload policy

- INA226 `0x41` (A1=GND, A0=VS) is assigned to main-brush current.
- INA226 `0x44` (A1=VS, A0=GND) is assigned to vacuum-motor current.
- Main-brush software overload/jam detection uses INA226 current samples with a configured startup blanking interval, filtering, persistence time and a latched fault.
- INA226 is supervisory telemetry, not a fast hardware short-circuit trip. Keep independent branch protection and physical power isolation.
- The side-brush pair and traction motors do not receive individual INA226 channels in this initial test platform. Do not display invented current values for them.

The R100 shunt is 0.1 ohm. INA226 shunt full scale ±81.92 mV corresponds to ±0.8192 A. Confirm the main-brush startup and running current remain inside that measurement range; range overflow invalidates the software threshold decision.

The vacuum motor receives a bounded PWM duty ramp at startup (soft-start). The duty-ramp duration and initial duty are commissioning parameters, not fixed safety values.

## 4. Firmware separation

The reusable motion controller remains platform-independent. All physical motor behavior, GPIO polarity, PWM, encoder acquisition, kinematics, current processing and local actuator faults belong in a vacuum-robot platform adapter and its drivers.

The future mower must use a separate platform adapter for its BLDC/ESC drive, Hall feedback, current shunts and mower-specific interlocks. Do not transfer the vacuum robot's L298N, optical encoder, motor or peripheral assumptions into the mower adapter.

Keep device-specific initialization and control outside `main.c`. Do not put actuator logic, kinematics, current thresholds or platform state machines in `main.c`. The current main entrypoint and USB/IMU transport path are outside this hardware-map change.

## 5. Proposed firmware module boundaries

```text
platforms/
├── vacuum_robot/
│   ├── robot_test_platform.c
│   ├── robot_test_platform.h
│   ├── robot_outputs.c
│   ├── robot_outputs.h
│   ├── robot_drive.c
│   ├── robot_drive.h
│   ├── robot_encoders.c
│   ├── robot_encoders.h
│   ├── robot_current.c
│   └── robot_current.h
└── mower/
    └── separate adapter and drivers (BLDC / Hall / current-shunt specific)

drivers/
├── ina226/
├── l298n/
└── mosfet_outputs/
```

The reusable `RobotMotionController` API must not include these platform-specific headers or HAL handles. Platform operations remain bounded and non-blocking. The hardware adapter translates generic body-velocity requests into this test chassis' wheel commands.

## 6. CubeMX change constraints

Preserve:
- STM32F405RGT6 / LQFP64;
- USB FS PA11/PA12, Device_Only;
- I2C2 PB10/PB11;
- TIM2 1 MHz / 32-bit;
- HSE 8 MHz, PLL 168 MHz SYSCLK, USB 48 MHz;
- SWD and oscillator pins.

The CubeMX file is a configuration source, not a place for application logic. Do not accept generated edits to `main.c`; platform initialization must be invoked through a dedicated platform/startup integration outside that file.

No motor output is enabled merely because CubeMX generated peripheral initialization. Keep outputs in their safe OFF state until the physical commissioning sequence passes.


## 7. E-STOP relay and INA226 I2C address additions

The current CubeMX allocation uses PC1 as ESTOP_RELAY_EN. LOW is the safe default; HIGH requests relay energization only after local ARM and safety interlocks are valid. PC1 connects directly to relay-module S; onboard NPN Q1 drives the coil. Module + receives Android-host USB VBUS +5 V through the physical NC E-STOP contact; module - connects to common logic GND. MOSFET-module CH4 is not used.

The physical E-STOP button must be a normally-closed contact in series with the relay coil supply, independent of STM32 firmware. The relay's normally-open power contact interrupts the battery feed to MAINBOARD. For the inspected WeAct STM32F4 CoreBoard V1.1, board VCC is separate from USB-C connector VBUS: SB3 is unpopulated, reverse-current protection is present, and the intended logic supply is external pack/regulator VCC while USB CDC remains connected to Android. The GPIO state is not relay-contact feedback. No automatic re-arm is permitted after STOP, E-STOP, reset or watchdog.

The existing hardware contract records the INA226 strap/address variants on I2C2 PB10/PB11:
- A1=GND, A0=VS (A0 jumper): 7-bit address `0x41`.
- A1=VS, A0=GND (A1 jumper): 7-bit address `0x44`.

Accepted logical mapping: INA226 `0x41` (A1=GND, A0=VS) = main-brush current; INA226 `0x44` (A1=VS, A0=GND) = vacuum-motor current. Confirm physical straps and run an I2C scan before firmware constants are committed.


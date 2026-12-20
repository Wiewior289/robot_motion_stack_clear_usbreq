# STM32 drive preset and event policy

Status: drive preset protocol and platform-independent resolution implemented. Physical motion execution is not yet commissioned.

## 1. Manual command model

Android sends semantic intent. STM32 owns the drive profile and all actuator outputs.

The additive application message is `DRIVE_PRESET` (type `0x14`). Existing `MOTION_COMMAND` body and its 28-byte application payload remain unchanged.

| PRESET_ID | Meaning | Local STM32 target |
|---:|---|---|
| 1 | FORWARD | +configured linear velocity, mm/s |
| 2 | BACKWARD | -configured reverse velocity, mm/s |
| 3 | TURN_LEFT | +configured angular velocity, mrad/s |
| 4 | TURN_RIGHT | -configured angular velocity, mrad/s |

The payload contains COMMAND_ID, PRESET_ID, RESERVED=0 and nonzero VALID_FOR_MS. The dispatcher maps the preset to an internal command value and places it in the existing bounded P1 motion slot. STOP remains P0. HEARTBEAT does not extend the command lease.

The four local profile values are in `RobotMotionControllerConfig`:
- `preset_forward_velocity_mm_s`
- `preset_reverse_velocity_mm_s`
- `preset_turn_rate_mrad_s`

The core refuses ARM if a preset is zero or exceeds the corresponding maximum. Host-test values are fixtures, not production settings.

The Android console should hold a direction command only while the user holds the button and refresh its lease using new command IDs. Releasing the button should submit STOP. The TX scheduler's pending direction slot may coalesce to the newest intent; it must never coalesce over STOP.

## 2. Important current integration boundary

The firmware application now initializes `RobotMotionController`, binds it to the bench dispatcher and vacuum-platform `RobotMotionPlatformOps`, and calls `RobotMotionController_Step()` from `RobotFirmwareApp_Service()`. This is a cooperative fail-closed binding, not a commissioned control loop: controller configuration is zero, the adapter is not initialized, dispatcher readiness remains false, and no production caller of `RobotMotionController_Arm()` exists.

Therefore a successful protocol decode or host-test dispatcher ACCEPTED result is not proof of motor execution. The controller path reaches the runtime state machine, but it cannot command an active platform output. No PWM/L298N output is attached or started by firmware.

The existing `robot_l298n_drive.c` is a low-level signed-duty driver. It does not provide wheel-speed regulation, odometry, encoder feedback, body-velocity kinematics or physical stopped-state validation.

## 3. Encoder and odometry limits

Current hardware notes report:
- wheel diameter: 61 mm;
- gear ratio: 48:1;
- optical slots: 15 per motor revolution;
- selected-edge count: nominally 720 pulses per wheel revolution;
- nominal circumference: approximately 191.64 mm;
- nominal scale: approximately 3.757 pulses/mm.

This gives approximately 751 pulses for 200 mm only as an uncalibrated geometric estimate. It is not a valid production target until rolling distance is measured on the assembled chassis under load. Wheel slip, tire compression, gearbox play and missed edges change the result.

The present `.ioc` configures TIM5 CH1/CH2 as falling-edge input capture on PA0/PA1 with a 1 MHz timer counter. It starts capture interrupts through `RobotWheelEncoder_Init()` during firmware initialization; it still does not feed an age-qualified wheel-speed estimator or closed-loop motion controller in the active runtime path. The single-channel sensors do not independently measure wheel direction. The adapter may infer direction from the commanded H-bridge state, while encoder pulses provide magnitude only.

A 45-degree in-place turn cannot be converted into wheel pulse targets until wheel track width and effective rolling circumference have been measured. Do not derive a turn distance from a guessed chassis width.

## 4. Intended control stack

`Android intent -> CZAR V1 -> ROBOT CONTROL LINK -> RobotControlDispatcher -> RobotMotionController -> RobotMotionPlatformOps -> vacuum platform adapter -> L298N / encoders / feedback`

The platform-independent controller owns motion state, limits, command lease, link watchdog and stop arbitration. The adapter owns:
- differential-drive kinematics;
- left/right velocity targets;
- H-bridge direction sequencing;
- PWM output;
- encoder pulse count and speed estimate;
- local speed regulators;
- measured body velocity and stopped-state feedback.

A change of chassis changes the adapter and profile, not the command decoder or generic controller.

## 5. Vacuum test-platform event policy proposal

This is a draft behavior table derived from the requested vacuum-robot behavior. It is not active code and not commissioned.

| Event / latch | Traction | Main brush | Side brushes | Vacuum | Resume condition |
|---|---|---|---|---|---|
| Directional impact candidate | No immediate output action | Keep running during validated escape | Keep running during validated escape | Keep running unless current/thermal fault | Only after event confirmation and bounded recovery completion |
| Impact front-right (example) | Reverse about 200 mm, pivot away about 45°, then resume previous command | Keep running | Keep running | Keep running | Original motion lease valid, feedback/interlocks valid, no higher-priority fault |
| Tilt latch | Stop traction | Stop | Stop | Policy still unresolved | Valid latch release plus explicit policy check and unexpired original motion lease |
| Lift latch | Stop | Stop | Stop | Stop | Lift latch released, all interlocks/feedback valid, and unexpired original motion lease; otherwise remain stopped |

The directional labels depend on the verified phone mounting and specific-force sign. The V2 detector's signed XYZ axis does not yet provide a fully validated external contact-side label. The eight-sector XY classifier is a later algorithmic stage.

## 6. Mower policy is separate

The mower must use a separate platform adapter and action policy. It is not a vacuum robot with one output renamed to blade.

Requested safety direction:
- tilt/lift stops traction and blade;
- blade restart is not automatic merely because a latch clears;
- restarting the blade requires a separate valid re-arm condition;
- mower-specific stop and interlock sequencing must be validated independently.

The vacuum platform's brush/vacuum policy must never be reused as the mower blade policy.

## 7. Event procedure execution model

Event automation will be implemented as a bounded sequence state machine, not as blocking delays inside the IMU callback:

1. receive event candidate;
2. validate sample/time and classify direction;
3. correlate with current motion, encoder, current and platform feedback;
4. arbitrate priority against STOP, lift, tilt, current and link faults;
5. select platform-specific action table;
6. execute one bounded phase (distance or angle target);
7. verify completion from encoder/feedback, not elapsed time alone;
8. resume only if the saved command lease is still valid and the policy permits it;
9. record completion, failure, timeout or cancellation.

An IMU peak is a candidate, not confirmation of a collision. A fault or STOP preempts recovery. A recovery sequence may not resurrect an expired command.

## 8. Remaining implementation slices

1. Keep ARM outside the Android protocol. V1 requires a deliberate local operator reset/re-arm action after the manual reset procedure; no Android command, HEARTBEAT, reconnect or event-latch clear may arm or resume motion. The local control is the WeAct board's built-in USER KEY on PC13 (`LOCAL_ARM_BTN`, active HIGH, GPIO input with pull-down). The `.ioc` assignment exists; firmware debounce, edge qualification and ARM invocation remain to be implemented. Direction presets must never implicitly arm the controller.
2. Extend the existing TIM5 input-capture interrupt path with pulse-count/period age validity and a wheel-speed estimator.
3. Build the closed-loop differential-drive adapter on `RobotL298nDrive`, including speed control and direction reversal sequencing.
4. Populate calibrated counts/mm, max speeds, turn rate and stop thresholds only after measurement.
5. Connect controller to the firmware service schedule while keeping the platform unavailable until feedback and interlocks are commissioned.
6. The PERIPHERAL_COMMAND/PERIPHERAL_STATUS messages and manager already exist. Implement the physical CH1/CH2/CH3 backend under STM32-local lease/interlock policy; keep the two side-brush motors as one PC0/CH2 actuator. CH4 is not used for E-STOP or as a normal peripheral actuator.
7. Add event sequence engine using explicit platform-specific policies; eight-sector XY classification is later and must have physical sign validation.


## Peripheral command integration status

The STM32 firmware path now decodes PERIPHERAL_COMMAND in RobotMotionBench, runs RobotPeripheralController and returns PERIPHERAL_STATUS. RobotFirmwareApp_Service calls the manager every loop so link loss, lease expiry and interlock loss are locally supervised.

The default bench backend deliberately reports the three physical peripheral actuators unavailable. Therefore CH1/CH2/CH3 commands return OUTPUT_STATE=UNKNOWN / REJECTED_BAD_STATE and no peripheral GPIO is toggled. This is intentional until the main-brush, shared side-brush pair and vacuum output drivers have commissioned polarity, feedback and interlocks. CH4 is unused. The E-STOP relay module is separate from the MOSFET actuator module; PC1 drives its S input directly and onboard Q1 drives the coil. The PC0 shared side-brush output is one logical actuator, not two independent channels.

The bench uses provisional software limits of 5 seconds maximum ON lease and 1.5 seconds link-watchdog timeout. They are bench defaults, not commissioned safety values. Review and measure them before enabling any physical channel.


## Hardware allocation update (2026-12-15)

The accepted production logical map assigns MOSFET CH1 main brush (PC2), CH2 side-brush pair (PC0), and CH3 vacuum PWM (PC6/TIM8_CH1). MOSFET CH4 is unused. The Songle relay module receives Android-host USB VBUS +5 V through the physical NC E-STOP contact; its - input connects to common logic GND and its S input is driven directly by PC1 `ESTOP_RELAY_EN` (3.3 V). The module's onboard Q1 drives the coil. The relay NO contact disconnects battery feed to MAINBOARD while STM32 logic remains powered from its independent always-on VCC supply.

INA226 `0x41` (A1=GND, A0=VS) measures main-brush current. INA226 `0x44` (A1=VS, A0=GND) measures vacuum-motor current. These are accepted logical assignments; physical strap/I2C scan and acquisition-driver integration remain open.

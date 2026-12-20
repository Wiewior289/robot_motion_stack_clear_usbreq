# Robot Test Console and Event Contract

Status: application and event-system contract for the next development stages. The Android manual-control console UI, PLATFORM TELEMETRY runtime and production event engine are not implemented. PERIPHERAL_COMMAND/PERIPHERAL_STATUS codecs, bench routing and generic manager do exist; the physical peripheral output backend remains unavailable/uncommissioned.

## 1. Purpose and stage boundaries

The work is split into three independently verifiable stages:

A. Hardware platform: schematic, wiring, assembly, electrical verification and commissioning.

B. Manual test console: STM32 platform adapter and an Android application used to exercise the hardware deliberately, observe feedback and diagnose failures.

C. Event-driven automation: deterministic local event classification and response procedures on STM32.

YOLO11s/perception integration is later and must not be used as a prerequisite for validating the manual platform. The test console is not the final mower autonomy application.

The test console must make the real execution path observable. It is not a substitute for STM32-local control, interlocks or stop behavior.

## 2. Responsibility split

### Android / Exynos Test Console

Android owns:
- human interface and manual test requests;
- display of STM32 state, command acknowledgement and measured telemetry;
- display of peripheral state and current measurements;
- communication diagnostics, counters and event history;
- export of test-session logs.

Android does not own:
- motor PWM generation or commutation;
- wheel-speed regulation;
- final direction-change sequencing;
- current-limit enforcement;
- physical stopped-state determination;
- local fault response or final emergency-stop decision;
- autonomous event recovery.

A UI command is a request. Its acceptance and execution state are reported by STM32.

### STM32

STM32 owns:
- command validation and state permission;
- the motion state machine and platform adapter;
- local stop behavior and stopped-state validation;
- local ARM, feedback/interlock evaluation and E-STOP relay permit;
- traction and peripheral outputs;
- local interlocks and fault latching;
- current/encoder acquisition and derived motion feedback;
- event classification and event/action execution in the later automation stage;
- link watchdog and command lease.

The Android connection, camera, YOLO process and UI must never be required for STM32 to stop the platform safely.

## 3. Android Test Console screens

The first manual-control console is an additional tab in the existing Android USB Probe application at `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe`. It must remain a separate screen/tab from the current diagnostic/IMU screen, with independent UI state and lifecycle. Reuse the existing USB service, TX Owner, response dispatcher and protocol module; do not create a second USB connection or writer. The Motion Probe application remains a separate IMU acquisition/CSV tool.

### 3.1 Manual

Purpose: controlled operator-driven actuation.

Required controls:
- directional pad: forward, reverse, rotate left, rotate right;
- STOP, visually distinct and always available while a session is active;
- adjustable bounded linear and angular setpoints;
- selectable command validity within STM32-configured limits;
- ON/OFF requests for main brush, the shared side-brush pair (one GPIO), and vacuum;
- vacuum PWM request with bounded soft-start if the hardware adapter reports support;
- explicit display of command result, active command ID and current STM32 motion state.

Directional buttons produce body-velocity requests. They do not map directly to raw PWM or H-bridge input pins.

The UI must distinguish:
- button/request currently held or requested;
- command offered to the Android scheduler;
- command transmitted;
- STM32 response received and correlated;
- command accepted/rejected;
- STM32 state showing execution or completed stop.

The UI must not display a command as physically executed merely because the USB write completed or a CZAR ACK was received.

### 3.2 Telemetry

Display the latest valid STM32 snapshot and its age:
- motion state and armed/readiness state;
- active command ID and command age/remaining lease, if reported;
- requested body velocity;
- measured body velocity;
- left/right wheel pulse counts, speed and feedback validity;
- estimated distance and its calibration status;
- motor/peripheral current values with validity and measurement age;
- interlock state and fault flags;
- local stop state and stopped-feedback indication.

Distance derived from the current single-channel optical encoder is an estimate. Direction is inferred from the commanded driver direction unless the hardware later adds independent direction sensing. The UI must label that limitation and must not present inferred direction as measured quadrature feedback.

The current ROBOT CONTROL LINK V1 MOTION_STATUS body contains only command correlation/result, motion state, status flags, active command ID and fault flags. It does not contain encoder counts, wheel speeds, INA226 readings, per-peripheral state or detailed interlock telemetry. Do not overload reserved fields or change the frozen body layout to make the screen appear complete. PLATFORM_TELEMETRY V1 currently carries traction/encoder state, validity/age, interlocks and aggregate fault flags. It does not contain INA226 current or per-peripheral state fields; the UI must show those items as unavailable until a separate contract and acquisition/backend paths exist.

Detailed telemetry is defined by the additive polled contract `protocol/PLATFORM_TELEMETRY_V1.md`: Android sends PLATFORM_TELEMETRY_REQUEST (0x15), STM32 returns correlated PLATFORM_TELEMETRY (0x16). The body layout and literal vectors are specified in `protocol/PLATFORM_TELEMETRY_V1_GOLDEN_VECTORS.md`; C/Java codecs and runtime integration remain outstanding. Polling is P2 and uses the existing single TX Owner. The existing CZAR V1 and core IMU_BATCH/MOTION_RESULT layouts remain unchanged.

### 3.3 Peripherals

Display the physical actuators separately:
- main brush (MOSFET CH1, STM32 PC2);
- side-brush pair L+P as one shared actuator (MOSFET CH2, STM32 PC0);
- vacuum (MOSFET CH3, STM32 PC6/TIM8_CH1).

MOSFET-module CH4 is not used for E-STOP and is not an operator actuator. STM32 PC1 `ESTOP_RELAY_EN` connects directly to the Songle relay-module S input; the module contains its own NPN coil driver. The relay module + receives Android-host USB VBUS +5 V through the physical NC E-STOP contact, module - connects to common logic GND, and PC1 drives S directly. The relay NO power contact disconnects battery feed to MAINBOARD; STM32 logic remains powered from its independent always-on VCC supply. The physical NC E-STOP contact interrupts relay energization independently of MCU. PC1 is a command, not contact feedback.

Represent both side-brush motors as one actuator only. PC0 (SIDE_BRUSHES_EN) drives the shared CH2 output; both motors are connected in parallel and always switch together. There are no separate left/right command IDs, states or controls. CH4 is not assigned to E-STOP and is not exposed as an ordinary actuator control. Show current measurement validity/value only where a sensor exists: INA226 `0x41` (A1=GND, A0=VS) measures main-brush current and INA226 `0x44` (A1=VS, A0=GND) measures vacuum-motor current. Do not synthesize per-motor current values for the side-brush pair.

A requested state and an actual output state are different values. The UI must not assume a relay/MOSFET changed state merely because the request was accepted.

PWM controls must show the requested value and the applied value separately if the adapter reports both. PWM frequency, scaling and allowed duty range are hardware commissioning parameters, not Android assumptions.

### 3.4 Events

Display an append-only session view of event records received from STM32:
- event ID and event type;
- local STM32 timestamp;
- event source and validity;
- motion state at trigger time;
- related command ID;
- severity/result;
- action/recovery state and completion or failure reason, when applicable.

An event displayed by Android is a record of STM32 classification. Android does not independently convert a UI observation into a safety event.

### 3.5 Configuration

Show only configuration values that STM32 reports as active or accepts through an explicit configuration command:
- linear/angular velocity limits;
- command lease limit;
- watchdog configuration/status;
- encoder scale and wheel geometry calibration;
- current thresholds and persistence settings;
- event classifier thresholds and timing windows;
- peripheral PWM limits.

Every value must carry a source/status marker: compiled default, configured value, measured calibration, or not commissioned. Editing a displayed value must not imply it has been applied.

### 3.6 Diagnostics

Display:
- USB connection/session state;
- transport request/response counters;
- application message and command IDs;
- command acceptance/rejection result;
- heartbeat counter and last valid heartbeat age;
- command lease state;
- RX/TX queue depth and overflow/drop counters where exposed;
- parser/CRC/application decode errors;
- encoder signal validity and stale-feedback counters;
- I2C/INA226 read errors;
- local fault flags and reset eligibility.

CSV/session export belongs to Android diagnostics and must not run in STM32 control timing paths.

## 4. Existing protocol boundary

The current repository defines:
- frozen CZAR V1 transport framing;
- ROBOT MOTION application payload V1 for IMU_BATCH and MOTION_RESULT;
- ROBOT CONTROL LINK V1 message definitions for HEARTBEAT, MOTION_COMMAND/MOTION_STATUS, DRIVE_PRESET and PERIPHERAL_COMMAND/PERIPHERAL_STATUS;
- P0 STOP, P1 SET_MOTION/HEARTBEAT and P2 telemetry scheduling rules;
- command ID replay handling and separate link watchdog / command lease semantics.

The outer CZAR envelope remains unchanged. Application message IDs, command IDs and CZAR frame sequence numbers are separate identifiers and must not be conflated.

The current Android transport design has one TX owner and one completion dispatcher. Existing USB request buffer ownership and completion rules remain in force. The console must use the existing transport owner; UI callbacks and actuator producers must not perform USB operations directly.

The current CZAR diagnostic/bench integration and single-outstanding-request behavior are not proof that the final combined control and telemetry traffic budget is sufficient. The Android USB Probe already has HEARTBEAT and STOP/SET_MOTION producers, but no manual motion-control tab. Measure scheduling and response latency before increasing concurrency or changing transport ownership.

## 5. Manual control command semantics

### 5.1 SET_MOTION

Use the existing ROBOT CONTROL LINK V1 MOTION_COMMAND / SET_MOTION:
- linear velocity in mm/s;
- angular velocity in mrad/s;
- bounded VALID_FOR_MS;
- unique session-scoped COMMAND_ID;
- Android application MESSAGE_ID independent of COMMAND_ID.

STM32 checks state, interlocks, ranges, command freshness and lease before applying a target.

A new target supersedes an older pending target only according to the existing bounded dispatcher policy. A command already consumed by the controller is governed by the STM32 state machine.

Changing the sign of a requested velocity is not permission to reverse motor outputs immediately. Controlled direction change belongs to the platform adapter/controller behavior and must be commissioned on the physical chassis.

### 5.2 STOP

Use the existing P0 MOTION_COMMAND / STOP:
- zero linear and angular velocity;
- VALID_FOR_MS = 0;
- STOP cannot be replaced by SET_MOTION while pending;
- pending motion requests are cleared by STOP.

STOP acceptance is not physical stop completion. Android must continue displaying STOPPING until STM32 reports the commissioned stopped condition or a fault. A transport ACK is not a motion acknowledgement, and a MOTION_STATUS ACCEPTED result is not proof that the wheels have stopped.

Android does not directly operate the E-STOP relay. STM32 owns the local STOP/fault/lease decision and relay permit based on local FB and interlocks. The accepted block-level power path is Android-host USB VBUS +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly; relay NO contact disconnects battery feed to MAINBOARD while STM32 logic remains powered from its independent always-on VCC supply. A physical NC E-STOP contact interrupts relay energization independently of MCU. A missing STOP confirmation must be reported as unconfirmed by Android; it does not authorize Android to bypass STM32 and toggle actuator outputs.

### 5.3 HEARTBEAT and command lease

Heartbeat and motion command freshness remain separate:
- HEARTBEAT refreshes link liveness only after valid, newer heartbeat counter progression;
- SET_MOTION starts/refreshes its lease only when a new valid command is accepted;
- heartbeat never extends command lease;
- duplicate/stale frames or command IDs must not refresh either mechanism;
- a reconnect or heartbeat alone must not re-arm or resume previous motion.

Timeout values remain commissioning parameters. Do not copy bench heartbeat cadence into a safety timeout without measured timing analysis.

## 6. Peripheral command contract boundary

The ROBOT CONTROL LINK V1 contract defines PERIPHERAL_COMMAND (0x12) and PERIPHERAL_STATUS (0x13). The message bodies and semantics are specified in `protocol/ROBOT_CONTROL_LINK_V1.md`; the current bench routes them through `RobotPeripheralController`, whose default backend deliberately reports channels unavailable until the physical backend is commissioned. Do not encode peripheral state in reserved MOTION_COMMAND bits or MOTION_STATUS flags.

That future message must define:
- actuator/channel identifier;
- requested mode (OFF, ON or PWM where supported);
- requested value and units;
- command/message correlation;
- allowed range and state/interlock permission;
- acknowledgement versus applied-output feedback;
- timeout, stale-command and fault behavior.

The STM32 adapter remains the only owner of the MOSFET module inputs. Android must never control those pins directly.

## 7. Event system: STM32-local deterministic execution

The event engine is a later stage, separate from the manual console. It must not be implemented by Android UI callbacks or depend on YOLO inference timing.

An event is interpreted against the motion context active when it occurred. The minimum event context is:
- STM32 local monotonic timestamp;
- current motion state and active command ID;
- commanded body velocity or wheel setpoints;
- left/right wheel speed and direction validity;
- left/right motor current where measured;
- IMU sample timestamp, STM32 receive timestamp, values and validity;
- latest vision observation reference/age/confidence when vision is eventually connected;
- trigger source, peak, duration and classifier result.

Android SensorEvent timestamps and STM32 TIM2 timestamps are independent clock domains. Preserve both and the STM32 receive time. Never subtract values from these clock domains as if synchronized.

### 7.1 Event processing stages

The implementation must keep these stages explicit:
1. acquisition and validity checks;
2. event candidate detection;
3. correlation with motion state and independent sensor context;
4. classification;
5. priority arbitration;
6. action selection;
7. bounded action execution;
8. completion/failure recording.

A single IMU acceleration peak is not sufficient to declare a confirmed collision. A wheel encoder reporting RPM is not proof of ground speed. Vision detections are observations with age/confidence, not direct motor commands.

### 7.2 Priority and cancellation

Safety priority is local and deterministic:
- hardware emergency/fault and confirmed collision take precedence over nominal motion and recovery;
- collision during slip recovery cancels recovery and executes collision-stop policy;
- invalid/stale sensor data must not be silently treated as a valid zero measurement;
- Android-link loss revokes remote motion authority and enters the locally commissioned safe state;
- an event action must not bypass actuator interlocks or fault latches.

The exact numerical thresholds, persistence windows, action sequence and retry limits are platform-specific commissioning data. They are not guessed in this document.

### 7.3 Action procedure contract

Every multi-step event response must define, before implementation:
- entry conditions;
- state(s) in which it is permitted;
- priority and preemption rules;
- exact requested actuator/body action;
- speed and displacement/time bounds;
- completion condition based on feedback, not command issuance alone;
- phase timeout;
- maximum retries;
- cancellation conditions;
- terminal state;
- event/action result record;
- behavior when required feedback is invalid or stale.

A procedure must terminate in a known safe state on timeout or failed feedback. It must not wait indefinitely, repeat indefinitely or resume a previous command implicitly.

The detailed behavior already developed for the mower project must be transcribed into a dedicated event/action table from its established requirements and tests. This contract defines the required structure; it does not invent or replace those mower-specific decisions.

## 8. Event register and history

STM32 owns the authoritative event/action state. Android holds a diagnostic copy for display and export.

Each event record should contain, at minimum:
- event sequence/ID;
- event code;
- timestamp in STM32 clock domain;
- source and validity flags;
- motion state and command ID at trigger;
- classifier result and relevant measured features;
- selected action/procedure ID;
- action phase and result;
- fault/cancellation/timeout reason.

The STM32 event/sample history must be bounded. On overflow, the system must expose a loss counter or discontinuity marker. It must not block the motion-control task to preserve diagnostic history.

Android's event list is not the authoritative control register and cannot clear STM32 fault/event latches by deleting a row from the UI.

## 9. Test and acceptance sequence

### Stage B: manual test console

1. Build and install the console without enabling traction outputs.
2. Verify USB connection, session changes, heartbeat and message correlation.
3. Verify that invalid, stale, duplicate and out-of-range commands are rejected.
4. Verify P0 STOP priority and cancellation of pending SET_MOTION.
5. Verify the console distinguishes transport completion, command acceptance and physical execution.
6. Verify telemetry validity/age and visible counter increments under induced communication loss.
7. Test main brush, the side-brush pair as one combined actuator, and vacuum on their respective MOSFET channels with the chassis supported and a physical power cutoff reachable.
8. Verify encoder counts, direction-inference labeling, speed and distance against an independent reference.
9. Verify INA226 values against a reference instrument and record measurement error.
10. Verify local stop, stopped feedback, watchdog and command-lease behavior before free movement.

### Stage C: event engine

1. Host-test classifier math, boundaries, wraparound and priority arbitration with deterministic synthetic inputs.
2. Replay recorded sensor/feedback traces with expected event/action results.
3. Test stale/missing sensor data and ring overflow.
4. Test event preemption, especially collision/fault during an active recovery procedure.
5. Test every phase timeout and every terminal failure state.
6. Verify no action is considered complete from a setpoint alone.
7. Commission thresholds and timings on the actual platform at low energy and constrained speed.
8. Keep YOLO11s disconnected until the manual platform and local event contracts pass independently.

## 10. Explicit non-goals

This contract does not:
- modify CZAR V1 framing or CRC;
- modify frozen ROBOT MOTION payload V1 fields or golden vectors;
- redefine ROBOT CONTROL LINK V1 fields in place;
- claim that detailed encoder/current/interlock telemetry messages already exist (PERIPHERAL_COMMAND/PERIPHERAL_STATUS are defined, but detailed sensor telemetry is still outstanding);
- make Android the safety controller;
- add mower blade control to the vacuum test platform;
- invent mower collision/slip recovery sequences or thresholds;
- integrate YOLO11s into the manual commissioning application;
- authorize free-running motor tests before hardware commissioning.

New application message types or incompatible field changes require their own protocol revision, codecs and literal golden vectors. The Java and C implementations must be tested against the same independent vectors.


## 8. Accepted hardware ownership update (2026-12-15)

The production logical output map is PC0 -> MOSFET CH2 shared side-brush pair; PC1 `ESTOP_RELAY_EN` -> relay-module S directly (onboard Q1 drives the coil); PC2 -> MOSFET CH1 main brush; PC6/TIM8_CH1 -> MOSFET CH3 vacuum. MOSFET-module CH4 is not used for E-STOP or exposed as an actuator. INA226 `0x41` is assigned to main-brush current and `0x44` to vacuum-motor current.

STM32 makes every final actuator acceptance decision using local FB, interlocks, local ARM, command/session freshness, lease and fault state. Android submits bounded requests and timestamped observations only. The relay's NO contact disconnects the battery feed to MAINBOARD; STM32 logic remains powered from its independent always-on VCC supply. The physical NC E-STOP contact interrupts coil power independently of MCU. The selected relay hardware is the Songle SRD-05VDC-SL-C module. Its onboard driver is controlled directly by PC1 on S; its DC/inductive-load suitability for the actual MAINBOARD feed remains a commissioning check.
## 9. Event confirmation and post-relay voltage feedback update (2026-12-15)

Frame-derived events must use temporal confirmation rather than a single detection. The agreed visual-anomaly principle is persistence across multiple frames. If the visual tracking reference is lost, acquire a new reference and require consistent observations against it before confirming the anomaly. The exact frame count, N-of-M rule, time window, confidence threshold and reacquisition criteria are not frozen.

YOLO object detection is not visual odometry. YOLO supplies object/class/box observations; visual odometry is a separate tracking/motion-estimation stage and is deferred until the Exynos 9810 PCB/camera have their final physical mounting angle. A future command-versus-visual-motion contradiction is a supervisory anomaly candidate only. It must use fresh observations and preserve command ID, frame/reference identity, sequence and timestamp domains. STM32 retains final stop/latch authority. No VISION_EVENT schema or numeric event ID is defined here.

Lift/tip and strong impact remain separate event classes. Lift/tip is latched until explicit local re-arm; accelerometer data does not directly measure static height. Impact classification must use a signed XYZ/gyro window and validated mounting/sign convention. Numeric thresholds and confirmation windows remain commissioning/design inputs, not invented constants.

The INA226 VBUS inputs are intended to monitor the common MAINBOARD bus downstream of the relay contact, with INA226 VCC/I2C powered from the always-on STM32 board VCC domain, independent of USB-C connector VBUS. This is post-relay bus-voltage feedback, not relay auxiliary-contact feedback. It does not prove mechanical contact position. The separate INA226 VBUS-sense wiring, common-node topology and discharge/backfeed behavior remain uncommissioned. This does not refer to the already confirmed WeAct board USB-C connector VBUS/VCC isolation.

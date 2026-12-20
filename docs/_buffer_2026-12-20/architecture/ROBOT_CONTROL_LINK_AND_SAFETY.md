# Robot control, Android link and safety architecture

Status: system ownership and safety architecture; control-link runtime has partial integration. The firmware-owned Motion Controller is bound to the dispatcher and stepped cooperatively, but the platform adapter Init and single-cycle Service are not called in the firmware runtime. Physical motion/safety remain fail-closed and uncommissioned.

This document records system-level ownership and safety requirements. The normative message contract is `protocol/ROBOT_CONTROL_LINK_V1.md`. Runtime source integration must not be confused with configured/qualified physical behavior.

## 1. Responsibility split

### STM32F405: deterministic motion and safety owner

STM32 owns every time-critical and safety-critical action:

- motor PWM / enable outputs and the low-level motor-control loop;
- wheel speed feedback from the current single-channel optical encoder inputs (the vacuum test platform; no quadrature direction measurement);
- motor-current supervision through the assigned INA226 channels on the vacuum test platform;
- current motion state, commanded setpoints and motion-state transitions;
- event/action table and local event classification using local and received data;
- slip-recovery procedure;
- collision response;
- blade and traction stop interlocks;
- Android-link watchdog, command lease and safe standby transition.

STM32 must remain able to stop the blade and traction motors without Android, YOLO, USB, or a host-side decision. A valid Android frame may request a movement or change its target; it must never directly control PWM timing or bypass STM32 safety checks.

### Android / Exynos: perception and motion intent

Android is the non-deterministic perception and planning side:

- provides timestamped IMU samples;
- runs YOLO11 and reports obstacle detections / vision observations;
- combines perception into a high-level motion intent;
- sends or refreshes motion commands with explicit validity;
- sends a heartbeat independently of camera inference and image-processing cadence.

Android is not the owner of motor commutation, PWM, wheel-speed control, current protection, collision-stop execution, or the final safety decision.

## 2. STM32 motion context

An event must be interpreted against the motion state active when it happened. The minimum context for an event record is:

- current STM32 motion state (for example: standby, straight drive, turn, direction change, slip recovery);
- commanded linear/angular motion or wheel setpoints;
- left/right optical pulse-derived wheel-speed estimates; direction is inferred from the H-bridge command;
- available motor-current measurements and validity/age (INA226 channels are assigned to main brush and vacuum only; traction current is not assigned);
- latest accepted Android command ID and its age;
- IMU measurement timestamp, local receive timestamp, acceleration, angular rate and orientation sample/validity;
- latest YOLO observation timestamp, class/track identifier and confidence, when present;
- event trigger, peak, duration and classifier result.

A threshold calibrated for straight travel must not be blindly reused during a turn. Expected response and event limits are state-dependent. The table is evaluated on STM32, not in an Android callback.

## 3. Event/action policy

The following table is a policy baseline. It defines ownership and required outcomes, not numerical thresholds or final motor-driver sequences.

| Event / condition | STM32 response | Notes |
|---|---|---|
| Normal straight drive | Continue deterministic speed control | Compare feedback against the straight-drive envelope |
| Turn / direction change | Use turn-specific expected motion | Account for expected yaw and lateral acceleration |
| Wheel slip candidate | Run a bounded local recovery procedure | Do not wait for Android to invent the recovery; exact release/retry sequence remains a commissioning item |
| Collision confirmed | Stop blade and stop traction drive | Required outcome; exact electrical stop/brake sequence must be validated on hardware |
| YOLO obstacle observation | Apply the state-table obstacle policy | Treat it as an observation with age/confidence, not a motor command |
| IMU impact / abnormal tilt | Raise an event candidate and correlate with optical encoder/current-sensor/motion context | A single acceleration peak is not sufficient to declare a collision |
| Android heartbeat timeout | Revoke remote motion authority and enter safe standby | Disable blade; stop traction using the locally validated stop mode |
| Motion-command lease expired | Do not continue the previous motion command | Heartbeat must not extend an expired motion command |
| Invalid / stale / duplicate frame | Reject it and do not refresh watchdog or command lease | CRC validity alone is insufficient |
| Local motor-driver / over-current fault | Enter local fault handling without Android | Exact limits and latching/reset policy are hardware-specific |

Safety priority must be deterministic. Hardware emergency/fault and confirmed collision take precedence over recovery and nominal motion. A collision during slip recovery cancels recovery and executes collision stop.

The exact blade policy during slip recovery is not specified yet. Until that policy is selected and tested, the recovery routine must not infer permission to keep the blade enabled.

## 4. Slip estimation: use residuals, not one threshold

For a differential drive with track width B, wheel feedback gives:

- `v_expected = (v_right + v_left) / 2`
- `omega_expected = (v_right - v_left) / B`

STM32 compares expected body motion with independent observations:

- wheel-speed estimates from single-channel optical pulse sensors;
- angular rate from the IMU gyroscope;
- acceleration / orientation from the IMU;
- motor current as a load/torque proxy;
- vision observations, and later visual odometry only if it is actually implemented and validated.

A wheel can spin while its optical pulse sensor reports a plausible or even high RPM. Therefore encoder RPM alone is not evidence of ground speed. The single-channel sensor does not independently measure direction; direction is inferred from the commanded H-bridge state. IMU yaw/acceleration and other independent observations help identify disagreement, but do not by themselves prove wheel slip. Thresholds and persistence windows must be calibrated on the actual chassis, tires, grass, soil and slope.

## 5. Ring-buffer responsibilities

There are different buffers for different jobs. They must not be conflated.

### Android sensor history

The existing `android_imu_probe` module keeps a raw per-sensor ring buffer (the Motion Probe app currently configures 2,048 samples per requested sensor). It is used for:

- retaining the lead-in before an event trigger;
- preserving raw samples for diagnosis and offline classification;
- creating a bounded pre-event / post-event batch if the transport contract later needs it;
- counting overwritten samples.

A useful event window should include several hundred milliseconds before the trigger and a configurable post-trigger tail. The current 2,048-sample capacity is a storage capacity, not a claim that the full buffer must be transmitted for every event.

### Existing STM32 USB receive ring

The current `usbd_cdc_if.c` has a 4,096-byte USB RX byte ring with 4,095 usable bytes. This is a transport byte buffer, not an IMU sample history. Overflow is latched as a stream discontinuity and the CZAR parser is reset before subsequent bytes are consumed.

### Target STM32 motion/event history

A separate bounded sample/event ring is required in the future firmware. It should correlate received IMU data with STM32-local data at the time of receipt:

- STM32 local monotonic timestamp;
- Android sensor event timestamp (kept as a separate clock domain);
- frame/session/sequence and sensor sample sequence;
- active motion state and accepted command ID;
- wheel setpoints and optical pulse-derived wheel-speed estimates;
- available INA226 current samples (main brush and vacuum only; traction current is not assigned);
- IMU values and validity flags;
- vision event reference / age where available.

The STM32 ring must be written by bounded, deterministic code. USB parsing, image inference, CSV logging and blocking disk/network operations must not run in the motor-control timing path.

### Timestamp rule

Android `SensorEvent.timestamp` and STM32 TIM2 time are different clock domains. Store both, plus STM32 receive time. Do not subtract one clock from the other or compare them as if synchronized.

CZAR V1 `ANDROID_TX_NS` is the Android frame-send timestamp, not the timestamp of the IMU sample inside the payload. A future IMU payload must carry the original per-sample event timestamp and a sample sequence/loss indication. Clock-offset/synchronization is a separate design task.

## 6. Existing CZAR V1 boundary

The canonical wire contract is `protocol/CZAR_V1.md`. It is frozen and remains unchanged.

It already provides:

- MAGIC, VERSION and REQUEST/RESPONSE type;
- SESSION_ID and per-frame SEQUENCE;
- bounded PAYLOAD_LEN;
- Android transmit timestamp and STM32 receive/transmit timestamps;
- CRC-32/ISO-HDLC over VERSION through the last payload byte;
- little-endian fields and byte-exact golden vectors.

Important current boundary: CZAR V1 defines transport framing, transaction identity, integrity and ACK only. Application semantics are defined separately in ROBOT MOTION PAYLOAD V1 and ROBOT CONTROL LINK V1. The current control-link contract includes HEARTBEAT, MOTION_COMMAND/MOTION_STATUS, DRIVE_PRESET and PERIPHERAL_COMMAND/PERIPHERAL_STATUS. VISION_EVENT remains incomplete and is not an actuator command. The diagnostic bench path and physical motion execution path remain separate.

Do not insert undocumented meanings into the existing diagnostic payload and do not change its golden vectors. The application payload contracts are already maintained separately inside the CZAR V1 PAYLOAD field. Do not modify the frozen CZAR envelope or existing payload golden vectors when adding application semantics.

## 7. Requirements already captured by the application payload contract (reference)

The application contract must define distinct logical message kinds, at minimum:

- `MOTION_COMMAND`: high-level intent / mode and requested body motion; STM32 maps it into wheel setpoints and applies local limits;
- `HEARTBEAT`: Android/link liveness, independent of YOLO and camera frame rate;
- `IMU_BATCH`: raw or explicitly defined scaled sensor samples, with event timestamps, per-stream sequence and validity;
- `VISION_EVENT`: obstacle observation with class/track, confidence and observation age;
- `MOTION_STATUS`: acknowledgement, accepted command ID, current STM32 state and fault/event status.

The byte-level message contracts and codec/golden-vector status are maintained in `protocol/ROBOT_CONTROL_LINK_V1.md` and `protocol/ROBOT_MOTION_PAYLOAD_V1.md`. Do not create a parallel payload format in this architecture note.

Every command-bearing payload must define:

- payload schema version and message kind;
- command ID in addition to the outer frame sequence;
- motion mode and units / coordinate convention;
- requested body setpoints (prefer SI linear velocity and angular velocity over raw PWM);
- a bounded `valid_for_ms` command lease;
- explicit stop / safe-state request semantics;
- semantic range checks and applicable STM32 state-table permission.

The command lease is measured by STM32 from the time a complete, valid command is accepted, using STM32's local timer. Do not compare Android monotonic nanoseconds directly with STM32 microseconds. A duplicate or out-of-order command must not renew the lease.

The outer CZAR CRC protects the whole application payload in transit. Acceptance still requires valid frame structure, CRC, current session, expected sequence policy, valid payload version/type, valid ranges and unexpired command lease. CRC detects accidental corruption; it is not authentication.

## 8. Heartbeat, watchdog and standby

Heartbeat and motion-command freshness are two separate mechanisms:

1. **Link watchdog** answers: is the Android controller still communicating?
2. **Command lease** answers: is the current movement instruction still authorized to execute?

A heartbeat may refresh the link watchdog only after complete frame and payload validation. It must not extend the motion-command lease. A command may refresh its lease only when it is new, valid, in range and accepted by the STM32 state machine.

Heartbeat generation must not depend on YOLO inference completion, camera delivery, CSV writes, UI refresh or a blocking operation. The Android link task must have bounded scheduling and must report missed sends. STM32 uses its own timer; loss of heartbeat or command expiry causes a local transition to safe standby.

Safe standby baseline on Android-link loss:

- revoke remote motion authority;
- disable the blade output;
- stop traction through a validated local stop mode;
- reject stale commands until a new session/arming procedure succeeds;
- retain fault and event diagnostics.

A new connection or heartbeat alone must not automatically restart the blade or resume the last movement. Arming/restart conditions must be explicit and local safety interlocks must pass.

Heartbeat period, watchdog timeout, command lease maximum and stop timing are commissioning parameters. They are intentionally not assigned guessed numbers here.

## 9. Data validity and scheduling

- The IMU sample timestamp is the sensor event time, not the callback or USB send time.
- Each sensor stream needs its own sample sequence or an unambiguous batch ordering rule.
- Missing samples, ring overwrites, rejected frames and USB RX overflows must be observable counters.
- Newer commands supersede older commands; stale commands must never be replayed after reconnect.
- Vision observations require capture timestamp/age and confidence; a stale obstacle box is not a current observation.
- Safety events are evaluated on STM32 with deterministic priority and bounded execution time.
- High-rate IMU data must not starve command/heartbeat handling. Scheduling/aggregation and maximum batch age must be measured before selecting the final payload layout.

The present stop-and-wait diagnostic transport is not yet evidence that the target IMU + vision + command traffic schedule will meet real-time deadlines. A measured traffic budget and scheduling policy are required before production control is enabled.

## 10. Current implementation versus target

Implemented in the repository today:

- Android IMU acquisition, per-sensor history and bounded asynchronous CSV capture;
- current Android USB Probe IMU batch producer, HEARTBEAT producer and STOP/SET_MOTION request producers;
- Android USB Host / CDC transport with one TX owner and one USB completion dispatcher;
- frozen CZAR V1 framing, CRC, incremental parser and diagnostic stop-and-wait response;
- core Robot Motion and ROBOT CONTROL LINK Java/C codecs, router, dispatcher command slots,
  heartbeat freshness, replay protection, lease/watchdog and host tests;
- STM32 IMU_BATCH detector and MOTION_RESULT V1/V2 diagnostic response paths;
- firmware-owned RobotMotionController initialization, dispatcher binding and cooperative
  `RobotMotionController_Step()` call from `RobotFirmwareApp_Service()`;
- vacuum-platform adapter callback bridge and separate single-cycle traction-service source
  (`robot_stm32_vacuum_traction_service.c`), with host-test fixture;
- HAL-independent fixed-phase control scheduler primitive with host tests;
- passive service timing probe plus SERVICE_TIMING V1 C codec, vectors, bench route and Linux
  one-shot capture utility.

Current runtime/commissioning boundary:

- RobotMotionController config is zero and dispatcher readiness is false.
- The platform adapter is not initialized and its single-cycle traction Service function is
  not called from `RobotFirmwareApp_Service()`; no runtime ARM caller exists and PC13 has no
  application debounce/edge qualification path.
- The scheduler primitive is not integrated into the firmware service path; current controller
  Step cadence is the cooperative main-loop cadence, not a verified fixed-rate tick.
- L298N/PWM outputs are not attached or started. The relay-permit request API is not called.
- The default peripheral backend reports physical MOSFET channels unavailable.
- No INA226 acquisition driver is present in the active firmware tree; assigned current monitor
  addresses do not mean current measurement is implemented.
- No event-to-actuator procedure engine or production collision/slip recovery runtime exists.
- PLATFORM_TELEMETRY 0x15/0x16 has a wire contract and literal vectors, but codecs/runtime/UI
  are not implemented. SERVICE_TIMING 0x17/0x18 is a separate implemented diagnostic path;
  the Android app currently does not decode its response.
- Android manual motion-control UI is not implemented. ADB Wi-Fi/scrcpy are debug/UI channels,
  not part of the CZAR USB control path.

The repository therefore contains a substantial, host-testable control stack and a fail-closed
firmware runtime binding. It is not yet a commissioned robot motion controller. Keep Android as
request/perception/HMI and STM32 as the sole physical execution/safety authority.

## 11. Commissioning values still required

The following cannot be safely inferred from repository code or current IMU CSV experiments:

- wheel track width, wheel radius and encoder pulses/revolution;
- motor-driver enable/brake polarity and validated stop mode;
- assigned INA226 channel calibration/range/filtering for main brush and vacuum; traction current sensing is not assigned on the current test platform;
- maximum linear/angular velocity and acceleration/deceleration;
- collision thresholds and multi-sensor confirmation window;
- slip residual thresholds, persistence time, retry count and release maneuver;
- blade behavior during slip recovery;
- heartbeat period, link watchdog timeout and maximum command lease;
- IMU mounting transform, sensor-axis convention and game-rotation-vector alignment;
- frame/batch rates, maximum allowed sample age and USB traffic budget;
- explicit arming, fault-latch and manual-reset conditions.

These values belong in hardware-specific configuration and tests, not unexplained constants in the first firmware implementation.


## 15. Accepted vacuum-platform safety ownership (2026-12-15)

For the current differential-drive vacuum-robot test platform, Android is a request/observation source and HMI. STM32 owns final command acceptance/rejection and execution using local FB validity/age, local ARM, interlocks, command freshness/replay protection, command lease, link watchdog and fault latch. Android must not directly drive GPIO, PWM, L298N, MOSFET module inputs or the E-STOP relay.

Accepted output map: PC0 -> MOSFET CH2 (side-brush pair); PC1 `ESTOP_RELAY_EN` -> relay-module S input directly; onboard Q1 drives the coil; PC2 -> MOSFET CH1 (main brush); PC6/TIM8_CH1 -> MOSFET CH3 (vacuum). MOSFET-module CH4 is not used for E-STOP. INA226 `0x41` measures main-brush current; `0x44` measures vacuum-motor current. Traction and side-brush current measurement are not assigned.

Accepted E-STOP topology: Android-host USB VBUS +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly; relay NO power contact in series with battery feed to MAINBOARD. STM32 logic remains on its independent always-on VCC supply while MAINBOARD is disconnected; the inspected WeAct board has unpopulated SB3, separated connector USB VBUS/VCC and reverse-current protection. A physical NC E-STOP contact interrupts relay energization independently of MCU. No automatic re-arm. INA226 post-relay VBUS provides bus-voltage observation, not mechanical contact feedback. INA226 sense wiring and relay load suitability remain commissioning items.
## 16. Updated event-confirmation and vision boundary (2026-12-15)

The accepted event-processing rule is temporal: candidate observations must persist across multiple frames/samples before confirmation where the event source is frame-based. If a visual tracking reference is lost, acquire a new reference and require consistent observations against that new reference before confirming a motion anomaly. The exact frame count, N-of-M rule, time window, confidence threshold and reacquisition criteria are not frozen.

YOLO object detection is not visual odometry. YOLO detections provide object/class/box observations; visual odometry is a separate tracking and motion-estimation stage. A possible unexpected 360-degree rotation or contradiction between requested motion and estimated visual motion belongs to a future supervisory anomaly detector. It must compare age-qualified visual estimates with timestamped command history and available wheel/IMU feedback, preserve command IDs and timestamp/clock-domain metadata, and reject stale/lost-reference observations. STM32 retains final stop/latch authority.

Visual odometry is intentionally deferred until the Exynos 9810 PCB and camera have their final physical mounting angle. The immediate implementation sequence remains base hardware, local actuation and feedback first. No VISION_EVENT schema, numeric IDs or firmware implementation is added by this decision.

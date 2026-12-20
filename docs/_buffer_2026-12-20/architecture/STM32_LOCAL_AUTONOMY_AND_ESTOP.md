# STM32 local autonomy, command policy and E-STOP

Status: architecture contract for the test vacuum-robot platform. It defines responsibility and safety boundaries; timing values, relay wiring and actuator limits remain commissioning items.

## 1. Ownership

Android is not a motor controller. It is an operator/supervisor and a producer of timestamped sensor and vision observations. It may request a named motion preset or a bounded command with a lease. It must not directly control STM32 GPIO, PWM, bridge direction pins, MOSFET outputs or the E-STOP relay.

STM32 is authoritative for physical behavior. It validates requests, owns command/session/sequence state, checks leases and interlocks, executes local state machines, closes the motion loop from local feedback and decides safe behavior without Android.

## 2. Layered data path

```text
Android SensorManager / YOLO / operator
  -> timestamp + sequence + validity metadata
  -> bounded Android priority queues
  -> one USB TX owner / UsbRequest completion dispatcher
  -> USB CDC
  -> CZAR V1 frame parser, CRC, session/sequence and transport ACK
  -> bounded STM32 ingress and application decoder
  -> ROBOT CONTROL LINK V1 dispatcher
  -> local command/event policy table
  -> RobotMotionController / vacuum-robot platform adapter
  -> L298N / MOSFET peripheral backend / relay permit
  -> encoder, current and output-state feedback
  -> local status and timestamped telemetry back to Android
```

USB CDC owns byte transport only. CZAR V1 owns framing, integrity, transaction identity and transport-level ACK/retry. ROBOT CONTROL LINK V1 owns application message meaning and command policy inputs. RobotMotionController owns platform-independent motion state. The vacuum-robot adapter owns GPIO, PWM, encoder, current measurement and driver-specific behavior. STM32 local safety/event logic owns interlocks, event confirmation, latches, preemption and recovery. Android displays and requests; it does not own physical actuator state.

## 3. Acknowledgements and timestamps

Do not collapse these into one “success”:
1. USB transfer completion: host/device transfer completed.
2. CZAR ACK: matching transport transaction received.
3. Application ACCEPTED/REJECTED: STM32 decoded and evaluated the application request.
4. EXECUTING: local state machine began a defined procedure.
5. COMPLETED: local completion criteria were observed.
6. PHYSICALLY_STOPPED: local output disable plus measured wheel-speed/standstill criteria satisfied.

Preserve Android sensor event timestamp separately from Android callback time and STM32 receive time. Do not compare timestamps across clock domains without an explicit synchronization/offset model. STM32 TIM2 is the local monotonic timebase; use wrap-safe unsigned elapsed-time arithmetic.

## 4. Priority and queue policy

| Priority | Class | Policy |
|---|---|---|
| P0 | Hardware E-STOP / local fault / STOP | Never queued behind telemetry; latch immediately; preempt procedures and motion |
| P1 | Motion command, DISARM, peripheral OFF | Bounded control slot; stale requests rejected |
| P2 | HEARTBEAT / lease renewal | Small bounded slot; cannot overwrite STOP |
| P3 | IMU batches / vision observations | Bounded, age-checked; drop stale/oldest according to explicit policy |
| P4 | Diagnostics / LCD / bulk telemetry | Best effort; must never delay control |

An in-flight USB transfer cannot be preempted by an Android software queue. STOP must also be acted on locally by STM32 as soon as its valid frame is parsed. Hardware E-STOP is independent of USB.

## 5. STM32 local command/event table

| Input | Acceptance conditions | STM32-local action | Loss/failure behavior |
|---|---|---|---|
| HEARTBEAT | Valid session, increasing sequence, fresh receive timestamp | Refresh link watchdog only | Watchdog expiry locally invalidates remote motion authority |
| MOTION_COMMAND | Valid session/sequence, allowed state, bounded lease, controller ready, local ARM and interlocks true | Store setpoint/target in local controller; execute at fixed control tick | Lease expiry, stale feedback, watchdog or interlock loss causes local safe stop and fault latch |
| DRIVE_PRESET | Known preset ID, valid lease, state permits it | Resolve ID through local table; Android cannot supply raw GPIO/PWM | Unknown preset rejected; no output changes |
| STOP / DISARM | Valid or locally asserted safety input; STOP path is not delayed by ordinary work | Latch stop, invalidate active motion lease, stop traction, disable peripherals as policy requires, de-energize relay permit | Remains latched until local recovery sequence |
| PERIPHERAL_COMMAND | Known actuator ID, lease, interlock, range and local policy | Apply local output request; report readback state | Link loss/lease expiry/interlock loss requests OFF locally |
| IMU_BATCH | Valid schema, timestamp/sequence, bounded size and age | Update local detector only; no direct actuator write | Stale or discontinuous batch discarded; local safety remains independent |
| VISION_EVENT | Only after a complete versioned contract and freshness policy exist | Update local observation/event candidate; never direct motor output | Stale/lost camera data expires; no automatic unsafe action |
| Local encoder/current fault | Local validity and threshold rules | Latch fault; invalidate motion authority; disable affected outputs | Recovery requires explicit local policy and valid feedback |
| Physical E-STOP loop opens | Independent relay-coil circuit opens | Relay drops without MCU cooperation; firmware observes fault if a separate feedback input is later provided | No automatic re-energization after loop restoration |

Unknown, stale, malformed or replayed events cannot cause output transitions. Event detection, confirmation and procedure execution are separate stages.

## 6. Deterministic STM32 service model

This is a priority model, not yet a verified scheduler implementation. Measure WCET and period on target.

1. Hardware E-STOP path and immediate relay disable.
2. Encoder capture ISR bookkeeping and fixed-rate motion-control tick.
3. STOP latch, command lease, heartbeat watchdog and session validity.
4. Event procedure engine and preemption.
5. Peripheral output state and INA226 acquisition/processing.
6. USB CDC parsing and application command decode.
7. Diagnostic observer, LCD and telemetry.

ISRs capture minimal state, timestamps and ring entries only. No blocking I2C, USB sends, printf, heap allocation or procedure execution in ISR context. Each periodic service needs a period, WCET budget, overrun counter, input-age limit and defined overrun response.

Preserve TIM2 as the 1 MHz 32-bit monotonic timebase and TIM5 as the separate wheel pulse capture timer.

## 7. Local ARM input allocation

- MCU pin: PC13, label `LOCAL_ARM_BTN`, GPIO input with internal pull-down.
- Physical control: the WeAct STM32F4 64-pin CoreBoard V1.1 onboard USER KEY. Its schematic connects PC13 to VDD33 through R5=330 Ω when pressed.
- Electrical semantics: released=LOW; pressed=HIGH. The 330 Ω resistor is in series with the switch; the MCU's internal pull-down defines the released state.
- PC13 is input-only for this application. Do not drive an LED, relay or other load from PC13. ST specifies a 3 mA limit and restricted output use for PC13-PC15; this design uses PC13 only as a logic input.
- Firmware must debounce in software, require a stable released state after boot, and accept only a new debounced press edge. A button held during reset/startup must not arm.
- The input is an operator request, not an E-STOP and not a direct relay control. It may call the local ARM/re-arm policy only after the controller and platform predicates pass.
- Current `RobotMotionController_Arm()` rejects the `FAULT` state, and there is no dedicated fault-clear API. Therefore this button allocation does not yet define or implement recovery from a latched FAULT. Fault acknowledgement/reset must be a separate, fault-class-aware policy; do not clear every fault merely because the operator pressed ARM.
- This `.ioc` assignment does not yet implement button sampling, debounce, ARM invocation, fault recovery or relay-permit logic.

## 8. E-STOP relay allocation

- MCU pin: PC1, `ESTOP_RELAY_EN`.
- LOW: relay de-energized / actuator power permission removed.
- HIGH: request relay energization only after local ARM and all safety interlocks are valid.
- Reset/startup: PC1 is driven LOW before runtime services.
SUPERSEDED: an earlier proposal used a separate external transistor stage between PC1 and the relay-control domain. The selected Songle relay module already has onboard Q1; current prototype wiring is direct PC1 -> module S, with module + supplied from Android-host USB VBUS +5 V through the physical NC E-STOP and module - connected to common logic GND. MOSFET-module CH4 is unused.
- Physical button: normally-closed contact in series with relay-coil supply, independent of MCU firmware.
- Power contact: normally-open relay contact interrupts the battery feed to MAINBOARD. STM32 logic remains powered from its independent always-on VCC supply; USB CDC remains connected to the Android host. On the inspected WeAct board SB3 is unpopulated, VCC and connector USB VBUS are separated, and reverse-current protection is present. Verify the relay contact is in series with the intended battery feed.
- Feedback: a separate contact/feedback input is needed to prove contact state. Current PC1 implementation only knows requested GPIO state.
- No automatic re-arm after E-STOP, MCU reset, watchdog or link loss.

SUPERSEDED inventory assumption: the available relay was previously described as an unidentified Omron 5 V AC/DC coil relay. The photographed candidate is now identified as a complete Songle SRD-05VDC-SL-C relay module; see §13. The old bare-coil wiring statement is not a current wiring instruction. The functional architecture remains de-energize-to-isolate and is not a certified safety circuit.

## 9. Hardware mapping

| Pin | Role |
|---|---|
| PA0 / TIM5_CH1 | Left wheel optical encoder |
| PA1 / TIM5_CH2 | Right wheel optical encoder |
| PA8 / TIM1_CH1 | L298N ENA PWM |
| PA7 / TIM3_CH2 | L298N ENB PWM |
| PB12–PB15 | L298N IN1–IN4 |
| PC0 | MOSFET CH2, side-brush pair |
| PC1 | E-STOP relay permit output |
| PC2 | MOSFET CH1, main brush |
| PC6 / TIM8_CH1 | MOSFET CH3, vacuum PWM |
| PC13 | LOCAL_ARM_BTN, onboard USER KEY input, active HIGH, pull-down |
| PB10 / PB11 | I2C2 SCL/SDA |
| PA11 / PA12 | USB FS CDC |
| TIM2 | 1 MHz 32-bit monotonic timebase |

 The Songle module is powered from Android-host USB VBUS +5 V. PC1 (3.3 V) connects directly to S; onboard NPN Q1 (J3Y) is the low-side coil driver, R1 marked 151 is 150 ohm in the LED/base path, and D1 is the flyback diode. Module - connects to common logic GND. The physical NC E-STOP interrupts the module +5 V feed. The relay NO contact remains in series with the battery feed to MAINBOARD. STM32 board logic remains powered from independent VCC; USB CDC remains connected to Android as the data link.

## 10. INA226 addresses and policy

I2C2 is PB10/PB11 and currently configured at 100 kHz. The hardware contract records:
- A1=GND, A0=VS (A0 jumper): 7-bit address `0x41`.
- A1=VS, A0=GND (A1 jumper): 7-bit address `0x44`.

Accepted logical assignment: INA226 `0x41` (A1=GND, A0=VS) measures main-brush current; INA226 `0x44` (A1=VS, A0=GND) measures vacuum-motor current. Verify the physical module straps and I2C scan before committing firmware address constants.

R100 is 0.1 ohm; ±81.92 mV corresponds to ±0.8192 A. INA226 sampling is supervisory and must include validity, age, filtering, startup blanking, persistence and latched overload policy. Keep independent branch protection.

## 11. Implementation sequence and exit gates

### Stage 0 — Contract and hardware reconciliation
- Make this document and hardware contract agree with CubeMX and firmware.
- Remove obsolete Core/Inc/Backup and Core/Src/Backup test snapshots.
- Freeze logical peripheral channels: CH1 main brush, CH2 side-brush pair, CH3 vacuum. CH4 is not allocated to E-STOP.
- Freeze PC1 `ESTOP_RELAY_EN` -> relay-module S directly; module + from Android-host USB VBUS +5 V through physical NC E-STOP; module - to common GND; relay NO contact disconnects battery feed to MAINBOARD.
- Record INA226 `0x41` = main brush and `0x44` = vacuum; verify physical straps and I2C scan before firmware constants are committed.
- Preserve USB, I2C2, TIM2 and encoder allocations.

Exit: one canonical map, no contradictory active pin map, relay remains default OFF.

### Stage 1 — Safe outputs and relay integration
- Verify PC1 LOW at reset/startup and external pull-down.
- Verify relay driver polarity with motor power disconnected.
- Verify NC E-STOP opens coil current independently of STM32.
- Verify relay contact disconnects intended actuator supply path and can interrupt DC inrush/stall current.
- Add separate contact feedback if the system must diagnose welded contacts.

Exit: E-STOP chain tested with a current-limited, disconnected-load setup; no automatic re-arm.

### Stage 2 — Platform adapter and feedback
- Build wheel speed estimator from TIM5 captures with sample-age validity.
- Calibrate pulses/revolution, wheel circumference and track width.
- Connect differential kinematics, PI and L298N through platform ops.
- Keep reusable controller independent of HAL and pin definitions.

Exit: one wheel lifted/current limited, direction, coast, stop and feedback-age behavior measured.

### Stage 3 — Controller integration and local autonomy
- Instantiate RobotMotionController in firmware-owned static storage.
- Read/debounce PC13 LOCAL_ARM_BTN and add explicit local ARM/DISARM policy; gate relay permit only after all local predicates pass.
- Run fixed-rate motion tick with measured period/WCET.
- Connect dispatcher readiness to actual adapter validity, not a constant.
- Test command leases, heartbeat timeout, replay, STOP, E-STOP, reset and recovery.

Exit: link loss stops locally; no stale command restart; STOP is proven by feedback.

### Stage 4 — Peripherals and INA226
- Implement CH1/CH2/CH3 physical backend.
- Implement INA226 acquisition at `0x41` for main-brush current and `0x44` for vacuum-motor current, with independent validity/age and overload policies.
- Test readback and independent branch protection.

Exit: enabled outputs have truthful readback, current/thermal limits and local lease behavior.

### Stage 5 — Event procedure engine
- Define event candidate, confirmation, classification, latch/rearm and action phases.
- Map each event to a local procedure ID and explicit transition table.
- Add bounded preemption, timeout, cancellation and safe terminal state.
- Keep final action local to STM32.

Exit: deterministic replay and injected communication-loss/STOP/fault tests.

### Stage 6 — Android operator console and telemetry
- Display transport ACK, application acceptance, execution and physical completion separately.
- Expose valid/stale sensor and actuator feedback with timestamps.
- Keep Android command production behind one scheduler and one USB TX owner.

### Stage 7 — Vision integration
- Complete VISION_EVENT contract, codec and golden vectors.
- Define capture timestamp, coordinate frame, confidence, age and sequence loss.
- Treat YOLO as an observation source, never as direct actuator authority.

Exit: measured freshness under full IMU/control load; camera/Android loss is safe.

## 11. Current implementation boundary

The firmware initializes PC1 LOW through `RobotEstopRelay_Init()` and provides a guarded `RobotEstopRelay_RequestPermit()` API. The firmware-owned Motion Controller is now bound to the dispatcher and platform callback interface, but the vacuum adapter is not initialized, no physical local ARM source/debounce path exists, no contact feedback is available, and no runtime caller invokes `RobotEstopRelay_RequestPermit()`. Therefore the relay remains de-energized in the current running application. This is a source/runtime status statement, not a physical E-STOP qualification.

No physical relay, contact, motor or INA226 address test is claimed by this document.


## 12. Accepted hardware decisions (2026-12-15)

| Resource | Accepted function |
|---|---|
| PC1 `ESTOP_RELAY_EN` | Direct 3.3 V logic command to relay-module S; onboard Q1 drives coil |
| MOSFET CH4 | Not used for E-STOP; actuator MOSFET module is powered directly from 4S1P |
| Relay NO power contact | Disconnects battery feed to MAINBOARD when coil is de-energized |
| Physical E-STOP | NC contact in series with relay-coil supply, independent of MCU |
| STM32 supply | Independent board VCC from the pack logic regulator; USB-C connector VBUS is isolated; USB CDC remains connected to Android for data |
| INA226 `0x41` | Main-brush current |
| INA226 `0x44` | Vacuum-motor current |

SUPERSEDED historical inventory note: the earlier unidentified Omron 5 V AC/DC relay assumption was replaced by the selected Songle SRD-05VDC-SL-C relay module. Do not use the Omron coil description as the current wiring contract. The selected module's actual battery-load suitability still requires verification.

The active firmware relay module still only initializes PC1 LOW and exposes a guarded permit-request API. It is not yet connected to local ARM, complete interlock evaluation or STOP/fault/watchdog handling. PC1 directly drives module S; the module's onboard Q1 drives the coil. INA226 VBUS observation is bus-voltage feedback, not mechanical relay-contact feedback. No physical E-STOP test is claimed.
## 13. Post-relay bus-voltage feedback and relay module update (2026-12-15)

The intended INA226 wiring is distinct from mechanical relay-contact feedback:

- Both INA226 VBUS inputs are intended to connect to the common MAINBOARD supply rail downstream of the relay NO contact.
- Both INA226 VCC pins and I2C logic remain powered from the always-on STM32 board VCC supply (independent of USB-C connector VBUS), independent of the switched MAINBOARD rail.
- INA226 VBUS measures the downstream bus relative to GND. VCC powers the monitor; it is not the measured MAINBOARD rail.
- 0x41 remains assigned to main-brush current and 0x44 to vacuum current. Their VBUS measurements can additionally observe the shared post-relay bus if the physical VBUS wiring is common as intended.

This is named post-relay bus-voltage feedback. It is not an auxiliary contact and does not directly prove mechanical contact position. A candidate policy, not yet commissioned, is:

| Relay request / measured bus | Candidate interpretation |
|---|---|
| Permit ON; valid VBUS rises above a validated threshold after settling | POWER_PRESENT |
| Permit OFF; valid VBUS falls below a validated threshold after the measured discharge interval | POWER_ISOLATED |
| Permit OFF; valid VBUS remains above threshold beyond the validated maximum decay interval | POWER_ISOLATION_FAULT candidate |
| VBUS sample invalid, stale or unavailable | POWER_STATE_UNKNOWN |

Do not implement these states with guessed thresholds or delays. Measure MAINBOARD capacitance/discharge, account for backfeed and alternate supplies, validate sensor age and VCC independence, and define hysteresis. If the monitor loses VCC, its reading is unavailable, not proof of 0 V. Independent branch protection and the physical NC E-STOP coil interruption remain required.

A photographed single-channel relay module carries a Songle SRD-05VDC-SL-C relay. The visible case marking includes 10 A at 30 VDC and 10 A at 28 VDC. The module includes its own driver circuitry and 3-pin control header; it is not a bare relay coil. Trigger polarity, pin order, input voltage, isolation and actual board topology must be verified before wiring. The previous Omron-coil assumption and PC1 -> MOSFET CH4 -> bare coil path are superseded. The selected prototype topology is PC1 -> module S directly; module + is powered from Android-host USB VBUS +5 V through the physical NC E-STOP, module - is common GND. The module's onboard Q1 drives the coil; no external transistor is needed. CH4 is not used. The physical NC E-STOP must still interrupt the relay's energization path independently of MCU software. The printed DC rating does not establish suitability for the actual inductive battery load; verify the manufacturer's rating, inrush/stall current, suppression and board thermal behavior.

## 14. Event confirmation and visual-motion anomaly policy (2026-12-15)

Event detection is split into candidate generation, temporal confirmation, classification, latch/re-arm and procedure execution. A single observation is not automatically a confirmed safety event.

### Lift and impact

- Lift/tip is a latched safety event, particularly for a mower with a blade. Accelerometer data can expose transient specific-force/orientation changes, but a stationary robot held at a new height does not produce a direct height measurement. Use a time window and validated mounting transform; after confirmation, retain the latch until explicit local re-arm. The platform-specific response must disable the blade and define traction behavior.
- Strong impact is a distinct event class. Preserve signed XYZ acceleration and gyro data over a bounded window, including peak and duration. Do not map the signed accelerometer vector directly to the direction of the external impact until controlled physical pushes validate that interpretation.

### YOLO, visual tracking and visual odometry

YOLO object detection and visual odometry are not synonyms. YOLO produces object/class/box observations. Visual odometry is a separate motion-estimation pipeline that tracks scene features or equivalent visual references across frames and estimates camera/robot motion.

The agreed confirmation principle for a vision-derived motion anomaly is temporal persistence across multiple frames. If the tracking reference is lost, the pipeline must acquire a new reference and require consistent subsequent observations before confirming an anomaly. Frame count, N-of-M rule, time window, confidence threshold and reference-reacquisition criteria remain deliberately unspecified until the final camera/Exynos 9810 PCB mounting angle is fixed and data is measured.

Visual odometry is deferred behind the base hardware and local motion-control work. Once implemented, compare only age-qualified visual estimates with timestamped Android command history and available wheel/IMU motion feedback. A 360-degree yaw estimate or other command/observation contradiction is a candidate supervisory anomaly, not a direct motor command. Preserve command ID, frame/track/reference identity, sample sequence, capture timestamp and local receive timestamp; do not subtract unsynchronized Android and STM32 clocks. Lost/stale reference or a stale frame cannot confirm the anomaly. STM32 owns the final stop, latch and recovery decision.

No new vision payload fields or numeric event IDs are defined by this architecture addendum. Additive protocol changes require the versioned control-link contract and golden vectors before implementation.
## 15. Accepted relay-control power-domain topology (2026-12-15)

The relay-control path is independent of the four-channel actuator MOSFET module:

- The actuator MOSFET module is powered directly from the 4S1P battery pack. Its CH4 is powered within the battery-side actuator domain and cannot provide the required independent USB-side relay-control supply. CH4 is removed from the E-STOP relay path and is not allocated as the relay-coil switch.
- The relay module receives +5 V from the STM32 USB-side supply, independently of the 4S1P-powered actuator module.
- STM32 PC1 remains the logical ESTOP_RELAY_EN output at 3.3 V and connects directly to the module S input.
- The relay module already contains its own NPN low-side coil driver (Q1 marked J3Y), input LED, R1 marked 151 (150 ohm) and flyback diode D1. No additional external transistor stage is required.
- Module + connects to Android-host USB VBUS +5 V; module - connects to common logic GND; module S connects to PC1. Respect the board's + / - / S silkscreen.
- The physical NC E-STOP contact must interrupt the module +5 V feed independently of PC1 and firmware. Loss of Android-host USB VBUS +5 V, MCU reset, PC1 default LOW, or physical E-STOP opening must result in relay de-energization and MAINBOARD isolation.
- STM32 board logic remains powered from independent VCC after the relay opens; USB CDC remains connected to Android as a data link. INA226 VCC/I2C remain on the board VCC logic domain and its VBUS sense inputs observe the separate post-relay MAINBOARD rail.

This supersedes every earlier E-STOP diagram that routed PC1 through MOSFET-module CH4 to a bare Omron coil or treated CH4 as the relay switch. Do not copy those historical paths into wiring diagrams or PCB netlists.

Prototype interface decision is closed from the supplied module schematic and board markings: + = Android-host USB VBUS +5 V through the physical NC E-STOP, - = common logic GND, S = direct PC1 3.3 V input. The onboard Q1 (J3Y), R1 (151 = 150 ohm), LED1 and D1 provide the module driver/input network. Remaining work is ordinary bench commissioning only: verify header/contact terminal markings and continuity, confirm the relay activates from 3.3 V on S, verify NC interruption and INA226 post-relay bus behavior, and confirm the relay contact/load rating is suitable for the actual battery-fed MAINBOARD load. No extra transistor stage is part of this prototype.

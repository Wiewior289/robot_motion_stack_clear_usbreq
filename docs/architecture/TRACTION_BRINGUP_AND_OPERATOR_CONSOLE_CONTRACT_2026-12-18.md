# VACUUM ROBOT TEST PLATFORM — TRACTION BRING-UP AND OPERATOR CONSOLE CONTRACT — 2026-12-18

Status: **DECISION BASELINE / IMPLEMENTATION CONTRACT FOR THE FIRST MECHANICAL MOTION MILESTONE**.

Source branch copied without source changes:
`work/android-bench-tabs-recorder-2026-12-18`

New working branch:
`work/traction-bringup-contract-2026-12-18`

## Motto and engineering objective

> **Potrzebujesz ruchu mechanicznego, bo dopiero on pokaże, gdzie model matematyczny i rzeczywistość zaczynają się kłócić.**

This is the governing principle of this stage. Physical motion is required to expose discrepancies that cannot be established by source inspection or simulation alone: thermal drift, motor/driver voltage drop, encoder pulse quality, mechanical asymmetry, queue latency, USB scheduling effects, buffer ownership errors and real stop behavior.

The target covered by this contract is specifically the existing **differential-drive vacuum-robot test platform** described in `ROBOT_TEST_PLATFORM_HARDWARE.md`: STM32F405, two RS365S gearmotors, L298N, single-channel optical wheel encoders, Android USB Host console and LCD2004. It is not the future mower drivetrain, not a T-34/autonomous combat-machine concept, and not a production machine. The immediate objective is to close this platform's existing execution chain and rotate both traction motors on the bench. Do not import mower-specific hardware, safety architecture, interlocks or commissioning gates into this test-platform contract.

## 1. Scope

### Included in this stage

- Existing Android USB CDC application and existing CZAR V1 transport.
- Existing ROBOT MOTION / ROBOT CONTROL LINK code, without silently changing frozen layouts.
- Android manual operator console in the existing USB Probe application.
- Android IMU streaming remains enabled; STM32 keeps classifying received IMU data.
- STM32 Motion Controller, platform adapter, traction service and L298N driver.
- TIM5 CH1/CH2 single-channel optical encoder capture and wheel-speed estimation.
- Direction inferred from the commanded/applied H-bridge direction, clearly marked as inferred.
- Existing PI controller and differential-drive calculations as initial implementation.
- LCD2004 as a local live observer, with automatic screen rotation because no dedicated physical display-navigation buttons are available.
- ARM, STOP, command validity/lease and physical E-STOP behavior as defined or explicitly marked unresolved below.
- Minimal parameter editing and persistent TXT configuration export from Android.
- Existing runtime timing instrumentation and available telemetry. No duplicate diagnostics framework.

### Explicitly excluded

- YOLO11 and vision integration.
- Brush, vacuum and other peripheral actuation.
- INA226-based traction current feedback. Current hardware allocation does not provide traction motor current measurement.
- Mower drivetrain, blade logic, mower-specific interlocks and production-machine requirements.
- Production certification or final safety qualification. This contract covers supervised development testing of the vacuum-robot platform only.
- New APKs, new USB connections, second TX writer, replacement protocol or a new diagnostic subsystem.
- Introducing another scheduler/framework or changing the existing scheduler API. The existing STM32 fixed-phase scheduler is retained and integrated as specified in Section 11.

## 2. System responsibility and execution chain

Android is the operator/observation endpoint. STM32 is the local motion controller and actuator owner.

```text
ANDROID USB PROBE
  ├─ Manual console (scrcpy operator)
  ├─ IMU acquisition and existing batch transport
  ├─ command request + validity
  └─ status/telemetry/timing display
          │
          │ existing USB CDC + CZAR V1
          ▼
STM32F405
  ├─ parser / application router / dispatcher
  ├─ IMU ingestion and event classification
  ├─ ARM / STOP / lease / watchdog state
  ├─ Motion Controller
  ├─ platform adapter + traction service
  ├─ TIM5 encoder capture + speed estimator
  ├─ PI + differential kinematics
  └─ TIM1/TIM3 PWM + PB12..PB15 direction
          │
          ▼
        L298N
          │
          ▼
   left and right RS365S motors
```

Android must not generate PWM, toggle H-bridge direction pins or implement the wheel-speed loop. A transmitted USB request or an application ACK is not evidence that the motors moved. STM32 reports acceptance, execution state and measured feedback separately.

## 3. Preserve existing interfaces and work

The following are retained and must not be rewritten as part of this stage:

- CZAR V1 framing and transport.
- Existing USB CDC request ownership and TX Owner.
- Existing bounded queues and P0/P1/P2 arbitration.
- CRC, message framing, session/message/command identifiers and response correlation.
- HEARTBEAT producer and watchdog/lease separation.
- Android IMU acquisition, batching and timestamp preservation.
- Existing TIM2 timebase and service timing probe.
- Existing encoder, estimator, PI, direction sequencer, adapter and controller implementations unless code inspection proves a specific defect.

Do not change queue capacities, IMU sampling/batching cadence, timeout values, protocol field meanings or timer assignments merely to make integration easier. Any necessary change must identify the violated contract and provide evidence.

## 4. Physical pin and power mapping

Use the current branch hardware contract, current CubeMX `.ioc` and current firmware baseline as the authority. Do not copy historical/superseded pin maps.

Current documented allocations:

| Function | Pin/peripheral |
|---|---|
| Left wheel encoder | PA0 / TIM5_CH1 input capture |
| Right wheel encoder | PA1 / TIM5_CH2 input capture |
| Left/right traction PWM | PA8 / TIM1_CH1 and PA7 / TIM3_CH2 |
| L298N direction inputs | PB12–PB15 |
| Relay permit command | PC1 / ESTOP_RELAY_EN |
| Local ARM button | PC13 / LOCAL_ARM_BTN |
| USB CDC | PA11 / PA12 |
| LCD2004 I2C | PB10 / PB11, I2C2 |
| Local timebase | TIM2 |

The encoder inputs are single-channel pulse signals. Pulse frequency supports speed estimation; direction is inferred from applied bridge state. The firmware/UI must not describe it as quadrature direction feedback.

### E-STOP power domains

The documented prototype topology is:

- Battery pack nominally 14.4 V feeds MAINBOARD/actuator power through the relay NO contact.
- Relay module is supplied from Android-host USB-side +5 V through the physical normally-closed E-STOP loop.
- PC1 drives the relay module S input; the module has its own coil driver.
- STM32 logic has an independent VCC supply and remains powered when the battery feed is isolated.
- USB CDC remains connected for diagnosis after the relay drops.
- PC1 is a relay-permit command, not contact-position feedback.
- There is no auxiliary-contact or welded-contact feedback in the current design.

The installed relay module is the available prototype part marked 30 VDC / 10 A. Its actual role in this platform is to disconnect the nominal 14.4 V battery pack from the MAINBOARD/actuator power section. USB-powered STM32 logic remains alive for command/status observation after the battery feed is removed. Treat the relay as the test platform's existing power-isolation element, not as a certified mower safety contactor. Its contact behavior under the actual motor load still needs to be observed; the printed rating is not a substitute for that measurement.

The physical NC E-STOP loop must be independent of STM32 firmware. Software STOP and physical E-STOP are distinct paths.

## 5. Motion request semantics and validity

The existing ROBOT CONTROL LINK V1 contract already defines SET_MOTION with a bounded `VALID_FOR_MS` command lease. The dispatcher starts the lease at acceptance. HEARTBEAT does not extend the motion lease. Lease expiry must stop locally and must never preserve motion indefinitely.

Manual operator behavior must support two clearly separated concepts:

1. **Motion target**: desired linear/angular body velocity, translated locally by STM32 into wheel targets.
2. **Motion validity / hold duration**: how long the accepted request remains authorized unless refreshed or superseded.

The Android console may expose a bounded validity-duration control (slider or numeric field) for deliberate manual movement. It must not confuse command validity with PWM frequency, PWM duty or encoder pulse frequency.

For held directional controls, the Android application may refresh a request only through the existing command path and TX Owner. The precise refresh policy must be reconciled with the current lease implementation and STOP behavior before coding. Releasing a direction control must cause an explicit stop/zero-target request according to the agreed UI behavior; UI release must not be assumed to have reached STM32 until acknowledged/status confirms it.

The existing ROBOT CONTROL LINK V1 `MOTION_COMMAND` body and golden vectors are frozen. Do not add a remote ARM field or repurpose reserved bytes in V1.

## 6. ARM, REARM, STOP and E-STOP

These states/actions are distinct:

- **ARM**: operator grants motion authority after STM32-local readiness checks.
- **REARM**: explicit recovery/re-authorization after a stop/fault class that permits rearming.
- **STOP**: software command to stop motion, with P0 priority.
- **E-STOP**: independent physical NC loop de-energizes the relay and disconnects battery feed from MAINBOARD.
- **DISARM**: revoke motion authority and return to non-moving safe state.

### Operator ARM requirement

The operator must be able to request ARM from the Android manual console, because the platform is operated through scrcpy and physical access to PC13 is limited.

PC13 remains available as a local input/alternative where practical; it must not be the only way to arm the first bench platform.

**Explicit test-platform decision:** ARM is intentionally required as a control in the existing Android USB Probe manual console so the operator can arm/disarm the vacuum-robot test platform through scrcpy. This is a deliberate bench-test feature, not an accidental violation of the V1 contract and not a declaration that the future mower will use remote ARM. ROBOT CONTROL LINK V1 remains frozen and unchanged: it has no Android ARM message and its ARM rule remains local-only. Implement the test-console ARM request through a separately versioned, explicitly bench-scoped control extension/interface. Do not encode ARM into DRIVE_PRESET, SET_MOTION, HEARTBEAT or reserved V1 bytes. STM32 remains authoritative and may reject ARM based on its actual test-platform readiness/fault state.

STM32 remains authoritative: the Android ARM control is only a request. STM32 performs local readiness/interlock/fault checks and returns the actual ARM_STATE and reason for rejection.

### Implemented supervised bench ARM profile (2026-12-19)

The first physical bring-up profile uses these explicit controller limits: 1.5 s link watchdog, 1.0 s stop timeout, 500 ms maximum command lease, 120 mm/s maximum linear speed, 600 mrad/s maximum angular speed, and 100 mm/s forward/reverse presets with 400 mrad/s turn preset.

The stationary-at-boot case needs special treatment: a single-channel optical encoder has no edge history before the first movement, so it cannot produce an encoder-derived stopped proof while the wheel is stationary. The controller therefore has one explicit bench-only setting, `bench_allow_initial_arm_without_stop_proof`, enabled in this supervised profile. It applies only to initial ARM before any wheel output has ever been applied. It does not fabricate encoder speed or weaken the stop qualifier after motion.

Adapter feedback now reports:
- capture snapshot validity independently of per-wheel speed-estimate validity;
- platform readiness only when the adapter is initialized and both L298N PWM channels are started;
- software interlock status only while no adapter/output fault is latched;
- stopped after prior wheel actuation only when each previously driven wheel passes the existing encoder-derived coast/quiet qualifier. A wheel that never received output is treated as not having a motion stop to complete.

On accepted ARM, firmware requests the existing PC1 relay permit. PC1 is only a permit request; there is no auxiliary contact feedback. The physical NC E-STOP loop remains the independent coil-power interruption. DISARM drops the permit, and a latched controller/scheduler fault drops it as well. The profile is for supervised bench testing only; it is not production safety qualification and does not claim relay-contact or welded-contact detection.


### Proposed state outline for agreement

```text
BOOT / RESET
    |
    v
DISARMED
    | ARM request accepted locally
    v
ARMED / READY
    | valid MOVE request
    v
MOVING
    | STOP / lease expiry / operator release policy
    v
STOPPING
    | stop completion according to available feedback
    v
STOPPED (still armed only if policy explicitly allows)
    | new valid MOVE
    +----------------------> MOVING

Any state -- E-STOP / fault / watchdog / interlock loss --> FAULT or DISARMED
```

This outline is not yet a complete normative transition table. Ordinary STOP behavior (remain ARMED/READY or force DISARMED) and the precise rearm conditions remain open decisions. For this bench platform, do not add mower-level safety states or unrelated interlocks. Still, MCU reset, latched controller fault and physical E-STOP activation must not cause automatic motion or automatic re-arming when power/USB returns.

### STOP behavior

Existing V1 contract specifies:

- STOP is P0.
- STOP clears pending motion requests and cannot be replaced by SET_MOTION.
- STOP is idempotent.
- STOP must not restore an earlier MOVE.
- command-lease expiry is independent of HEARTBEAT.

Implementation must close the current runtime gap: the existing firmware currently keeps dispatcher motion readiness false, which causes protocol STOP and SET_MOTION to be rejected before reaching the active controller. STOP must become operational in the actual runtime path, not merely exist in codecs/tests.

STOP response and physical stop are separate evidence. A valid STOP response indicates protocol processing; measured stopped-state confirmation requires valid local feedback and the configured stopping criterion.

### E-STOP behavior

The physical NC loop must de-energize the relay without USB, Android, STM32 scheduling or application cooperation. In this vacuum-robot test platform, this removes the 14.4 V battery feed from the MAINBOARD/actuator power section; STM32 logic and USB remain powered so the operator can observe the state. Restoring the NC loop must not itself issue ARM or restart motion. PC1 HIGH is a relay-permit request, never proof of contact closure.

This is the prototype platform's physical E-STOP/power-isolation path, not a certified mower safety chain. Confirm the assembled wiring and observe relay operation under the actual test load before relying on it. No contact feedback or welded-contact detection is currently documented.

## 7. Manual Android console

Add the manual-control surface to the existing Android USB Probe application. Do not create a second APK or USB transport. Keep the existing LINK/TESTS diagnostics and IMU acquisition functional. The ARM/DISARM controls are intentionally part of this test application so the operator can conduct the supervised bench test through scrcpy.

### Motion panel

- Direction pad: forward, reverse, rotate left, rotate right.
- Distinct, always-visible STOP control while a control session is active.
- ARM / DISARM / REARM controls with state-aware enable/disable behavior.
- Velocity target input with bounded slider or numeric entry.
- Command validity/lease duration slider or numeric entry.
- Display current requested command, COMMAND_ID, response result, current STM32 motion state and age of last status.
- Clearly distinguish request queued, transmitted, accepted, executing, stopped-confirmed and unknown/unconfirmed.
- Do not display a physical movement claim from USB write completion alone.

### PWM and calibration controls

Keep motion semantics separate from low-level bench calibration:

- Normal movement control uses velocity targets and the STM32 PI loop.
- A restricted/manual bench test may expose bounded PWM duty only if an explicit low-level test mode already exists or is separately defined and guarded. Raw PWM is not the normal directional command.
- PWM frequency is a hardware/timer configuration parameter, not a casual live joystick control.
- Encoder pulse frequency is measured feedback, not a command.
- Calibration parameter: distance per encoder pulse (or equivalent scale). The UI must show whether the value is compiled default, operator-edited, saved, applied, or measured/calibrated.

Any calibration edit requires explicit Apply/Confirm. Android must not imply that STM32 has applied a value until it receives confirmation.

### TXT persistence

When the operator confirms the configuration, Android writes the selected values to a human-readable TXT file. The file should include:

- schema/version identifier;
- timestamp;
- source branch/firmware identifier when available;
- wheel/encoder calibration and units;
- command validity default/range;
- velocity and PWM bench limits;
- PWM timer frequency only if it is an actual configurable parameter;
- values' provenance (default / edited / measured);
- confirmation/application status.

The TXT file is a portable configuration record. It is not automatically authoritative firmware state. Loading it must validate ranges and require explicit application/confirmation. No unrequested cloud sync or database layer.

## 8. LCD2004 observer and automatic screen rotation

LCD2004 stays integrated over I2C2. There are no dedicated physical buttons available for screen navigation, so the display must rotate automatically through a small, deterministic set of pages.

Candidate pages:

1. **MOTION** — motion state, ARM state, active command/lease remaining.
2. **WHEELS** — left/right speed estimate and feedback-validity indication.
3. **ENCODERS** — cumulative pulse counts and feedback age/staleness.
4. **PWM** — applied left/right duty and commanded direction.
5. **DISTANCE** — estimated left/right wheel travel derived from pulse count × configured distance-per-pulse.
6. **IMU/LINK** — latest classified event/state and age/latency values that are meaningful in one clock domain.

LCD is an observer only. It must not become part of the controller's execution path and must not block motion service. Refresh and page rotation must be non-blocking, bounded and lower priority than STOP/motion control. Use existing runtime timing measurement; do not add a second timing subsystem.

Because LCD2004 has four rows, pages may show two or more values per line. Invalid/stale values must be marked invalid/stale, not printed as zero. Inferred encoder direction must be marked as inferred.

## 9. IMU and latency

IMU acquisition and transport remain active during traction bring-up. STM32 continues classification from received timestamped data. The aim is to observe real interaction between USB, IMU processing, command control and mechanical motion.

Preserve clock domains:
- Android SensorEvent and Android monotonic timestamps remain in Android time.
- STM32 TIM2 values remain STM32-local.
- Do not subtract these clocks without an explicit synchronization/offset model.

Display latency quantities only with defined start/end points and timestamp domain. Distinguish Android callback delay, queue residence, USB/application RTT and STM32 service execution. Do not call all of them "IMU latency".

No additional synthetic workload or benchmark is required for the first mechanical motion milestone.

## 10. Firmware integration requirements

Use the existing implementations and close the missing runtime chain:

- initialize the platform adapter with validated bench configuration;
- attach and start the existing L298N PWM driver in a disabled/zero-output state;
- service the traction adapter/service from the existing firmware runtime;
- connect encoder captures to the active estimator;
- connect dispatcher readiness to actual adapter/controller readiness, not a constant or fake flag;
- initialize non-zero, explicitly bounded bench controller parameters;
- implement the explicitly bench-scoped Android ARM/DISARM request and state reporting through an additive versioned interface; preserve frozen ROBOT CONTROL LINK V1;
- route STOP through the actual controller and make it effective even while ordinary motion command handling is disabled;
- ensure STOP clears/preempts pending movement and does not restore stale targets;
- execute local lease/watchdog expiry without Android cooperation;
- keep the existing IMU processing path active;
- keep LCD work bounded and non-blocking.

Do not set `platform_ready=1`, `interlocks_ok=1` or `stopped=1` as placeholder values. Readiness must reflect actual adapter/configuration/bench predicates. Do not mark physical feedback as commissioned before measuring it.

The fixed-phase scheduler is integrated using the initial bench profile in Section 11. Do not treat its initial period/lateness values as qualified under concurrent Android USB/IMU load; measure that load and tune the profile before enabling physical traction.

## 11. First mechanical bring-up sequence

The first target is the vacuum-robot test chassis defined in `ROBOT_TEST_PLATFORM_HARDWARE.md`, with both drive wheels lifted clear of the surface, bounded/current-limited power, low initial command limits and the existing physical NC relay/E-STOP path independently accessible. The intended rigor is appropriate to a supervised electronics/mechatronics bench prototype, not a production mower. Do not add unrelated mower requirements as prerequisites.

1. Verify logic and relay default-off behavior with traction supply isolated.
2. Verify PWM/direction outputs at zero duty before energizing motors.
3. Run one motor at low command; observe its TIM5 pulses, inferred direction, estimated speed and applied PWM.
4. Stop it and verify software STOP behavior and the available stopped feedback.
5. Repeat for the other motor.
6. Run both wheels at low speed.
7. Test left/right differential commands and controlled reversal through the existing coast/quiet/deadtime sequencer.
8. Keep Android IMU and USB traffic active; observe latency, command response, queue behavior and service timing while wheels move.
9. Record actual behavior and adjust calibration/limits/PI from measurements.

The operator remains physically present and able to isolate motor power. This is a supervised bench test, not permission for unattended operation.

## 12. First milestone acceptance criteria

The first milestone is complete when:

- Android can connect using the existing USB CDC path.
- Operator can request ARM through the agreed control interface and see STM32's actual ARM state.
- MOVE requests with bounded validity are accepted only in the permitted state.
- STM32 autonomously drives both wheels through L298N.
- TIM5 pulses are consumed by the live estimator for both wheels.
- Direction is inferred from applied bridge state and explicitly identified as such.
- PI adjusts PWM from measured speed feedback.
- STOP reaches the live runtime and stops traction; no stale command resumes.
- command-lease expiry and link loss invoke local stop behavior.
- physical E-STOP independently removes the 14.4 V battery feed from the MAINBOARD/actuator power section while STM32/USB logic remains available as designed.
- Android IMU processing remains active and the USB link remains responsive during motion.
- LCD rotates through useful motion/encoder/PWM/distance/status pages without blocking the control path.
- operator can edit and persist configuration to TXT, and UI distinguishes saved configuration from values actually applied by STM32.

Physical motor rotation is demonstrated on the vacuum-robot test stand. No claim is made about outdoor travel, localization, mower operation, blade control, YOLO, collision autonomy or production safety certification.

## 13. Open decisions to resolve before the corresponding implementation

Do not silently guess these values or semantics:

1. **Bench ARM wire contract:** Android ARM/DISARM is an accepted requirement for the vacuum-robot test console. Define the additive, bench-scoped versioned command/interface and its status response. Keep ROBOT CONTROL LINK V1 byte-for-byte unchanged. This decision does not apply to the future mower.
2. **STOP arming semantics:** Does ordinary software STOP leave the controller ARMED/READY for the next deliberate MOVE, or does it force DISARMED and require REARM?
3. **Manual button release:** Is release of a directional button an immediate STOP, a zero-velocity MOVE, or does the current command continue only until its short lease expires? The UI must not leave this ambiguous.
4. **MOVE hold/refresh:** For continuous manual control, determine whether the console periodically refreshes the bounded lease while a direction remains pressed, using the existing TX owner and without queue buildup.
5. **Fault recovery:** Which fault classes may be acknowledged/rearmed from the Android console, which require PC13/local physical action, and which require a power cycle? ARM must not clear an arbitrary FAULT latch.
6. **Bench low-level PWM mode:** Decide whether raw PWM control is needed for initial driver characterization, or whether the existing velocity/PI path is used from the first rotation.
7. **Lease and speed limits:** Choose measured bench values and allowed UI ranges. Do not invent timing or PWM values in this contract.
8. **LCD page interval:** Choose a human-readable auto-rotation interval that does not block the firmware service; implement with non-blocking time checks.
9. **Calibration ownership:** Confirm whether TXT configuration remains Android-side and is applied through an existing configuration mechanism, or whether a specific STM32 persistence mechanism is required later.

These decisions are scoped to the vacuum-robot test platform. Future mower/peripheral requirements must not block its first traction bring-up and must not be pulled into this contract.

## 14. Repository workflow and contract precedence

Before modifying source:

1. Re-read README and Project State and Handoff for the current branch.
2. Read the relevant protocol contracts and literal vectors.
3. Read the hardware pin/power contract and current CubeMX baseline.
4. Inspect the exact firmware/Android source call path.
5. Confirm current implementation against each contract.
6. Report contradictions before changing code.
7. Preserve the source branch as the reference checkpoint. Work on this copied branch.

Normative precedence:
- Frozen protocol documents and golden vectors govern wire compatibility.
- Current hardware contract plus CubeMX/current schematic govern pin mapping.
- This document governs the agreed scope and bring-up milestone, but does not silently override a frozen protocol or verified electrical contract.
- README/handoff describe implementation state and must be reconciled after source changes.
- Tests and physical measurements are evidence; plans and host tests are not physical commissioning.

## 15. Change log

- 2026-12-18: Initial bring-up contract created on `work/traction-bringup-contract-2026-12-18`, copied from `work/android-bench-tabs-recorder-2026-12-18`. Records the immediate traction objective, Android console ARM request requirement, LCD automatic page rotation, bounded MOVE validity, STOP/E-STOP separation, IMU retention and configuration TXT persistence.
- 2026-12-18: Scope correction. Contract explicitly targets the vacuum-robot test platform only, not the future mower. Android ARM/DISARM is an intentional bench-console feature via a separately versioned bench interface; frozen ROBOT CONTROL LINK V1 is not modified. E-STOP wording now describes the actual 14.4 V MAINBOARD isolation and always-powered USB/STM32 logic.

## 2026-12-18 implementation correction — P0 STOP independent of readiness

The firmware implementation must accept P0 STOP regardless of
`motion_controller_ready`; readiness gates motion requests, not stopping requests.
The controller consumes STOP before platform-feedback qualification and invokes the
local stop callback. STOP clears pending movement and lease state. A feedback failure
during STOPPING must not be interpreted as physical STOPPED; when a stop timeout is
configured, expiry latches FAULT.

Before adapter initialization, the vacuum adapter's stop callback is a no-output
safe-state operation because no L298N drive can yet be attached or started. This does
not constitute physical stop confirmation. The initialized adapter uses its existing
local stop/output sequencing path.

Host regression tests cover STOP while disarmed, STOP preemption of active motion,
and stop-feedback loss. CI and physical target verification remain separate evidence
gates.


## 11. Fixed-phase control scheduler integration decision

The existing `RobotControlScheduler` is to be used in the firmware runtime, not left as an
unused primitive. It is distinct from Android's `RobotControlPriorityScheduler`: the Android
scheduler arbitrates queued USB messages (P0/P1/P2), while the STM32 scheduler paces the local
motion-control cycle. Both are retained and tested at their respective boundaries.

The first firmware integration uses a 1,000 µs fixed-phase motion tick and 250 µs maximum
start lateness. The due tick runs `RobotMotionController_Step()` and then the initialized,
started two-wheel traction adapter service. The outer cooperative service continues USB RX/TX,
IMU processing, peripheral supervision, LED and LCD work between motion ticks. No catch-up
burst is permitted. A latched scheduler overrun triggers local DISARM/STOP and does not
automatically recover or re-arm.

These values are an initial bench profile, not a claim of loaded timing qualification. The
existing 2026-12-17 timing capture is only a baseline; the profile must be exercised with
simultaneous Android IMU batches, heartbeat, control traffic and service-timing diagnostics
before physical traction is enabled. The adapter and L298N remain fail-closed until separately
commissioned.

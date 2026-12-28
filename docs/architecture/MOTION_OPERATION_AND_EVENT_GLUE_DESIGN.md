# Motion operation identity and runtime event glue

**Status:** DESIGN PROPOSAL / DOCUMENTATION ONLY  
**Target branch:** feature/independent-startup-duty-sliders-2026-12-25  
**Scope:** current vacuum test platform motion lifecycle, encoder accounting and future STM32-owned procedure execution.

This document defines the missing semantic layer between accepted motion commands, the existing traction controller, cumulative wheel feedback and future event-driven procedures. It does not claim that the proposed operation accounting or runtime manager is implemented.

## 1. Explicit implementation boundary

The current development priority is a reliable and measurable motion platform.

- The STM32 remains the authority for motion acceptance, leases, traction, local stop and safety state.
- Android remains the operator interface and observation/telemetry consumer. It does not own PWM, bridge direction, traction recovery or safety decisions.
- The current IMU detector and its Android/STM32 data path are **PAUSED** for motion integration. Its known mathematical/classification issue remains unresolved. It must not feed the motion controller, event policy, recovery logic or actuator outputs in this phase.
- No YOLO, visual odometry, INA226-derived recovery policy or autonomous obstacle response is introduced by this document.
- Existing protocol V1 layouts and golden vectors remain unchanged.

The event/procedure architecture is staged behind successful motion-platform validation. The immediate software priority is exposing and validating both wheel targets, both measured wheel speeds, both PI outputs and both encoder pulse streams. The operation pulse counter is a supporting UI result, not a reason to introduce a complex identity framework before traction is understood.

## 2. Existing foundations (as currently specified)

### 2.1 Motion ownership

The current control path is:

Android request → USB/CZAR → application router → control dispatcher → Motion Controller → platform adapter → L298N driver

The dispatcher is the bounded application handoff. The Motion Controller owns motion state and command lease behavior. The vacuum adapter owns wheel geometry, encoder interpretation, feedback validity, traction service and the L298N output requests. There must remain exactly one owner of traction output requests.

P0 STOP is distinct from DISARM and E-STOP. STOP cancels pending motion and starts the STM32-local stop sequence. Acceptance of a STOP request is not proof of physical stop. STOP while ARMED does not itself revoke ARM authority; after feedback-qualified STOPPED, a fresh SET_MOTION is required to move again.

### 2.2 Existing wheel counters and telemetry

The encoder driver maintains independent cumulative left/right pulse counts. Each accepted capture edge increments its wheel's unsigned counter. A coherent snapshot reads both counters under one interrupt-masked section.

PLATFORM_TELEMETRY_V1 defines:
- LEFT_ENCODER_PULSE_COUNT and RIGHT_ENCODER_PULSE_COUNT;
- cumulative unsigned counts since acquisition initialization, wrapping modulo 2^32;
- independent validity flags for each counter;
- left/right estimated signed wheel velocity and feedback age;
- ACTIVE_COMMAND_ID, motion state, ARM state and fault flags.

Important implementation boundary: the V1 telemetry contract exists, but the inspected firmware application does not currently implement a PLATFORM_TELEMETRY request handler or a live Android telemetry view. Do not treat a field in a contract as an implemented runtime feature.

The single-channel pulse sensors do not measure direction. Direction of signed velocity is inferred from the adapter-confirmed H-bridge direction epoch. A cumulative pulse count is therefore not itself a signed distance counter.

The diagnostic event channel already emits:
- WHEEL_TARGET when a wheel target changes;
- PI_OUTPUT when measured speed or applied PI duty changes;
- WHEEL_FEEDBACK periodically, including per-wheel pulse count and edge age;
- command-path and traction fault events.

These records are opt-in diagnostic observations, not the normal platform telemetry UI. The Android CSV recorder consumes them, but the current simplified main UI does not expose a live traction monitor.

### 2.3 Existing command identity

The application COMMAND_ID is session-scoped and participates in dispatcher freshness/replay protection. Each transmitted SET_MOTION request is a command transaction. Android refreshes a held direction by sending another bounded SET_MOTION before the previous lease expires.

Consequently, a sequence of command IDs can represent one continuous operator-held movement. The pulse counter for that movement must span those refreshes. A separate motion_operation_id is not required for the first implementation.

## 3. Required operator-facing pulse counter

The required UI object is one **current/last completed movement result**, not a general operation registry.

### 3.1 Start and accumulation

- Start the movement counter when STM32 actually applies/accepts the first nonzero movement target from an idle/stopped controller state.
- Capture the coherent cumulative encoder baseline for both wheels at that boundary:
  - left_start_count;
  - right_start_count;
  - per-wheel validity;
  - STM32 start timestamp.
- Every subsequent SET_MOTION refresh belonging to the still-active continuous movement updates the current command/lease but does not reset either baseline.
- During movement, display the cumulative pulse delta for left and right independently.
- Keep the raw cumulative counters separate from the per-movement deltas.

The deltas are wrap-safe unsigned magnitudes:

left_delta = (uint32_t)(left_current - left_start_count)

right_delta = (uint32_t)(right_current - right_start_count)

A missing/invalid counter invalidates only that wheel's delta. Never display invalid feedback as zero.

### 3.2 End boundary and result retention

The normal movement boundary is the accepted P0 STOP followed by STM32 feedback-qualified STOPPED.

- Releasing a direction button queues STOP. Android button release is not itself the completion boundary.
- The STM32 continues to own the stop sequence.
- Freeze and publish the final left/right deltas only when the controller reaches feedback-qualified STOPPED.
- Keep that last completed result visible during idle time.
- The first actual execution of the next movement starts a new baseline/current result. Do not clear the previous result merely because a button was touched or a command was queued.
- If the movement ends through lease expiry, DISARM, session loss, scheduler fault or traction fault, retain the final available pulse deltas with the actual terminal reason and validity. Do not label it a successful STOPPED result unless stop feedback confirms it.

The current manual UI normally sends P0 STOP on release. A direct target/direction change without a completed STOP must not silently reset the counter. Its exact transition policy must be handled by the Motion Controller/adapter state machine, not guessed from Android touch events.

### 3.3 Direction semantics

The counters are pulse magnitudes because the sensors are single-channel. They do not independently reveal wheel direction.

If signed wheel travel is later required, accumulate pulses against the adapter-confirmed applied direction epoch. The requested Android direction alone is insufficient during reversal preparation, coast, deadtime or a failed output transition.

The nominal geometry in the vacuum hardware contract may convert pulse deltas to nominal wheel travel, but that result is wheel travel inferred from encoder geometry, not ground displacement. Slip, tire deformation, backlash, missed pulses and false edges remain error sources.

## 4. Traction asymmetry diagnosis takes priority

Before adding operation IDs, procedure IDs or recovery behavior, the system must expose a synchronized view of:

| Signal | Left wheel | Right wheel | Diagnostic purpose |
|---|---|---|---|
| Requested wheel target | mm/s | mm/s | Verify straight motion produces equal targets |
| Estimated wheel speed | mm/s + validity/age | mm/s + validity/age | Compare actual feedback estimates |
| PI output | signed duty ‰ | signed duty ‰ | See how each regulator compensates |
| Encoder | cumulative pulse count + edge age | cumulative pulse count + edge age | Detect missing, stale or implausible pulse streams |
| Output | applied command/PWM register snapshot | applied command/PWM register snapshot | Separate PI request from driver output |

For straight motion (angular request zero), differential-drive target calculation should produce equal left/right wheel speed setpoints. If target values differ, investigate command decoding, body-to-wheel kinematics and sign/rounding before mechanical theories.

If targets are equal but measured speeds differ, compare:
- pulse periods and pulse-count progression;
- estimator validity and age;
- startup acquisition/control mode;
- PI output duty;
- applied bridge direction and PWM register snapshots.

A larger PI duty on one side can be a valid compensation for different load. It is not by itself proof of a defective regulator. Conversely, equal duty with different speed can indicate unequal mechanics, motor constants, supply/driver loss or a measurement problem.

## 5. Event and procedure glue: future architecture

The future STM32-local event path is conceptually:

local observations → event candidate/qualification → event registry → policy lookup → procedure executor → Motion Controller requests → traction adapter

This is a target architecture, not current runtime behavior.

Responsibilities:
- Observation sources publish typed, timestamped facts and validity. They do not directly actuate motors.
- Event qualification decides whether evidence is sufficient for a named event. A raw threshold crossing is not automatically a confirmed collision or traction fault.
- Event registry owns event identity, severity, source, timestamp, confidence/validity and lifecycle.
- Policy/algorithm registry maps a qualified event and current robot state to an allowed response. It does not write PWM.
- Procedure executor owns bounded multi-step sequencing, step timeout, cancellation and terminal result. It submits ordinary bounded motion requests to the existing Motion Controller.
- Motion Controller and safety path retain final authority. STOP, DISARM, scheduler latch, session change and hard faults must preempt or inhibit procedure execution according to the safety contract.

A future procedure such as STOP → reverse → rotate → forward at reduced speed is a sequence of separately bounded motion steps under one procedure identity. Each step must have an explicit completion condition, timeout, abort condition and safety precondition. A procedure must not assume that a requested movement occurred merely because its command was accepted.

No automatic retry, duty assist, obstacle escape or blade policy is authorized by this architecture document. Those require separate contracts and test evidence.

## 6. Android presentation boundary

The Android application should eventually display STM32-authoritative records:
- current movement's left/right pulse deltas;
- the last completed movement's retained result;
- cumulative counts separately from per-movement deltas;
- per-wheel target, estimated speed, PI duty, encoder validity and age;
- terminal outcome/reason;
- future procedure ID, active step and qualified event history.

Android may cache and render records, but it must not invent movement boundaries from button presses, refresh timers or local command submission. If a response is missing or stale, the UI must show unavailable/stale rather than a fabricated zero or completed movement.

The Android main screen now has a read-only TRACTION LIVE MONITOR fed by the existing opt-in motion diagnostic channel. It displays the latest per-wheel target, estimated speed, PI duty, cumulative pulse count and encoder edge age. This is diagnostic telemetry, not per-movement pulse accounting; the panel labels cumulative counts explicitly. The CSV recorder remains available from the same start/stop controls. The existing eventView/command-result text is not an event history. The existing motion diagnostic channel is a low-level causal recorder. A future operator-facing Events view must distinguish:
1. diagnostic trace records;
2. qualified robot events;
3. procedure lifecycle records.

These are different data classes and should not be collapsed into one generic event list.

## 7. Staged implementation plan

1. **Traction observability and hardware diagnosis (current priority).** The Android live monitor exposes left/right targets, estimated speeds, PI outputs, cumulative pulse counts and edge ages through the existing diagnostic channel. Verify equal straight-line setpoints first, then compare speed/PI/encoder behavior. Output snapshots remain available in the CSV diagnostic trace. No IMU integration.
2. **Per-movement encoder result.** Add a small STM32-owned baseline/finalization state tied to the active controller movement. Refresh commands preserve the baseline. P0 STOP finalizes only after feedback-qualified STOPPED. Android retains the last completed result.
3. **Operation lifecycle extension only if needed.** Do not introduce a general motion_operation_id registry unless command correlation, diagnostic retention or future procedure composition proves it necessary.
4. **Telemetry transport.** Implement the existing PLATFORM_TELEMETRY_V1 contract or define a reviewed additive telemetry message. Preserve existing wire bytes and golden vectors. Add C/Java codecs and independent literal golden vectors for any new fields.
5. **Event registry and procedure executor.** Design and test with deterministic internal events first. Keep external sensors disconnected.
6. **Sensor integration, later.** Revisit IMU only after its math issue has a reproducible failing test and corrected regression suite. Then integrate it as an observation source, not as an actuator controller. YOLO/INA226/visual odometry follow separate contracts.

## 8. Required validation gates

- Host tests for movement start, repeated SET_MOTION refresh without baseline reset, P0 STOP, feedback-qualified STOPPED, lease expiry, session rollover, fault termination and counter wraparound.
- Tests proving that invalid feedback is not displayed as zero.
- Tests proving that command IDs remain distinct from the movement result and that refresh command IDs do not split one held movement.
- Tests proving that global cumulative encoder counters are never reset by movement boundaries.
- Tests proving that signed pulse accumulation uses only adapter-confirmed applied direction epochs.
- Host tests comparing equal straight-line wheel targets and independent PI output updates.
- CI for exact commit and firmware compile/link.
- On-target measurements for wheel direction, pulse capture, speed estimator, PI duty, stop qualification and movement count correlation.
- Physical stop and safety commissioning remain separate evidence gates.

## 9. Open decisions (must be resolved before implementation)

1. For a direct direction/target change without a completed P0 STOP, should the controller reject it, internally complete a stop boundary first, or treat it as a new movement after the adapter's reversal sequence?
2. Which exact controller transition marks movement start: successful platform target application or first confirmed nonzero applied wheel output?
3. Which terminal reason and final pulse validity are reported when lease expiry is followed by stop timeout or feedback loss?
4. Should completed movement results be retained only in Android RAM for the current app session or persisted across app restart?
5. Does future procedure composition require a stable procedure ID now, or can it be added when the procedure executor is actually designed?

Until these decisions are resolved, the lifecycle above is design intent only. Existing firmware behavior and V1 wire contracts remain authoritative.

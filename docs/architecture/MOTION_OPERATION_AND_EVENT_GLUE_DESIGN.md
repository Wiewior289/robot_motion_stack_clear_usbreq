# Motion operation identity and runtime event glue

**Status:** DESIGN PROPOSAL / DOCUMENTATION ONLY  
**Target branch:** feature/independent-startup-duty-sliders-2026-12-25  
**Scope:** current vacuum test platform motion lifecycle, encoder accounting and future STM32-owned procedure execution.

This document defines the missing semantic layer between accepted motion commands, the existing traction controller, cumulative wheel feedback and future event-driven procedures. It does not claim that the proposed identifiers or runtime manager are implemented.

## 1. Explicit implementation boundary

The current development priority is a reliable and measurable motion platform.

- The STM32 remains the authority for motion acceptance, leases, traction, local stop and safety state.
- Android remains the operator interface and observation/telemetry consumer. It does not own PWM, bridge direction, traction recovery or safety decisions.
- The current IMU detector and its Android/STM32 data path are **PAUSED** for motion integration. Its known mathematical/classification issue remains unresolved. It must not feed the motion controller, event policy, recovery logic or actuator outputs in this phase.
- No YOLO, visual odometry, INA226-derived recovery policy or autonomous obstacle response is introduced by this document.
- Existing protocol V1 layouts and golden vectors remain unchanged.

The event/procedure architecture is staged behind successful motion-platform validation. The first implementation in this document's scope is identity and accounting for ordinary motion operations, not autonomous recovery.

## 2. Existing foundations (as currently specified)

### 2.1 Motion ownership

The current control path is:

Android request → USB/CZAR → application router → control dispatcher → Motion Controller → platform adapter → L298N driver

The dispatcher is the bounded application handoff. The Motion Controller owns motion state and command lease behavior. The vacuum adapter owns wheel geometry, encoder interpretation, traction service and the L298N output requests. There must remain exactly one owner of traction output requests.

P0 STOP is distinct from DISARM and E-STOP. STOP cancels pending motion and starts the STM32-local stop sequence. Acceptance of a STOP request is not proof of physical stop. STOP while ARMED does not itself revoke ARM authority; after feedback-qualified STOPPED, a fresh SET_MOTION is required to move again.

### 2.2 Existing wheel counters and telemetry

PLATFORM_TELEMETRY_V1 already defines:
- LEFT_ENCODER_PULSE_COUNT and RIGHT_ENCODER_PULSE_COUNT;
- cumulative unsigned counts since acquisition initialization, wrapping modulo 2^32;
- independent validity flags for each counter;
- left/right estimated signed wheel velocity and feedback age;
- ACTIVE_COMMAND_ID, motion state, ARM state and fault flags.

The single-channel pulse sensors do not measure direction. Direction of signed velocity is inferred from the adapter-confirmed H-bridge direction epoch. A cumulative pulse count is therefore not itself a signed distance counter.

The diagnostic event channel also has per-wheel WHEEL_FEEDBACK records with pulse count and feedback age. That channel is a causal diagnostic recorder, not a replacement for the coherent polled platform telemetry contract.

### 2.3 Existing command identity

The application COMMAND_ID is session-scoped and participates in dispatcher freshness/replay protection. Each transmitted SET_MOTION request is a command transaction. Android may refresh a held direction by sending another bounded SET_MOTION before the previous lease expires.

Consequently, a sequence of command IDs can represent one continuous operator-intended movement. A command ID must not be overloaded to mean the entire continuous movement.

## 3. Three identity levels

| Identifier | Lifetime | Owner | Meaning |
|---|---|---|---|
| command_id | One accepted application command | Existing dispatcher/protocol | Identifies one SET_MOTION/STOP request and its replay/response correlation |
| motion_operation_id | One continuous logical movement | Proposed STM32 motion-operation manager | Groups command refreshes that continue the same movement intent |
| procedure_id | One higher-level multi-step procedure | Future STM32 procedure executor | Groups multiple motion operations, pauses and checks into one named procedure |

These identifiers are not interchangeable. procedure_id is future-facing and must not be introduced into the current command path until a procedure executor is specified.

### 3.1 Motion operation lifecycle

A motion operation is created when the Motion Controller actually accepts a new nonzero motion target for execution, not merely when Android queues a request.

A subsequent SET_MOTION refresh belongs to the same operation only when the controller confirms that it is a lease/target refresh of the same continuous movement. This decision must be based on the controller's applied target and transition semantics, not on Android button state or transport timing alone.

A new operation is required after:
- a completed STOP;
- motion completion by a future bounded motion primitive;
- cancellation, abort or fault termination;
- a new movement after the controller has returned to a terminal stopped state;
- a target transition that the finalized operation contract classifies as a new movement rather than a refresh.

A direction reversal or material target change must not be silently grouped until its exact semantics are specified against the adapter's coast, quiet qualification, deadtime, direction-prepare and startup-reacquisition states. It may be represented as a new operation or as a sub-transition within an operation; that is an explicit design decision still open.

### 3.2 Terminal outcomes

Each operation must end with exactly one terminal outcome:
- STOPPED — feedback-qualified stop completion;
- COMPLETED — a future bounded motion primitive reached its completion condition;
- ABORTED — explicitly cancelled before normal completion;
- FAULTED — controller/adapter/scheduler fault terminated the operation;
- LEASE_EXPIRED — the active command lease expired and initiated local stop;
- SESSION_LOST — session rollover revoked motion authority and initiated local stop.

The terminal record must distinguish the trigger/reason from the physical stop result. A terminal outcome is not emitted as physically stopped until the existing feedback-qualified stop condition is satisfied. If stop confirmation fails or times out, the operation terminates as a fault, not as a successful STOPPED result.

## 4. Encoder accounting per operation

Keep the existing cumulative hardware/software counters. Do not reset them at command boundaries.

At operation start, capture a coherent baseline:
- left_start_count;
- right_start_count;
- validity state for both counters;
- STM32 timestamp;
- operation identity.

At any later snapshot, the unsigned pulse deltas are wrap-safe:

left_delta = (uint32_t)(left_current - left_start_count)

right_delta = (uint32_t)(right_current - right_start_count)

These are pulse magnitudes, not signed travel. A missing/invalid counter invalidates the corresponding operation delta; it must never be replaced with zero.

If the system needs signed wheel travel, the implementation must accumulate pulses against the adapter-confirmed applied direction epoch. The requested Android direction alone is insufficient during reversal preparation, coast, deadtime or a failed output transition. The existing single-channel encoder cannot independently prove physical direction.

The nominal geometry in the vacuum hardware contract may convert pulse deltas to nominal wheel travel, but that result is wheel travel inferred from encoder geometry, not ground displacement. Slip, tire deformation, backlash, missed pulses and false edges remain error sources. Complete-pair odometry requires valid fresh feedback from both wheels.

An operation summary should preserve at least:
- start/end cumulative pulse counts per wheel;
- unsigned pulse deltas per wheel;
- signed pulse accumulation only if direction epochs were valid throughout;
- validity and feedback-age information;
- start/end timestamps;
- terminal outcome and reason;
- command IDs observed during the operation.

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

A future procedure such as STOP → reverse → rotate → forward at reduced speed is a sequence of separately bounded motion operations under one procedure identity. Each step must have an explicit completion condition, timeout, abort condition and safety precondition. A procedure must not assume that a requested movement occurred merely because its command was accepted.

No automatic retry, duty assist, obstacle escape or blade policy is authorized by this architecture document. Those require separate contracts and test evidence.

## 6. Android presentation boundary

The Android application should eventually display STM32-authoritative records:
- current motion operation and its state;
- left/right pulse deltas and validity;
- cumulative counts separately from per-operation counts;
- command IDs associated with the operation;
- terminal outcome/reason;
- future procedure ID, active step and event history.

Android may cache and render records, but it must not invent operation boundaries from button presses, refresh timers or local command submission. If a response is missing or stale, the UI must show unavailable/stale rather than a fabricated zero or completed operation.

The existing eventView/command-result text is not an event history. The existing motion diagnostic channel is a low-level causal recorder. A future operator-facing Events view must distinguish:
1. diagnostic trace records;
2. qualified robot events;
3. procedure lifecycle records.

These are different data classes and should not be collapsed into one generic event list.

## 7. Staged implementation plan

1. Motion platform stabilization (current priority). Validate forward/reverse, encoder edge capture, direction epochs, startup acquisition, PI handoff, scheduler timing, STOP and session-loss behavior on hardware. No IMU integration.
2. Operation identity/accounting design closure. Inspect exact Motion Controller and adapter transition points; finalize refresh grouping, reversal semantics, terminal outcomes and counter snapshot ownership.
3. Operation manager implementation. Add a HAL-independent STM32 component with host tests. It observes controller lifecycle and encoder snapshots; it does not own PWM or bypass the controller.
4. Telemetry evolution. Preserve PLATFORM_TELEMETRY_V1 bytes. Define an additive version/message only after field semantics, snapshot consistency, C/Java codecs and literal independent golden vectors are reviewed.
5. Android telemetry UI. Display authoritative operation records and separate cumulative/per-operation counters. Do not create UI controls for unsupported firmware actions.
6. Event registry and procedure executor. Design and test with deterministic synthetic/internal events first. Keep external sensors disconnected.
7. Sensor integration, later. Revisit IMU only after its math issue has a reproducible failing test and corrected regression suite. Then integrate it as an observation source, not as an actuator controller. YOLO/INA226/visual odometry follow separate contracts.

## 8. Required validation gates

- Host tests for operation start, refresh grouping, STOP, lease expiry, session rollover, fault termination, wraparound counters, invalid snapshots and direction-epoch changes.
- Tests proving that command IDs remain distinct from operation IDs.
- Tests proving that operation accounting does not reset or mutate global encoder counters.
- Tests proving that missing feedback is invalid, not zero.
- Tests proving that a procedure cannot bypass STOP, DISARM, scheduler fault latch or session-change stop.
- CI for exact commit and firmware compile/link.
- On-target measurements for wheel direction, pulse capture, stop qualification and operation count correlation.
- Physical stop and safety commissioning remain separate evidence gates.

## 9. Open decisions (must be resolved before implementation)

1. Does a direction reversal close the current operation and start a new one, or remain a transition within one operation?
2. Which exact controller transition marks operation start: accepted target application, first nonzero wheel target, or confirmed nonzero PWM?
3. Should zero-target pivot/one-wheel motion count as one operation with per-wheel active flags, or use a distinct operation subtype?
4. Which terminal record is authoritative when lease expiry is followed by stop timeout or feedback loss?
5. What additive telemetry/event transport is preferred for operation lifecycle records while preserving V1?
6. What retention depth and persistence policy are required for completed operation summaries?

Until these decisions are resolved, the identifiers and lifecycle above are design intent only. Existing firmware behavior and V1 wire contracts remain authoritative.

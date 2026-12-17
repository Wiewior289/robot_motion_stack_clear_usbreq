# STM32 control stack architecture and integration order

Status: target architecture and staged implementation plan. The original source audit was captured at commit `0702f5699359c916b2967f796bb40f423c195717`; use the current [Project State and Handoff](../PROJECT_STATE_AND_HANDOFF.md) for branch/HEAD, newer decisions and current implementation status. This document is a plan, not a claim that the physical robot is commissioned.

## 1. Target architecture

```text
ANDROID APP
    |
    | DRIVE_PRESET / PERIPHERAL_COMMAND
    v
USB CDC / CZAR V1
    |
    v
ROBOT CONTROL DISPATCHER
    |
    +---- MOTION CONTROLLER
    |         |
    |         v
    |    PLATFORM ADAPTER
    |         |
    |         +-- L298N
    |         +-- ENCODERS
    |         +-- PI SPEED CONTROL
    |
    +---- PERIPHERAL CONTROLLER
    |         |
    |         +-- MAIN BRUSH
    |         +-- SIDE BRUSH PAIR (one logical actuator)
    |         +-- VACUUM
    |
    +---- EVENT PROCEDURE ENGINE
              |
              +-- IMPACT RECOVERY
              +-- TILT LATCH
              +-- LIFT LATCH
              +-- PLATFORM-SPECIFIC POLICY
```

The diagram is the target logical architecture. It does not imply that every actuator has a
separate physical output today, or that event actions are already implemented.

### Ownership rules

- Android is an operator console and diagnostics client. It sends semantic requests and displays
  STM32-reported state. It does not generate motor PWM or own safety decisions.
- CZAR V1 remains the transport envelope. Its framing and existing wire contract are not changed
  by this integration plan.
- The Robot Control Dispatcher validates/routes application commands, owns bounded command
  slots, command freshness and link-watchdog data. It does not directly drive pins.
- RobotMotionController owns motion state, arming, command lease, stop arbitration and calls a
  platform-independent `RobotMotionPlatformOps` interface.
- The platform adapter owns chassis-specific kinematics, wheel targets, PWM/H-bridge sequencing,
  encoder interpretation, wheel PI, measured motion feedback and physical stopped-state feedback.
- RobotPeripheralController owns per-actuator command replay, lease expiry, interlock checks,
  output readback and OFF-on-link-loss behavior. The hardware backend owns physical pin mapping.
- Event Procedure Engine is STM32-local. It consumes validated event/context snapshots and invokes
  bounded motion/peripheral actions through their existing controllers. It does not run in Android
  callbacks and does not bypass either controller. It is not currently a command type routed by
  RobotControlDispatcher; it is an internal event-driven subsystem.

## 2. Module completeness audit

Legend:
- **Implemented**: source module and tests/contracts exist.
- **Partial / not integrated**: useful primitive exists, but the complete runtime path is missing.
- **Not implemented**: no corresponding production module/path was found in the inspected tree.
- **Not commissioned**: code may exist, but hardware mapping/measurements/acceptance are outstanding.

| Layer | Repository evidence | Status | Missing work |
|---|---|---|---|
| Android USB/CZAR transport | Existing Android USB CDC Probe, CZAR V1 codec/transport | Implemented as diagnostic transport | Manual motion console UI is not present yet; add it as a separate tab in the existing USB Probe, reusing its service and single TX Owner |
| DRIVE_PRESET | C/Java codec, dispatcher mapping, bounded P1 slot, controller command translation | Routed to the firmware-owned controller boundary | Controller readiness is false (zero config, uninitialized adapter); no active motor execution |
| PERIPHERAL_COMMAND / STATUS | C codec, Java-side protocol definitions/tests, bench routing and response | Implemented at protocol/manager level | Confirm complete Android codec coverage and add the operator UI; physical channels remain unavailable in default bench backend |
| Robot Control Dispatcher | Bounded STOP/P1 motion slots, heartbeat, command ID freshness, lease/watchdog logic, tests | Connected to the firmware-owned RobotMotionController through RobotMotionBench | Physical readiness remains false; peripheral routing remains in RobotMotionBench / RobotPeripheralController |
| RobotMotionController | State machine, explicit Arm/Disarm, Step, stop/fault logic, host tests | Initialized in firmware and stepped from RobotFirmwareApp_Service() | Cooperative main-loop cadence only; zero config; no runtime ARM caller; no fixed-rate scheduler integration |
| Platform adapter interface | `RobotMotionPlatformOps` callback bridge plus single-cycle traction service in `robot_stm32_vacuum_traction_service.c` | Callback bridge bound to controller; traction service host-tested | Firmware calls neither adapter Init nor adapter Service; no configured geometry/limits; feedback/interlocks/stopped state not target-qualified; PWM/L298N output not attached or started |
| L298N low-level driver | Signed duty, PWM binding, coast/brake, reversal refusal; adapter source binds per-wheel sequencers to coast + encoder-derived quiet qualification + deadtime + apply | Source-level driver/adapter path implemented and host-testable | Not initialized, attached or started by firmware; quiet threshold/deadtime need target commissioning; encoder quiet is not proof of physical zero or certified stop |
| PWM primitive | STM32 PWM output primitive and tests | Implemented | Final timer/channel/frequency/duty configuration must be verified against actual hardware |
| Encoder capture and estimate | TIM5 CH1/CH2 input capture; age-qualified estimator; direction epoch; adapter-side snapshot projection | Capture is started by firmware Init; estimator/projection are implemented in adapter source | Adapter remains uninitialized, so estimator is not active in runtime feedback; verify electrical levels, pulse waveform and calibrated scaling on target |
| Differential kinematics + wheel PI | Adapter source generates left/right targets, runs per-wheel PI on valid feedback and applies signed duty through L298N sequencers | Implemented in source/host-test scope | Adapter Init/runtime execution is withheld; production geometry, feed-forward/PI parameters and start/stop behavior remain uncommissioned |
| Physical motion feedback | Adapter feedback callback and estimator/odometry source exist | Software projection is implemented but not active/commissioned on target | Validate wheel speed/body velocity, age/validity, interlocks, faults and measured stopped state; no INA226 acquisition driver in active firmware |
| Peripheral controller | Per-channel leases, replay handling, interlocks, readback, service step | Implemented as generic manager | Replace unavailable bench callbacks with a commissioned hardware backend; preserve truthful output readback |
| Side-brush pair | Hardware contract confirms both side-brush motors in parallel on MOSFET CH2, controlled by PC0 (SIDE_BRUSHES_EN) | <strong>GPIO allocation confirmed</strong>; one logical actuator | Keep one shared command/state for the pair |
| Event detection | Existing IMU detector V1/V2 and diagnostic event/latch traces | Partial: detection only | Detection candidate must be correlated with motion/encoder/current/platform context and validated |
| Event Procedure Engine | No production bounded procedure state machine found | Not implemented | Add priority arbitration, bounded phases, feedback completion, timeout, cancellation, terminal safe state and event records |
| Platform-specific policy | Vacuum behavior draft and separate mower safety direction documented | Policy draft only | Convert approved policies into explicit tables/configuration and tests; do not reuse vacuum policy for mower blade |
| Detailed telemetry to Android | MOTION_STATUS remains limited; PLATFORM_TELEMETRY_REQUEST/PLATFORM_TELEMETRY V1 wire contract and literal vectors are defined | Contract frozen; codec/runtime pending | Implement independent Java/C codecs, snapshot producer, poll/response routing and validity-aware Android view |

## 3. Important integration facts and constraints

### Motion path is not yet closed

The firmware application initializes the motion bench and wheel encoder, binds a firmware-owned `RobotMotionController` to the bench dispatcher and the vacuum adapter `RobotMotionPlatformOps`, and calls `RobotMotionController_Step()` from `RobotFirmwareApp_Service()`. This is a fail-closed controller binding only. The firmware does not call `RobotStm32VacuumPlatformAdapter_Init()` or `RobotStm32VacuumPlatformAdapter_Service()`; the separate traction-service translation unit is source/host-tested but not part of the active runtime cycle. Controller limits are zero, no runtime ARM caller exists, dispatcher readiness remains disabled. The controller Step call follows cooperative main-loop cadence, not a measured fixed-rate control schedule. The HAL-independent control scheduler primitive exists but is not called by this service path.
A protocol response or dispatcher ACCEPTED result must not be interpreted as physical execution.

### Encoder capture and adapter feedback implementation

The current firmware `RobotFirmwareApp_Init()` calls `RobotWheelEncoder_Init(&wheel_encoder, &htim5)`,
which starts TIM5 CH1/CH2 input-capture interrupts. The platform adapter source now contains the
pulse-age estimator, direction-epoch projection and consumption path into differential-drive PI.
However, `RobotStm32VacuumPlatformAdapter_Init()` is not called by the firmware, so that estimator
and PI path is not active in the runtime feedback loop. Documentation must distinguish started
hardware capture from adapter source implementation and from target-verified feedback.


### Side-brush pair is one actuator

Both side-brush motors are connected in parallel to MOSFET channel CH2 and are controlled together
by STM32 GPIO PC0 (SIDE_BRUSHES_EN). This allocation is confirmed in the hardware contract and
CubeMX pin report. The software model must expose exactly one side-brush-pair actuator, one command
identity and one requested/applied state. Separate left/right IDs, controls, status fields or telemetry
are not part of this platform.

### Protocol compatibility

- Keep CZAR V1 framing unchanged.
- Keep existing frozen ROBOT CONTROL LINK V1 message layouts and golden vectors unchanged.
- DRIVE_PRESET remains a semantic motion request, not raw PWM.
- PERIPHERAL_COMMAND remains a separate actuator request; do not overload motion fields.
- Additional telemetry/event records require an additive message/schema and independent golden
  vectors/codecs.
- Distinguish CZAR frame sequence, application MESSAGE_ID and actuator/motion COMMAND_ID.
- USB transfer completion, CZAR ACK, application acceptance and physical execution are four
  different states.

### Safety boundaries

- Explicit local arming is required; a direction preset or heartbeat must never arm the platform.
- STOP, link-watchdog expiry, command-lease expiry, fault and interlock loss are STM32-local.
- Invalid or stale feedback must not be converted into a valid zero-speed/stopped indication.
- A zero PWM command or zero setpoint is not proof that the chassis has physically stopped.
- Event recovery must be preemptible by STOP, fault, lift/tilt latch and higher-priority events.
- A procedure may resume the previous motion only if its policy permits it and the original motion
  lease is still valid.
- No motor/peripheral output is enabled merely because firmware compiles.

## 4. Recommended integration order

This order minimizes debugging ambiguity: establish safe hardware primitives first, close the
motion loop second, then expose it to Android, and only then automate events.

### Stage 0 — Freeze interfaces and capability profile

1. Keep the architecture in this document as the target.
2. Reconcile current hardware allocation against the schematic and the actual connector wiring.
3. Declare each actuator as independent, paired/shared, or unavailable in the active platform
   capability profile.
4. Freeze command meanings, units, IDs, response semantics and current golden vectors.
5. Keep the production path disabled until a platform adapter reports valid feedback and readiness.

**Exit criteria:** GPIO/channel allocation is already confirmed by the hardware contract. Record only remaining commissioning values (active polarity, PWM behavior, current limits and measured electrical behavior); represent the side-brush pair as one actuator.

### Stage 1 — Complete and commission the STM32 platform adapter

Source-level building blocks now exist: TIM5 input capture, atomic per-wheel snapshot,
age-qualified wheel-speed estimator, direction epoch tracking, differential target generation,
per-wheel PI, startup acquisition, non-blocking coast/quiet/deadtime sequencing, signed-duty
L298N driver, a `RobotMotionPlatformOps` callback bridge and the single-cycle traction service
in `robot_stm32_vacuum_traction_service.c`. The traction service has a host fixture, but the
firmware application does not call it.

Remaining work is not to recreate these modules. It is to:
1. Integrate adapter Init, drive attachment/start and the single-cycle Service function into
   the firmware-owned control runtime, with explicit safe-state handling.
2. Review every source module and its host-test/CI evidence as one adapter chain.
3. Initialize the adapter only after its complete configuration is supplied from measured
   geometry, encoder scale, current/thermal limits, direction polarity and stop behavior.
3. Verify target encoder levels, edge polarity, pulse capture and speed estimates.
4. Qualify per-wheel startup acquisition, bumpless PI handoff and reversal sequencing on a
   motor-power-isolated bench and then with lifted wheels/current-limited power.
5. Implement/qualify coherent physical feedback, interlocks, fault flags and measured stopped state.
6. Keep PWM/L298N output startup disabled until the safety and commissioning gates are closed.

**Exit criteria:** host/target evidence for adapter state transitions and sensor validity, followed
by controlled low-energy commissioning with an independent reachable power cutoff.


### Stage 2 — Complete the firmware control runtime

The firmware-owned controller is already initialized, connected to the dispatcher/adapter
callbacks and stepped cooperatively from `RobotFirmwareApp_Service()`. The remaining work is:
1. Select the control period and start-lateness tolerance from physical target measurements.
2. Define what a latched scheduler overrun does to controller state and output permission.
3. Integrate the scheduler without allowing catch-up bursts or skipping local safety/STOP work.
4. Implement PC13 release-at-boot qualification, debounce and local ARM/DISARM policy.
5. Provide only measured, bounded controller and adapter configuration.
6. Connect dispatcher readiness to qualified adapter feedback and interlocks.
7. Verify STOP priority, command lease, heartbeat watchdog, disarm, fault and stop-timeout behavior.
8. Keep outputs disabled when feedback, interlocks, schedule health or adapter readiness is invalid.

**Exit criteria:** the full request-to-controller path executes only under qualified local
permission, bounded configuration, fresh feedback and a measured deterministic service schedule.


### Stage 3 — Commission peripheral hardware backend

1. Implement hardware callbacks for each verified output: availability, interlocks, set, readback.
2. Preserve generic per-channel leases and duplicate-command behavior.
3. Configure active polarity, PWM support/frequency/range and current limits from measured hardware.
4. Keep unsupported channels unavailable. Do not fake readback.
5. Verify each channel independently before combined operation.

**Exit criteria:** each exposed channel has verified OFF/ON/PWM behavior as supported, truthful
readback, lease expiry and local OFF behavior on link/interlock loss.

### Stage 4 — Build the Android operator console

1. Reuse the existing CZAR V1 USB transport owner and transport-independent protocol modules.
2. Add DRIVE_PRESET controls and separate peripheral controls.
3. Use a single TX scheduler/owner; UI callbacks do not write USB directly.
4. Implement held-button lease refresh with new command IDs and STOP on release.
5. Show transport completion, application acceptance and physical execution separately.
6. Display motion state, active command, actuator requested/applied state, feedback validity/age,
   faults, watchdog and lease.
7. Do not display independent side-brush controls unless the active platform capability profile
   reports them independently available.

**Exit criteria:** USB reconnect/session handling, STOP priority, stale/duplicate rejection and all
status transitions tested without motor power; then controlled physical tests.

### Stage 5 — Implement the local Event Procedure Engine

1. Define a common event record and a coherent timestamped context snapshot.
2. Separate candidate detection from event confirmation/classification.
3. Correlate IMU with motion state, wheel feedback, current and platform interlocks.
4. Implement deterministic priority/preemption and cancellation.
5. Execute procedures as bounded non-blocking state machines; never use blocking delays.
6. Require feedback-based completion, per-phase timeout, bounded retries and a known safe terminal
   state.
7. Record completion, failure, timeout and cancellation with event/action IDs.
8. Add vacuum and mower policy tables separately. Mower blade restart requires its own explicit
   re-arm policy.

**Exit criteria:** deterministic host tests for every transition and preemption case; hardware tests
with constrained movement; no event procedure can bypass STOP, interlocks or fault latches.

### Stage 6 — Add telemetry and event history to Android

1. Define additive telemetry/event messages without changing frozen V1 layouts.
2. Add C and Java codecs plus shared literal golden vectors.
3. Preserve STM32 monotonic time and Android time as separate clock domains.
4. Expose data validity and age, not just numeric values.
5. Keep event history bounded on STM32 and export/session logging on Android.

**Exit criteria:** loss, stale-data, overflow and reconnect behavior visible and tested; UI never
conflates requested state with measured/applied state.

## 5. Immediate next implementation slice

The controller-to-dispatcher binding and cooperative Step call are already present, and a passive physical service-time baseline is now available (2026-12-17). It does not establish a fixed-rate control period or loaded worst-case timing. The next integration slice is therefore: measure service behavior under defined Android/USB/IMU/LCD loads; select a period and lateness tolerance; define the overrun-to-safe-state response; complete physical feedback/interlock/E-STOP qualification and PC13 ARM logic; then verify STOP/lease/watchdog/fault behavior with simulated and physical platform. Do not initialize/attach L298N, start PWM or enable dispatcher readiness before those prerequisites. Do not change CubeMX pin assignments as part of this slice.

## 6. Scope protection

This plan does not authorize:
- changing `main.c`, the CubeMX `.ioc`, timer allocation or GPIO mapping without explicit review;
- changing CZAR V1 or frozen ROBOT CONTROL LINK V1 layouts;
- enabling uncommissioned motor or peripheral outputs;
- treating the current bench detector as an autonomous recovery engine;

- changing existing L298N coast/brake/reversal semantics as an incidental refactor.

### Stage 1 implementation note — wheel-speed estimator slice

The first isolated Stage 1 slice now exists as
`robot_wheel_speed_estimator.h/.c`. It is HAL-independent and host-testable. It consumes one
wheel's projected encoder snapshot, applies the configured pulse-age limit, reuses the existing
pulse-period conversion math, and separates no-edge, no-period, valid, stale and direction-unknown
states. The host test is
`docs/STM32_INTEGRATIONS/test_robot_wheel_speed_estimator.c`.

This closes only the pure estimation primitive. The adapter still must construct the per-wheel
input from an atomic encoder snapshot, supply commissioned scaling/freshness values, track
H-bridge direction validity across the measured pulse interval, and integrate the estimator with
the PI/L298N sequence. It must not infer physical stopped state from no-edge/stale feedback.



## 2026-12-15 adapter control/odometry validity decision

The motion adapter must expose three distinct layers: per-wheel estimator status, active-wheel traction-control validity, and complete-pair odometry validity. A zero-target wheel is PWM=0/COAST and excluded from PI feedback gating; no encoder edge on that inactive wheel is permitted for traction control but is not a zero-speed measurement or physical STOP. Odometry requires both wheel estimates and becomes unavailable when either is invalid. Every nonzero target, including mixed-sign commands and in-place turns, requires valid feedback from that wheel. The shared startup-to-PI handoff gate includes all nonzero-target wheels. Post-handoff loss on any active wheel latches a common traction fault and coasts both wheels. See docs/STM32_WHEEL_STARTUP_ACQUISITION.md.

Implementation status at this snapshot: DECIDED contract, adapter source not yet reconciled; do not treat this paragraph as runtime capability. Firmware runtime, readiness, interlocks and physical stopped-state remain disabled/fail-closed.


## 2026-12-15 primary adapter policy: per-wheel control modes

The primary motion-adapter design is a two-wheel control-mode manager, not a collection
of function-local startup exceptions. The adapter owns one mode per wheel:

```c
typedef enum
{
    WHEEL_CONTROL_INACTIVE,
    WHEEL_CONTROL_STARTUP,
    WHEEL_CONTROL_CLOSED_LOOP,
    WHEEL_CONTROL_FAULT
} WheelControlMode;
```

The mode meanings and transition rules are normative in
[Wheel startup acquisition contract](../STM32_WHEEL_STARTUP_ACQUISITION.md).
In summary: zero target means INACTIVE + PWM=0/COAST; nonzero target without qualified
feedback means bounded STARTUP using the existing passive startup-acquisition helper;
qualified active wheels cross one shared, bumpless handoff into CLOSED_LOOP; any
post-handoff feedback loss on an active wheel latches common FAULT and coasts both.
No automatic STARTUP fallback/retry is permitted after a closed-loop feedback fault.

The continuous adapter service is the single owner of the full cycle:
atomic encoder pair snapshot -> both estimators -> per-wheel mode/state progression ->
shared startup/PI handoff -> PI -> output sequencers -> L298N -> coherent feedback.
Application code supplies bounded service cadence and configuration, but must not
schedule separate per-wheel PWM writers or bypass the adapter.

Control validity and odometry validity remain separate. The active-wheel control gate
requires valid estimates only for nonzero targets; odometry requires a valid estimate
from both wheels. A wheel mode must never be treated as an estimator status, physical
stopped-state, readiness or interlock result.

### Implementation status update (2026-12-15)

The source implementation now includes the adapter-owned per-wheel mode state and
`RobotStm32VacuumPlatformAdapter_Service()`. It consumes one atomic encoder pair
snapshot, updates both independent estimators, excludes zero-target wheels from the
traction-control gate while preserving pair-only odometry validity, runs independent
startup acquisition, applies a shared bumpless PI handoff, performs non-blocking
output-sequencer steps and applies L298N commands. The L298N driver now enforces a
prepared-direction token and the PI uses linear feed-forward plus signed, direction-
preserving correction.

The service is fail-closed on snapshot/capture loss, invalid service cadence, startup
timeout, stale feedback after a wheel has become READY but before shared handoff, and
any active-wheel feedback loss after handoff. A commanded sign reversal is explicitly
requalified through coast/quiet/deadtime, a new direction epoch, a post-prepare atomic
baseline and STARTUP; automatic restart after a feedback fault remains forbidden.

The source/test additions exist, but HOST_TESTED applies only after the new GitHub
workflow run reports PASS. The service has not been connected to the firmware runtime.
Runtime readiness, interlocks, ARM, physical STOP, motor enable and hardware commissioning
remain separate gates. The implementation sequence now continues with host/CI verification,
target compilation, then a separately reviewed runtime integration change.

The earlier "implementation status at this decision" section is historical and describes
the state before this source update; this section is the current implementation record.


### 2026-12-16 deterministic scheduler implementation slice

A HAL-independent fixed-phase scheduler primitive is now implemented in
`robot_control_scheduler.h/.c` with host tests. It requires an explicit period and
start-lateness tolerance, uses wrap-safe 32-bit microsecond deadlines, does not execute
catch-up bursts, measures cycle execution duration, and latches deadline/execution overruns.

This primitive is not yet integrated into `RobotFirmwareApp_Service()`. The firmware's
current main-loop cadence remains unqualified. No control frequency or lateness tolerance
is selected until target measurements establish the loop latency and worst-case execution
budget. Do not initialize the scheduler with a guessed production period. Before runtime
integration, define the overrun response so a latched scheduler fault cannot leave a future
active control loop silently running without scheduled updates. The current fail-closed
controller configuration and disabled outputs remain unchanged.

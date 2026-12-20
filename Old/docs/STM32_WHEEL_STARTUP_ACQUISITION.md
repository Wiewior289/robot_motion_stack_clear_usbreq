# Wheel startup acquisition contract

Status: DECIDED contract; portable helper and adapter-owned traction service IMPLEMENTED in source and host-test scope. The service is implemented in `robot_stm32_vacuum_traction_service.c`; firmware binds PlatformOps callbacks but calls neither adapter Init nor adapter Service. Active traction runtime and hardware commissioning remain disabled.
Scope: first differential-drive vacuum test platform, two single-channel optical wheel encoders, STM32F405 and L298N traction bridge.

## Single ownership
There is exactly one traction manager. RobotStm32VacuumPlatformAdapter owns startup-to-PI handoff and every L298N output request. The startup helper is passive, HAL-independent state only. It never writes PWM/GPIO, changes bridge direction, blocks, or independently stops the robot. Do not add a second PWM writer or startup controller.

## Encoder and direction model
Each wheel has one optical pulse channel. It measures pulse count and pulse period, not rotation direction. Direction is inferred only from the adapter-confirmed L298N H-bridge direction epoch. A pulse-count increment proves edge activity only.

A usable startup sample requires a nonzero period from at least two edges, a fresh edge within estimator age, a nonzero inferred direction from an epoch stable over the measured interval, and a valid wheel-speed estimate. NO_EDGE, NO_PERIOD, STALE, DIRECTION_UNKNOWN, capture loss and snapshot failure are not zero-speed measurements and cannot complete acquisition.

## Start condition and duty phase
Startup acquisition is mandatory whenever the commanded chassis transitions from a zero wheel-target pair to a nonzero wheel-target pair. It is not repeated on every periodic update while moving. A new start after STOP reacquires feedback.

Before energizing each wheel: establish and confirm the requested H-bridge direction; capture a fresh atomic pulse-count baseline after the direction epoch; apply a caller-configured bounded startup duty with the requested sign.

Each wheel has its own acquisition state, pulse baseline, first-edge timeout and period timeout. Startup duty is held on commanded wheels until all nonzero-target wheels are READY. A wheel with an exactly zero target is commanded to PWM=0 and COAST, is excluded from startup acquisition and PI, and does not require a valid speed estimate for the traction-control gate. Its encoder status remains truthful: NO_EDGE/NO_PERIOD/STALE is not rewritten as zero speed. If both wheel targets are zero, acquisition does not start.

No default duty or timeout is commissioned. 300–500 permille (30–50%) is only a candidate bench sweep, not a production default. Select values using current-limited lifted-wheel tests and record breakaway duty/current/voltage/load.

## Per-wheel progression
IDLE -> WAIT_FIRST_EDGE -> WAIT_PERIOD -> READY; timeout transitions to terminal FAULT.

WAIT_FIRST_EDGE waits for pulse_count to differ from the captured baseline. No first edge before first_edge_timeout_us faults.
WAIT_PERIOD begins on the first observed edge and waits for estimator-qualified period/direction feedback. No valid sample before pulse_period_timeout_us faults.
READY means this wheel has a fresh direction-qualified speed sample. It remains at bounded startup duty until every commanded wheel is READY.
FAULT remains terminal until explicit manager recovery/reset.

Both state machines advance independently from one atomic left/right snapshot. One READY wheel does not enter PI early; all active wheels cross the handoff gate together.

## PI handoff
When all commanded wheels are READY, the manager performs one coordinated handoff to both existing PI controllers. Handoff must be bumpless: seed/track PI state against currently applied startup duty and latest measured speed before PI duty replaces startup duty. Do not insert an uncommanded zero-duty interval or reset bridge direction epoch. The adapter now implements this with RobotDifferentialDrive_TrackWheelPI(); the shared startup/PI handoff is covered by the adapter host-test fixture. If the tracked duty cannot be represented within the configured integral bound, handoff fails closed.

After handoff, feedback is mandatory for every wheel whose target is nonzero. A zero-target wheel is excluded from PI and from the traction-control feedback gate while PWM=0/COAST is commanded. Any active-wheel feedback loss, stale sample, invalid estimate or direction ambiguity requests COAST on both wheels, latches one traction feedback fault and prevents continued motion. Do not automatically retry startup after a fault. A target-zero wheel with continuing encoder edges is still physically moving; it is not considered stopped.

## Fault and STOP
A missing first edge or missing valid period is a traction/encoder acquisition fault. If either commanded wheel faults, latch one drive fault and coast both L298N channels through existing output sequencing. Do not continue driving the healthy wheel.

A zero target/STOP cancels acquisition and requests coast. Helper Cancel only resets helper state; it does not prove a stop or perform hardware output. Readiness, interlocks and physical stopped-state remain fail-closed. Encoder feedback is not a redundant safety channel, physical E-STOP or proof of zero rotor speed.

## Timing and verification
Timeouts are caller-supplied microseconds in TIM2 1 MHz domain, nonzero and <= INT32_MAX. Startup duty is 1–1000 permille and must be clamped by configured differential-drive max PWM. Production values require bench commissioning.

The portable helper test covers first-edge detection, estimator-qualified completion, separate first-edge and period timeouts, pulse-count wrap, TIM2 wrap, invalid config and cancel. The adapter host-test fixture now covers independent wheel progress, shared handoff, zero-target exclusion, post-handoff common fault, and STOP-before-PWM cancellation. The current GitHub Actions run must pass before these tests are classified as HOST_TESTED.

This contract does not authorize firmware runtime integration or motor energization. Keep controller readiness and physical safety gates closed.


## Continuous adapter, control-feedback and odometry contract (DECIDED 2026-12-15)

The platform adapter is designed as the single continuous motion-service owner. Its deterministic service cycle, implemented in `robot_stm32_vacuum_traction_service.c`, consumes one atomic left/right encoder snapshot, updates both wheel estimators, evaluates active-wheel feedback requirements, advances startup/PI control, and applies both wheel outputs through the existing output sequencers. The firmware application must call this service at a bounded cadence; the current `RobotFirmwareApp_Service()` does not yet call it. Do not independently schedule per-wheel PWM writers.

Three validity concepts are deliberately separate:

1. Per-wheel estimate validity (RobotWheelSpeedEstimate.status): describes what the encoder actually measured. NO_EDGE, NO_PERIOD, STALE and DIRECTION_UNKNOWN are never converted into a fabricated zero velocity.
2. Traction-control feedback validity: requires valid, fresh, direction-qualified estimates only for wheels with nonzero wheel-speed targets. A zero-target wheel is commanded PWM=0/COAST and excluded from PI. Its lack of encoder edges is permitted for this control gate.
3. Odometry pair validity: requires valid, fresh, direction-qualified estimates from both wheels. Differential-drive body velocity cannot be reconstructed from one wheel alone. If either estimate is unavailable, odometry is invalid/unavailable; do not substitute zero for the missing wheel.

For a zero-target wheel, PWM=0 is an output command, not a measured physical state. If encoder edges continue, preserve the measured estimate/status and do not claim the wheel is stationary. This exception is not a stop qualifier and cannot satisfy physical STOP, reversal quiet qualification, readiness or interlocks.

Examples:
- L=0, R=250 mm/s: left is coasted and excluded from PI feedback gating; right requires valid feedback. Odometry is invalid unless the left encoder independently provides a valid estimate.
- L=250, R=-50 mm/s: both wheels are active and both require valid feedback. Opposite signs are intentional differential motion, not an inactive-wheel exception.
- L=-v, R=+v: both wheels remain active; equal magnitude and opposite direction describe an in-place turn. Both encoders remain mandatory for control and odometry.

When an active wheel loses valid feedback after PI handoff, the adapter latches a common traction fault and coasts both wheels. No automatic retry is permitted. During startup, per-wheel acquisition progresses independently, but the PI handoff is a shared gate across all nonzero-target wheels. Startup duty and timeout values remain caller-supplied and uncommissioned.

feedback_valid exposed to odometry means a complete valid pair, not merely that the active wheel(s) can be controlled. Keep valid_mask as the per-wheel evidence. The control gate must be represented separately and must never be used as odometry validity.

This decision supersedes earlier working wording in this file and in adapter handoff notes that required both wheel estimates for PI unconditionally. It does not relax physical-stop qualification or authorize firmware runtime motor enablement.


## Global per-wheel control-mode policy (DECIDED 2026-12-15)

This is the primary adapter control policy. It supersedes any design that scatters
startup exceptions or feedback-validity exceptions across individual functions.

Each wheel is managed by the adapter with one explicit control mode:

```c
typedef enum
{
    WHEEL_CONTROL_INACTIVE,
    WHEEL_CONTROL_STARTUP,
    WHEEL_CONTROL_CLOSED_LOOP,
    WHEEL_CONTROL_FAULT
} WheelControlMode;
```

Mode semantics:

- `WHEEL_CONTROL_INACTIVE`: target is exactly zero. The adapter requests PWM=0/COAST;
  startup acquisition and PI are skipped for this wheel. Its estimator continues to
  report the actual encoder state. INACTIVE does not mean physically stopped.
- `WHEEL_CONTROL_STARTUP`: target is nonzero, but this wheel has not yet qualified
  closed-loop feedback. The adapter performs the existing per-wheel startup-acquisition
  procedure and applies only caller-configured, bounded startup duty with the requested
  direction. This is the one intentional open-loop phase.
- `WHEEL_CONTROL_CLOSED_LOOP`: the shared handoff has completed. This wheel is driven
  by its own PI controller using its own valid, fresh, direction-qualified estimate.
- `WHEEL_CONTROL_FAULT`: this wheel has entered a terminal control fault. The common
  adapter fault policy coasts both wheels and prevents automatic restart.

The adapter owns both wheel modes and the shared transition policy. The startup helper
remains a passive per-wheel qualification state machine; it does not own PWM, direction,
fault arbitration or recovery. It is not replaced or duplicated by the mode enum.

### Entry, progression and shared handoff

- A transition from a zero target pair to a pair containing one or two nonzero targets
  enters STARTUP independently for each nonzero-target wheel. A zero-target wheel enters
  INACTIVE and is coasted.
- A new commanded start after an explicit STOP follows the same acquisition path.
- Each active wheel independently establishes its direction epoch, captures a fresh
  atomic pulse-count baseline after direction preparation, applies bounded startup duty,
  and advances its own startup helper.
- A wheel may become individually acquisition-ready before the other. It remains in
  STARTUP at bounded startup duty; it must not enter PI early.
- The adapter opens one shared handoff gate only when every currently nonzero-target
  wheel is acquisition-ready. All active wheels then transition to CLOSED_LOOP in the
  same service cycle.
- The handoff must seed/track each PI state against its currently applied startup duty
  and latest measured speed. It must not insert a zero-duty gap or reset a valid
  direction epoch.
- If a target becomes zero during acquisition, that wheel transitions to INACTIVE and
  is coasted; the shared gate is evaluated against the remaining active wheels.
- If all targets become zero, startup is cancelled and both wheels are coasted.

### Fault boundary and no implicit recovery

The open-loop phase is a bounded startup exception only. It is not a general fallback
for loss of feedback during normal closed-loop motion.

After the shared handoff, invalid, stale or direction-ambiguous feedback from any
nonzero-target wheel transitions the common traction controller to FAULT, requests
COAST on both wheels, and latches the fault. Do not return that wheel to STARTUP and
do not retry automatically. A subsequent start requires the explicit manager-level
fault recovery/reset and re-arm policy; that recovery policy remains separately
specified and must not be inferred from clearing a helper.

The zero-target exception remains limited to traction control. Complete-pair odometry
still requires two valid wheel estimates. The enum mode is not estimator validity,
odometry validity, physical STOP, readiness or interlock evidence.

### Required adapter implementation and acceptance tests

The adapter must expose one deterministic continuous service cycle with this ownership
order: atomic encoder-pair snapshot; both estimator updates; per-wheel mode evaluation;
per-wheel startup-helper progression; shared handoff decision and PI seeding/update;
both output-sequencer steps; L298N output application; coherent feedback publication.

No application-level or per-wheel secondary PWM writer is allowed. The firmware service
scheduler must call this adapter cycle at a bounded cadence; the cycle must reject or
fault on invalid timing according to the adapter contract rather than silently reuse
stale duty.

Required host tests include: one active/one inactive wheel; both active; mixed-sign
targets; in-place turn; independent acquisition progress; shared handoff barrier;
bounded startup duty; bumpless handoff; target-zero during startup; STOP cancellation;
one active-wheel acquisition timeout coasting both; post-handoff feedback loss latching
common FAULT; no automatic retry; and odometry remaining invalid when either estimate
is unavailable.

The mode manager, continuous service cycle, independent startup progression, shared
startup-to-PI handoff, PI tracking/seed and common post-handoff traction fault are now
implemented by `RobotStm32VacuumPlatformAdapter_Service()` in the separate
`robot_stm32_vacuum_traction_service.c` translation unit and exercised by the adapter
host-test fixture. The firmware application does not currently call this function. The
service consumes one atomic pair snapshot and is intended to be the sole production
traction cycle when integrated. The older split update/control/apply functions remain for compatibility
and diagnostics; do not combine them with Service() or use them as a second writer.

A STARTUP wheel that has reached READY must still have a currently VALID estimate while
waiting for a peer. If that estimate becomes stale/invalid before the shared handoff, the
adapter faults both wheels rather than handing off stale data or silently restarting.
A commanded target sign change is a deliberate new direction epoch: the output sequencer
coasts, qualifies quiet/deadtime, prepares the new bridge direction, then the service
captures a post-prepare atomic baseline and re-runs startup acquisition. This is not a
recovery path for feedback loss.

The PI uses the Alpha Rover-style linear feed-forward idea, but retains signed measured
velocity and projects it onto the commanded direction. Reverse physical motion therefore
increases error. The PI correction can reduce duty to its 1-permille direction-preserving
floor, but cannot command reverse polarity. The 1-permille floor is a digital output floor,
not a measured motor breakaway duty. Bumpless handoff seeds the integral to the currently
applied startup duty; seeding rejects values that cannot be represented within the configured
integral bound.

The code and new host test sources are committed, but passing host/CI execution must be
confirmed from the corresponding workflow run. Startup duty, first-edge/period timeouts,
reversal deadtime, speed limits and PI gains remain caller-supplied and uncommissioned.
The controller-to-dispatcher runtime binding and cooperative Step call exist, but the platform
adapter is not initialized; PC13 has no application debounce/ARM path; readiness, interlocks,
physical stopped-state and motor enable remain fail-closed.


## Reversal quiet-time lower bound

For an output reversal, the stop qualifier's required no-pulse interval is
`max(min_coast_quiet_us, ceil(circumference_um * 1000 / (counts_per_revolution * max_qualified_speed_mm_s)))`.
Both elapsed time since COAST and elapsed time since the most recent pulse must reach this
interval. Any new pulse restarts the latter. The configured minimum quiet duration is a real
lower bound, not a validation-only parameter. This is still a software qualifier, not proof
that the physical rotor has zero speed.

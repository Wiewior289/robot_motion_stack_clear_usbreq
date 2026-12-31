# Motion control and traction contract

**Revision:** 2026-12-20; adaptive-startup and active-set clarifications updated 2026-12-26  
**Scope:** shared motion controller and current vacuum-platform traction adapter  
**Status:** REQUIRED behavior; implementation state is summarized separately below.

## 1. Ownership and execution

STM32 owns command validation, motion state, leases, local watchdog, wheel targets, feedback qualification, traction output sequencing and local stop execution. Android may request bounded motion and display authoritative STM32 responses; it must not write PWM, GPIO, H-bridge direction or safety outputs.

The software boundary is:

Android request → USB/CZAR transport → application router → control dispatcher → RobotMotionController → RobotMotionPlatformOps → platform adapter → actuator driver.

The dispatcher is the protocol/application handoff. The Motion Controller owns the motion state machine. The platform adapter owns platform geometry, wheel kinematics, encoder semantics, feedback validity, traction service and actuator output sequencing.

## 2. Wheel feedback model

The vacuum platform has one pulse channel per wheel. A pulse stream gives edge activity and period, not physical rotation direction. Direction is inferred only from the adapter-confirmed L298N direction epoch. Never label this as measured quadrature direction.

Keep three distinct notions:
1. **Estimator validity:** whether a wheel has a fresh, direction-qualified speed estimate. NO_EDGE, NO_PERIOD, STALE, DIRECTION_UNKNOWN and capture failure are not zero speed.
2. **Traction-control validity:** every wheel with a nonzero target must have valid feedback. A zero-target wheel is commanded PWM=0/COAST and excluded from PI gating; its encoder state remains truthful.
3. **Odometry validity:** requires a valid, fresh estimate from both wheels. Never calculate complete-pair odometry by substituting zero for a missing wheel.

## 3. Startup and closed-loop PI handoff

For each commanded nonzero wheel, the adapter executes an independent breakaway/acquisition sequence. STM32 deterministically supplies the requested direction through the L298N direction inputs; the single-channel encoder is not a direction sensor.

Per wheel:
- establish the requested H-bridge direction at zero duty;
- capture a fresh atomic pulse-count baseline after the direction epoch is established;
- apply the configured initial startup duty only after direction and baseline are confirmed;
- start the first-edge deadline from confirmed nonzero PWM application; ramp steps never restart or extend this deadline;
- while in WAIT_FIRST_EDGE, advance startup duty by 50 permille every 30 ms, with one step maximum per service call;
- for the current supervised vacuum bench profile, begin at 400 permille and use a 100 ms first-edge deadline. The nominal 1 ms-service sequence is 400 permille at 0 ms, 450 at 30 ms, 500 at 60 ms and 550 at 90 ms. Timeout is checked before a due ramp step; delayed service does not produce catch-up bursts;
- the first raw edge ends the breakaway ramp immediately and starts the independent 50 ms pulse-period qualification deadline. Hold the last successfully applied startup duty unchanged throughout WAIT_PERIOD; do not reduce it or start PI from one edge;
- a second captured edge and the estimator's fresh, direction-qualified period/speed validation are required before the wheel enters READY. The period timeout is absolute from the first edge;
- a wheel that reaches READY holds its actual startup duty while another active wheel is still acquiring.

All currently active wheels must have valid, fresh, direction-qualified feedback before the shared closed-loop gate opens. The coordinated handoff is bumpless: seed/track PI state against each entering wheel's actually applied startup duty and latest measured speed. Already-closed-loop peers retain their PI state and applied duty while the shared gate is temporarily closed for a newly active or reversing wheel. After handoff, the STM32 PI is the sole owner of speed correction and may increase or decrease duty according to measured speed error. The startup profile imposes no artificial minimum-duty floor on closed-loop PI. Android supplies bounded body-velocity requests only.

The state boundary is STARTUP_DUTY_RAMP → WAIT_PERIOD_WITH_HELD_DUTY → READY → BUMPLESS_HANDOFF → CLOSED_LOOP_PI. A zero-target wheel remains inactive/coasted and is excluded from the active feedback gate.

A target-zero wheel is INACTIVE and coasted. If both targets become zero, cancel acquisition and coast both wheels. The zero-target exception does not make the wheel physically stopped and does not relax odometry's complete-pair requirement.

When the active set expands because a wheel changes from zero target to nonzero, or when an active wheel changes direction, the shared PI update gate closes while that wheel performs startup reacquisition. Any already-closed-loop peer holds its last successfully applied duty without further PI updates and retains its existing PI accumulator. Once every currently active wheel has fresh, direction-qualified feedback, perform the coordinated handoff: seed only wheels still in STARTUP against their actually applied startup output; preserve PI state for peers that were already in CLOSED_LOOP. Resume PI updates for the complete active set on the next control tick. Removing a wheel from the active set does not require feedback from that now-inactive wheel; the remaining active set continues under its own qualified feedback.

After handoff, invalid/stale/direction-ambiguous feedback on any active wheel latches a common traction fault and coasts both wheels. Do not retry startup automatically after a post-handoff feedback fault.

## 3a. Adaptive per-wheel closed-loop duty — 2026-12-29 owner update

**Normative precedence:** This subsection replaces Section 3's coordinated/shared PI handoff and active-set peer-hold requirements **for the vacuum test-platform production traction service**. Historical shared-handoff descriptions in Section 3 and the as-built values in Section 7 describe the previous implementation; they are not requirements for the new adaptive regulator.

- Preserve the existing independent STARTUP sequence: 400 permille initial, +50 permille every 30 ms before first raw edge, hold actually applied duty after first edge through second edge and direction-qualified valid period.
- Each READY wheel independently enters CLOSED_LOOP. The other wheel may remain in STARTUP. Each closed-loop wheel holds and corrects its own duty without a shared active-set PI gate.
- Seed closed-loop state from that wheel's **actually applied L298N duty**, never from an assumed linear target-speed feed-forward such as 240 permille at 120 mm/s.
- For each wheel, compute expected encoder period from nominal circumference, counts/revolution and commanded speed magnitude. A new measured edge qualifies period-based over/under-speed correction. An overdue edge qualifies **pre-timeout** upward duty correction using age since the last physical edge. Do not treat absence of an edge as a measured zero speed, signed direction, or odometry distance.
- Fixed-phase 1 ms scheduler polls correction eligibility. PWM carrier and scheduler do **not** imply duty correction every 1 ms. A corrected duty remains applied across PWM cycles; issue at most one bounded step per eligible correction window. Each wheel owns its correction timestamp and latest consumed edge count.
- Candidate **supervised vacuum bench** parameters (owner update 2026-12-31): normal new-edge correction uses ±5% period tolerance, ±25 permille and max(10000 us, upper normal period) window. Missing-edge recovery retains +20% expected-period threshold, +50 permille and max(5000 us, 2 × expected period) window, only with no new edge and valid feedback. Both paths share the last correction timestamp; no catch-up bursts. Numeric cap remains 1000 permille. The configured closed-loop edge-age limit remains 100000 us; stale feedback still faults both wheels. They are provisional and require physical calibration of mechanical response, motor current and temperature.
- For a nonzero signed target, clamp duty to 1..max_pwm_permille to preserve the prepared H-bridge direction; 1 permille is a representable direction token, **not** a breakaway floor. Zero target coasts. Preserve the existing reversal sequencer.
- Per-wheel updates may have asymmetric duty to maintain identical commanded wheel speeds. A feedback fault in any active wheel still latches a **common** traction fault and coasts both. The existing absolute feedback timeout is not restarted by duty corrections. No automatic startup/re-arm after a feedback fault.
- Keep the raw pulse-period velocity estimate, validity flags and cumulative pulse counters unchanged for Android diagnostics and future odometry. Current Android UI and CZAR/protocol bytes remain unchanged.
- The legacy split-API feed-forward/PI implementation is retained for compatibility; it is **not** the production vacuum traction correction path after this change. Avoid extrapolating the vacuum L298N duty semantics to an unknown mower BLDC module.
- Host CI proves only software properties. Initially test with wheels lifted and short supervised intervals; measure motor current and temperature before increasing mechanical loading. No evidence currently qualifies stall current or physical stability.

## 4. Direction reversal and outputs

There is one traction manager and one owner of L298N output requests: the vacuum platform adapter. Do not add a second PWM writer. Reversal uses coast, encoder-derived quiet qualification, deadtime, direction preparation, a fresh post-prepare baseline and startup reacquisition. Do not reverse bridge polarity directly from a changed Android target.

Encoder quiet is a software qualification based on the single-channel signal. It is not an independent safety channel or proof of zero rotor speed.

## 5. STOP and terminal states

A STOP request cancels traction targets and initiates the locally owned output stop sequence. The controller remains STOPPING until the platform feedback reports stopped, or enters FAULT if feedback is lost or the configured stop timeout expires. A request accepted by dispatcher, transport ACK, controller STOPPING state, zero target or PWM=0 is not by itself physical stop completion.

When STOP is requested while ARMED, it does not revoke ARM authority or dispatcher motion readiness. After feedback-qualified completion the controller enters STOPPED and may accept a fresh bounded SET_MOTION without another ARM request. STOP does not automatically resume movement: a new motion command is required. When STOP is received while already disarmed, SAFE_STANDBY remains the terminal state. DISARM and session rollover retain their separate authority-revocation behavior.

STOP must remain processable as priority P0 even when normal motion readiness is false. It must not depend on Android, USB, IMU, YOLO or a new command lease to execute locally.

## 6. Fixed-phase control service

The current bench runtime uses a fixed-phase motion scheduler:
- period: 1,000 µs;
- maximum start lateness: 250 µs;
- no catch-up bursts;
- execution duration and deadline overruns are observed;
- a latched scheduler overrun triggers local DISARM/STOP and does not auto-recover/re-arm.

These values are a provisional supervised bench profile, not a loaded timing qualification or production timing guarantee. Re-measure under concurrent USB CDC, IMU batching, heartbeat, operator control, LCD and diagnostic traffic before physical traction acceptance.

## 7. As-built status observed on 2026-12-20

The inspected firmware source initializes the adapter, attaches the L298N driver and starts both PWM carriers at zero duty. The 1 ms scheduler is initialized and polled from RobotFirmwareApp_Service(); on a due tick the application refreshes encoder feedback, handles a pending session change, steps the Motion Controller and services traction when a target is valid.

The current bench configuration in robot_firmware_app.c is:
- track width 235 mm;
- 720 selected-edge counts/revolution and 191640 µm nominal wheel circumference;
- maximum wheel speed 500 mm/s and maximum PWM 1000 permille;
- maximum absolute body linear velocity 250 mm/s; Android manual linear range 50–250 mm/s (default 120 mm/s); angular limit remains 600 mrad/s;
- startup duty 400 permille initial; +50 permille every 30,000 µs only in WAIT_FIRST_EDGE, nominally 400/450/500/550 permille at 0/30/60/90 ms; first-edge timeout 100,000 µs and pulse-period timeout 50,000 µs; first raw edge freezes the ramp and applied duty is held through WAIT_PERIOD until estimator-qualified feedback is valid;
- reversal deadtime 50,000 µs;
- PI Kp 256 Q8, Ki 0, integral limit ±500 permille, maximum update interval 100,000 µs;
- controller link watchdog 1,500,000 µs, stop timeout 1,000,000 µs, command validity ceiling 500 ms;
- initial ARM without prior stop proof is allowed only by the explicit bench configuration flag; the runtime treats this as a one-shot boot exception consumed by the first accepted ARM, STOP sequence, DISARM or session rollover.

These are values found in source, not fully commissioned motor constants. They must not be copied as mower or production defaults.


## 8. Legacy startup-duty tuning interface

TRACTION STARTUP DUTY V1 (0x1D/0x1E) remains in the wire registry for compatibility with the earlier bench console. The current Android manual traction console no longer displays or sends these controls. The normal operator path supplies only bounded body-velocity requests; startup duty is generated locally by the STM32 adaptive acquisition state.

The legacy RAM setting remains bounded by the adapter configuration and does not write Flash, EEPROM or external storage. The current bench default is 400 permille; first-edge ramp and hold behavior are defined in Section 3. This legacy interface is not part of normal speed control and must not be used to tune duty concurrently with Linear/Angular requests.

## 9. Evidence boundary

Host tests and CI demonstrate software behavior within their test seams. They do not prove physical wheel rotation, direction, current limits, loaded scheduler timing, mechanical stop distance, relay contact position, E-STOP interruption or mower safety. Those remain separate hardware acceptance gates.

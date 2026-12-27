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

## 3. Startup and PI handoff

For each commanded nonzero wheel:
- establish the requested H-bridge direction at zero duty;
- capture a fresh atomic pulse-count baseline after the direction epoch is established;
- apply an initial 100 permille startup duty only after the direction and baseline are confirmed;
- independently ramp that wheel by 30 permille every 10 ms, saturating at 500 permille, while waiting for estimator-qualified feedback;
- enforce a 100 ms first-edge deadline measured from confirmed nonzero PWM application; ramp steps never restart or extend this deadline;
- the first raw edge ends first-edge acquisition and starts the 50 ms pulse-period deadline, but does not stop the ramp;
- continue ramping during WAIT_PERIOD until a fresh, direction-qualified speed estimate is valid; then stop the startup ramp and enter READY. The pulse-period timeout is absolute from the first captured edge and has priority over another ramp step.

All active wheels must qualify before any active wheel enters closed-loop PI. The handoff is coordinated and bumpless: PI state is tracked/seeded against the currently applied startup duty and latest measured speed. A wheel that becomes READY early remains in bounded STARTUP until the shared gate opens. After handoff, the existing PI is the only owner of speed correction; it increases or decreases PWM from measured speed error. Android supplies body-velocity requests only and does not select motor duty.

A target-zero wheel is INACTIVE and coasted. If both targets become zero, cancel acquisition and coast both wheels. The zero-target exception does not make the wheel physically stopped and does not relax odometry's complete-pair requirement.

When the active set expands because a wheel changes from zero target to nonzero, or when an active wheel changes direction, the shared PI update gate closes while that wheel performs startup reacquisition. Any already-closed-loop peer holds its last successfully applied duty without further PI updates and retains its existing PI accumulator. Once every currently active wheel has fresh, direction-qualified feedback, perform the coordinated handoff: seed only wheels still in STARTUP against their actually applied startup output; preserve PI state for peers that were already in CLOSED_LOOP. Resume PI updates for the complete active set on the next control tick. Removing a wheel from the active set does not require feedback from that now-inactive wheel; the remaining active set continues under its own qualified feedback.

After handoff, invalid/stale/direction-ambiguous feedback on any active wheel latches a common traction fault and coasts both wheels. Do not retry startup automatically after a post-handoff feedback fault.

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
- startup duty 100 permille initial, adaptive +30 permille every 10,000 µs up to 500 permille through WAIT_FIRST_EDGE and WAIT_PERIOD; the ramp stops only when estimator-qualified speed feedback is valid; first-edge timeout 100,000 µs and pulse-period timeout 50,000 µs;
- reversal deadtime 50,000 µs;
- PI Kp 256 Q8, Ki 0, integral limit ±500 permille, maximum update interval 100,000 µs;
- controller link watchdog 1,500,000 µs, stop timeout 1,000,000 µs, command validity ceiling 500 ms;
- initial ARM without prior stop proof is allowed only by the explicit bench configuration flag; the runtime treats this as a one-shot boot exception consumed by the first accepted ARM, STOP sequence, DISARM or session rollover.

These are values found in source, not fully commissioned motor constants. They must not be copied as mower or production defaults.


## 8. Legacy startup-duty tuning interface

TRACTION STARTUP DUTY V1 (0x1D/0x1E) remains in the wire registry for compatibility with the earlier bench console. The current Android manual traction console no longer displays or sends these controls. The normal operator path supplies only bounded body-velocity requests; startup duty is generated locally by the STM32 adaptive acquisition state.

The legacy RAM setting remains bounded by the adapter configuration and does not write Flash, EEPROM or external storage. Adaptive acquisition clamps its initial applied duty to 500 permille and uses the fixed ramp profile described in Section 3. This legacy interface is not part of normal speed control and must not be used to tune duty concurrently with Linear/Angular requests.

## 9. Evidence boundary

Host tests and CI demonstrate software behavior within their test seams. They do not prove physical wheel rotation, direction, current limits, loaded scheduler timing, mechanical stop distance, relay contact position, E-STOP interruption or mower safety. Those remain separate hardware acceptance gates.

# Wheel startup acquisition contract

Status: DECIDED behavior; portable per-wheel helper IMPLEMENTED; adapter integration and runtime use PENDING.
Scope: first differential-drive vacuum test platform, two single-channel optical wheel encoders, STM32F405 and L298N traction bridge.

## Single ownership
There is exactly one traction manager. RobotStm32VacuumPlatformAdapter owns startup-to-PI handoff and every L298N output request. The startup helper is passive, HAL-independent state only. It never writes PWM/GPIO, changes bridge direction, blocks, or independently stops the robot. Do not add a second PWM writer or startup controller.

## Encoder and direction model
Each wheel has one optical pulse channel. It measures pulse count and pulse period, not rotation direction. Direction is inferred only from the adapter-confirmed L298N H-bridge direction epoch. A pulse-count increment proves edge activity only.

A usable startup sample requires a nonzero period from at least two edges, a fresh edge within estimator age, a nonzero inferred direction from an epoch stable over the measured interval, and a valid wheel-speed estimate. NO_EDGE, NO_PERIOD, STALE, DIRECTION_UNKNOWN, capture loss and snapshot failure are not zero-speed measurements and cannot complete acquisition.

## Start condition and duty phase
Startup acquisition is mandatory whenever the commanded chassis transitions from a zero wheel-target pair to a nonzero wheel-target pair. It is not repeated on every periodic update while moving. A new start after STOP reacquires feedback.

Before energizing each wheel: establish and confirm the requested H-bridge direction; capture a fresh atomic pulse-count baseline after the direction epoch; apply a caller-configured bounded startup duty with the requested sign.

Each wheel has its own acquisition state, pulse baseline, first-edge timeout and period timeout. Startup duty is held on commanded wheels until all nonzero-target wheels are READY. A wheel with an exactly zero target is not energized and is excluded from acquisition; zero target is not an encoder fault. If both wheel targets are zero, acquisition does not start.

No default duty or timeout is commissioned. 300–500 permille (30–50%) is only a candidate bench sweep, not a production default. Select values using current-limited lifted-wheel tests and record breakaway duty/current/voltage/load.

## Per-wheel progression
IDLE -> WAIT_FIRST_EDGE -> WAIT_PERIOD -> READY; timeout transitions to terminal FAULT.

WAIT_FIRST_EDGE waits for pulse_count to differ from the captured baseline. No first edge before first_edge_timeout_us faults.
WAIT_PERIOD begins on the first observed edge and waits for estimator-qualified period/direction feedback. No valid sample before pulse_period_timeout_us faults.
READY means this wheel has a fresh direction-qualified speed sample. It remains at bounded startup duty until every commanded wheel is READY.
FAULT remains terminal until explicit manager recovery/reset.

Both state machines advance independently from one atomic left/right snapshot. One READY wheel does not enter PI early; all active wheels cross the handoff gate together.

## PI handoff
When all commanded wheels are READY, the manager performs one coordinated handoff to both existing PI controllers. Handoff must be bumpless: seed/track PI state against currently applied startup duty and latest measured speed before PI duty replaces startup duty. Do not insert an uncommanded zero-duty interval or reset bridge direction epoch. The exact adapter seeding implementation and tests are mandatory integration work.

After handoff, dual-wheel feedback remains mandatory. Any active-wheel feedback loss, stale sample, invalid snapshot or direction ambiguity invalidates the pair, requests coast on both wheels, latches a traction feedback fault and prevents continued motion. Do not automatically retry startup after a fault.

## Fault and STOP
A missing first edge or missing valid period is a traction/encoder acquisition fault. If either commanded wheel faults, latch one drive fault and coast both L298N channels through existing output sequencing. Do not continue driving the healthy wheel.

A zero target/STOP cancels acquisition and requests coast. Helper Cancel only resets helper state; it does not prove a stop or perform hardware output. Readiness, interlocks and physical stopped-state remain fail-closed. Encoder feedback is not a redundant safety channel, physical E-STOP or proof of zero rotor speed.

## Timing and verification
Timeouts are caller-supplied microseconds in TIM2 1 MHz domain, nonzero and <= INT32_MAX. Startup duty is 1–1000 permille and must be clamped by configured differential-drive max PWM. Production values require bench commissioning.

The portable helper test covers first-edge detection, estimator-qualified completion, separate first-edge and period timeouts, pulse-count wrap, TIM2 wrap, invalid config and cancel. Adapter tests must additionally cover independent wheel progress, pair gate, one-wheel timeout stopping both, zero-target exclusion, signed bounded duty, bumpless PI handoff, post-handoff feedback loss and STOP cancellation.

This contract does not authorize firmware runtime integration or motor energization. Keep controller readiness and physical safety gates closed.

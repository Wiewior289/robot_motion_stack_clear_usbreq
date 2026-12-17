# STM32 wheel encoder input-capture layer

Status: TIM5 input capture is started by firmware; pulse snapshot, age-qualified estimator, direction epoch and adapter-side PI/output integration exist in source. The adapter is not initialized by firmware, so no closed-loop traction control is active on target.

## Hardware mapping

- Left pulse input: PA0 / TIM5_CH1
- Right pulse input: PA1 / TIM5_CH2
- CubeMX config: TIM5 32-bit free-running, PSC=83, falling edge, APB1 timer clock 84 MHz. Nominal counter tick = 1 MHz.
- Current generated TIM5 MSP code enables the TIM5 IRQ and configures PA0/PA1 AF2.

The new RobotWheelEncoder_Init() starts both channels with HAL_TIM_IC_Start_IT(). The callback increments per-wheel pulse counters and captures the period between falling edges. TIM2 provides the last-edge timestamp in the application microsecond clock domain.

## Direction limitation

Each optical encoder is single-channel. The capture layer measures pulse count and period only. Signed speed is calculated using the commanded H-bridge direction; it is an inferred sign, not an independent direction measurement. Do not treat this as quadrature feedback or as proof against a wheel being back-driven.

## Calibration math

RobotWheelEncoderMath converts counts to distance and pulse deltas to integer mm/s. It requires calibrated counts/revolution and rolling circumference. The hardware note's 720 selected edges/revolution and 61 mm wheel diameter yield nominal 191.64 mm circumference and about 3.757 counts/mm. This is a geometric starting estimate only.

At that nominal scale, 751 counts is near 200 mm. It must not be used as a commissioned stopping/recovery target until measured on the assembled robot under load.

An in-place 45-degree turn still requires measured track width and effective rolling circumference. No turn target is derived here.

## Safety and integration

The encoder module does not start PWM or command the L298N. Starting TIM5 capture is input-only. The motion controller remains uninstantiated in the application and dispatcher readiness remains false. No traction command can energize the H-bridge through this change.

The capture ISR does minimal work: read CCR, increment 32-bit pulse count, update period and timestamp. Consumers use a short interrupt-masked snapshot. The application starts TIM2 before enabling captures.

Host tests for the pure conversion math are in docs/STM32_INTEGRATIONS/test_robot_wheel_encoder_math.c. The HAL capture ISR itself requires STM32CubeIDE build and hardware verification.

## Age-qualified wheel-speed estimator

The portable estimator is implemented in:

- `Core/Inc/robot_wheel_speed_estimator.h`
- `Core/Src/robot_wheel_speed_estimator.c`

It consumes a HAL-independent projection of one wheel's `RobotWheelEncoderSnapshot` and uses
the latest pulse period plus TIM2 age. It reuses `RobotWheelEncoderMath_ComputeSpeedMmS()`.
Current CubeMX configuration sets TIM5 and TIM2 to 1 MHz (PSC=83 from the 84 MHz APB1 timer
clock), so both timing fields are interpreted as microseconds.

The caller supplies calibrated `counts_per_revolution`, rolling circumference in micrometres,
and `max_edge_age_us`. No production value for these is selected by the estimator. `max_edge_age_us` is restricted to
`INT32_MAX` or less so the configured age horizon stays below half the uint32 timer range. Host tests
use the existing nominal 720 counts/revolution and 191640 um circumference only as fixture data,
and 100000 us as a freshness boundary only for testing.

Status meanings:

- `NO_EDGE`: capture is active but this wheel has not produced an edge since initialization.
- `NO_PERIOD`: one edge exists, but there is not yet a second edge to calculate a period.
- `VALID`: edge age is within the configured limit, a nonzero period exists, and the caller
  supplied a valid inferred direction (-1 or +1).
- `DIRECTION_UNKNOWN`: pulse-period magnitude is available, but the caller supplied direction
  zero. Signed speed is not valid.
- `STALE`: last edge age exceeds the configured limit. Numeric speed outputs are zeroed.
- `INVALID`: capture is inactive or the estimate cannot be produced.

No status means “physically stopped”. In particular, `NO_EDGE` and `STALE` must not be
converted into a valid zero-speed reading. The integer mm/s conversion truncates fractional
values, so a `VALID` estimate may also quantize to 0 mm/s at very low speed; that is still not
a physical stop proof. A missing pulse can be a stationary wheel, a
disconnected sensor, a failed sensor or a stalled acquisition path.

Because the encoder is single-channel, direction is supplied by the adapter from the applied
H-bridge state. The adapter may supply a nonzero direction only when it can establish that the
direction was stable over the pulse interval represented by the period. During coast, reversal,
or an uncertain transition, pass zero and treat the signed estimate as unavailable. The
estimator does not independently measure wheel direction.

Host test: see `docs/STM32_INTEGRATIONS/test_robot_wheel_speed_estimator.c` and
`tests/README.md`. The estimator and direction projection are consumed by the
vacuum-platform adapter source, which also feeds differential targets/PI. They are not active
in the target runtime because the firmware does not call adapter Init. No target pulse
validation, calibrated speed result or stopping-threshold commissioning is claimed.


## H-bridge direction epoch qualification

The portable helper `robot_wheel_direction_tracker.c/.h` records the timestamp of each change
in the adapter-confirmed applied H-bridge direction. For a captured pulse interval, it compares
that transition timestamp with the TIM2 timestamp of the ending edge and the TIM5 pulse-period
duration. A direction sign is returned only when the latest transition is strictly before the
whole measured interval. A transition inside the interval or after the ending edge returns
unknown direction. Coast is represented as direction zero.

The comparison uses unsigned uint32 subtraction for TIM2 wrap and rejects pulse periods above
`INT32_MAX`, where ordering cannot be established unambiguously. Both TIM2 timestamps and
TIM5 pulse periods are configured at 1 MHz; the period is a duration, so the two free-running
counter origins do not need to be synchronized.

The adapter must update the tracker only after a corresponding L298N output operation succeeds.
When `RobotL298nDrive_SetWheel()` reports `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`, the
adapter records coast/zero direction, waits for its non-blocking quiet/deadtime conditions, then
applies the new sign in a separate call and records it. The helper is host-tested and is used by the adapter source. It is not active in target
runtime while adapter Init is withheld.

## Vacuum-platform adapter encoder-feedback slice

`robot_stm32_vacuum_platform_adapter.c/.h` now binds the already initialized TIM5 capture
owner and caller-supplied estimator configurations. Each update calls
`RobotWheelEncoder_GetSnapshot()` once, so left and right pulse data originate from the same
interrupt-masked snapshot. The adapter then projects separate inputs for each wheel, asks its
independent direction tracker for a stable inferred sign, and calls the wheel-speed estimator.

The encoder snapshot now also captures `snapshot_timestamp_us` from TIM2 inside the same
interrupt-masked critical section as the left/right fields. The adapter uses that timestamp for
both wheel age calculations, avoiding a caller timestamp sampled before a capture ISR updates
one channel. The adapter publishes both wheel estimates together with a per-wheel validity mask and an
aggregate `feedback_valid` flag. `snapshot_valid` means a coherent capture snapshot was read;
it does not mean either wheel estimate is valid. `feedback_valid` is true only when both wheel
estimates have status `VALID`. A stale/no-edge/no-period/direction-unknown wheel remains invalid;
it is never replaced with a measured zero.

The host test mocks only the snapshot provider and tests the projection, independent wheel
validity, direction-epoch rejection and snapshot-read failure. The actual TIM5 capture ISR and
interrupt-masked snapshot implementation remain target-side code. The adapter currently has no
wheel-target, PI, L298N/PWM or `RobotMotionPlatformOps` execution path and is not called by
`RobotFirmwareApp_Service()`. It does not enable any motor output or claim a stopped state.

## Differential targets and feedback-gated PI slice

The adapter now accepts body-velocity targets and uses
`RobotDifferentialDrive_ComputeWheelTargets()` to produce left/right wheel speed targets.
It retains separate `RobotDifferentialDriveWheelState` instances and updates each PI controller
only when both wheel estimates are valid and a nonzero elapsed interval is within the configured
`max_update_interval_us`.

The first valid feedback sample establishes the PI time origin; it does not generate a duty
request. Invalid/stale/direction-ambiguous feedback resets both integrators and clears both duty
requests. A wheel target sign change resets that wheel's integrator. The adapter computes signed
duty requests and a `control_valid` qualifier in source; it also passes valid output requests to
the L298N sequencers. This source path is not running on target because adapter Init is withheld.
The startup policy and portable per-wheel helper are integrated into the adapter-owned source
service, including the bumpless PI handoff. Differential geometry, speed, PI gain, startup
duty/timeouts, deadtime and update-interval values remain caller-supplied; tests use fixture
values only.

## Non-blocking wheel-output reversal sequencer

`robot_wheel_output_sequencer.c/.h` is a HAL-independent per-wheel action planner. It emits
`COAST` before any nonzero sign reversal, then `WAIT` until the configured reversal deadtime
has elapsed from an explicitly confirmed coast operation, and only then emits `APPLY` with the
latest requested signed duty. First-ever energization does not wait for a reversal deadtime.
A zero request coasts an energized wheel and holds an already coasted wheel.

The sequencer never performs hardware operations or blocks. The future L298N adapter must call
`ConfirmCoast()` only after `RobotL298nDrive_Coast()` succeeds and
`ConfirmApplied()` only after `RobotL298nDrive_SetWheel()` succeeds. The existing L298N driver
remains the authority for PWM/GPIO sequencing and rejects a direct nonzero sign change. The
sequencer's deadtime is not proof that the rotor is physically stopped; it is a separate
commissioned reversal delay. No production deadtime value is selected.

## L298N output binding and reversal action execution

The vacuum-platform adapter can now attach an already initialized, not-started
`RobotL298nDrive` with a required caller-supplied reversal deadtime. `AttachDrive()` only binds
the driver; `StartDrive()` is a separate explicit call that starts both PWM channels at zero.
Adapter initialization does not start PWM.

`ApplyDriveOutput()` passes each wheel's latest signed PI duty to its independent output
sequencer only when `control_valid` is true. Invalid control feedback requests coast. A
`COAST` action calls `RobotL298nDrive_Coast()`; only after success does the adapter confirm
coast and record direction zero. An `APPLY` action calls `RobotL298nDrive_SetWheel()`; only
after success does it confirm the applied sign and update the encoder direction epoch. An
unexpected `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED` is treated as a confirmed coast and starts
the deadtime again. Other driver errors latch the adapter output fault and request
`RobotL298nDrive_Stop()`.

The adapter samples TIM2 after each successful output operation for the direction epoch
timestamp. It never waits in a delay loop; repeated calls advance the per-wheel sequencers.
This is source-level integration. Firmware owns a static adapter object and binds its PlatformOps
callbacks to the controller, but does not call adapter Init; therefore the adapter service is not
active in `RobotFirmwareApp_Service()`. No production deadtime, startup duty/timeouts or PI
parameters are selected.
The deadtime does not prove physical zero speed.

## Control-output freshness and invalid-feedback coast

The adapter invalidates PI output immediately when an encoder snapshot cannot be read or either
wheel estimate is not `VALID`: both duty requests are cleared, both integrators are reset and the
PI time origin is invalidated. In addition, `ApplyDriveOutput()` checks the age of the last valid
PI result against `max_update_interval_us`. An expired duty pair is treated as zero and each
energized wheel is coasted through its output sequencer. This bounds stale duty while the
cooperative service continues to run; it is not an independent hardware watchdog if the service
task itself stops executing.

## Encoder-derived low-speed qualification before reversal

The L298N driver's contract requires the adapter to coast first and wait for both a
commissioned reversal deadtime and a low-speed/quiet qualification before applying the opposite
sign. The output sequencer now accepts an explicit `quiet_qualified` input; elapsed deadtime
alone cannot authorize reversal.

`robot_wheel_stop_qualifier.c/.h` implements a per-wheel, parameterized qualification:
- it can begin only after a successful coast and an atomic encoder snapshot with at least one
  previously observed pulse;
- it derives the no-pulse interval from the configured wheel circumference, counts/revolution
  and maximum qualified speed:
  `ceil(circumference_um * 1000 / (counts_per_revolution * max_qualified_speed_mm_s))`;
- it requires both that interval since the latest pulse and `min_coast_quiet_us` since the
  qualification window began;
- any new pulse restarts the pulse-age part of the window;
- missing capture, missing edge history or ambiguous timer age returns `UNKNOWN`, never QUIET.

This is an encoder-derived bound on wheel speed under the assumption that the optical pulse path
is functioning and does not miss edges. It is not proof of mathematical zero speed, a redundant
safety channel, or a certified E-STOP. The production threshold and quiet duration remain
uncommissioned caller inputs. The adapter will not reverse if the qualifier remains UNKNOWN.

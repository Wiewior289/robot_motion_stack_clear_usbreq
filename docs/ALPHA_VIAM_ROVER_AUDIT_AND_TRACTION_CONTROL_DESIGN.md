# External reference audit: Alpha Viam Rover and single-channel L298N traction

Audit date: 2026-12-15
Reference repository: [alpharover/alpha_viam_rover](https://github.com/alpharover/alpha_viam_rover)
Inspected revision: \`10cac6956b134783855a9c1d5febe65a62f6b5f2\`

## Scope

This audit examined the L298N ros2_control implementation, its README, ADR-0001,
relevant URDF parameters and the driver build definition. The source of primary interest is
[\`l298n_system.cpp\`](https://github.com/alpharover/alpha_viam_rover/blob/10cac6956b134783855a9c1d5febe65a62f6b5f2/drivers/l298n_hardware/src/l298n_system.cpp)
with its declaration in
[\`l298n_system.hpp\`](https://github.com/alpharover/alpha_viam_rover/blob/10cac6956b134783855a9c1d5febe65a62f6b5f2/drivers/l298n_hardware/include/l298n_hardware/l298n_system.hpp).

The reference README explicitly says that wheel encoders are not fully sorted and remain
work in progress. ADR-0001 records the initial accepted implementation as open-loop PWM
mapping and describes closed-loop PI as a future addition. The current source contains
additional PI code, but this repository-level context matters: this is a useful reference
implementation, not a fully validated reference platform or a source of calibrated
production constants.

## Findings in the reference implementation

### Single-channel encoder

\`QuadEncoder::attach()\` selects quadrature decoding when B is present. If B is absent,
it sets \`single_channel_ = true\` and registers a rising-edge callback on A. The callback
increments or decrements ticks using the latest \`dir_\` value. \`set_direction()\` updates
that value directly from the requested motor direction.

This is the same broad inference model used by our robot, but the reference does not
qualify the direction over the full encoder pulse period. It also does not create a
direction epoch, reject a pulse interval containing a direction transition, or require
a post-transition encoder baseline. The reference can therefore sign transition-period
pulses using a new command while the wheel still physically rotates in the old direction.
Our existing \`RobotWheelDirectionTracker\` plus the speed estimator's period-age and
direction qualification is strictly more appropriate for this hardware.

### Speed estimation

The reference hardware \`read()\` takes a delta of signed tick count between control
cycles, divides by cycle duration, and updates velocity. This is a fixed-window/count
estimate. It does not expose a per-wheel NO_EDGE, NO_PERIOD, STALE or DIRECTION_UNKNOWN
quality result. It also contains an open-loop fallback that integrates commanded
velocity when encoder configuration is absent. That fallback must not be copied into
our traction feedback: commanded speed is not measured motion and cannot prove STOP.

Our existing estimator uses captured pulse period and edge age. It offers better
low-speed resolution for sparse single-channel pulses and explicit measurement quality.
The trade-off is that freshness/timeout values must be selected for the actual motor,
wheel, and minimum operating speed.

### Feed-forward and PI

The reference computes nominal duty from the magnitude of the velocity command divided
by maximum wheel speed, then adds a per-wheel PI correction. It clamps the integral and
applies a slew limit to duty. This is the useful part worth retaining: a nominal
speed-to-duty feed-forward term reduces the amount of steady-state error the PI must
correct.

The reference error uses \`abs(command) - abs(measured_velocity)\`. That loses the sign
of physical motion. A wheel moving backward while commanded forward can appear to have
the correct speed magnitude. Its direction pins are also updated directly inside the
motor update path, and the same direction is inferred immediately for encoder ticks.

Our implementation therefore uses the feed-forward concept but keeps signed feedback.
Measured speed is projected onto the commanded direction; physical motion against the
command becomes negative projected speed and increases error. PI output is magnitude-only
and retains the target sign, so a speed correction cannot independently reverse the
H-bridge. The integral is seeded from the currently applied startup duty at the shared
handoff. Integral bounds and feed-forward calibration remain caller-supplied parameters.

### Output sequencing and stop semantics

The reference writes direction pins directly from its motor command and selects braking
behavior at zero according to \`brake_on_zero_\`. It has a watchdog and a configurable slew
rate, but it does not implement our separate direction preparation token, encoder epoch
confirmation, pulse re-baseline, quiet qualification and non-blocking reversal sequencing.

We retain our COAST semantics for zero target and fault. This is deliberate: BRAKE and
COAST are physically different L298N states. The external implementation's active-brake
option is not a substitute for our COAST contract or for a physically qualified stop.

## Decisions applied to this repository

1. Retain the existing atomic encoder pair snapshot, period-based wheel speed estimator,
   direction epoch tracker, startup helper, differential kinematics, output sequencer and
   stop/quiet qualifier. These were already present and are not rewritten.
2. Adopt nominal linear target-speed-to-PWM feed-forward in the existing per-wheel PI
   controller. Keep signed measured speed, target-direction projection, integral clamp,
   conditional anti-windup and a non-reversing output polarity.
3. Add a PI tracking/seed operation so the shared STARTUP-to-CLOSED_LOOP handoff begins
   from the duty currently applied by the driver. If that duty cannot be represented
   within the configured integral bound, handoff fails closed.
4. Enforce an L298N prepared-direction token: a nonzero command is accepted only when
   the driver has prepared the matching direction while duty is zero. Same-direction
   duty updates do not rewrite bridge polarity. COAST/BRAKE/STOP clear the token.
5. Integrate the existing passive startup helper into one adapter-owned service cycle.
   Each active wheel acquires independently; all active wheels remain on startup duty
   until all are READY; the handoff is shared. A zero-target wheel is inactive and does
   not block traction control, but remains invalid for odometry when its measurement is
   unavailable.
6. A commanded sign change causes an intentional coast/quiet/deadtime and requalification
   through a new direction epoch and post-prepare baseline. It is not a fallback after
   feedback loss. After shared handoff, invalid feedback on any active wheel latches a
   two-wheel COAST fault with no automatic retry.
7. Do not copy reference PWM frequency, PI gains, deadband, slew settings, encoder glitch
   filter or motor limits. They belong to different Raspberry Pi/pigpio hardware, wiring
   and mechanics. Our caller-supplied parameters still need measured calibration.

## Verification boundary

The source implementation and host-test fixtures are committed. The current workflow run
must be checked before declaring HOST_TESTED. The adapter source now contains the per-wheel traction service and is bound to the firmware
controller through `RobotMotionPlatformOps`; however, `RobotStm32VacuumPlatformAdapter_Init()`
is not called by firmware. The controller Step runs cooperatively from
`RobotFirmwareApp_Service()`, but adapter readiness, interlocks, ARM, physical stopped-state
and motor enable remain fail-closed. No claim is made here about target-qualified TIM5 capture
under load, motor dynamics, physical stop, electrical noise, thermal/current limits or hardware
commissioning.

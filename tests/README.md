# Test strategy

## Current automated tests

- Android CZAR V1 unit tests remain in the existing USB diagnostic app.
- Android IMU ring-buffer and rolling-average tests are in `modules/android_imu_probe/src/test`.
- STM32 CZAR V1 host tests are in `docs/STM32_INTEGRATIONS/test_czar_protocol.c`.

Run Android tests:

```sh
gradle -p android testDebugUnitTest
```

Run STM32 protocol host tests from the repository root:

```sh
cc -std=c99 -Wall -Wextra -Werror \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/czar_protocol.c \
  docs/STM32_INTEGRATIONS/test_czar_protocol.c \
  -o /tmp/test_czar_protocol
/tmp/test_czar_protocol
```

## Hardware tests still required

- Sensor timestamp cadence and jitter under simultaneous sensor activation.
- Callback delivery-delay distribution.
- Ring-buffer overwrite and CSV queue-drop counters under sustained capture.
- Reconnect and USB stream integrity on the physical Android + STM32 pair.
- STM32 processing-time and failsafe behavior under realistic load.

## STM32 wheel-speed estimator host test

The age-qualified wheel-speed estimator is transport- and HAL-independent. Run it with the
existing encoder conversion primitive:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_encoder_math.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_speed_estimator.c \
  docs/STM32_INTEGRATIONS/test_robot_wheel_speed_estimator.c \
  -o /tmp/test_robot_wheel_speed_estimator
/tmp/test_robot_wheel_speed_estimator
```

Expected output: `ROBOT WHEEL SPEED ESTIMATOR tests: PASS`.

The tests cover startup without an edge, first-edge/no-period state, signed speed using an
externally inferred H-bridge direction, unknown direction while pulse activity exists, stale
edge rejection, the configured age boundary across TIM2 uint32 wrap, invalid arguments/config,
and inactive capture. The 100 ms age threshold is test data only; no production timeout is
commissioned by this test.


## STM32 wheel direction tracker host test

The direction tracker qualifies the sign inferred from the single-channel encoder. It returns a
nonzero sign only when the latest applied H-bridge direction transition is strictly earlier than
the pulse interval represented by the last captured edge and period. Transitions inside that
interval, transitions after its ending edge, coast/unknown direction, and pulse intervals above
the unambiguous half-range are rejected.

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_direction_tracker.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_differential_drive.c \
  docs/STM32_INTEGRATIONS/test_robot_wheel_direction_tracker.c \
  -o /tmp/test_robot_wheel_direction_tracker
/tmp/test_robot_wheel_direction_tracker
```

Expected output: `ROBOT WHEEL DIRECTION TRACKER tests: PASS`.

This is a portable primitive for the vacuum-platform adapter. It is not yet called by the
adapter or firmware runtime; no motor output behavior is changed by this module.

## STM32 vacuum-platform adapter encoder-feedback host test

The production `RobotStm32VacuumPlatformAdapter_Service()` cycle consumes exactly one atomic
left+right encoder snapshot and owns both estimators, per-wheel INACTIVE/STARTUP/CLOSED_LOOP/FAULT
progression, the shared bumpless PI handoff, output sequencers and L298N application. Startup
acquisition is independent per active wheel, but every active wheel remains on caller-configured
startup duty until all active wheels are READY. Wheels with zero target are coasted and excluded
from the traction-control gate; odometry still requires a valid pair. A commanded sign reversal
is a new direction epoch and re-enters startup qualification after the sequencer confirms coast,
quiet and deadtime. This explicit commanded transition is not a recovery path for lost feedback.
After handoff, invalid feedback on any active CLOSED_LOOP wheel latches a common two-wheel coast
fault with no automatic retry.

The host test supplies mocked atomic encoder-snapshot and L298N providers plus a TIM2 counter
stub. It exercises pair projection, independent wheel estimates, explicit PWM start, non-blocking
reversal, one-cycle prepare-to-baseline ordering, the shared startup/PI barrier, zero-target wheel
exclusion and post-handoff common fault. It does not test the physical TIM5 interrupt/capture
implementation, actual GPIO timing, motor behavior, or hardware commissioning.

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Itests/stm32_host_stubs \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_encoder_math.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_speed_estimator.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_direction_tracker.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_differential_drive.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_output_sequencer.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_stop_qualifier.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_platform_adapter.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_traction_service.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_startup_acquisition.c \
  docs/STM32_INTEGRATIONS/test_robot_stm32_vacuum_platform_adapter.c \
  -o /tmp/test_robot_stm32_vacuum_platform_adapter
/tmp/test_robot_stm32_vacuum_platform_adapter
```

Expected output: `ROBOT STM32 VACUUM PLATFORM ADAPTER tests: PASS`.

The same adapter host test also exercises the `RobotMotionPlatformOps` bridge. The read callback
reports wheel-derived body velocity only when both wheel estimates are valid, but deliberately
keeps `platform_ready`, `interlocks_ok` and `stopped` false: current hardware contracts provide
neither commissioned local interlock feedback nor a physically qualified stop threshold. The
apply callback stores a body-velocity target without writing PWM inline. The stop callback clears
the target and requests non-blocking coast through the L298N sequencers. This is a fail-closed
interface implementation, not permission to arm or a physical stop claim.

The test fixture uses nominal encoder scaling, 100 ms edge age, 200‰ startup duty, 50 ms
acquisition timeouts and 50 ms reversal deadtime only as test values. The adapter requires
caller-supplied values and does not provide production defaults. It does not implement commissioned
readiness, local interlocks, physical stopped-state proof, safety-rated E-stop behavior, or
runtime motor enable.


## STM32 non-blocking wheel-output reversal sequencer host test

The portable sequencer emits one bounded action per call: `COAST`, `WAIT`, `APPLY` or
`HOLD`. Hardware confirmation is explicit: the caller records coast only after the driver
confirms zero PWM and bridge inputs low, and records an applied sign only after the new signed
command succeeds. A reversal cannot apply a new sign until the configured deadtime has elapsed
from the confirmed coast timestamp. The helper does not wait, touch GPIO/PWM or claim physical
zero speed.

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_output_sequencer.c \
  docs/STM32_INTEGRATIONS/test_robot_wheel_output_sequencer.c \
  -o /tmp/test_robot_wheel_output_sequencer
/tmp/test_robot_wheel_output_sequencer
```

Expected output: `ROBOT WHEEL OUTPUT SEQUENCER tests: PASS`.

The test deadtime values are fixtures only. A production reversal deadtime must be measured and
commissioned for the actual motor/chassis; it is not a physical stopped-state proof.


## STM32 encoder quiet qualifier host test

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_stop_qualifier.c \
  docs/STM32_INTEGRATIONS/test_robot_wheel_stop_qualifier.c \
  -o /tmp/test_robot_wheel_stop_qualifier
/tmp/test_robot_wheel_stop_qualifier
```

Expected output: `ROBOT WHEEL STOP QUALIFIER tests: PASS`.

The fixture models 720 counts/revolution, 191640 µm circumference, 10 mm/s maximum qualified
speed and 50 ms minimum coast quiet time. These values exist only to exercise the arithmetic and
timer behavior; they are not production commissioning values. The test verifies no-edge UNKNOWN,
new-pulse restart, exact interval boundary, timer wrap and invalid configuration.


## STM32 wheel startup acquisition host test

The portable helper distinguishes first-edge detection from estimator-qualified period/direction
feedback. Pulse count alone never marks a wheel ready. It checks independent first-edge and
period-acquisition timeouts in the TIM2 microsecond domain.

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \\
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \\
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_startup_acquisition.c \\
  docs/STM32_INTEGRATIONS/test_robot_wheel_startup_acquisition.c \\
  -o /tmp/test_robot_wheel_startup_acquisition
/tmp/test_robot_wheel_startup_acquisition
```

Expected output: `ROBOT WHEEL STARTUP ACQUISITION tests: PASS`.

This tests the portable state helper only. Adapter integration, PI handoff, motor operation and
commissioning are not claimed.


## STM32 differential-drive feed-forward + PI host test

The wheel controller uses target-speed feed-forward plus a signed PI correction. The single-channel
encoder measurement is projected onto the target direction, output sign cannot reverse because
of PI overspeed correction, and the integral state can be seeded to track the active startup duty.

\`\`\`sh
cc -std=c99 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -fno-sanitize-recover=all \\
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \\
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_differential_drive.c \\
  docs/STM32_INTEGRATIONS/test_robot_differential_drive.c \\
  -o /tmp/test_robot_differential_drive
/tmp/test_robot_differential_drive
\`\`\`

Expected output: \`ROBOT DIFFERENTIAL DRIVE tests: PASS\`.

The feed-forward map is nominal linear scaling, not a measured motor model. Its speed/PWM slope
and PI gains still require bench calibration. The one-permille nonzero floor preserves the
requested H-bridge direction token; it is not a commissioned breakaway duty.

## STM32 L298N prepared-direction driver host test

This test compiles the real \`robot_l298n_drive.c\` against a minimal GPIO/PWM host shim. It verifies
that nonzero duty is rejected without a matching prepared direction, repeated same-direction duty
updates do not rewrite bridge polarity, direct reversals are refused, and coast/brake/failure clear
the preparation token.

\`\`\`sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \\
  -Itests/stm32_host_stubs \\
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \\
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_l298n_drive.c \\
  docs/STM32_INTEGRATIONS/test_robot_l298n_drive.c \\
  -o /tmp/test_robot_l298n_drive
/tmp/test_robot_l298n_drive
\`\`\`

Expected output: \`ROBOT L298N DRIVER tests: PASS\`.


The adapter service fixture also covers cancellation after direction preparation but before
nonzero PWM. A zero target at this point must issue COAST, clear the driver's prepared-direction
token and cancel the pending startup baseline; merely returning HOLD from the output sequencer
would leave the bridge direction pins configured despite the wheel being inactive.


The stop qualifier derives its required quiet interval as the maximum of the geometry/speed
pulse interval and `min_coast_quiet_us`. Its host test checks the configured quiet floor immediately
below and at the threshold; a value that is merely validated but not applied is a regression.


The PI test is compiled with UndefinedBehaviorSanitizer and includes an extreme-but-valid public configuration to check that integral time scaling does not overflow signed 64-bit arithmetic before division.


## STM32 relay-permit policy host test

The HAL-independent relay policy is shared by the firmware application glue and this host test.
The test injects fake enable/disable operations and verifies the event mapping: accepted ARM
enables; explicit DISARM and controller FAULT disable; STOP, link-watchdog expiry, command-lease
expiry, scheduler overrun and rejected ARM keep the existing permit request unchanged.

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_relay_permit_policy.c \
  docs/STM32_INTEGRATIONS/test_robot_relay_permit_policy.c \
  -o /tmp/test_robot_relay_permit_policy
/tmp/test_robot_relay_permit_policy
```

Expected output: `ROBOT RELAY PERMIT POLICY tests: PASS`.

This verifies software policy and injected callback dispatch only. It does not read PC1, relay
contacts, coil current or motor power, and is not a physical E-STOP test.


## Relay permit + motion controller transition integration test

This test links the production motion controller, dispatcher, control-link codec and relay-permit
policy. The relay is represented by injected callbacks; it does not use STM32 HAL or GPIO.

It checks:
- P0 STOP starts the controller's local stop sequence and leaves the relay permit requested;
- link watchdog expiry starts the local stop sequence and leaves the permit requested;
- command lease expiry reaches STOPPED while retaining controller armed/readiness and relay permit;
- scheduler-overrun policy keeps the permit; a subsequent controller FAULT event disables it.

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_link_v1.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_dispatcher.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_controller.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_relay_permit_policy.c \
  docs/STM32_INTEGRATIONS/test_robot_relay_controller_integration.c \
  -o /tmp/test_robot_relay_controller_integration
/tmp/test_robot_relay_controller_integration
```

Expected output: `ROBOT RELAY CONTROLLER INTEGRATION tests: PASS`.

This is a host-level controller/policy integration test, not a full invocation of the HAL-bound
`FirmwareBenchControl()` or `RobotFirmwareApp_Service()`. It does not prove physical PC1,
relay contact behavior, or motor stopping.


## Full CZAR → ARM → motion → STOP host integration test

`docs/STM32_INTEGRATIONS/test_robot_firmware_motion_path.c` retains the fail-closed and bad-CRC
regressions and adds a positive-path scenario. The positive path feeds CZAR-framed heartbeat,
BENCH_CONTROL ARM, SET_MOTION and STOP messages through the production CZAR parser and
`RobotMotionBench` application routing. Its ARM callback calls the real
`RobotMotionController_ArmWithReason()`; the test does not set dispatcher readiness directly.

The fake platform exposes valid feedback, readiness/interlocks, applied velocity and stop state.
The test checks accepted ARM, accepted command result, controller application of the target,
MOTION_STATUS state/active-command correlation, STOPPING after P0 STOP, and stop completion
only after fake feedback reports stopped.

The STM32 workflow compiles this test together with the production parser, router, dispatcher,
control-link codec, bench and motion-controller sources. CI execution for the new commit must
pass before this scenario is marked verified. This is a host integration test, not physical
motor, encoder, relay or stop-distance commissioning.


## STM32 control dispatcher session-reset regression

The dispatcher host test now includes a session-rollover regression. It queues motion and P0 STOP in one session, resets to a new session before the STOP is consumed, and asserts the current implementation's behavior: both command slots and the lease are cleared, controller readiness is retained, and a fresh HEARTBEAT restores link liveness without creating a new motion command.

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_link_v1.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_dispatcher.c \
  docs/STM32_INTEGRATIONS/test_robot_control_dispatcher.c \
  -o /tmp/test_robot_control_dispatcher
/tmp/test_robot_control_dispatcher
```

Expected output: `ROBOT CONTROL dispatcher tests: PASS`.

The test documents current dispatcher behavior. It does not assert that a live Motion Controller stops on session rollover and does not establish a physical stop. The STM32 workflow runs this test as a dedicated host-test step.

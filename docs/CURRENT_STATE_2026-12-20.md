# Current repository state — 2026-12-20

**Repository:** Wiewior289/robot_motion_stack_clear_usbreq  
**Working branch:** audit/traction-as-built-2026-12-19  
**Source inspection baseline:** 8b012205c1c51dac2d5b4b6b99ec1f1ec1e8d5b2  
**Documentation staging commit:** dfe0fac4b0ee722a6b534ba7128f772bb711cfea  
**Mode:** IMPLEMENTATION / SESSION ROLLOVER HOST-TESTED
**Latest validated source/test commit:** 6bfd3b907eec446e81a4b225e2a3618b846741d4
**STM32 CI:** PASS, run 50630268598
**Android CI:** PASS, run 50630268677

This is the current state digest. It supersedes the older handoff and 2026-12-17 audit snapshots. It does not replace wire contracts, product-owner decisions or test fixtures.

## Fix branch validation addendum — 2026-12-20

The separate branch `fix/stop-authority-imu-tilt-2026-12-20` has a documentation-closure HEAD after the validated source/test commit `0dcfbee7332a1a8e2c173da260692d569ac2b024`. The source/test commit's STOP/ARM/DISARM and IMU TILT changes passed STM32 host tests, static observer checks, full STM32F405 compile/link and Android unit/build CI:
- STM32: PASS, run `50662837317`.
- Android: PASS, run `50662837331`.

This is software/CI evidence only. It does not qualify the physical motor stop, wheel feedback, relay contact, E-STOP, USB detach/reconnect or mower safety. The audit branch and `main` were not changed by this fix branch.


## Executive state

The repository contains an integrated Android USB Host/CZAR diagnostic and bench-control application, plus STM32F405 firmware with an initialized vacuum-platform traction adapter, L298N output driver, fixed-phase scheduler and session-change stop handling.

This is a supervised software bring-up profile, not a commissioned physical robot. No physical motion, loaded timing, mechanical stop, E-STOP contact, relay feedback or mower safety qualification is established by the source inspection.

## Android

**Implemented in inspected source:**
- USB CDC transport is owned by ImuUsbService; the application uses one TX owner and a bounded priority scheduler.
- Manual direction commands, bounded motion commands, P0 STOP, heartbeat and BENCH_CONTROL ARM/DISARM are routed through that TX owner.
- BENCH_CONTROL response parsing correlates application message ID and request ID and displays the returned controller state/result.
- Local and synthetic IMU capture, batching, CSV logging, response tracing and configuration transactions exist.
- transportGeneration is independent of CZAR SESSION_ID; RX callbacks carry the generation, stale callbacks are rejected, and decoder/queues/producers/pending transactions are reset/aborted on transport state changes.

**Evidence boundary:** Android CI passed on source-inspection commit 8b012205 (run 50621655507). A second Android check for that same commit was in progress when inspected (run 50624254373). These are compile/unit-test evidence, not physical USB reconnect evidence.

## STM32F405

**Implemented in inspected source:**
- TIM5 wheel capture initialization.
- Vacuum adapter initialization and L298N driver attachment.
- L298N PWM carriers start at zero duty.
- Motion Controller uses a nonzero supervised bench configuration.
- Fixed-phase motion scheduler runs from RobotFirmwareApp_Service() with 1,000 µs period and 250 µs maximum start lateness.
- On a due tick: encoder feedback is refreshed, pending session change is consumed, StopForSessionChange() is invoked, controller Step runs, then traction service runs when a target is valid.
- P0 STOP is handled before normal readiness/feedback checks.
- Controller/adapter stop is feedback-qualified in software; timeout or feedback failure can transition to FAULT.
- A host integration test drives complete CZAR frames through the production CDC receive/parser path and the actual RobotFirmwareApp_Service() scheduler/controller path. It checks session-change stop, P0 STOP preservation, stale-motion rejection and re-ARM gating. CI is PASS for the exact commit above.
- The integration test uses a fake platform feedback implementation. It does not prove physical wheel stop or USB detach behavior.

**Not proven by source or host tests:** actual motor movement/direction, loaded wheel response, real current behavior, physical zero speed, stopping distance/time, physical E-STOP interruption, relay contact position, independent interlock sensing or hardware fault reaction.

## Bench values found in source

The current firmware source contains the following initial bench profile, not production-qualified constants:

| Parameter | Source value |
|---|---:|
| Wheel-axis track | 235 mm |
| Selected encoder edges | 720 / revolution |
| Nominal circumference | 191640 µm |
| Maximum wheel speed | 500 mm/s |
| Maximum PWM | 1000 permille |
| Startup duty | 200 permille |
| First-edge timeout | 50,000 µs |
| Period timeout | 50,000 µs |
| Reversal deadtime | 50,000 µs |
| Control tick | 1,000 µs |
| Maximum tick start lateness | 250 µs |
| Controller watchdog | 1,500,000 µs |
| Controller STOP timeout | 1,000,000 µs |
| Command validity ceiling | 500 ms |
| Initial zero-output ARM exception | enabled by explicit bench config; one-shot, consumed by the first accepted ARM, STOP sequence, DISARM or session rollover |

Do not reuse these as production mower values without measurement and review.

## 2026-12-27 traction startup addendum

The current branch replaces the earlier 100‰ / +30‰ per 10 ms / 500‰ cap startup profile with a 400‰ initial breakaway duty and +50‰ per 30 ms ramp, nominally reaching 550‰ by 90 ms. The 100 ms first-edge timeout remains absolute. The first raw encoder edge now stops the ramp immediately; the last applied duty is held while a second edge and fresh direction-qualified period are acquired. Each wheel independently hands off to adaptive duty control seeded from actual applied startup duty. Normal correction ±25‰, ±5%, max(10 ms, upper normal period); overdue recovery +50‰, age >1.2T, max(5 ms, 2T). Body linear limit 250 mm/s; Android manual range 50–250 mm/s.

The adapter default startup duty and session-reset value are both 400‰ so a USB/CZAR session rollover does not silently restore the old 200‰ startup profile. The legacy RAM-only tuning path remains idle-state gated.

This is source state, not physical acceptance. The 400/450/500/550‰ profile, current transient, actual breakaway margin, speed transient at handoff and reverse operation require controlled on-target validation.

## Safety boundary

ARM is implemented as a bench request, and accepted ARM invokes the relay-permit policy. The production relay callback supplies constant true arguments to RobotEstopRelay_RequestPermit(1,1). Adapter interlocks_ok is software-derived from drive readiness and adapter/traction fault flags; it is not physical E-STOP/contact feedback. PC1 is a request output, not contact feedback. The board map also assigns PC13 as LOCAL_ARM_BTN, active HIGH with pull-down; the inspected firmware runtime does not read or debounce PC13, so Android BENCH_CONTROL is the implemented bench ARM/DISARM path.

The adapter's stopped indication uses initial zero-output state and then encoder-derived quiet qualification. It is not redundant physical rotor sensing. The initial ARM no-stop-proof exception is one-shot and is not reusable after ARM, STOP, DISARM or session rollover.

## Current known gaps

1. Physical USB detach/reconnect, stale callbacks and OUT-in-flight behavior on the target Android device.
2. Physical motor direction, startup duty/current, encoder scale and loaded traction behavior.
3. Physical stop time/distance and encoder-quiet qualifier validation against independent measurement, including after session rollover.
4. Scheduler/service timing under simultaneous USB CDC, IMU, heartbeat, operator and LCD traffic.
5. Independent physical interlock inputs and their fail-state semantics.
6. Physical NC E-STOP interruption, relay/contact feedback and post-relay bus-voltage behavior.
7. Event Procedure Engine and production telemetry runtime remain separate future work; do not infer them from diagnostic/event observer code.

## Canonical references

- [Contract index](../contracts/README.md)
- [System boundaries and product profiles](../contracts/SYSTEM_BOUNDARIES_AND_PRODUCT_PROFILES_2026-12-20.md)
- [Motion control and traction](../contracts/MOTION_CONTROL_AND_TRACTION_2026-12-20.md)
- [Control authority and safety](../contracts/CONTROL_AUTHORITY_AND_SAFETY_2026-12-20.md)
- [Android–STM32 transport and session](../contracts/ANDROID_STM32_TRANSPORT_AND_SESSION_2026-12-20.md)
- [Vacuum test platform hardware](../contracts/VACUUM_TEST_PLATFORM_HARDWARE_2026-12-20.md)
- [Test evidence](TEST_EVIDENCE.md)
- [Repository audit](REPOSITORY_AUDIT_2026-12-20.md)
- [Product safety decisions, owner-provided](decisions/PRODUCT_SAFETY_POLICY_DECISIONS_2026-12-19.md)
- [Protocol contract index](../protocol/README.md)

## Confirmed IMU findings — 2026-12-20

The following defects were confirmed on the audit base. The separate fix branch above corrects the software defects and has CI-confirmed host/build coverage; physical validation remains open.

1. **Synthetic generator inconsistency on the audit base (CONFIRMED):** the base branch emitted a changing Z quaternion for every profile, including `STATIONARY`, while acceleration and gyro described a stationary device. The separate fix branch replaces this with physically coherent rigid-body profiles, including `YAW_ONLY`; it deliberately retains the selected raw three-channel profile and does not add `TYPE_LINEAR_ACCELERATION` or `TYPE_GRAVITY`. Android compile/unit-test CI PASS for validated source/test commit `0dcfbee`; no physical synthetic-profile run is claimed.

2. **Quaternion TILT included yaw on the audit base (CONFIRMED):** `process_rotation_vector()` gated TILT using the full current/reference quaternion dot product. The separate fix branch changes activation and axis metrics to use gravity direction expressed in sensor coordinates, so rotation about gravity does not activate TILT. STM32 host detector tests and full firmware CI PASS for validated source/test commit `0dcfbee`; physical trace validation remains open.

3. **Gyroscope TILT included yaw on the audit base (CONFIRMED):** `process_gyroscope()` integrated all three angular-rate axes into one angle magnitude. The separate fix branch propagates the gravity direction with `dg/dt = -omega × g`; the rate component parallel to gravity is therefore excluded from TILT. STM32 host detector tests and full firmware CI PASS for validated source/test commit `0dcfbee`; physical trace validation remains open.

4. **Selected raw IMU profile (OWNER-CHOSEN, NOT A DEFECT):** the USB probe intentionally registers uncalibrated accelerometer, uncalibrated gyroscope and game rotation vector only. The detector uses its raw-accelerometer compatibility path and the fixed startup gravity reference. The optional direct `TYPE_LINEAR_ACCELERATION` / `TYPE_GRAVITY` path is not part of this selected profile and is not to be added as part of the TILT correction.

**Implemented correction and host regression coverage:** the fix branch preserves the selected raw accelerometer / uncalibrated gyro / game-rotation-vector input path; synthetic samples are generated from a coherent rigid-body orientation; TILT uses gravity-direction change rather than full quaternion orientation; gyro gravity propagation excludes yaw about gravity. Host tests cover stationary reference, quaternion yaw-only, mixed yaw+tilt axis selection, gyro yaw about tilted gravity, raw-accelerometer startup gravity reference and timestamp gaps. No threshold tuning, input sensor additions, baseline/latch/rearm redesign or 8-sector XY change was included. TILT is not safety-qualified until physical trace validation is complete.


## Motion command-path diagnostics — 2026-12-21

A separate branch, `feature/motion-command-path-diagnostics-2026-12-21`, adds three additive STM32 event codes to the existing V1 diagnostic ring without changing CZAR framing or existing event layouts:

- `COMMAND_DEQUEUED` (0x0016): emitted after the Motion Controller takes a queued dispatcher command.
- `APPLY_BODY_VELOCITY_RESULT` (0x0017): emitted around the platform adapter callback, distinguishing command dequeue from adapter acceptance.
- `STARTUP_OUTPUT_APPLIED` (0x0018): emitted only after the L298N SetWheel call succeeds and the output sequencer confirms the applied nonzero startup command.

The controller and traction adapter expose a bounded observer callback; the firmware routes it into the existing diagnostic ring. Android maps the new event IDs to CSV names. Host tests cover command dequeue/apply event ordering and startup output event generation. STM32 CI run `50903073158` and Android CI run `50903073245` passed for source commit `be9927f4b5fe4ee02c282ef87e1d5ddf79331846`. These records prove software call flow and driver-level success only, not voltage at L298N pins or physical wheel motion. Hardware validation remains pending.

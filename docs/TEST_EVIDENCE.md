# Test and measurement evidence register

**Last reconciled:** 2026-12-20  
**Rule:** evidence is scoped to an exact commit, test seam and hardware setup. A pass at one layer does not imply pass at another.

## CI / host evidence

| Evidence ID | Layer | Commit | Result | What it establishes | What it does not establish |
|---|---|---|---|---|---|
| CI-STM32-2026-12-19 | STM32 host tests + firmware build + static observer contract | df8c1462 (full SHA recorded in historical audit) | PASS, workflow run 50519384515 | Build/test success for the STM32 changes in that commit | Not a fresh build of the 2026-12-20 HEAD; no physical motor or safety verification |
| CI-ANDROID-2026-12-19 | Android unit tests/build | 385277d77f1b46c30103e17826a823274206d075 | PASS, run 50519531050 | Android CI for that exact commit | Not physical detach/reconnect behavior |
| CI-ANDROID-2026-12-20-A | Android unit tests/build | 8b012205c1c51dac2d5b4b6b99ec1f1ec1e8d5b2 | PASS, run 50621655507 | Android CI for the source-inspection baseline | Not physical USB or actuator behavior |
| CI-ANDROID-2026-12-20-B | Android | 8b012205c1c51dac2d5b4b6b99ec1f1ec1e8d5b2 | IN PROGRESS at inspection, run 50624254373 | A second check was running | No conclusion until it completes |

| CI-STM32-SESSION-2026-12-20 | STM32 full host suite + firmware build + static observer contract | 6bfd3b907eec446e81a4b225e2a3618b846741d4 | PASS, run 50630268598 | Includes the new full RobotFirmwareApp_Service() session-rollover integration test and STM32F405 firmware compile/link | Fake platform only; does not prove physical USB detach, motor stop, E-STOP or loaded timing |
| CI-ANDROID-SESSION-2026-12-20 | Android unit tests/build | 6bfd3b907eec446e81a4b225e2a3618b846741d4 | PASS, run 50630268677 | Android build and unit tests for the same repository commit | Not physical detach/reconnect behavior |

The session-rollover commit above includes implementation changes. Later documentation-only commits do not change its source/test result; CI evidence remains attached to the exact source commit.

## Host-test coverage visible in repository

The test inventory describes separate host tests for wheel-speed estimation, direction epochs, adapter service, reversal sequencing, stop qualification, startup acquisition, differential-drive PI, L298N driver behavior, relay-permit policy, controller/relay transitions, full CZAR-to-motion path and dispatcher session reset.

The test source and workflow configuration must be inspected for the exact target commit before classifying a test as CI_CONFIRMED. Presence of a test source is not evidence that it passed.

The Android UsbTransportGeneration test covers monotonic begin/invalidation and decoder reset across a generation boundary. It is not an Android UsbRequest hardware integration test.

The STM32 session-rollover host test is `docs/STM32_INTEGRATIONS/test_robot_firmware_session_rollover.c`. It feeds framed CZAR bytes through the stubbed CDC_Read() interface; the real RobotFirmwareApp_Service(), parser, RobotMotionBench, dispatcher, 1 ms scheduler and Motion Controller execute. The fake platform controls stopped feedback. This is HOST_TESTED/CI_CONFIRMED software behavior, not ON_TARGET_MEASURED physical stop behavior.

## Documentation-cleanup CI evidence

| Evidence ID | Layer | Commit | Result | What it establishes | What it does not establish |
|---|---|---|---|---|---|
| CI-DOCS-2026-12-20 | Android workflow after documentation-only archive commit | bf22136529f4a23d6a23632a9d5d2b3935ab7890 | PASS, run 50625005871 | The Android workflow passed for this exact documentation-only commit | Not a firmware build or physical hardware test; later documentation-only commits are separate commits |

## Physical/on-target evidence

| Evidence | Status | Boundary |
|---|---|---|
| STM32F405 firmware was previously built/flashed and the diagnostic path exercised on a physical board | HISTORICAL ON-TARGET evidence; exact scope is in archived hardware baseline | Does not prove current traction motion or E-STOP behavior |
| TIM2 service timing snapshot on 2026-12-17: 712,558 samples; last/max execution 79/121 µs; last/max entry interval 81/123 µs; invalid calls 0 | ON-TARGET MEASURED for the earlier cooperative service baseline | Not measured under active Android IMU/USB saturation and not a qualification of the 1 ms motion tick |
| STM32 session rollover through RobotFirmwareApp_Service() using fake platform | HOST_TESTED / CI_CONFIRMED, run 50630268598 for commit 6bfd3b907eec446e81a4b225e2a3618b846741d4 | Confirms software state/stop sequencing and feedback gate; does not prove physical motion/stop |
| Physical Android detach/reconnect on target phone | NOT RUN / UNVERIFIED | Includes callback generation behavior and UsbRequest OUT-in-flight edge |
| Actual motor startup/direction/closed-loop operation on vacuum chassis | NOT RUN / UNVERIFIED in evidence inspected here | Requires controlled current-limited mechanical test |
| Physical stop time/distance and encoder quiet cross-check | NOT RUN / UNVERIFIED | Must compare encoder-derived stop state with independent measurement |
| NC E-STOP power interruption and relay contacts under actual load | NOT RUN / UNVERIFIED | Needs real wiring/contact/load validation |
| Independent interlock input path and relay/contact feedback | NOT IMPLEMENTED or UNVERIFIED in inspected application path | Software flags/PC1 do not replace physical input evidence |
| Current protection thresholds/response | NOT DEFINED for the current test platform | INA226 is observation, not fast primary protection |

## Evidence status rules

Use only:
- PASS / FAIL for an executed test with a reproducible procedure;
- NOT RUN where no execution evidence exists;
- BLOCKED with the specific blocker;
- UNVERIFIED where the code or hardware evidence is insufficient;
- NOT APPLICABLE where the test does not apply to the selected profile.

Never infer physical stop, relay position, contact interruption, current protection or motor movement from a source-code flag or host-test fake.

## IMU classifier and synthetic-source findings — 2026-12-20

| Evidence ID | Layer | Status | Confirmed finding | Required validation |
|---|---|---|---|---|
| IMU-SYNTH-001 | Android synthetic test source | FIX CANDIDATE STAGED / CI PENDING | Audit-base `STATIONARY` paired a changing Z quaternion with stationary acceleration and gyro. Fix branch derives acceleration, gyro and quaternion from one rigid-body orientation model and adds `YAW_ONLY`; the selected raw sensor profile remains unchanged. | CI compile/unit tests; host detector yaw-only and mixed-rotation tests; later compare synthetic traces with physical samples. |
| IMU-TILT-001 | STM32 quaternion classifier | FIX CANDIDATE STAGED / CI PENDING | Audit-base full-quaternion threshold included yaw. Fix branch uses sensor-frame gravity-direction separation and its swing-axis metric. | Host tests: pure Z rotation does not assert TILT; X/Y tilt and mixed yaw+tilt retain the gravity-direction axis. Physical trace validation remains open. |
| IMU-TILT-002 | STM32 gyro classifier | FIX CANDIDATE STAGED / CI PENDING | Audit-base integrated all three angular-rate axes into TILT magnitude. Fix branch propagates gravity direction with `dg/dt = -omega × g`. | Host tests: yaw about upright and tilted gravity does not assert TILT; X-axis tilt, raw-accelerometer startup gravity reference and timestamp-gap handling remain functional. Physical trace validation remains open. |
| IMU-RAW-PROFILE-001 | Android sensor registration | OWNER-CHOSEN PROFILE | USB probe intentionally registers only uncalibrated accelerometer, uncalibrated gyroscope and game rotation vector. Detector's raw-acceleration compatibility path with fixed startup gravity reference is the selected input path. | Preserve this three-channel profile; test the existing raw path. Do not add virtual sensors as part of the TILT math correction. |

These findings invalidate the affected synthetic-run evidence as qualification of TILT or as coverage of the V2 primary acceleration path. Existing event counts remain observations of the old test configuration only; they must not be used to claim reliable TILT or IMPACT classification. No physical safety qualification is implied.

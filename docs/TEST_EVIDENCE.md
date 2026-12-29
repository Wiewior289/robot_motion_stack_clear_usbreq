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
| CI-STM32-STOP-IMU-2026-12-20 | STM32 full host suite + static observer contract + STM32F405 compile/link | 0dcfbee7332a1a8e2c173da260692d569ac2b024 | PASS, run 50662837317 | Includes yaw/gravity detector tests, controller and full CZAR-to-motion STOP path, full RobotFirmwareApp_Service() session rollover, relay integration/policy, traction host suite and firmware artifact | Fake platform feedback; not physical wheel stop, relay contact, E-STOP, loaded timing or USB detach |
| CI-ANDROID-STOP-IMU-2026-12-20 | Android unit tests/build | 0dcfbee7332a1a8e2c173da260692d569ac2b024 | PASS, run 50662837331 | Android build and unit tests for synthetic IMU/profile and app source at validated source/test commit | Not runtime validation on the target Android device or physical IMU trace validation |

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
| IMU-SYNTH-001 | Android synthetic test source | ANDROID CI CONFIRMED | Synthetic profiles now derive raw acceleration and game-rotation quaternion from one rigid-body orientation; body-frame gyro is derived from consecutive quaternion deltas. `YAW_ONLY` is included in manual and automatic suites. | Android build/unit CI PASS for validated source/test commit `0dcfbee`. Numerical runtime trace comparison and target-device sensor capture remain unverified. |
| IMU-TILT-001 | STM32 quaternion classifier | HOST_TESTED / CI_CONFIRMED | TILT activation compares reference/current sensor-frame gravity directions; full quaternion yaw is not part of the activation metric. | Detector host tests and STM32 CI PASS for validated source/test commit `0dcfbee`: pure yaw does not assert TILT; mixed yaw+roll retains the gravity swing axis. Physical IMU trace validation remains open. |
| IMU-TILT-002 | STM32 gyro classifier | HOST_TESTED / CI_CONFIRMED | Gyro path propagates gravity direction using `dg/dt = -omega × g`; angular rate parallel to gravity does not change tilt. | Detector host tests and STM32 CI PASS for final HEAD: yaw about upright/tilted gravity is excluded; X-axis tilt, raw-accelerometer startup gravity reference and timestamp-gap handling pass. Physical trace validation remains open. |
| MOTION-STOP-001 | STM32 Motion Controller / dispatcher / runtime | HOST_TESTED / CI_CONFIRMED | Armed P0 STOP retains ARM/readiness, terminates in feedback-qualified STOPPED, and requires a fresh SET_MOTION to move again. DISARM, session rollover and watchdog still revoke authority. | Controller tests and full CZAR/RobotFirmwareApp_Service()/relay integration host tests PASS in STM32 CI run 50662837317. Physical motor deceleration and stop feedback remain unverified. |
| IMU-RAW-PROFILE-001 | Android sensor registration | OWNER-CHOSEN PROFILE | USB probe intentionally registers only uncalibrated accelerometer, uncalibrated gyroscope and game rotation vector. Detector's raw-acceleration compatibility path with fixed startup gravity reference is the selected input path. | Preserved unchanged; raw-accelerometer startup gravity reference is covered by detector host tests. Do not add virtual sensors as part of the TILT math correction. |

Historical synthetic-run counts from the audit-base generator remain observations of that old test configuration only. The corrected generator now has coherent source logic and Android build coverage, but still needs comparison against real target-device IMU traces. The TILT math has host regression coverage, not physical qualification. No physical safety qualification is implied.


## Motion command-path diagnostics — 2026-12-21

| Evidence ID | Layer | Status | Confirmed finding | Required validation |
|---|---|---|---|---|
| MOTION-DIAG-PATH-001 | STM32 controller/adapter diagnostic observer | HOST_TESTED / CI_CONFIRMED | Added COMMAND_DEQUEUED (0x0016), APPLY_BODY_VELOCITY_RESULT (0x0017) and STARTUP_OUTPUT_APPLIED (0x0018). Tests verify dequeue/apply ordering and that startup output is reported only after successful L298N SetWheel plus sequencer confirmation. Startup output event is emitted once per startup epoch per wheel. | STM32 CI run 50903073158 and Android CI run 50903073245 passed for source commit be9927f4b5fe4ee02c282ef87e1d5ddf79331846. Flash and execute on the vacuum platform; verify event sequence and physical motor behavior separately. |

These events close the software-observation gap between dispatcher acceptance, controller dequeue, platform target acceptance and startup duty application. They do not prove physical voltage at the driver, IR input edges, wheel rotation or direction.


## I2C-SCHED-001 — Non-blocking LCD/I2C and motion background admission — 2026-12-25

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Source audit of `feature/motion-command-path-diagnostics-2026-12-21` at `435cb17ae89210481b0594e15c9b3d6db6ac3462` | SOURCE-CONFIRMED | The master transmit/receive HAL IT entry points contained a CPU spin while `I2C_FLAG_BUSY` remained asserted. The submit call occurred from the main-loop LCD service path after the scheduler cycle. | Whether I2C was actually BUSY at the timestamp of the physical 442 us scheduler fault. |
| `fix/i2c-nonblocking-motion-scheduler-2026-12-25` | IMPLEMENTATION COMMITTED / CI PENDING | HAL IT BUSY checks return immediately; transport retry/recovery is state-driven and split across service turns; I2C service is independent of LCD state; background observer work is deferred near the next motion deadline. | Exact commit CI result, on-target WCET, loaded scheduler jitter, actual bus electrical behavior and A/B correlation with the former 442 us fault. |
| Physical A/B: LCD enabled vs LCD service suppressed | NOT RUN | Planned validation using the same motor/USB/IMU workload and service timing capture. | Must be run on the assembled platform. |


## SCHED-LOCKOUT-001 — Scheduler fault lockout, stop maintenance and service-stage timing — 2026-12-25

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Scheduler fault ARM lockout | IMPLEMENTED / HOST-TEST PENDING | ARM is rejected with existing reason `FAULT_LATCHED` while scheduler latch is set; no automatic scheduler reset or REARM is introduced. | Exact target-device response under load and reboot recovery procedure. |
| Stop-only maintenance after scheduler fault | IMPLEMENTED / HOST-TEST PENDING | Cooperative maintenance continues local STOP state/timeout, encoder refresh and adapter coast service without resuming motion ticks. | Physical stop, encoder quiet validity and timing under loaded USB/IMU/LCD traffic. |
| SERVICE_STAGE_TIMING 0x001E | IMPLEMENTED / HOST-TEST PENDING | One-second windowed last/max/count measurements for control, encoder, controller, traction, stop-only service, peripheral, LED, USB TX/RX, I2C and LCD stages. Existing SERVICE_TIMING V1 body remains unchanged. | On-target measurement, diagnostic ring capacity under actual capture/poll rate and causal attribution under representative load. |
| OUTPUT_FAULT initial baseline | IMPLEMENTED | Sentinel initialization no longer reports a false initial fault-clear event. | Actual output-fault transitions on target hardware. |

## SCHED-LOCKOUT-001 — final CI evidence — 2026-12-25

| Evidence | Status | Reference |
|---|---|---|
| STM32 host tests including scheduler fault/stop path | PASS | [STM32 Actions run 51792567445](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51792567445) |
| Static observer contract | PASS | Same STM32 run |
| STM32F405 compile/link and artifact upload | PASS | Artifact `STM32F405_USB_CDC-firmware`, 863435 bytes |
| Android build and unit tests | PASS | [Android Actions run 51792567443](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51792567443) |
| Physical platform test | NOT RUN | Target-hardware evidence still required |

The STM32 run explicitly reported `robot service stage timing tests: PASS`, `robot_control_scheduler: all tests passed`, and `ROBOT FIRMWARE SESSION ROLLOVER tests: PASS`. Successful CI establishes compile/link and host behavior only; it is not evidence that the earlier 425/548 us late-start condition has been eliminated on the physical platform.


## TRACTION-STARTUP-DUTY-001 — Independent per-wheel startup duty — 2026-12-25

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Protocol `TRACTION STARTUP DUTY V1` | CONTRACTED / HOST_TESTED | Additive command `0x1D` and response `0x1E`; fixed sizes and literal request/response vectors; 0..1000 permille bounds; response correlation and applied-value reporting. C and Java codec tests pass. | USB electrical transport and cross-language exchange on physical devices. |
| STM32 adapter runtime setting | HOST_TESTED / CI_CONFIRMED | Independent RAM-only left/right fields; source boot defaults 200/200; values bounded by platform max; adapter rejects active wheel/output state; adapter reset API restores 200/200; zero duty is accepted by startup config validation without bypassing first-edge timeout. | Physical session rollover restoring config on target and physical PWM/output behavior. |
| STM32 request safety gate | SOURCE-IMPLEMENTED / CI_CONFIRMED | DISARMED SAFE_STANDBY only, pending stop/session/motion rejected, fault flags and adapter faults rejected, valid stopped feedback/interlocks required, no output command or prepared direction. | Hardware interlock truth and physical stopped feedback under real motor conditions. |
| Android sliders and TX path | HOST_TESTED / CI_CONFIRMED | Two independent 0..1000‰ controls, send only on drag release, queued through existing TX owner, pending request coalescing and STOP priority, applied values only shown after correlated STM32 response, controls locked outside confirmed safe state. | Actual Android USB CDC request/response on the target phone and safe-state UI transition with live STM32 telemetry. |
| STM32 CI | PASS | [Run 51811649648](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51811649648): host tests, C codec, app route, adapter tests, firmware compile/link and artifact upload. Firmware artifact: `STM32F405_USB_CDC-firmware`. | Physical flash and platform validation. |
| Android CI | PASS | [Run 51811713839](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51811713839): Java unit tests, both debug APK builds and upload of `robot-motion-android-debug`. | Installation and end-to-end operation on target Android phone. |
| Physical platform | NOT RUN | No physical validation is claimed. | Flash new firmware, install matching USB probe APK, DISARM, wait for confirmed SAFE_STANDBY/stopped feedback, submit left/right values, verify response and compare actual encoder/PWM behavior. |


## SCHED-IMU-STARTUP-002 — IMU scheduler admission and encoder startup timing — 2026-12-25

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| IMU batch admission in STM32 main loop | HOST_TESTED / CI_CONFIRMED | A pending IMU batch is retained without detector processing when the fixed-phase scheduler has no time beyond the existing 250 µs background guard. The full-service host regression verifies deferral at the boundary and processing after the next control tick. | Actual detector WCET under target CPU/interrupt/USB load and the physical scheduler lateness distribution. |
| Individual I2C/LCD background admission | SOURCE-IMPLEMENTED / STM32_COMPILE_CONFIRMED | Each low-priority I2C/LCD stage re-checks available scheduler slack immediately before its own call; it does not reuse a single pre-group budget decision. | On-target loaded timing and actual peripheral transaction durations. |
| P0 STOP after terminal FAULT | HOST_TESTED / CI_CONFIRMED | A P0 STOP accepted after controller FAULT is consumed once without restarting the already-issued local stop path; the STOP slot does not remain pending. | Physical stop path remains subject to existing hardware evidence gates. |
| Encoder first-edge timeout boundary | HOST_TESTED / CI_CONFIRMED | Startup timer begins after successful L298N output application and sequencer confirmation. The first captured edge timestamp is compared to the timeout deadline even if the 1 kHz service observes that edge on the following tick. | Physical capture interrupt latency, actual PWM-to-first-wheel-edge time and the cause of the earlier asymmetric wheel behavior. |
| STM32 CI | PASS | [Run 51857586217](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51857586217): all host tests, static observer contract, STM32F405 compile/link and artifact upload. Artifact `STM32F405_USB_CDC-firmware`, 874,779 bytes. | Flashing and testing on the target STM32F405. |
| Android CI | PASS | [Run 51857586176](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51857586176): unit tests and debug APK builds. | Physical USB CDC exchange remains unverified; Android source was unchanged in this update. |
| Physical platform | NOT RUN | No physical result is claimed by CI. | Flash firmware, then repeat low-speed and reverse startup tests with current slider settings; compare observed motion/encoder acquisition and confirm no early FAULT. |

The 1 ms scheduler period and 250 µs start-lateness threshold were not relaxed. No new runtime diagnostic events, counters or logging were introduced. Startup duty controls and their RAM-only semantics remain intact.


## TRACTION-ACTIVE-FEEDBACK-001 — Conditional active-wheel feedback and shared PI gate — 2026-12-26

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Application/service ordering audit | SOURCE-CONFIRMED | The main control tick refreshes encoder feedback before `RobotMotionController_Step()` and `RobotStm32VacuumPlatformAdapter_Service()`. The former refresh previously cleared both PI states when complete-pair validity was false, even when the missing wheel had target zero. | Physical reproduction of the previous duty collapse on the assembled robot. |
| Adapter feedback refresh regression | IMPLEMENTED / CI PENDING | Complete-pair validity remains reserved for odometry. Incomplete pair feedback no longer clears traction PI/output when the invalid wheel is inactive; active-wheel validity remains explicit. | Target-device execution with an actual inactive encoder input. |
| Shared active-set handoff regression | IMPLEMENTED / CI PENDING | An active-set expansion or direction reacquisition pauses PI updates for already-closed-loop peers while they hold their last applied duty. All active wheels must qualify before the shared bumpless handoff resumes PI. | Loaded motor transitions, physical current/velocity transient and mechanical response. |
| Split PI API regression | IMPLEMENTED / CI PENDING | A zero-target wheel with NO_EDGE does not block the valid nonzero-target wheel; complete-pair odometry validity remains false. | Firmware production uses the atomic traction service; split API is retained as a tested non-production entry point. |
| Physical platform | NOT RUN | No physical behavior is claimed. | Flash the tested firmware and repeat one-wheel/arc-turn and active-set transition tests while monitoring both encoder channels and PWM. |


## TRACTION-ACTIVE-FEEDBACK-001 — CI correction — 2026-12-26

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Initial STM32 run `51991281824` | FAIL | Static observer contract PASS; adapter host test stopped at an obsolete assertion expecting encoder refresh to clear PI/output fields on incomplete pair validity. | Corrected regression and full STM32 build. |
| Android run `51991281822` | PASS | Android workflow completed successfully; Android source was not changed. | None for this source-only STM32 correction. |
| Corrected adapter host regression | IMPLEMENTED / CI PENDING | Test now separates encoder-estimator publication from traction-owned PI/output gating; refresh must report invalid feedback without mutating applied PI/output fields. | CI rerun. |


## TRACTION-ACTIVE-FEEDBACK-001 — Handoff failure localization — 2026-12-26

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| STM32 CI run `51991506794` | FAIL | Static observer contract PASS; adapter test reached active-set expansion and failed at the final shared handoff service call. | Exact state causing handoff failure. |
| Host-only trace | IMPLEMENTED / CI PENDING | Prints pre-handoff estimator, direction, acquisition, PI and actuator state only in the host regression process. | CI trace output. |


## TRACTION-ACTIVE-FEEDBACK-001 — Preserve established PI state during peer reacquisition — 2026-12-26

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Host-only trace, STM32 CI run `51991776528` | SOURCE-OBSERVED / HOST TEST FAIL | Both wheel estimates were valid at 266 mm/s; the new wheel reached READY. Handoff rejected the already-closed-loop peer because exact tracking of its changed target at held 200‰ required -584‰ integral, beyond the ±500‰ bound. | Corrected handoff regression and CI. |
| Updated handoff | IMPLEMENTED / CI PENDING | Startup wheels are tracked against applied startup duty; existing closed-loop peers preserve their established PI state through the temporary shared-gate pause. | Host regression and STM32 compile/link. |
| Physical platform | NOT RUN | No physical response is claimed. | Verify one-wheel operation, active-set expansion, duty response and current transient on target hardware. |


## TRACTION-ACTIVE-FEEDBACK-001 — Final CI verification — 2026-12-26

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| STM32 host suite | PASS | Run [51992008979](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51992008979): all host tests passed, including adapter active-wheel feedback gating, one-wheel operation with an inactive encoder, shared active-set reacquisition, PI state preservation and next-tick PI resume. | Physical motor/encoder response and loaded scheduler timing. |
| Static observer contract | PASS | Same STM32 run; source-level observer checks passed. | Physical behavior. |
| STM32F405 build/link | PASS | Same STM32 run; target firmware compiled and linked successfully. | Flash/execute on target. |
| Firmware artifact | UPLOADED | `STM32F405_USB_CDC-firmware`, 875,218 bytes; artifact was not expired at verification. | Actual device programming and runtime validation. |
| Android CI | PASS | Run [51992008980](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51992008980); Android job completed successfully. Android source was not changed. | None for this firmware-only change. |
| Physical platform | NOT RUN | No physical result is claimed. | Verify inactive-wheel encoder absence while other wheel is closed-loop, then zero→nonzero active-set transition, applied PWM and measured wheel speed. |


## TRACTION-ADAPTIVE-STARTUP-001 — Adaptive startup and independent Android speed controls — 2026-12-26

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Startup acquisition ramp | HOST_TESTED / CI_CONFIRMED | Per-wheel startup state begins at 100‰, advances +30‰ per 10 ms while waiting for the first edge, and saturates at 500‰. The 100 ms first-edge deadline is not extended by ramp steps. | Physical wheel response and actual PWM/current profile. |
| Startup-to-PI handoff | SOURCE-CONFIRMED / HOST_TESTED | Existing independent wheel acquisition and coordinated bumpless shared PI handoff remain the transition after estimator-qualified period/direction feedback. | Physical speed transient and closed-loop stability. |
| Android manual console | ANDROID_TESTED / CI_CONFIRMED | Linear 50–120 mm/s and Angular 50–600 mrad/s have independent controls; directional buttons use only their corresponding value. Manual Duty controls are not displayed. | Physical USB command exchange and UI operation on the target phone. |
| Android build artifact | UPLOADED | Run [52020971853](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52020971853), artifact `robot-motion-android-debug-6cabaffc8fc6df2279f6cccdeff08b5375342e9d`, 1,883,445 bytes, retained until 2027-01-25. Contains the debug APK outputs from the tested commit. | Install and run on target Android phone. |
| STM32 host suite and target build | PASS | Run [52020971755](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52020971755): host tests, static observer contract and STM32F405 compile/link passed. | Flash and execute on the physical STM32F405. |
| Firmware artifact | UPLOADED | Artifact `STM32F405_USB_CDC-firmware`, 875,922 bytes, retained until 2027-03-26. | Program the board and verify runtime behavior. |
| Physical platform | NOT RUN | No physical result is claimed. | Verify startup duty ramp, first-edge timing, measured speed, PI duty correction, reversal and STOP behavior on the assembled platform. |


## TRACTION-ADAPTIVE-STARTUP-002 — Continue ramp until estimator-qualified feedback — 2026-12-27

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Startup acquisition state machine | HOST_TESTED / CI_CONFIRMED | STM32 run [52107876113](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52107876113) passed the startup acquisition regression, all other STM32 host tests, static observer contract and STM32F405 compile/link. A raw first edge moves WAIT_FIRST_EDGE to WAIT_PERIOD and starts the absolute pulse-period timeout. The +30‰/10 ms ramp continues during WAIT_PERIOD and stops only on `feedback_valid`; timeout precedes a ramp step and a delayed service call advances at most one step. | Physical wheel response, pulse timing, current profile and closed-loop stability. |
| Contract | UPDATED | The normative startup sequence now distinguishes raw edge capture from estimator-qualified speed and documents both independent absolute deadlines. | Physical behavior. |
| Physical platform | NOT RUN | No physical result is claimed. | Verify ramp under real wheel load, valid period qualification, timeout behavior and coordinated PI handoff on the assembled platform. |


## TRACTION-FAULT-SNAPSHOT-001 — Final CI verification — 2026-12-27

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Diagnostic ring | PASS | STM32 run [52107876113](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52107876113): 127 normal records are admitted, normal overflow is counted, and the critical fault record occupies slot 128 without overwriting FIFO contents. | Ring behavior under a hardware-generated sustained producer/consumer load. |
| Fault snapshot and routing | PASS | Same run: adapter regression verifies one pre-clear snapshot with cause, failing wheel, estimator state and pre-reset duty; bench regression verifies the snapshot uses the critical ring slot. Static observer contract passed. | Physical fault injection and verification of the full Android CSV row from the target board. |
| STM32F405 firmware | PASS / ARTIFACT UPLOADED | Same run compiled and linked the firmware. Artifact `STM32F405_USB_CDC-firmware`, 879,080 bytes, expires 2027-03-27. | Flash and run on physical STM32F405. |
| Android | PASS / APK ARTIFACT UPLOADED | Android run [52107876194](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52107876194), artifact `robot-motion-android-debug-60094369897526078359e8b632027dcce31c5ce4`, 1,883,411 bytes, expires 2027-01-26. Includes CSV label for event 0x001F. | Install and verify CSV capture on target Android phone. |
| Physical traction platform | NOT RUN | No hardware runtime result is claimed. | Confirm event timestamp/encoding, ring reserve under live polling, raw-edge ramp continuation, measured speed and shared PI handoff. |


## TRACTION-STARTUP-HANDOFF-003 — Freeze breakaway ramp at first edge — 2026-12-27

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Startup acquisition regression | PENDING CI | Tests specify 500‰ initial duty, +75‰ per 30 ms (nominal 500/575/650/725‰), absolute 100 ms first-edge timeout, immediate ramp freeze on first edge and held duty until estimator-qualified period. | Exact-HEAD CI result and physical response. |
| Adapter integration regression | PENDING CI | Test drives independent left/right acquisition, verifies first-edge WAIT_PERIOD hold, READY qualification and coordinated bumpless shared PI handoff from 500‰ applied duty. | Exact-HEAD CI result and physical speed transient. |
| Firmware configuration | SOURCE UPDATED | Runtime and session-reset default both use 500‰; period timeout remains 50 ms. | Actual breakaway margin, current peak and reverse behavior on hardware. |
| Mower BLDC applicability | HYPOTHESIS ONLY | Contract records a reusable pattern only where the exact BLDC module supports PWM/direction and provides suitable feedback. | Exact driver model, input semantics, telemetry/feedback, arming, internal loops and safety interface. |
| Physical platform | NOT RUN | No physical result is claimed. | Measure both wheels, both directions, PWM/current profile, first-edge timing, held duty and PI handoff transient. |


## TRACTION-LIVE-MONITOR-001 — Android per-wheel diagnostic view — 2026-12-28

| Evidence | Status | What is established | What remains unverified |
|---|---|---|---|
| Android live monitor | ANDROID CI CONFIRMED | Added a read-only main-screen monitor for independent left/right wheel target, estimated speed, PI duty, cumulative encoder pulse count and edge age. It consumes existing MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1 records through the existing TX owner and 10 Hz opt-in diagnostic poll. Existing CSV recording remains available. | Physical USB CDC exchange, event freshness/ring behavior under motor operation and correctness against independent oscilloscope/tachometer measurements. |
| Android CI | PASS | [Run 52382869899](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52382869899), exact source commit `3f0b98ac0e7819066637d235726098ece22bced8`: CZAR host tests, Android unit tests, debug APK assembly and artifact upload passed. | Install and verify on target phone. |
| APK artifact | UPLOADED | `robot-motion-android-debug-3f0b98ac0e7819066637d235726098ece22bced8`, 1,881,235 bytes; artifact ID `18086586950`; expires 2027-01-27. | Physical install and USB session validation. |
| Per-movement pulse result | NOT IMPLEMENTED | This change displays the STM32 cumulative left/right counts. It does not yet capture a per-movement baseline or retain a final movement delta after feedback-qualified STOPPED. | STM32-owned start baseline and STOPPED finalization, additive result transport, Android retained-result state and host regressions. |
| Physical traction | NOT RUN | No motor, encoder or stop behavior is claimed by Android CI. | Verify equal straight-line targets, per-wheel speed/PI response, encoder pulse progression and final stop result on the assembled platform. |

## TRACTION-ADAPTIVE-DUTY-001 — Independent edge-window controller, 2026-12-29

| Gate | State | Evidence / limitation |
|---|---|---|
| Source & contract audit | CONFIRMED | Reviewed existing PI Ki=0, linear FF, shared handoff gate, physical startup acquisition and Android monitor. Updated traction contract supersedes shared handoff. |
| Independent controller host tests | CI PASS | STM32 run [52604980304](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52604980304), exact commit `db222398b1af4e3ac5f26205a122fac5bff918d6`. |
| Traction adapter integration | CI PASS | Same run exercises independent STARTUP to CLOSED_LOOP transitions, active peer correcting late edge during other wheel STARTUP, common fault. |
| STM32F405 firmware compile/link | CI PASS | Same run, firmware artifact uploaded. Current HEAD validation still requires checking newer changes. |
| Android APK + unit tests | CI PASS | [52604980176](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52604980176) on same commit. Later UI label requires exact-HEAD Android confirmation. |
| Protocol | NO WIRE MODIFICATIONS | Existing CZAR/diagnostic events used without introducing new bytes. |
| Initial hardware trial | NOT RUN | First wheels lifted with short supervised motion, compare each cumulative count, estimated speed, applied Duty and fault. Then one-wheel load asymmetry, surface change, STOP. |
| Electrical/thermal commissioning | NOT RUN | No measured L298N current, motor stall current, duty-to-torque curve, temperature or loaded scheduler latency. |
| ESP32 UART diagnostics | DEFERRED | Only after basic physical traction validation. |


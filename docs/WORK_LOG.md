# Documentation work log

Append-only. Each entry records a repository change and its validation boundary.

## 2026-12-20 — DOC-001 — Source audit and staging

- Branch: audit/traction-as-built-2026-12-19
- Source inspection baseline: 8b012205c1c51dac2d5b4b6b99ec1f1ec1e8d5b2
- Backup branch: backup/audit-traction-as-built-2026-12-20-before-doc-cleanup
- Change: moved 23 superseded/historically stale documents without content edits into docs/_buffer_2026-12-20/.
- Staging commit: dfe0fac4b0ee722a6b534ba7128f772bb711cfea
- Scope: documentation paths only; no firmware, Android source, protocol codec, CubeMX or hardware configuration changes.
- Validation: Git tree inspection before/after; exact branch ref updated with expected prior SHA.
- Result: STAGED.

## 2026-12-20 — DOC-002 — Canonical docs and status reconciliation

- Commit: d6b1e396b4d4bd10f3cd41eb3a2083803b4024f5
- Added five dated canonical contracts, current-state digest, repository audit, test-evidence register, cleanup plan and this log.
- Replaced README with current repository entry point.
- Removed volatile implementation-status column from protocol/README.md; wire registry and golden-vector ownership retained.
- Corrected BENCH_CONTROL_V1's inaccurate claim that accepted ARM does not request PC1. No wire fields, IDs or golden-vector bytes changed.
- Scope: documentation only.
- Validation: reviewed branch-specific source for firmware runtime, dispatcher/controller/adapter, Android USB/session and bench-control paths.
- Result: COMMITTED.

## 2026-12-20 — DOC-003 — Link reconciliation and decisions taxonomy

- Commit: f8ac09d6050c9b35e8500b421d51c58caff1dbc7
- Moved owner safety decisions from docs/audit/ to docs/decisions/ without content edits.
- Moved the 2026-12-19 as-built audit into the temporary buffer as a historical snapshot.
- Reconciled active links from Android IMU and ROBOT CONTROL LINK to new canonical contracts.
- Scope: documentation only; protocol bytes and executable source unchanged.
- Result: READY FOR ARCHIVE.

## 2026-12-20 — DOC-004 — Archive historical snapshots

- The 24 historical documents in docs/_buffer_2026-12-20/ were moved to Old/docs/ while preserving their repository-relative subdirectory structure.
- Added Old/README.md with source and archive rules.
- Temporary buffer README was removed; the buffer directory is now empty/absent.
- One relative link inside the archived Robot Motion Data Path document was adjusted to continue pointing to the still-current Android IMU pipeline document.
- Validation: link review of the 24 buffered documents and active incoming references before archive.
- Scope: documentation paths only.
- Result: ARCHIVED; final tree/ref/CI validation remains.

## 2026-12-20 — DOC-005 — Hardware-map reconciliation

- Commit: 16c9f4bb9b468e65d24b786da3131bc6b5f3e949.
- Added verified PA0/PA1, PA7/PA8, PB12–PB15, PC0/PC1/PC2/PC6/PC13, PB10/PB11 and PA11/PA12 allocation to the dated vacuum hardware contract.
- Explicitly recorded PC13 as allocated but not sampled/debounced by the inspected firmware runtime.
- Updated safety/current-state records. Android BENCH_CONTROL remains the implemented bench ARM/DISARM path.
- Validation: compared the new table with Old/docs/architecture/NOTATKA_STM32_HARDWARE.md; searched firmware app, main, adapter and relay sources for PC13/GPIO_PIN_13/read calls.
- Scope: documentation only.

## 2026-12-20 — DOC-006 — Final tree audit

- Source baseline: 8b012205c1c51dac2d5b4b6b99ec1f1ec1e8d5b2; validated documentation head: 16c9f4bb9b468e65d24b786da3131bc6b5f3e949.
- Final tree comparison: 68 Markdown path/content changes; zero non-Markdown path changes; zero changed non-Markdown source files under integrations/, modules/, tests/ or android/.
- All five golden-vector blobs are byte-identical by SHA to the source baseline.
- 24 historical docs under Old/docs/; no docs/_buffer_2026-12-20 path remains.
- Reviewed active README/contracts/protocol links and archived local links; no broken targets in the reviewed set.
- Android check on 16c9f4bb was QUEUED at the time of this log entry. Prior documentation-only commit bf221365 had Android CI PASS (run 50625005871). No STM32 hardware test was run as part of this cleanup.
- Result: documentation tree validated; CI for exact HEAD pending.

## Status vocabulary

PASS, FAIL, NOT RUN, BLOCKED, NOT APPLICABLE, UNVERIFIED. Do not mark an unexecuted test PASS. Add a new entry for every subsequent cleanup commit; do not rewrite previous entries.

## 2026-12-20 — IMU-001 — Confirmed classifier and synthetic-source defects

- Branch inspected: `audit/traction-as-built-2026-12-19`.
- Source HEAD inspected: `570d770a525c73e5ef139d37d2166f891653c63b`.
- Confirmed in `MainActivity.java::startSyntheticGenerator()`: all synthetic profiles receive a changing Z-axis quaternion; `STATIONARY` simultaneously emits zero gyro and constant gravity acceleration. The source also omits `TYPE_LINEAR_ACCELERATION` and `TYPE_GRAVITY` registration/emission.
- Confirmed in `robot_motion_detector_v2.c`: quaternion TILT activation uses full-orientation dot product; gyro TILT magnitude integrates all three axes. Neither path separates yaw from gravity-direction tilt.
- Recorded findings and required regression coverage in `docs/CURRENT_STATE_2026-12-20.md` and `docs/TEST_EVIDENCE.md`.
- No source implementation changed in this entry. The existing CI PASS does not cover these semantic defects.
- Status: DOCUMENTED / IMPLEMENTATION REQUIRED.

## 2026-12-20 — SESSION-001 — Firmware-service session rollover completion

- Branch: `audit/traction-as-built-2026-12-19`.
- Validated implementation/test commit: `6bfd3b907eec446e81a4b225e2a3618b846741d4`.
- Added a host seam for the production `RobotFirmwareApp_Service()` runtime. The integration test supplies CZAR frames through the CDC receive stub; it does not call the parser or dispatcher directly.
- Added `docs/STM32_INTEGRATIONS/test_robot_firmware_session_rollover.c` and wired it into `.github/workflows/stm32-firmware-build.yml`.
- Test coverage: movement active during session rollover; local STOP initiation; HEARTBEAT and BENCH_CONTROL ARM do not restore authority while STOPPING; P0 STOP remains serviced during an active stop; a second session rollover preserves the active stop; delayed old-session SET_MOTION is rejected; SAFE_STANDBY requires fake platform stopped feedback; first-ARM exception cannot be reused after stop/session change.
- Corrected the bench initial ARM bypass: `bench_allow_initial_arm_without_stop_proof` now seeds a one-shot runtime state. First accepted ARM, STOP initiation, DISARM and session rollover consume it.
- CI: STM32 PASS, run `50630268598`; Android PASS, run `50630268677`; both for the exact commit above. STM32 run includes full firmware compile/link and the new runtime session-rollover test.
- Evidence boundary: the platform interface is faked. No physical USB detach, motor deceleration, encoder quiet, stop distance, relay contact or E-STOP test was performed.
- Status: HOST_TESTED / CI_CONFIRMED; PHYSICAL STOP UNVERIFIED.

## 2026-12-20 — STOP-IMU-001 — STOP authority lifecycle and yaw-excluding TILT

- Working branch: `fix/stop-authority-imu-tilt-2026-12-20`; base: `350e6fafad24483447f361a461bc59a878db8cea`.
- STOP correction: an armed P0 STOP retains ARM authority and dispatcher readiness, initiates the local output stop sequence, and terminates in feedback-qualified STOPPED. A fresh SET_MOTION is required to move again. STOP while disarmed still terminates in SAFE_STANDBY. DISARM, session rollover and watchdog expiry retain their authority-revocation paths.
- Feedback-loss correction: while STOPPING, a missing platform snapshot is allowed only until the configured stop timeout, then latches the stop-feedback fault. It is not immediately reclassified as the generic armed-feedback fault.
- Added controller and full RobotFirmwareApp_Service() regression cases for ARM → motion → STOP → STOPPED → fresh motion without re-ARM, plus DISARM during STOPPING (authority/readiness revoked, terminal SAFE_STANDBY), session-rollover preservation and feedback-timeout behavior.
- TILT math candidate: quaternion path compares gravity direction in sensor coordinates rather than full orientation; gyro path propagates the same gravity direction using `dg/dt = -omega × g`. Rotation about gravity (yaw) is excluded from TILT activation. Existing accelerometer/gyro/game-rotation-vector input profile, detection baseline, rolling window, latch and rearm logic are retained.
- Synthetic scenarios now derive raw acceleration, gyro and quaternion from one rigid-body rotation model; added YAW_ONLY.
- Added detector regression cases for quaternion yaw-only, mixed yaw+tilt axis selection, gyro yaw about a tilted gravity vector and gyro timestamp gaps. Added a dedicated CI host-test step and branch/path filters.
- Validation at entry time: source and tests staged as Git blobs only; no commit/CI run yet. No physical target test performed.
- Status: IMPLEMENTATION CANDIDATE / CI PENDING / HARDWARE UNVERIFIED.

## 2026-12-20 — STOP-IMU-001 validation closure

- Validated source/test commit: `0dcfbee7332a1a8e2c173da260692d569ac2b024`; documentation-closure commit follows it. Base audit branch and `main` remain unchanged.
- STM32 CI: PASS, run `50662837317`. All host tests passed, including Robot Motion Detector V2 yaw/gravity tests, controller STOP/feedback tests, complete CZAR-to-Motion Controller path, full RobotFirmwareApp_Service() session rollover, relay controller/policy and traction tests. Static observer contract passed; STM32F405 firmware compile/link and artifact upload passed.
- Android CI: PASS, run `50662837331`. Android unit tests/build passed for source/test commit `0dcfbee`, including the coherent synthetic generator and automatic `YAW_ONLY` profile.
- Corrected STOP semantics: P0 STOP while armed retains ARM/readiness, completes at feedback-qualified STOPPED and never resumes movement without a fresh SET_MOTION. DISARM, session rollover, watchdog expiry and FAULT remain authority-revoking paths.
- Corrected TILT math: quaternion path uses sensor-frame gravity direction; gyro path propagates gravity with `dg/dt = -omega × g`. Raw three-channel sensor profile and existing baseline/window/latch/rearm are retained. No eight-sector XY classification was included.
- Physical validation was NOT RUN: real wheel movement/direction, physical deceleration/stop time-distance, encoder quiet cross-check, target-phone IMU traces, USB detach, relay contacts and NC E-STOP remain UNVERIFIED.
- Status: HOST_TESTED / CI_CONFIRMED / PHYSICAL HARDWARE UNVERIFIED.


## 2026-12-25 — I2C-SCHED-001 — Non-blocking I2C start and background admission

- Working branch: `fix/i2c-nonblocking-motion-scheduler-2026-12-25`.
- Base: `feature/motion-command-path-diagnostics-2026-12-21` at `435cb17ae89210481b0594e15c9b3d6db6ac3462`.
- Confirmed source defect: the vendored STM32F4 `HAL_I2C_Master_Transmit_IT()` and `HAL_I2C_Master_Receive_IT()` entry points spun on `I2C_FLAG_BUSY` before enabling their interrupt-driven transfer. This could stall the cooperative main loop before returning from an ostensibly non-blocking API.
- Changed those two HAL IT entry points to return `HAL_BUSY` immediately when the bus flag is set. Other polling/DMA/sequential HAL APIs were not changed because they are not used by the current LCD transport path.
- Reworked `I2CAsyncTransport`: persistent bus BUSY is retained as `WAIT_BUS_IDLE`; its age is bounded; timeout/error recovery progresses through ABORT, DEINIT and INIT on separate service calls. A single service call executes at most one recovery phase.
- Removed transport servicing from `LCD2004_Service()`. The firmware app now services I2C independently of LCD health and admits low-priority LCD/I2C work only when the fixed-phase scheduler reports more than the configured background guard before its next deadline.
- Extended the fixed-phase scheduler with a wrap-safe background-budget query. The 1,000 us period, 250 us start-lateness threshold, no-catch-up behavior and fail-closed fault latch are unchanged. Motion execution remains cooperatively polled from the main loop; this change does not claim an interrupt-driven hard-real-time scheduler.
- Added host scheduler tests and static source checks for the HAL BUSY path, transport recovery states and app/service ordering. Added the working branch to the STM32 CI branch filter.
- Validation at commit creation: CI PENDING; physical target build/flash and A/B loaded timing test NOT RUN. Peripheral reset still cannot release a slave physically holding SDA low; that remains a hardware bus-recovery limitation.
- Status: IMPLEMENTATION COMMITTED / CI PENDING / ON-TARGET UNVERIFIED.


## 2026-12-25 — SCHED-LOCKOUT-001 — Scheduler fault lockout and stop-only service

- Working branch: `fix/scheduler-fault-lockout-stop-timing-2026-12-25`; base commit: `65aa0f2bfe14acafff98268913b6434584048a41`.
- Kept the scheduler fault latch permanent for the boot. BENCH_CONTROL ARM returns the existing `FAULT_LATCHED` reason when the scheduler is latched. No scheduler reset, REARM command or protocol change was introduced; canonical BENCH_CONTROL V1 withholds REARM pending a separate recovery policy.
- Added a paced, cooperative stop-only maintenance path after scheduler fault. It refreshes encoder feedback, consumes pending session rollover, services controller STOP state/timeout and advances adapter coast/stop qualification. It cannot grant motion authority, clear the scheduler fault or accept ARM. P0 STOP remains serviceable.
- Added a one-second windowed service-stage duration probe and additive MOTION_DIAGNOSTIC event `SERVICE_STAGE_TIMING` (0x001E), retaining the existing SERVICE_TIMING V1 wire contract.
- Fixed the initial false `OUTPUT_FAULT arg0=0` report by establishing adapter boot fault state as the diagnostic baseline.
- Added full-service host regression for overrun → DISARM/STOP → P0 STOP maintenance → SAFE_STANDBY → ARM rejection, plus a portable service-stage timing unit test. Updated Android event naming and protocol documentation.
- CI and target validation are separate evidence gates. The 1 ms stop-only maintenance cadence is cooperative from the main loop, not an interrupt-driven hard-real-time task.


## SCHED-LOCKOUT-001 — post-commit CI verification

- Tested source commit: `89cc7bba31df711d2fd101dc570a09892cf909ba`.
- STM32F405 workflow run `51792567445`: SUCCESS. Both `static-observer-contract` and `build` jobs completed successfully.
- Android workflow run `51792567443`: SUCCESS.
- Verified explicit host-test output: `robot service stage timing tests: PASS`, `robot_control_scheduler: all tests passed`, and `ROBOT FIRMWARE SESSION ROLLOVER tests: PASS`.
- STM32 artifact `STM32F405_USB_CDC-firmware` uploaded, 863435 bytes, not expired at verification time. Download is available from the STM32 Actions run.
- CI proves host regressions and target compile/link. It does NOT prove physical wheel encoder signals, motor output behavior, stop response or loaded timing on the real platform.


## 2026-12-25 — TRACTION-STARTUP-DUTY-001 — Independent RAM-only per-wheel startup duty

- Working branch: `feature/independent-startup-duty-sliders-2026-12-25`; base branch: `fix/scheduler-fault-lockout-stop-timing-2026-12-25` at `0e9b2d3e9254d9bdcf9f9caf8a6466d3eda12ce9`.
- Added additive application protocol `TRACTION STARTUP DUTY V1`: command `0x1D` (20 bytes) and response `0x1E` (36 bytes), with request/message correlation and separate requested/applied left/right values. Existing CZAR V1, BENCH_CONTROL V1 and ROBOT CONTROL LINK V1 layouts were not changed.
- STM32 adapter now accepts independent left/right `startup_duty_permille` values in its runtime RAM config only. It does not write PWM/GPIO, Flash, EEPROM or external storage. The existing traction adapter remains sole output owner.
- Firmware request handler requires DISARMED `SAFE_STANDBY`, no active stop/session/command, no controller/scheduler/platform fault, valid platform/interlocks and stopped feedback, inactive wheels, zero commands and zero prepared directions. `STOPPED` while armed is not accepted.
- Both values default to 200 permille on MCU reset and are restored to 200/200 when a USB/CZAR session rollover is consumed. Startup duty 0 permille is now a valid diagnostic setting; the existing first-edge acquisition timeout remains active and unchanged.
- Android USB probe exposes two independent 0..1000 permille SeekBars. It submits one pair only from `onStopTrackingTouch`, through the existing TX scheduler/owner. Pending values are not displayed as applied; only response values confirmed by STM32 become authoritative in the UI. UI controls remain locked unless current transport and state are confirmed as disarmed SAFE_STANDBY with no faults.
- Added C and Java codecs, literal golden vectors, adapter and startup-acquisition tests, app policy tests, TX scheduler coalescing/STOP tests, protocol documentation and CI wiring.
- STM32 CI run `51811649648` on commit `f43669e14e7182b00369e1d3b49ebbf93b3eeed8`: PASS, including C protocol codec, application routing, adapter/startup acquisition host tests, full existing host suite, STM32F405 compile/link and firmware artifact upload. Artifact: `STM32F405_USB_CDC-firmware` (873443 bytes).
- Android CI run `51811713839` on final Android source commit `f1dc71f0b25681aeb25308b557a741048f3e3719`: PASS, including unit tests, both debug APK builds and artifact upload. Artifact: `robot-motion-android-debug` (ZIP contains `usb_probe-debug.apk` and `motion_probe-debug.apk`).
- Hardware behavior is NOT VERIFIED: no flash-to-board, USB session rollover on physical Android/STM32, slider-to-response transaction or real motor/encoder startup test has been performed. CI confirms source tests and target compile/link only.
- Status: IMPLEMENTED / HOST_TESTED / CI_CONFIRMED / PHYSICAL HARDWARE UNVERIFIED.


## 2026-12-25 — SCHED-IMU-STARTUP-002 — Background admission and encoder startup timeout boundary

- Working branch: `feature/independent-startup-duty-sliders-2026-12-25`; validated source commit: `7c95637639ea9cbecb5555c2a9ef05e90afb4bf9`.
- IMU batch classification in `CZAR_TxPump()` is now deferred while the fixed-phase scheduler has no background slack beyond its existing 250 µs guard. The request remains pending; control command routing and STOP processing are not moved behind the detector path.
- I2C transport, LCD source observation, LCD rendering and LCD2004 service each re-check the scheduler budget immediately before their own service call. A prior background stage can no longer consume the guard and then admit the remaining group based on a stale decision.
- The scheduler's 1,000 µs period, 250 µs start-lateness threshold, no-catch-up behavior and permanent fault latch are unchanged. No new diagnostic events, counters or logs were added.
- A P0 STOP accepted after the controller has entered terminal FAULT is now consumed without restarting the stop sequence. This prevents a stale STOP slot from remaining valid and repeatedly triggering controller-step observation.
- Startup acquisition retains the atomic pulse-count baseline captured after direction preparation. Its first-edge timeout now starts only after `RobotL298nDrive_SetWheel()` succeeds and the output sequencer confirms application. The captured edge timestamp, rather than the next 1 kHz service timestamp, determines whether the first edge met its deadline.
- The 50,000 µs startup timeouts, independent per-wheel startup-duty settings, `TRACTION STARTUP DUTY V1` protocol and Android sliders remain unchanged.
- Added host regressions for IMU deferral at the exact background guard, post-FAULT P0 STOP consumption, first-edge timestamp/deadline ordering, late service observation, timer wrap and zero-duty timeout behavior.
- STM32 CI run [51857586217](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51857586217): PASS. Host tests, static observer contract, STM32F405 compile/link and firmware artifact upload all passed. Artifact: `STM32F405_USB_CDC-firmware` (874,779 bytes).
- Android CI run [51857586176](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/51857586176): PASS. Android unit tests and both debug APK builds passed; no Android source was changed in this implementation.
- Physical target validation was NOT RUN. Scheduler jitter under active phone IMU/USB load, actual wheel first-edge timing and physical motor behavior still require on-target testing.
- Status: IMPLEMENTED / HOST_TESTED / CI_CONFIRMED / PHYSICAL HARDWARE UNVERIFIED.


## 2026-12-26 — TRACTION-ACTIVE-FEEDBACK-001 — Active-wheel feedback gating and shared PI reacquisition

- Working branch: `feature/independent-startup-duty-sliders-2026-12-25`; audited base HEAD: `61b0f53ce830ae35ce25ec921fadc22eeab3d051`.
- Contract audit confirmed that zero-target wheels are INACTIVE/COAST and excluded from traction PI gating, while complete-pair validity remains mandatory for odometry.
- Source audit found an integration contradiction: `RobotFirmwareApp_Service()` refreshes encoder feedback before the motion-controller step and the traction service, but `RobotStm32VacuumPlatformAdapter_UpdateEncoderFeedback()` invalidated both PI states and both wheel duties whenever either estimator was invalid. A zero-target wheel with NO_EDGE therefore erased the active wheel's PI output on every main control tick.
- Removed complete-pair odometry validity as a reason to clear traction output. The refresh now publishes complete-pair odometry validity separately from active-wheel feedback validity; hard snapshot/configuration failures remain fail-closed.
- Aligned the split PI API with the active target mask. It updates only nonzero-target wheels, while an inactive wheel is held at zero duty and excluded from the feedback gate.
- Closed a second shared-handoff gap: when the active set expands or a wheel reverses, already-running closed-loop peers hold their last applied duty and do not integrate PI until every active wheel is requalified. The coordinated handoff then tracks each PI state against the actual applied drive command.
- Added host regressions reproducing the production app order (encoder refresh before traction service), an inactive encoder with no edges, one-wheel PI operation, and active-set expansion through WAIT_FIRST_EDGE/WAIT_PERIOD to shared PI handoff.
- Startup acquisition, single-channel direction inference, first-edge timing boundary, 50 ms timeouts, PWM carrier, startup duty defaults/sliders, PI gains and protocol layouts are unchanged.
- Validation at commit creation: CI PENDING; physical motor/encoder validation NOT RUN.


## 2026-12-26 — TRACTION-ACTIVE-FEEDBACK-001 — CI regression correction

- First STM32 CI run `51991281824` completed with static observer contract PASS and firmware build job FAIL. Android run `51991281822` passed.
- The failing assertion was in the pre-existing `test_stale_and_no_edge_are_not_valid_zero_speed()`: it expected the encoder-refresh helper itself to clear PI validity and both duty fields whenever the complete wheel pair was invalid. That expectation encoded the same estimator/traction/odometry conflation being removed.
- Updated the test to assert that the refresh reports invalid estimator/control feedback while leaving PI/output state untouched. Output gating and fault handling remain owned by the traction service, which evaluates active-wheel targets.
- No production source changed in this CI correction.
- Validation after correction: STM32 CI PENDING; physical motor/encoder validation NOT RUN.


## 2026-12-26 — TRACTION-ACTIVE-FEEDBACK-001 — Host-only handoff failure localization

- Follow-up STM32 CI run `51991506794` passed static contract checks but failed the expanded adapter host test during the active-set requalification handoff.
- Added temporary host-test-only state output immediately before the failing service call to capture each estimator status/speed/period, direction epoch, startup acquisition state, target mask, PI clock, and applied drive commands.
- No production firmware logging or runtime instrumentation is added. The host trace will be removed after the failure is localized.
- Validation: STM32 CI diagnostic rerun PENDING; hardware validation NOT RUN.


## 2026-12-26 — TRACTION-ACTIVE-FEEDBACK-001 — Preserve established PI state across peer reacquisition

- Host-only trace from STM32 CI run `51991776528` confirmed both wheel estimates were valid (`266 mm/s`, `1000 us` period) and the newly activated left wheel had reached `READY`. The shared handoff failed because the already-closed-loop right wheel's new target (350 mm/s) could not be exactly tracked at its held 200 permille output within the configured ±500 permille integral limit; `TrackWheelPI()` correctly rejected the unreachable state.
- Updated shared handoff semantics: only wheels in `STARTUP` are newly tracked against the currently applied startup output. Peers that were already `CLOSED_LOOP` retain their existing PI accumulator across the bounded shared-gate pause and resume PI on the next control tick.
- Extended regression now verifies the right wheel holds 200 permille during left-wheel acquisition, preserves the existing integral through handoff, and then increases output on the next PI tick for its updated 350 mm/s target.
- Removed temporary host-only tracing. No runtime logging, integral limits, PI gains, startup duty values or timeout values changed.
- CI verification: STM32 run `51992008979` PASS (static-observer-contract and build); Android run `51992008980` PASS. Firmware artifact `STM32F405_USB_CDC-firmware` uploaded (875,218 bytes; not expired at verification). Hardware validation NOT RUN.


## 2026-12-26 — ANDROID-APK-001 — Explicit installable APK artifact and provenance

- Branch: `feature/independent-startup-duty-sliders-2026-12-25`; base HEAD: `6ac865c1ca7e1003a171d9d5283323defd59e389`.
- Existing Android workflow already ran `testDebugUnitTest assembleDebug`; the previous artifact was tied to an older commit and had no embedded build provenance.
- Updated the workflow to collect both debug APK outputs, publish them under a commit-specific artifact name, and include a build manifest with repository, branch, commit SHA, run ID and SHA-256 checksums.
- The workflow remains triggered on push, pull request and manual dispatch. This commit's push should start a new build for the exact updated HEAD.
- Validation boundary: CI run and artifact availability are pending; no APK is claimed available until the new run succeeds and its artifact is inspected.


## 2026-12-26 — TRACTION-ADAPTIVE-STARTUP-001 — Local adaptive startup and independent speed requests

- Working branch: `feature/independent-startup-duty-sliders-2026-12-25`.
- Startup acquisition now stores a per-wheel applied startup-duty command and advances it by 30 permille every 10 ms while waiting for the first encoder edge, from the configured 100 permille initial value up to a 500 permille ceiling. The ramp is independent per wheel and stops when the first edge is captured.
- First-edge timeout is 100,000 µs from confirmed PWM application. Ramp steps do not restart the deadline. Pulse-period timeout remains 50,000 µs. The existing estimator qualification, coordinated shared handoff and PI controller remain in place.
- Android manual console replaces the shared Linear/Angular magnitude slider with independent Linear 50–120 mm/s and Angular 50–600 mrad/s controls. FORWARD/REVERSE use Linear; ROTATE LEFT/RIGHT use Angular. Manual Startup Duty controls are no longer displayed.
- Added a host unit regression for ramp step timing, saturation and absolute first-edge timeout. Existing adapter tests continue to exercise shared handoff and post-handoff feedback fault behavior.
- Validation: CI was triggered for the firmware and Android commits; final results are recorded after completion. No physical target test is claimed.
- Status: SOURCE IMPLEMENTED / CI PENDING / PHYSICAL HARDWARE UNVERIFIED.


## 2026-12-26 — TRACTION-ADAPTIVE-STARTUP-001 — CI and APK artifact confirmation

- Final source commit tested: `6cabaffc8fc6df2279f6cccdeff08b5375342e9d`.
- Android run [52020971853](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52020971853): PASS. Unit tests and debug APK assembly passed. Uploaded artifact `robot-motion-android-debug-6cabaffc8fc6df2279f6cccdeff08b5375342e9d`, 1,883,445 bytes, containing both debug APK outputs; expiry 2027-01-25.
- STM32 run [52020971755](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52020971755): PASS. Static observer contract, STM32 host tests and STM32F405 compile/link passed. Uploaded artifact `STM32F405_USB_CDC-firmware`, 875,922 bytes; expiry 2027-03-26.
- The exact commit above is common to both workflows, so the APK and firmware artifacts are source-aligned.
- Physical platform validation remains NOT RUN. CI does not establish motor startup, encoder acquisition, actual PWM/current, closed-loop stability or safe stop behavior on hardware.
- Status: SOURCE IMPLEMENTED / HOST_TESTED / ANDROID_TESTED / CI_CONFIRMED / ARTIFACTS_UPLOADED / PHYSICAL HARDWARE UNVERIFIED.


## 2026-12-27 — DIAG-RING-CRITICAL-RESERVE-001 — Reserve one slot for a fault snapshot

- Audited the current V1 ring implementation against Section 7 of the diagnostic event contract. The previous all-capacity normal FIFO dropped the newest event once 128 records were queued; it had no way to preserve a fault-cause snapshot generated at that moment.
- Changed normal event admission to a 127-record limit while retaining the fixed 128-record ring and FIFO tail semantics. Added a dedicated critical push API that can occupy the final slot without overwriting, moving or racing the oldest record.
- Sequence numbers are still consumed for every push attempt, including drops. TOTAL_RING_DROPS and RING_OVERFLOW_SEEN still report overload; no transport body, event record layout, poll rate or event production rate changed.
- Expanded the C host regression to fill the normal quota, verify a normal drop, enqueue a critical fault record into slot 128, verify a subsequent drop, and drain the FIFO while checking that the final critical record is returned last.
- The critical API is now available for the traction fault snapshot added in the next implementation step. This commit does not yet emit the new fault event.
- Validation at commit creation: CI PENDING; physical target validation NOT RUN.


## 2026-12-27 — TRACTION-FAULT-SNAPSHOT-001 — Preserve fault context before adapter reset

- Added diagnostic event 0x001F TRACTION_FAULT_SNAPSHOT. The traction adapter emits it once, before setting the fault latch and before clearing startup acquisition, PI state, duty commands and wheel modes.
- The record identifies the cause and failing wheel, and snapshots both wheel acquisition status, control mode, estimator status, signed duty and captured pulse period. Fault call sites provide distinct causes for snapshot failure, service timing, active feedback loss, startup timeout, shared handoff, PI and output application failures.
- The bench diagnostic path classifies only this event as critical and routes it through the ring's reserved slot. All existing events remain normal-priority; no PI-tick, encoder-edge or ramp-step logging was added.
- Android CSV event naming now recognizes TRACTION_FAULT_SNAPSHOT (0x001F); the V1 diagnostic response layout is unchanged.
- Added adapter and bench host regressions for pre-clear snapshot contents, one-shot emission and reserved-slot routing.
- Validation at commit creation: CI PENDING; physical target validation NOT RUN.


## 2026-12-27 — TRACTION-ADAPTIVE-STARTUP-002 — Continue ramp through period qualification

- Corrected the acquisition semantics: a raw edge ends WAIT_FIRST_EDGE and starts the pulse-period timeout, but it no longer freezes the startup duty. The per-wheel +30 permille / 10 ms ramp continues during WAIT_PERIOD until estimator-qualified, direction-stable speed feedback becomes valid.
- The first-edge deadline remains measured from confirmed PWM output application; the pulse-period deadline remains measured from the first captured edge. Ramp updates extend neither deadline. Timeout is evaluated before a ramp update, and a delayed service call still performs at most one step.
- Startup output selection already reads each wheel's current acquisition duty while the wheel remains in STARTUP, so no additional PWM writer or service-path modification was required.
- Updated the traction contract and added regressions for ramp continuation after a raw edge, stopping at first valid feedback, one-step behavior after service delay, and period-timeout precedence.
- Validation at commit creation: CI PENDING; physical target validation NOT RUN.


## 2026-12-27 — TRACTION-FAULT-SNAPSHOT-001 — Compile dependency correction

- The first CI build for snapshot commit `912f853` passed the ring codec and bench tests but stopped while compiling the traction adapter test because the new diagnostic event constant was not visible in the traction service translation unit or adapter regression.
- Added the direct `robot_motion_diagnostic_v1.h` dependency to the production traction service and its host test. No runtime behavior or event layout changed.
- Revalidation is pending on the combined current branch HEAD; the earlier failed run is retained as a failed intermediate result.


## 2026-12-27 — Final CI verification for diagnostic ring, fault snapshot and startup ramp

- Current verified branch HEAD at this evidence update: `60094369897526078359e8b632027dcce31c5ce4`.
- STM32F405 Actions run [52107876113](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52107876113): all host regressions passed, including diagnostic ring reserve/critical enqueue, adapter pre-clear fault snapshot, bench critical routing and startup acquisition ramp tests; static observer contract passed; ARM compiler target build and link passed.
- Firmware artifact `STM32F405_USB_CDC-firmware`: 879,080 bytes; artifact ID `17976005152`; expiry 2027-03-27.
- Android Actions run [52107876194](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52107876194): build and unit tests passed. APK artifact `robot-motion-android-debug-60094369897526078359e8b632027dcce31c5ce4`: 1,883,411 bytes; artifact ID `17975750934`; expiry 2027-01-26.
- These results establish source/host tests and target compilation only. Physical motor/encoder response, fault injection, real USB CDC exchange and Android installation remain NOT RUN.


## 2026-12-27 — TRACTION-STARTUP-HANDOFF-003 — Breakaway ramp freeze and bumpless PI transfer

- Branch: `feature/independent-startup-duty-sliders-2026-12-25`.
- Base HEAD: `e43ab936e529f34721231598ca17b65c325c5b16`.
- Updated the normative motion/traction contract: initial 500‰; +75‰ per 30 ms while waiting only for the first edge; 100 ms absolute first-edge deadline; freeze ramp on the first raw edge; hold the last applied duty while the estimator qualifies the second-edge period; coordinated active-wheel gate and bumpless PI tracking from the actual applied duty.
- Updated firmware acquisition constants, 500‰ platform default and session-reset default. Updated the STM32 runtime bench startup profile to 500‰ / 100 ms / 50 ms.
- Updated startup acquisition and platform adapter regressions to cover exact 500/575/650/725‰ ramp points, no ramp after first edge, held duty through WAIT_PERIOD, and shared handoff after both wheels qualify.
- Corrected the fault snapshot's startup-mode duty source so the snapshot records the actual L298N command rather than the still-unused closed-loop duty field.
- Added a product-boundary note: the two-stage pattern is only a BLDC adaptation hypothesis until the exact driver input/feedback contract is verified; no L298N assumptions are exported to the mower.
- No wire protocol bytes, IDs, field layouts, Android UI or safety policy changed.
- Validation: pending exact-HEAD STM32 host suite, static observer contract and STM32F405 compile/link; physical startup, current and handoff remain NOT RUN.


## 2026-12-28 — MOTION-GLUE-001 — Motion operation identity and event architecture

- Branch: `feature/independent-startup-duty-sliders-2026-12-25`.
- Base HEAD inspected: `02e2db3241bb7c84dd2917af03817db26081a7cf`.
- Documentation commit: `7a6e66b0745cdf86aca91dcdd29b4bcd3c9dfa03`.
- Added `docs/architecture/MOTION_OPERATION_AND_EVENT_GLUE_DESIGN.md`.
- Recorded the implementation boundary: motion platform stabilization first; IMU detector/data path remains paused and disconnected from motion/event policy; no YOLO, INA226 recovery policy, autonomous obstacle response or protocol V1 changes.
- Documented existing cumulative left/right encoder counts and PLATFORM_TELEMETRY_V1 semantics, and separated command_id, proposed motion_operation_id and future procedure_id.
- Defined a proposed operation accounting model that preserves cumulative counters, treats deltas as unsigned pulse magnitudes, requires adapter-confirmed direction epochs for signed accumulation, and keeps invalid feedback distinct from zero.
- Defined future event/procedure responsibilities as architecture only. No runtime manager, protocol codec, Android UI or firmware source was changed.
- Validation: reviewed branch README, canonical contract index, motion/traction and safety contracts, protocol index, PLATFORM_TELEMETRY_V1, MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1, Android IMU architecture and axis-convention documents, and current dispatcher/application source.
- CI: NOT RUN (documentation-only commit).
- Hardware validation: NOT RUN.
- Status: DESIGN DOCUMENT ADDED / IMPLEMENTATION NOT STARTED.


## 2026-12-28 — TRACTION-LIVE-MONITOR-001 — Per-wheel traction observability in Android

- Branch: `feature/independent-startup-duty-sliders-2026-12-25`.
- Source commit: `3f0b98ac0e7819066637d235726098ece22bced8`.
- Added a read-only TRACTION LIVE MONITOR to the simplified Android manual console.
- The monitor consumes existing MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1 records through the existing TX owner and displays independent left/right target, estimated speed, PI duty, cumulative encoder count and edge age. It also displays the latest traction fault snapshot.
- Restored an explicit start/stop surface for the existing opt-in diagnostic CSV recorder; the existing 10 Hz diagnostic polling and P2 scheduling remain unchanged.
- No firmware source, wire layout, IMU logic, motor-control policy or safety behavior changed.
- Important limitation: displayed encoder values are cumulative since encoder initialization. Per-movement baseline/finalization and retained movement delta are NOT implemented by this commit.
- Android CI run `52382869899`: PASS, including CZAR host tests, Android unit tests, APK assembly and artifact upload. Artifact ID `18086586950`, 1,881,235 bytes, expires 2027-01-27.
- Physical USB CDC, monitor freshness under real motor load, encoder signal integrity and motor response: NOT RUN.
- Status: ANDROID SOURCE IMPLEMENTED / ANDROID CI CONFIRMED / PHYSICAL HARDWARE UNVERIFIED.

## 2026-12-29 — TRACTION-ADAPTIVE-DUTY-001 — Independent edge-window duty control

- Branch: `feature/adaptive-wheel-duty-control-2026-12-29`; source HEAD `56dd97a1dfb3ddc2435fb917d61cee69c28ff191`.
- Audited current canonical contracts, owner decision index, motion/event architecture, repository audit, work log, test evidence, Android live monitor, STM32 traction runtime, legacy FF/PI, startup and integration tests.
- Contradiction: shared handoff gate and FF+PI Ki=0 were correct for previous contract but contradicted the newer owner-specified independent per-wheel dynamic control. Superseded shared-gate behavior in the canonical traction contract without modifying CZAR wire fields.
- Implementation: HAL-independent `robot_adaptive_wheel_duty.c/.h` uses each wheel's actual applied startup duty, qualified new-period observation, overdue-edge age, bounded 75 permille steps, candidate 20% period tolerance, minimum 3 ms correction spacing, clamp 1..1000 for active direction. The STM32 production traction service transitions each READY wheel independently. Existing raw-estimator speed/status, STOP/fault and output sequencer remain.
- Legacy split-API FF+PI retained for existing host API clients; no claim it is the live production traction regulator after this change.
- Android read-only per-wheel monitor remains. Its display label was changed from PI to Duty without modifying event/protocol bytes.
- STM32 CI run [52604980304](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52604980304): PASS for host tests and firmware build on commit `db222398b1af4e3ac5f26205a122fac5bff918d6`.
- Android CI run [52604980176](https://github.com/Wiewior289/robot_motion_stack_clear_usbreq/actions/runs/52604980176): PASS on the same commit, before later Android label/documentation commits.
- Latest exact-HEAD Android/STM32 status and artifacts require subsequent confirmation. Physical response, wheel current and motor thermal behavior: NOT TESTED.

## 2026-12-31 — Stage 1 supervised bench tuning
Owner reports improved driving and 3100 diagnostic IDs without observed 0x10000000 fault on preceding firmware. New profile: 400‰ startup, +50‰/30 ms; recovery +50‰, age >1.2T, repeat max(5 ms, 2T). Normal correction and absolute deadlines unchanged. Android linear range 50–250 mm/s, STM32 body limit 250 mm/s. CI and physical validation of this change pending. Brush/INA and UART deferred.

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

## 2026-12-22 — RENODE-001 — Explicit monitor machine binding

- Branch: `test/renode-l298n-output-target-2026-12-22`.
- Baseline: `eae723c7f6bd892ae9fbac4f28d1244998f8e188`; test implementation commit: `ac61fe11ddf8f849dc781c61b21d46fb758ec6e5`; documentation commit: `5876d1304878ffb56db8b5e408d50c7f62504daf`.
- Failure evidence: Renode run `51041296301` built the Cortex-M4 probe ELF and Renode successfully, then failed on the first mailbox write with `No such command or device: sysbus`. Boot-marker polling in suite setup had previously succeeded. The failure is at the Robot/Renode monitor command boundary, before the next mailbox sequence can run.
- Upstream API inspection: `RenodeKeywords.ExecuteCommand(string command, string machine = null)` supports explicit machine selection; Renode's `mach create` supports a stable custom machine name.
- Change: create `stm32f405-probe` and pass that name as the second argument to every machine-scoped `Execute Command` operation, including platform/ELF load, mailbox, register accesses and pause. Global `emulation RunFor` remains unbound. No firmware, register sequence, pin mapping, linker or startup changes.
- Updated `tests/renode/README.md` to document explicit machine binding.
- Validation at entry: Renode Actions run `51105023967` for implementation commit `ac61fe11` was IN PROGRESS. Android workflows were also triggered by the pushes; they do not validate Renode behavior.
- Evidence boundary: this is a test-harness correction only. No production L298N module execution, real PWM waveform or physical motor behavior is established.
- Status: IMPLEMENTED / RENODE CI PENDING / HARDWARE NOT IN SCOPE.

## 2026-12-22 — RENODE-002 — Split CI stages and reduce ARM toolchain installation

- Branch: `test/renode-l298n-output-target-2026-12-22`.
- Baseline HEAD: `f75fcf1c3467609b5b224f0fc3e0831e91db7989`.
- Investigated cancelled Renode workflow run `51105023967` (job `157810002741`). The 45-minute job timeout interrupted the ARM toolchain installation before ELF compilation or Renode execution. APT index refresh completed in approximately 11 seconds. The install transaction requested 442 MB of archives, including the 347 MB `libstdc++-arm-none-eabi-newlib` package; cancellation occurred while that package was being downloaded. This was not a Renode test failure and not an APT index-refresh hang.
- Workflow change, commit `6c07253fe7f0a8774e0a2669e154c7ca5b337809`: split into `build-l298n-probe` and `run-renode-probe`. The first job installs the compiler, builds ELF/MAP and uploads them. The second downloads the exact artifact and runs Renode without installing the ARM toolchain.
- Toolchain optimization: pin the Ubuntu 22.04 GCC package version; use `--no-install-recommends` for this freestanding `-nostdlib` C probe; cache APT package archives; add bounded APT commands, retries and timestamps. The GCC archive cache avoids repeated network downloads on cache hits. Because GitHub-hosted runners are ephemeral, the package is still installed locally in the build job on each run.
- Renode stage timeout increased to 90 minutes. Build/toolchain stage has a separate 40-minute timeout. The Renode action retains its own revision-keyed cache.
- Updated `tests/renode/README.md` with the job split, cache behavior and evidence limits.
- Scope: CI workflow and documentation only. No firmware, Android, protocol, production L298N driver or probe C/assembly logic changed.
- Validation at log entry: workflow file committed; Actions result for the new pipeline is pending. No Renode PASS is claimed.
- Status: IMPLEMENTED / CI PENDING / HARDWARE NOT IN SCOPE.

### RENODE-002 validation correction

- First split-workflow run `51131332958` (commit `6c07253fe7f0a8774e0a2669e154c7ca5b337809`) confirmed the package reduction: APT selected only `gcc-arm-none-eabi` and `binutils-arm-none-eabi`, requiring 50.7 MB instead of 442 MB. Download completed in approximately 1.3 seconds and package setup completed in approximately 2 seconds.
- The job then failed in the additional package assertion. `dpkg-query -W package` was used as an existence test, but its exit status did not establish that the package state was `installed`. The compiler install itself succeeded; ELF compilation was skipped because of that faulty assertion.
- Corrected the assertion to inspect `db:Status-Status` and adjusted ownership of the APT cache's temporary-download directory. Follow-up run `51131605252` on commit `27026fd8258b11d998ac52c5970e45eba8fa6f14` is the current validation run.

### RENODE-002 first successful build-stage execution

- Run `51131605252`, build job `157903500675`: PASS.
- APT selected only `gcc-arm-none-eabi` and `binutils-arm-none-eabi`; it required 50.7 MB of archives and completed the download in approximately 1.2 seconds. Package installation and compiler verification passed.
- The probe compiled successfully. ELF size report: text=616, data=0, bss=0, total=616 bytes (0x268); ELF/MAP artifact uploaded successfully (10,990 bytes compressed artifact).
- The APT archive cache was saved under `arm-none-eabi-apt-ubuntu-22.04-gcc-10.3.2021.07-v1`.
- Renode job `157904100481` successfully downloaded the artifact and was still executing at the time of this entry. Overall workflow status remains IN PROGRESS; no Renode PASS is claimed.

### RENODE-002 Renode lifecycle diagnosis and correction

- Run `51131605252`, Renode job `157904100481`: FAIL. The ELF artifact download passed. Renode suite failed immediately with `Could not find machine named stm32f405-probe in the emulation`.
- Inspected the exact Renode source revision used by the run, `93cc2400fb754f6d14e9360163a1ac8d73f886f1`. Its `tests/robot_tests_provider.py` injects `Renode Test Setup` when a test has no explicit setup. The helper in `tests/renode-keywords.robot` calls `Reset Emulation` from `Renode Test Setup`.
- Confirmed lifecycle defect: the previous probe loader ran in `Suite Setup`; the automatically injected per-test setup then cleared that machine before the test case. This explains the missing named machine; no inference about the Renode machine API is needed.
- Fix commit `4f14d7ecae4eec0e092ee4df6da0f2b6012e1b3f`: leave suite setup/teardown for Renode server lifecycle, and define per-test setup as `Renode Test Setup AND Load STM32F405 Output Probe`, with standard `Renode Test Teardown`. Probe creation therefore runs after the reset and survives into the test body. Only the Robot test harness changed; no firmware/probe C code or register expectations changed.
- Updated `tests/renode/README.md` to explain this lifecycle ordering.
- Validation: the fix is committed and will trigger a new Actions run through the Renode test path filter. No test PASS is claimed until that run completes.

### RENODE-002 successful end-to-end CI validation

- Renode workflow run `51132669674` (#14), tested source commit `4f14d7ecae4eec0e092ee4df6da0f2b6012e1b3f`: **overall PASS**.
- Build job `157907228335`: PASS. APT package archive cache hit; install reported `Need to get 0 B/50.7 MB of archives`. The toolchain was installed from cached archives, probe ELF/MAP compiled and uploaded.
- Renode job `157907995073`: PASS. ELF artifact downloaded with matching SHA-256 digest. Renode build cache hit for revision `93cc2400fb754f6d14e9360163a1ac8d73f886f1`. Robot test `L298N Output Register Sequence` completed OK in 3.35 seconds; suite completed in 3.52 seconds.
- The Robot case executed the four mailbox commands INIT_SAFE, FORWARD, REVERSE and STOP and checked expected mailbox result markers plus GPIOB ODR, TIM1 CCR1/CCER and TIM3 CCR2/CCER values.
- Measured optimization: previous package transaction requested 442 MB; minimal toolchain archive set is 50.7 MB. On run #14 the cached archive download requirement was 0 B. Renode source/build cache also hit. Note: APT index metadata was still refreshed (23.5 MB); the compiler archives themselves were reused from cache.
- Evidence boundary: this is an isolated bare-metal MMIO probe on Renode's generic STM32F4 model. It does not execute the production L298N driver, adapter or Motion Controller; it does not prove analog PWM waveform, exact STM32F405RGT6 pin/timer behavior or physical motor movement.
- Status: RENODE PROBE CI PASS / PRODUCTION DRIVER INTEGRATION NOT YET TESTED / HARDWARE UNVERIFIED.

### RENODE-003 production-driver probe SRAM mailbox collision fix

- Action #27 (`51154383379`) failed in the production L298N driver INIT path with `ROBOT_L298N_PWM_ERROR`.
- Artifact/disassembly inspection established the cause: the mailbox command word at `0x20000000` aliased `.data.left_timer`, whose first member is `TIM_HandleTypeDef.Instance`. A mailbox write replaced the TIM1 pointer with the command value. The invalid timer instance explains the Renode accesses at offsets `0x2C`/`0x30` and writes at `0x35..0x38`.
- Corrected `renode_output_probe.ld`: reserve `0x20000000` through `0x200000FF` as a dedicated MAILBOX region; move ordinary RAM to `0x20000100` through `0x2001FFFF`; keep `_estack` at `0x20020000`. Add linker assertions for mailbox reservation size and `.bss` bounds.
- Kept the mailbox ABI and Robot Framework addresses unchanged. Production driver sources and the HAL shim are unchanged by this fix.
- Validation is pending the Actions run for this commit. No PASS is claimed until both build and Renode jobs complete and the test log confirms the production-driver register sequence.


# AS-BUILT code audit — communication and control ingress

- Audit branch: `audit/traction-as-built-2026-12-19`
- Baseline commit: `bbf980776d3a224b4f806bdad2da105dabfa3e73`
- Audit date: 2026-12-19
- Scope of this entry: Android USB/IMU ingress, CZAR V1 framing and ACK/retry, application routing and STM32 control dispatcher.
- Method: static inspection of source files on the audit branch. This entry does not claim that firmware was flashed or that hardware tests were executed.

## Status vocabulary

- `CONFIRMED`: implementation and relevant test/runtime evidence both inspected.
- `IMPLEMENTED`: implementation found in source; operation not yet independently validated.
- `DOCUMENTED_ONLY`: described by documentation, implementation not found in inspected scope.
- `CONTRADICTION`: inspected sources disagree.
- `UNDEFINED`: no unambiguous definition found.
- `UNVERIFIED`: evidence or call path not yet inspected.

## 1. Android USB Host transport

### Observed implementation

Status: `IMPLEMENTED`

Source:
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/UsbCdcAcmTransport.java`
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/ImuUsbService.java`

Observed:
- CDC ACM function is discovered from descriptors, opened with Android USB Host API, and control/data interfaces are claimed separately.
- The transport asserts DTR and RTS using CDC SET_CONTROL_LINE_STATE.
- RX uses one persistent bulk-IN `UsbRequest` with a 4096-byte direct buffer.
- A single completion thread owns `UsbDeviceConnection.requestWait()` and dispatches IN and OUT completions.
- A dedicated TX-owner thread is the only code path that creates and queues bulk-OUT `UsbRequest` instances.
- TX requests are copied into owned buffers. The OUT queue capacity is 64; at most one OUT request is active.
- RX completions are copied into a bounded queue with capacity 1024 chunks. The RX worker drains chunks and forwards timestamps to the application listener.
- Queue residence and request/completion timestamps are recorded separately.
- RX queue overflow, IN requeue failure, or fatal `requestWait()` failure causes transport failure/closure.
- Service owns device permission flow, attach/detach handling, transport lifetime, RX worker and partial wake lock.

### Gaps / not yet proven

- `IMPLEMENTED`: single-owner UsbRequest architecture is present in source. No Android hardware run has been inspected in this audit, so timing and race behavior remain unconfirmed.
- `UNVERIFIED`: close/cancel behavior across Android USB Host implementations; source attempts cancellation, closes the connection and joins workers for up to 500 ms, but this is not a hardware proof.
- `UNVERIFIED`: queue saturation behavior under sustained RX/TX contention and the relationship between 1024 RX chunks and real device/host scheduling.
- `UNVERIFIED`: whether every transport discontinuity is surfaced to the application parser as an explicit CZAR discontinuity/reset. The transport closes on RX queue overflow, but the complete reconnect/parser reset path still needs inspection.
- No evidence in this entry establishes a bounded worst-case USB latency. Instrumentation exists; a measurement is not a guarantee.

## 2. Android IMU acquisition and batching

### Observed implementation

Status: `IMPLEMENTED`

Sources:
- `modules/android_imu_probe/src/main/java/io/github/wiewior289/robotmotion/imu/AndroidImuReader.java`
- `modules/android_imu_probe/src/main/java/io/github/wiewior289/robotmotion/imu/ImuRingBuffer.java`
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/MainActivity.java`

Observed:
- `AndroidImuReader` registers requested Android sensors on a dedicated HandlerThread.
- Raw sensor values, Android event timestamp and callback timestamp are captured separately.
- Per-sensor ring buffers are bounded and count overwritten samples.
- Moving average is restricted to physical three-axis vector sensors; rotation-vector samples remain raw.
- The integrated USB Probe contains a collector/TX pipeline with a bounded sample queue and N/N+1 batch preparation (as described in code comments and app README).
- MainActivity contains an IMU batch producer and submits IMU_BATCH through the application TX scheduler and CZAR transaction path.
- README identifies 100 Hz requested periods for uncalibrated accelerometer and gyroscope. This is a requested rate, not proof of actual sensor delivery rate.

### Gaps / not yet proven

- `UNVERIFIED`: complete batch builder invariants, sample ordering, per-sensor timestamp alignment and behavior on partial/late batches require detailed inspection of the full MainActivity path and payload codec.
- `UNVERIFIED`: actual sensor frequencies, jitter, callback delay, sample loss and thermal/battery behavior on target hardware.
- The standalone `android_imu_probe` module contract explicitly leaves hardware validation pending.
- No attitude fusion, dead reckoning or physical motion estimate should be inferred from this acquisition layer alone.

## 3. CZAR V1 framing, parser and response ACK

### Observed implementation

Status: `IMPLEMENTED`

Sources:
- Android: `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/CzarProtocol.java`
- STM32: `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/czar_protocol.c`
- Runtime: `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_firmware_app.c`

Observed:
- CZAR uses MAGIC `CZAR`, V1 request/response envelopes, little-endian fields and CRC-32/ISO-HDLC.
- Android response decoder is incremental and does not rely on USB transfer boundaries. It retains a possible partial MAGIC suffix, checks declared length and CRC, and scans forward after malformed candidates.
- STM32 parser incrementally consumes incoming bytes, retains partial MAGIC prefixes, validates length and CRC, and consumes a complete valid declared frame as one frame even if MAGIC occurs inside its payload.
- STM32 runtime implements a stop-and-wait response slot: cached response, matching ACK correlation by session and sequence, 100 ms ACK timeout and up to three retransmissions.
- A duplicate request can trigger replay of the cached response. A distinct request can be held in a one-entry pending slot while the current response awaits ACK.
- Android has response ACK generation and duplicate-response re-ACK handling on the TX worker.

### Gaps / not yet proven

- `IMPLEMENTED`: framing and retry state machines are present. Cross-language test execution and fault-injection results have not yet been inspected, so mark as not `CONFIRMED`.
- `UNVERIFIED`: parser behavior under every malformed-header, bad-CRC, oversized-length and reconnect boundary case.
- `UNVERIFIED`: exact interaction between Android transaction timeout, queued ACK retry and transport close/reconnect.
- CZAR ACK confirms receipt/validation of a transport response. It does **not** confirm that a motion command was accepted or physically executed.

## 4. Application payload and routing

### Observed implementation

Status: `IMPLEMENTED`

Sources:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_application_router.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_link_v1.c`
- `modules/robot_motion_payload/src/main/java/io/github/wiewior289/robotmotion/protocol/RobotControlLinkV1.java`
- `protocol/ROBOT_CONTROL_LINK_V1.md`

Observed:
- Application router validates the common application header, schema version, reserved/common flag bytes and body length before classifying message type.
- Router classifies IMU_BATCH, CONFIG_COMMAND, HEARTBEAT, MOTION_COMMAND, PERIPHERAL_COMMAND, DRIVE_PRESET, telemetry/timing requests and bench-control requests. Response-only message types are classified separately.
- Java and C Control Link codec implementations exist for heartbeat, motion command/status, drive preset and peripheral command/status.
- The protocol distinguishes CZAR transport ACK from application-level MOTION_STATUS command result.
- Priority policy in the protocol document assigns STOP P0, motion/heartbeat P1 and telemetry/IMU P2.

### Gaps / not yet proven

- `UNVERIFIED`: complete one-to-one Java/C codec equivalence against all golden vectors and boundary cases.
- `UNVERIFIED`: runtime handling of every router class. Classification support does not by itself prove that the corresponding message is executed.
- `UNVERIFIED`: telemetry runtime path. The Control Link document explicitly describes PLATFORM_TELEMETRY_REQUEST/RESPONSE codecs and runtime as remaining work in its current-state section.
- `UNVERIFIED`: PERIPHERAL_COMMAND runtime integration and actuator safety behavior.
- The router classifies VISION_EVENT as reserved; this is not an implemented vision-to-motion control path.

## 5. STM32 control dispatcher

### Observed implementation

Status: `IMPLEMENTED`

Source:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_dispatcher.c`

Observed:
- Dispatcher has session-scoped state and resets heartbeat/command tracking on session change.
- HEARTBEAT counter progression is checked with wrap-aware unsigned sequence comparison. Duplicate/stale heartbeat does not refresh the watchdog timestamp.
- Link watchdog expiry is exposed as a predicate; no-heartbeat state is treated as expired.
- Command lease expiry is exposed as a predicate.
- STOP is accepted and placed in a dedicated P0 slot even while motion controller is not ready. It clears pending SET_MOTION and deactivates the lease.
- SET_MOTION / drive presets are accepted only while `motion_controller_ready` is true and no STOP is pending.
- Command IDs are checked for progression; duplicate identical command IDs replay the previous result, while conflicting/stale reuse is rejected.
- `TakeNextCommand()` gives STOP priority over SET_MOTION.

### Gaps / not yet proven

- `UNVERIFIED`: complete call-site integration of watchdog expiry and lease expiry into the controller stop path, including exact service cadence and fault propagation.
- `UNVERIFIED`: whether dispatcher queue semantics and command replacement match the complete Android scheduler behavior under concurrent producers.
- `UNVERIFIED`: physical stop latency. A queued/accepted STOP is not evidence that the motors have stopped.
- `UNVERIFIED`: local hardware interlock feedback and independent physical E-STOP state. Software readiness flags must not be treated as proof of physical safety circuit state.

## 6. STM32 USB CDC ingress

### Observed implementation

Status: `IMPLEMENTED`

Source:
- `integrations/STM32_firmware/STM32F405_USB_CDC/USB_DEVICE/App/usbd_cdc_if.c`

Observed:
- CDC receive callback copies bytes into a 4096-byte power-of-two ring buffer.
- Ring uses head/tail indices and reserves one slot to distinguish full from empty.
- On first overflow, an overflow latch is set and further bytes are discarded/count as lost until the overflow is taken/reset.
- `CDC_TakeRxOverflow()` atomically flushes the ambiguous stream and clears the latch.
- `CDC_Read()` snapshots the producer head and drains only the available bytes.
- TX checks USB configured state and CDC TxState before submitting a packet.

### Gaps / not yet proven

- `UNVERIFIED`: exact application call site and reaction to `CDC_TakeRxOverflow()` must be traced; presence of the API alone does not establish that parser state is reset on loss.
- `UNVERIFIED`: concurrency assumptions for ring head/tail access under USB interrupt producer and main-loop consumer, including target compiler/MCU behavior.
- `UNVERIFIED`: handling of CDC transmit completion, BUSY retries and response slot state under disconnect/reset.

## 7. Known documentation boundary

- `docs/ANDROID_INTEGRATIONS/README.md` is explicitly historical and points to the integrated USB CDC application README for current behavior.
- `modules/android_imu_probe/MODULE_CONTRACT.md` describes the standalone sensor module and marks hardware validation pending; it does not define the integrated USB wire format or motor control.
- `protocol/CZAR_V1.md` describes the frozen envelope and transport ACK/retry behavior.
- `protocol/ROBOT_CONTROL_LINK_V1.md` describes broader intended responsibilities and priority rules. Its documented feature inventory must be checked against runtime call paths, not treated as proof of implementation.
- Existing notes about physical E-STOP, relay and traction adapter remain separate from this communication-layer entry. Software command acceptance is not physical safety validation.

## 8. Next inspection steps

1. Trace every call site of `CDC_TakeRxOverflow()` and parser discontinuity handling.
2. Trace `RobotFirmwareApp_Service()` end-to-end: parser → router → IMU/config/control dispatch → response → motion controller.
3. Inspect the complete Android TX scheduler and IMU batch producer, including all queue capacities, coalescing/drop policies and timeout paths.
4. Compare Java and C codecs with golden vectors and corresponding tests; inspect CI workflows and actual run status.
5. Trace watchdog and command lease predicates to the actual stop action and adapter output path.
6. Only after these steps, update the status matrix and add further AS-BUILT findings.

YOLO11 directories are out of scope for this audit pass and must remain unchanged.


## 9. Follow-up trace: STM32 RX discontinuity and application service

Status: `CONFIRMED` (source call path inspected)

Sources:
- `USB_DEVICE/App/usbd_cdc_if.c`
- `Core/Src/robot_firmware_app.c`

Observed:
- `RX_Buffer_Write()` latches the first overflow and discards all subsequent bytes until the main loop handles the event.
- `RobotFirmwareApp_Service()` calls `CDC_TakeRxOverflow()` before `CDC_Read()`.
- When overflow is reported, the CDC ring is flushed and `CzarParser_NotifyDiscontinuity()` is called before new bytes are fed to the parser.
- Therefore the previously open CZAR candidate is explicitly invalidated after RX byte loss. This closes the earlier question about whether the overflow API is actually consumed.
- RX parsing and TX pumping run in the application service loop, outside the motion tick block. The motion tick is separately scheduled and performs encoder feedback update, controller step, traction service and scheduler completion.

Remaining uncertainty:
- This confirms the software discontinuity path, not USB behavior on every host/controller combination.
- Need inspect parser tests for exact resynchronization behavior after notification and verify the overflow counters are exposed in diagnostics.

## 10. Follow-up trace: dispatcher to local motion stop

Status: `IMPLEMENTED` (end-to-end source path found; physical behavior unverified)

Observed:
- `RobotControlDispatcher_Process()` decodes HEARTBEAT, MOTION_COMMAND and DRIVE_PRESET. It tracks heartbeat counter progression per CZAR session.
- A new heartbeat updates `last_heartbeat_us`; duplicate/stale counters produce a status response but do not refresh watchdog time.
- STOP is accepted into a dedicated slot even if the motion controller is not ready. It clears the pending SET_MOTION slot and command lease.
- SET_MOTION / drive presets are accepted only while `motion_controller_ready` is true.
- `RobotMotionController_Step()` consumes a pending STOP before platform feedback/readiness checks and starts the local stop sequence.
- While armed, controller Step checks link watchdog and command lease expiry. Link watchdog expiry begins a stop to SAFE_STANDBY; lease expiry begins a stop to STOPPED.
- Stop completion is based on platform feedback `stopped`. If feedback is missing while stopping or stop timeout expires, controller enters FAULT.
- `begin_stop()` calls the platform `request_stop` operation; the controller does not treat command acceptance or CZAR ACK as physical stop proof.
- `RobotFirmwareApp_Service()` calls the motion controller at the configured fixed-phase scheduler cadence. Scheduler overrun disarms and runs the local stop path; scheduler fault remains latched.
- The firmware app explicitly comments that PC1 relay control is a request, not contact feedback; the independent physical NC E-STOP remains separate.

Important distinction:
- A STOP application response with COMMAND_RESULT=ACCEPTED means the dispatcher accepted/queued the request. It does not mean the stop sequence completed.
- The controller's later state/feedback is the separate software confirmation path. Neither is a substitute for validating the physical NC E-STOP circuit and power stage on hardware.

## 11. New implementation concerns to investigate

1. `RobotControlDispatcher_Process()` has a single `last_command_id` / `last_command` replay record. Inspect behavior when a STOP is followed by a newer SET_MOTION before the STOP slot is consumed, and how the controller state prevents unsafe replacement.
2. Dispatcher session reset clears command slots and lease but preserves `motion_controller_ready`. Verify whether session change while armed is intentionally safe and whether the controller independently detects the session transition and stops. The inspected dispatcher code alone does not establish that.
3. Inspect the complete `RobotMotionBench_ProcessWithTrace()` dispatch order and error path to establish whether malformed/unsupported application messages can affect motion state or CZAR transaction completion.
4. Verify controller/adapter stop semantics: `request_stop`, target invalidation, zero PWM application, wheel quiet qualification, and timeout/fault transitions.
5. Inspect unit/integration tests and CI status before assigning `CONFIRMED` to any of these paths.



## 12. Test inventory and CI wiring inspected

Sources:
- `.github/workflows/stm32-firmware-build.yml`
- `.github/workflows/robot-motion-controller.yml`
- `.github/workflows/android.yml`
- `docs/STM32_INTEGRATIONS/test_robot_firmware_motion_path.c`
- `docs/STM32_INTEGRATIONS/test_robot_control_dispatcher.c`
- `docs/STM32_INTEGRATIONS/test_robot_motion_controller.c`
- `tests/README.md`

Observed:
- Host tests exist for CZAR parser, application router, Control Link C codec, dispatcher, controller, full CZAR-to-motion-controller path, scheduler, adapter and traction primitives.
- Android CI workflow builds Android testDebugUnitTest and APKs, and separately compiles/runs the STM32 CZAR host test.
- STM32 firmware workflow compiles and runs multiple portable host tests, including router, Control Link codec, motion bench, controller, scheduler and full firmware motion path.
- Controller tests cover STOP while disarmed, STOP preemption of active motion, disarm during STOPPING and stop-feedback timeout to FAULT.
- Dispatcher tests cover STOP preemption of pending SET_MOTION and rejection of SET_MOTION while STOP remains pending.
- The full motion-path test covers fail-closed behavior with a zeroed controller configuration and CRC-error transport handling.
- `tests/README.md` explicitly lists hardware tests still required: sensor cadence/jitter, callback delay, queue drops, physical Android↔STM32 reconnect/stream integrity and realistic-load STM32 processing/failsafe behavior.
- The same README explicitly states that adapter host tests do not test physical TIM5 capture/interrupt behavior, GPIO timing, motor behavior or hardware commissioning.

CI branch wiring concern:
- `.github/workflows/stm32-firmware-build.yml` push trigger lists `main`, several feature/work branches, including `work/traction-bringup-contract-2026-12-18`, but does **not** list `audit/traction-as-built-2026-12-19`.
- Its pull_request trigger has path filters but no branch allowlist. Therefore an ordinary push to the audit branch does not trigger this STM32 workflow; a PR event may trigger it when changed paths match.
- `.github/workflows/robot-motion-controller.yml` only targets `feature/modular-motion-controller-v1`, so it is not the audit branch's push validation path.
- `.github/workflows/android.yml` has unfiltered push and pull_request triggers, so it does include pushes to the audit branch.

Status:
- Test source presence: `IMPLEMENTED`.
- Test intent/coverage for the listed scenarios: `IMPLEMENTED` based on inspected test source.
- Actual CI pass/fail for the audit branch: `UNVERIFIED`; no workflow run result has been fetched in this pass.
- Hardware validation: `DOCUMENTED_ONLY` as pending in `tests/README.md`.

## 13. Correction / caution: adapter readiness must be rechecked at the exact runtime callback

The broad adapter host-test documentation says the bridge deliberately keeps `platform_ready`, `interlocks_ok` and `stopped` false because commissioning and physical stop proof are absent. Earlier inspection notes described adapter-derived readiness using driver attachment/start state and software fault flags. These statements may refer to different adapter revisions, callback layers or test-vs-production behavior. Do not collapse them into one conclusion.

Required next action:
- Inspect the exact `RobotStm32VacuumPlatformAdapter_ReadMotionFeedback()` implementation and its `RobotMotionPlatformOps` binding in the current branch.
- Compare that exact implementation with the adapter host-test assertions and docs.
- Record a `CONTRADICTION` only if both statements concern the same current implementation and runtime path. Until then this point is `UNVERIFIED`.



## 14. Hardware encoder model and traction feedback semantics

Status: `IMPLEMENTED` for the software model; physical pulse polarity, resolution and timing remain `UNVERIFIED`.

Hardware constraint supplied for this audit:
- Each driven wheel has one IR pulse channel. The signal provides pulse events/period, not quadrature direction.
- Direction is inferred from the direction state applied to the corresponding L298N inputs. This is commanded/applied direction, not an independent measurement of actual wheel direction.
- At startup from zero, no pulse is expected until the wheel begins moving and the first encoder edge arrives. A speed estimate requires a pulse period; the first edge alone does not establish a period.
- A wheel whose calculated target speed is zero may legitimately remain without pulses during a differential-drive maneuver. This must not be treated as loss of feedback for the other active wheel.

Observed source behavior:
- `robot_stm32_vacuum_platform_adapter.c` passes pulse count, pulse period, last-edge timestamp and edge-seen state to the wheel speed estimator. It obtains the signed direction from `RobotWheelDirectionTracker_GetStableDirection()`; the direction tracker is updated through `SetAppliedDirection()` after the L298N direction operation has been prepared/confirmed.
- The software therefore constructs signed wheel speed from unsigned pulse timing plus the applied L298N direction epoch. The encoder itself does not measure direction.
- The adapter publishes a per-wheel valid mask. Its aggregate `feedback_valid` requires both wheel estimates to be valid. This aggregate is used for complete-pair/odometry semantics, while the production traction service has a separate `active_mask` and per-active-wheel validity gate.
- In `robot_stm32_vacuum_traction_service.c`, a wheel with target speed exactly zero is put in `WHEEL_CONTROL_INACTIVE`, its startup acquisition is cleared and its PI state is reset. It is omitted from `active_mask`; the active wheel can proceed without requiring an encoder estimate from the inactive wheel.
- A nonzero target, including a newly commanded start or reversal, puts that wheel into `WHEEL_CONTROL_STARTUP`. Startup acquisition is per wheel. The inspected adapter test demonstrates the sequence: first edge leaves acquisition waiting for a period; a subsequent edge with a nonzero period makes that wheel READY. Shared PI handoff waits until all active wheels are ready.
- After handoff, loss of valid feedback on any active wheel latches a common traction fault and coasts both outputs. The host test explicitly exercises this case.
- A transition from a zero target to a nonzero target starts a fresh direction/startup epoch. A direction reversal also resets the affected wheel's PI state and requires the output sequencer/L298N direction preparation path.
- The L298N driver writes IN1/IN2 or IN3/IN4 GPIO direction states and applies PWM separately. Direction is prepared with zero duty; a direction change is not applied while the channel command is nonzero. Coast drives both corresponding IN pins low and sets PWM duty to zero.

Important distinctions and gaps:
- `CONFIRMED` in host-test scope: zero-target wheel exclusion and independent startup acquisition are covered by adapter tests. This is software test evidence, not a physical maneuver test.
- `IMPLEMENTED`: startup is not treated as an immediate zero-speed measurement. It waits for edge/period acquisition. The exact startup timeout/failure thresholds and their calibration against the real wheel/encoder pulse rate still require parameter-level review and hardware measurement.
- `CONTRADICTION / API SEMANTICS RISK`: the split feedback path `UpdateEncoderFeedback()` marks aggregate feedback invalid unless both wheel estimates are valid and invalidates its control output when that aggregate is incomplete. The production `RobotStm32VacuumPlatformAdapter_Service()` instead uses the active-wheel mask and permits an exactly-zero-target wheel to be inactive. These are different contracts; callers must not assume the split API has the same zero-wheel tolerance as the production service.
- `UNDEFINED`: the current target-zero rule is explicit, but no inspected evidence establishes a broader rule that a wheel with a nonzero target may temporarily produce no pulses during a maneuver. Such a case is currently treated as startup acquisition before handoff and as feedback loss/fault after handoff.
- `UNVERIFIED`: whether the applied L298N direction always corresponds to actual wheel direction under stall, slip, wiring fault or mechanical obstruction. A single-channel encoder cannot independently detect wrong-way motion.
- `UNVERIFIED`: physical encoder pulse integrity, pulses-per-revolution, minimum measurable speed, maximum edge age, startup timeout and stop-quiet thresholds on the assembled robot.

Audit implication:
- Keep three separate concepts in later contracts and tests: (1) pulse-derived speed magnitude/period validity, (2) direction inferred from the applied L298N state, and (3) whether that wheel is currently required to provide feedback by the active target/maneuver.
- Do not interpret a missing pulse as a universal fault. Classify it against the per-wheel target and startup/closed-loop phase. Conversely, do not silently forgive missing pulses on an active nonzero-target wheel after closed-loop handoff.
- Do not use this encoder arrangement as proof of actual direction or as a safety-rated stop sensor.


## 15. Startup acquisition, stale feedback, stop qualification and reversal gates

Scope note: this section records current code and host-test behavior only. The numeric values are explicitly not production-qualified in the firmware source. Final thresholds and maneuver-specific policy are deferred until bench/hardware tests produce evidence. No threshold is being recommended or tuned in this audit pass.

### Current configured values (as-built, not validated)

The runtime configuration in `robot_firmware_app.c` currently sets:
- Startup duty: 200 permille for each wheel.
- First-edge timeout: 50,000 us for each wheel.
- Pulse-period timeout after the first edge: 50,000 us for each wheel.
- Maximum encoder edge age: 100,000 us for each wheel.
- Stop qualifier: 720 selected-edge counts/revolution, 191,640 um circumference, max qualified speed 10 mm/s, minimum coast quiet interval 50,000 us.
- Reversal deadtime is supplied separately to `AttachDrive()`; its runtime callsite/value must be traced and recorded separately before this item is complete.
- The source comment explicitly calls startup/PI/quiet values existing host-test bench values carried into the first supervised bring-up profile, not production-qualified motor constants.

These are current constants, not measured safe/functional limits. The wheel geometry is documented in source, but actual encoder pulse calibration and mechanical stop behavior still require measurement.

### Startup acquisition behavior

- `RobotWheelStartupAcquisition_Begin()` records a per-wheel pulse-count baseline and enters WAIT_FIRST_EDGE.
- No new pulse before the first-edge timeout produces FIRST_EDGE_TIMEOUT and FAULT.
- The first count increment enters WAIT_PERIOD. The first edge alone is not treated as a valid speed measurement.
- A valid estimator feedback sample moves acquisition to READY. If no valid period arrives before pulse-period timeout, acquisition faults.
- In the production traction service, each nonzero-target wheel independently enters STARTUP. Startup duty is applied while waiting. The service does not hand any active wheel to closed-loop until all active wheels are READY and valid; the shared handoff is deliberate.
- If one wheel becomes READY while its active peer is still acquiring, its startup duty is held. If that already-ready wheel's feedback becomes invalid before the peer is ready, the service latches a traction fault.
- The adapter test `test_single_cycle_startup_shared_handoff_and_common_fault` covers sequential readiness and common fault on post-handoff feedback loss.

### Stale feedback and missing-pulse behavior

- The estimator returns NO_EDGE if no edge has ever been seen, NO_PERIOD after the first edge without a period, STALE when edge age exceeds the configured max edge age, and DIRECTION_UNKNOWN when a valid pulse period exists but the direction tracker cannot provide a stable applied direction.
- The estimator does not convert no-edge into a measured zero speed.
- In production service, a wheel with target exactly zero is INACTIVE and omitted from active feedback gating. This supports a wheel intentionally held stationary during a differential maneuver.
- A wheel with nonzero target is active. During STARTUP it may temporarily lack valid feedback while waiting for the configured acquisition stages. Once in CLOSED_LOOP, invalid feedback immediately latches traction fault; there is no open-loop retry path.
- Thus current behavior is not a single universal missing-pulse timeout: startup has first-edge and period timeouts; closed-loop uses estimator edge-age validity and immediately faults when the active wheel's estimate is invalid. The active-vs-inactive distinction is based on the computed wheel target, not on a semantic classification of a named maneuver such as turn or U-turn.
- A maneuver in which one wheel's computed target is exactly zero is represented by the inactive-wheel rule. If a wheel is physically expected to pause but still has a nonzero computed target, current code does not grant a special no-pulse allowance after handoff.

### Stop qualification behavior

- Stop qualification begins only after a successful coast operation and requires that the wheel has previously produced at least one encoder edge. If no edge has ever been observed, the qualifier reports UNKNOWN and cannot qualify quiet.
- Any new pulse during the coast window updates the last pulse count/timestamp and restarts the no-pulse age condition.
- QUIET requires both elapsed coast time and age since last pulse to reach the computed required interval. The computed interval is the larger of the geometry-derived time corresponding to the configured max qualified speed and the configured minimum coast quiet interval.
- With the current constants, the geometry-derived interval is approximately 26.62 ms, so the 50 ms minimum dominates. This is arithmetic from current constants, not a physical validation.
- The adapter's stopped feedback uses this qualifier for wheels that have ever been energized. A never-energized wheel is treated as stopped. A previously energized wheel without a prior encoder edge cannot be qualified as stopped by this mechanism.
- Stop qualification is a low-speed/no-pulse inference, not proof of zero physical velocity. The threshold and required duration need hardware correlation with coast-down measurements.

### Reversal sequencing

- First-ever energization bypasses the reversal deadtime/quiet gate.
- A direction change first requests coast, records a coast timestamp, then waits for both configured reversal deadtime and stop-quiet qualification before applying the opposite direction.
- The stop qualifier is therefore part of the reversal gate, not just controller STOP feedback.
- The sequencer tests cover coast confirmation, deadtime boundary and quiet qualification. The adapter tests cover output/coast failures and startup/reversal paths, but host fakes do not establish actual motor coast-down timing or wheel direction on hardware.

### Audit conclusions and deferred validation

- `IMPLEMENTED`: separate first-edge and pulse-period startup timeouts; per-wheel startup; zero-target inactive handling; post-handoff active-wheel feedback fault; stop quiet qualification; reversal deadtime plus quiet gate.
- `CONFIRMED` in host-test scope: the listed state transitions and boundary conditions exercised by the named unit tests. This is not hardware confirmation.
- `UNVERIFIED`: whether 50 ms first-edge timeout is achievable at the selected startup duty for the real motor, load, battery voltage and surface.
- `UNVERIFIED`: whether 50 ms pulse-period timeout and 100 ms max edge age are compatible with the minimum intended wheel speed and selected-edge encoder resolution.
- `UNVERIFIED`: whether the 50 ms quiet floor and 10 mm/s qualification threshold correlate with an acceptably stopped wheel after coast-down.
- `UNVERIFIED`: actual direction correctness under slip, stall, wheel lift or wiring fault. The single-channel encoder cannot independently validate direction.
- `UNDEFINED`: whether future maneuver policy should allow a bounded no-pulse interval for a wheel with a nonzero target during a particular turn/reversal profile. Current implementation only has the exact-zero target inactive rule; do not infer a broader allowance.
- `UNDEFINED`: behavior/acceptance policy for a previously energized wheel that has never generated an encoder edge when stop proof is requested. Current qualifier returns UNKNOWN; the higher-level safety consequence must be checked in controller stop path and hardware test plan.
- Threshold tuning is intentionally deferred. First collect real pulse-period distributions, startup edge latency, coast-down pulse tails, and wheel-specific behavior for straight drive, pivot/turn and return-to-zero maneuvers. Only then revise constants and contracts with measured evidence.



## 16. Reversal deadtime, stop completion and traction fault propagation

Scope: exact runtime value/callsite, local stop path, traction-service failure behavior and corresponding host-test coverage. This is static source/test inspection only; no physical motor or encoder test is claimed.

### 16.1 Reversal deadtime: exact runtime binding

Status: `IMPLEMENTED`; physical suitability `UNVERIFIED`.

Sources:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_firmware_app.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_platform_adapter.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_traction_service.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_output_sequencer.c`

Observed:
- Runtime calls `RobotStm32VacuumPlatformAdapter_AttachDrive(..., 50000U)`. The as-built reversal deadtime is therefore **50,000 us (50 ms)**.
- `AttachDrive()` rejects zero and values above `INT32_MAX`, then stores the supplied value in `adapter->reversal_deadtime_us`.
- Both output paths pass this stored value into `RobotWheelOutputSequencer_Step()`.
- First-ever energization does not wait for reversal deadtime.
- On a sign reversal, the sequencer requests COAST first. The adapter executes `RobotL298nDrive_Coast()`, confirms coast and records the coast timestamp. Opposite direction is not applied until both the elapsed deadtime and the wheel quiet qualifier are true.
- If the requested sign changes while waiting, the sequencer uses the latest requested sign; the host test covers this behavior.
- The 50 ms value is a configured bench/bring-up value, not a measured motor/chassis requirement.

### 16.2 STOP request and completion

Status: `IMPLEMENTED`; encoder-derived physical stop inference `UNVERIFIED`.

Observed:
- Controller `begin_stop()` calls the platform `request_stop` callback synchronously. Callback failure enters controller FAULT.
- Adapter `RequestStop()` clears body and wheel targets, marks the control output invalid, resets per-wheel control/startup state, and calls `RobotL298nDrive_Stop()` when the drive is started. The L298N stop path is expected by the adapter to coast both outputs; a driver failure latches output fault and returns platform error.
- The request callback does not itself declare the wheels stopped. Controller enters STOPPING and waits for a later `read_feedback()` result with `stopped != 0`.
- Adapter stop feedback uses the wheel quiet qualifier for each wheel whose output was ever applied. A wheel never energized is treated as stopped. A previously energized wheel without encoder edge history cannot be qualified by this mechanism.
- If a valid feedback read reports not-stopped until `stop_timeout_us`, controller enters FAULT. If feedback reads fail while STOPPING, controller also enters FAULT once the configured timeout has elapsed; before that, the current Step returns without treating the missing snapshot as stop confirmation.
- Runtime controller stop timeout is **1,000,000 us (1 s)**. The controller source also requires nonzero stop timeout for ARM.
- The adapter header comment says readiness/interlocks/stopped remain false until physical contracts are implemented and commissioned. This is inconsistent with the current callback and its host test: after AttachDrive+StartDrive, the callback reports `platform_ready=1` and `interlocks_ok=1`; `stopped` is then derived from the software encoder quiet qualifier / never-energized rule. This is a genuine `CONTRADICTION` between the header's broad statement and the current implementation/test. It does not establish that a physical NC E-STOP input is absent or ineffective; this callback simply does not report such a contact.
- `interlocks_ok` in this callback is computed from drive attached/started and software output/traction fault latches. It is not physical safety-interlock feedback.

### 16.3 Traction service failure and retry/latch behavior

Status: `IMPLEMENTED`; hardware reaction and stopping time `UNVERIFIED`.

Observed:
- `latch_traction_fault()` permanently sets `traction_fault_latched`, invalidates control output, zeroes both wheel duty commands, marks both wheel modes FAULT, cancels startup acquisition for both wheels and resets both PI states.
- If the drive is started, it immediately calls `RobotL298nDrive_Stop()`. On success it confirms coast for both output sequencers and sets both applied-direction trackers to coast. If the driver stop fails, `output_fault` is also latched.
- The service has no automatic retry/recovery path after the traction fault latch. Future service calls reject immediately while the latch is set. Recovery/reset behavior is not established by this inspected service path.
- Fault triggers include feedback snapshot failure, invalid service/PI timing interval, active closed-loop feedback loss, loss of a READY wheel while its peer is still acquiring, startup first-edge or pulse-period timeout, invalid startup arguments, shared handoff failure, PI update failure and output sequencing/driver failures.
- A zero-target wheel is excluded from active feedback gating. A nonzero-target wheel in STARTUP can wait for acquisition, subject to the configured startup timeouts. Once CLOSED_LOOP, invalid active-wheel feedback latches the common two-wheel fault; source comment explicitly says there is no open-loop retry.
- Firmware calls the traction service only when target_valid is set, and currently ignores its return value. The fault is nevertheless latched inside the adapter. On the next controller tick, adapter feedback read returns an error when the traction/output latch is set; if the controller is armed, `RobotMotionController_Step()` enters controller FAULT. This is a source-derived propagation path, not a measured response-time guarantee.
- Controller FAULT invokes a best-effort platform stop and the firmware loop disables the PC1 relay permit when it observes controller FAULT. Relay command state remains distinct from physical contact feedback.

### 16.4 Existing host-test evidence

Status: `CONFIRMED` for the specific host-test assertions; hardware behavior remains `UNVERIFIED`.

Inspected tests:
- `test_robot_wheel_output_sequencer.c`: first start bypasses reversal wait; reversal requires coast confirmation, deadtime and quiet qualification; latest requested sign wins during wait; coast/same-direction behavior; uint32 wrap and invalid inputs.
- `test_robot_stm32_vacuum_platform_adapter.c`: nonblocking L298N reversal; no-edge history does not authorize reversal; L298N output/coast/PWM failures latch faults; motion-platform bridge readiness/stop feedback; single-cycle startup/shared handoff/common fault.
- `test_robot_motion_controller.c`: STOP callback is invoked before feedback is consulted; stop-feedback loss times out to FAULT; fault latch blocks re-arm; uncommissioned profile blocks ARM; platform failure latches controller fault.

Coverage boundaries:
- Host tests use fake timer/snapshot/driver behavior. They do not measure physical coast-down, encoder pulse tails, motor direction, wheel inertia, braking distance, L298N thermal/current behavior or actual relay/contact timing.
- The adapter bridge test specifically verifies that RequestStop coasts outputs while `stopped` remains false, and that platform_ready/interlocks_ok are true after drive start. This is the test evidence supporting the header contradiction above.
- Existing sequencer tests prove the software gate ordering at selected synthetic timestamps. They do not validate that 50 ms is sufficient for the real chassis.
- No automatic recovery after a latched traction fault was found in the inspected service path. Whether recovery is intended to require reboot, explicit reinitialization or a future dedicated reset procedure remains `UNDEFINED`.

### 16.5 Audit conclusions / open items

- `IMPLEMENTED`: runtime reversal deadtime is 50 ms, passed from firmware app into adapter and consumed by both wheel output sequencers.
- `IMPLEMENTED`: STOP immediately invalidates targets and requests L298N coast, then controller waits for adapter stopped feedback or enters FAULT on timeout.
- `IMPLEMENTED`: traction service faults are latched, both wheel outputs are commanded to stop, and no open-loop retry is attempted after closed-loop feedback loss.
- `CONTRADICTION`: adapter header's claim that readiness/interlocks/stopped remain false until physical commissioning conflicts with current callback/test behavior. Correct documentation semantics must distinguish software drive readiness, software fault interlocks and encoder-derived quiet inference from physical safety-chain feedback.
- `UNVERIFIED`: actual stop latency and coast-down pulse tail under battery/load/surface conditions.
- `UNVERIFIED`: whether the 50 ms reversal deadtime and current quiet qualifier are suitable for the real drivetrain.
- `UNDEFINED`: explicit operator/service recovery procedure after traction/output fault latch.
- No threshold changes are proposed. Calibration remains deferred until instrumented hardware tests.


## 17. Session rollover, STOP persistence and Android control scheduling

Scope: STM32 dispatcher/controller session transition and Android application priority scheduler. Static source and host-test inspection only.

### 17.1 STM32 session rollover clears active safety-related dispatcher state

Status: `CONTRADICTION` with the documented no-resume/session safety intent; implementation behavior is confirmed by source. Runtime physical effect is not hardware-tested.

Sources:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_control_dispatcher.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_controller.c`
- `docs/STM32_INTEGRATIONS/test_robot_control_dispatcher.c`
- `protocol/ROBOT_CONTROL_LINK_V1.md`

Observed:
- For a recognized HEARTBEAT, MOTION_COMMAND or DRIVE_PRESET, `RobotControlDispatcher_Process()` calls `ResetSession()` when `session_valid==0` or the incoming CZAR session differs.
- `ResetSession()` clears both command slots, heartbeat history, last-command/replay history and command lease state. It preserves only `motion_controller_ready` among those operational flags; it does not call the Motion Controller and does not request a stop.
- If the controller is ARMED/MOVING and the first recognized payload in the new session is HEARTBEAT, the same Process call immediately records that heartbeat as fresh. On the next controller Step, link watchdog is therefore not expired. The command lease was cleared and `IsCommandLeaseExpired()` returns false when `command_lease_active==0`. The controller can consequently continue the previously applied motion without an active command lease.
- If the first recognized payload in the new session is SET_MOTION/DRIVE_PRESET, the new lease is created, but heartbeat remains unseen. The next controller Step sees the link watchdog expired and begins a stop before it reaches normal command processing.
- Therefore the behavior depends on which control message arrives first in the new session. A new-session HEARTBEAT can preserve an existing MOVING state while clearing the old lease. This conflicts with the documented policy that a new session/reconnect must not automatically resume or preserve prior motion absent a deliberate local ARM/fresh command sequence.
- Additional P0 issue: `ResetSession()` clears `stop_slot`. If a STOP is queued under the old session but has not yet been consumed by `RobotMotionController_Step()`, a recognized message from a new session can erase that pending STOP before the controller takes it. The reset routine itself does not call `begin_stop()`. This is a source-level race/order dependency; no test currently exercises it.
- Session reset is therefore not equivalent to a controller disarm/stop transition. It only resets dispatcher bookkeeping.

### 17.2 Existing tests do not cover the armed session transition

Status: `UNVERIFIED` test coverage for the safety-critical scenario.

The dispatcher test `test_heartbeat_watchdog_and_session_reset()` verifies that ResetSession clears heartbeat and command replay state. It does not configure an armed/moving controller, does not verify a stop transition after a session change, and does not check preservation of a pending STOP across a session change.

The current controller tests cover link watchdog expiry and command lease expiry as separate conditions, but do not exercise a session rollover where the first new-session message is HEARTBEAT. They also do not test a pending old-session STOP followed by a new-session control message before the controller tick.

Required test cases to close this evidence gap:
1. Controller MOVING with active lease; new-session HEARTBEAT arrives before Step. Assert the documented safe transition (not continued MOVING with lease cleared).
2. Old-session STOP is pending; new-session HEARTBEAT arrives before Step. Assert STOP is not silently discarded and the controller enters STOPPING.
3. New-session SET_MOTION is first message while controller was MOVING. Assert no motion continuation or automatic re-arm; require explicit local re-arm according to the product policy.
4. Session ID changes while STOPPING. Assert state_after_stop, stop request and stop confirmation remain coherent and cannot be bypassed by dispatcher reset.

### 17.3 Android priority scheduler behavior

Status: `IMPLEMENTED` for queue ordering; end-to-end command semantics `UNVERIFIED`.

Source:
- `modules/robot_motion_payload/src/main/java/io/github/wiewior289/robotmotion/protocol/RobotControlPriorityScheduler.java`
- `modules/robot_motion_payload/src/test/java/io/github/wiewior289/robotmotion/protocol/RobotControlPrioritySchedulerTest.java`

Observed:
- STOP has a dedicated pending slot, removes queued SET_MOTION entries and is selected before all other queued work.
- SET_MOTION offered while STOP is pending is rejected as `BLOCKED_BY_PENDING_STOP`.
- Once TX owner polls STOP, the pending STOP slot is cleared. A subsequent SET_MOTION can then be accepted into the control queue, even though the STOP may not yet have completed its USB transaction or received an application-level STOPPED status.
- The scheduler explicitly cannot preempt an item already taken by TX owner or a USB transfer already in flight. Its tests verify this boundary.
- The scheduler has no knowledge of STM32 motion state, ARM state, session ID, command lease or application-level STOP completion. It is a queue arbiter, not a motion-state gate.
- On STM32, once STOP is consumed, controller sets `motion_controller_ready=0`; subsequent SET_MOTION is rejected until readiness is deliberately restored. Thus a post-poll Android SET_MOTION is not shown to cause movement in the current STM32 path, but it can be transmitted and rejected. The Android scheduler alone does not enforce the documented no-resume policy.
- Queue-level STOP priority is not a guarantee of transport interruption or physical stop latency.

### 17.4 Command lease and STOP state observations

Status: `IMPLEMENTED` for current code paths; transition completeness `UNVERIFIED`.

- Dispatcher lease begins at command acceptance time, before the queued command is consumed by the controller. A newer pending SET_MOTION replaces the older pending slot and restarts the lease from the newer acceptance timestamp.
- Heartbeat refreshes link watchdog only, never command lease.
- When STOP is accepted, dispatcher clears pending SET_MOTION and deactivates the lease immediately. When STOP is consumed, controller disables motion readiness and begins the stop sequence.
- During STOPPING, controller returns before processing normal SET_MOTION. After successful STOP completion to STOPPED, the controller can process a queued command only if it is still armed and dispatcher readiness remains enabled. For explicit STOP, the controller clears armed/readiness and targets SAFE_STANDBY, so later SET_MOTION is rejected until local ARM.
- Command lease expiry while MOVING begins a stop targeting STOPPED; it does not disarm the controller. This differs intentionally from link-watchdog expiry, which clears armed/readiness and targets SAFE_STANDBY.
- A session reset can clear the lease without invoking either expiry path. This is the critical hole described in 17.1.

### 17.5 Audit conclusions

- `CONFIRMED`: session mismatch invokes dispatcher ResetSession before handling the new recognized control payload.
- `CONFIRMED`: ResetSession clears the pending STOP slot and command lease but does not invoke controller stop/disarm.
- `CONTRADICTION`: new-session HEARTBEAT can refresh the watchdog after ResetSession while an already MOVING controller remains armed; with lease cleared, the old motion may continue without an active command lease. This conflicts with the documented reconnect/session no-resume policy.
- `CONTRADICTION`: an unconsumed STOP can be erased by session reset.
- `IMPLEMENTED`: Android scheduler prioritizes pending STOP and blocks SET_MOTION only while STOP remains in its scheduler slot; it cannot preempt work already polled by TX owner.
- `UNVERIFIED`: full Android-to-STM32 behavior across session rollover, pending STOP, reconnect and USB in-flight transaction.
- No code changes are made in this audit. The session-reset/STOP ordering issue should be resolved at the contract level and then covered by deterministic controller+dispatcher tests before any firmware behavior is changed.


## 18. Android TX owner, CZAR response ACK/retry and STM32 transaction lifetime

Scope: static source and test inspection of Android USB Host transport, application TX owner, CZAR framing/response correlation and STM32 response slot. No Android device or STM32 hardware run was performed.

### 18.1 Android USB OUT completion is not application delivery

Status: `IMPLEMENTED`; physical USB/firmware delivery semantics `UNVERIFIED`.

Sources:
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/UsbCdcAcmTransport.java`
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/ImuUsbService.java`

Observed:
- `send()` clones caller data into an `OutTransfer`, enqueues it in a bounded queue of 64, and waits on that transfer's completion latch.
- A single TX-owner thread creates and queues bulk-OUT `UsbRequest` objects. At most one OUT request is active. The shared completion thread calls `requestWait()` and dispatches OUT completions.
- Successful `send()` returns the completed OUT buffer position. This is the Android USB request completion result, not evidence that STM32 parsed the CZAR frame, accepted the application request or executed a command.
- If the caller's timeout expires before the transfer starts, it marks the transfer cancelled and removes it from the queue. If the transfer has already started, it returns `-1` but deliberately leaves the active request and its buffer ownership intact until completion/cancellation. The caller therefore may report TX failure while bytes are still in flight and may later reach STM32.
- RX queue overflow, IN requeue failure or fatal `requestWait()` closes the transport. Service disconnect increments an RX generation, clears the active transport and closes it. A newly opened USB transport is a new transport instance; the inspected service does not persist application transaction state in the transport.
- No hardware evidence establishes worst-case OUT completion, cancellation or close behavior across supported Android versions.

### 18.2 Android application transaction and ACK semantics

Status: `IMPLEMENTED`; end-to-end delivery `UNVERIFIED`.

Sources:
- `CzarProtocol.java`
- `MainActivity.java`
- `docs/STM32_INTEGRATIONS/CZAR_RESPONSE_ACK_RETRY.md`
- `protocol/CZAR_V1.md`

Observed:
- `executeCzarRaw()` uses an atomic single-transaction gate, allocates a session/sequence pair, sends one request, then waits for a response correlated by exact session and sequence.
- A valid response envelope is checked for version, response type, session, sequence and known transport status. Android sends the reserved ACK for every envelope-valid response, including non-OK CZAR status, before interpreting the application payload or returning an application-level failure.
- ACK reuses the response session and sequence and uses payload `FF 41 43 4B`. Its send is serialized through the same application TX owner as duplicate-response re-ACKs.
- Android records `lastAckSessionId/Sequence` only after a response validates. A duplicate response matching that last acknowledged pair queues another ACK. An unmatched response that does not match the last acknowledged pair is counted but not ACKed.
- ACK TX success is only a completed Android bulk-OUT request. STM32 `ACK_RECEIVED` is the stronger evidence that a valid matching ACK reached and was accepted by the firmware CZAR state machine.
- The response ACK confirms receipt/validation of the CZAR response envelope, not successful application decoding, command acceptance, motion completion or physical stop. Application command status is carried separately in the payload.
- If Android's response wait times out, `finally` clears `pendingActive` and the pending response. A later response for that timed-out transaction is unmatched. The current callback only schedules duplicate re-ACK when the response matches the *last previously acknowledged* session/sequence. Therefore a late response for the just-timed-out sequence is not ACKed by this path; STM32 may retransmit it until retry exhaustion. This is a source-derived timeout/reconnect edge case, not a measured occurrence.

### 18.3 STM32 stop-and-wait response slot

Status: `IMPLEMENTED`; timing and physical link behavior `UNVERIFIED`.

Sources:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_firmware_app.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/czar_protocol.c`
- `docs/STM32_INTEGRATIONS/CZAR_RESPONSE_ACK_RETRY.md`
- `protocol/CZAR_V1.md`

Observed:
- The firmware accepts a request into the motion bench, then the main-context TX pump processes the application request once, builds a response into the persistent `czar_tx_buffer`, and submits it through CDC.
- After the CDC IN transfer-complete indication, the firmware enters WAIT_ACK and starts a 100 ms timeout. A matching reserved ACK with the same session and sequence completes the motion bench transaction and releases the active slot.
- On timeout, the same cached response bytes are submitted again. The retry policy allows three retransmissions after the initial response. A duplicate request with the active session/sequence schedules replay without rerunning the application processing.
- A distinct request received while a response is outstanding is copied into a one-entry pending slot. It is not treated as an implicit ACK. After ACK or retry exhaustion, the queued request is promoted and accepted/processed once.
- A matching ACK can be accepted while response state is IN_FLIGHT, WAIT_ACK or RETRY_PENDING. If it arrives while IN_FLIGHT, firmware records TX complete before recording ACK received.
- After retry exhaustion, the active transaction is completed/released and the queued request can be promoted. A later duplicate of the exhausted request, now that the active cache is gone, is no longer protected by that cached-response duplicate path and may be treated as a new request. No test found that exercises this late-duplicate-after-exhaustion boundary.
- The firmware's `CZAR_TxPump()` is called twice in the service loop, around RX parsing. RX parsing remains serviceable while a response is waiting for ACK.

### 18.4 Submission-error state handling

Status: `CONTRADICTION` with the bounded retry intent; source behavior confirmed, failure injection not tested.

Observed:
- In both initial response submission (`CZAR_TX_PENDING`) and retry submission (`CZAR_TX_RETRY_PENDING`), a successful `CDC_Transmit_FS()` changes the state to IN_FLIGHT.
- When the return is `USBD_BUSY`, the state is retained and a later pump can retry after CDC becomes ready.
- When the return is another non-OK/non-BUSY error, firmware increments/logs TX submission failure but does not change the state, release the transaction, or consume a bounded submission-failure budget.
- Consequently a persistent non-BUSY submission error can leave the slot in PENDING or RETRY_PENDING indefinitely, with repeated attempts/events on each service pump. In that state, the cached transaction is not released and the one-entry queued request is not promoted. This differs from the documented bounded response retransmission policy, which bounds ACK-timeout retransmissions but does not define a terminal policy for repeated hard CDC submission errors.
- No fault-injection test was found for persistent hard `CDC_Transmit_FS()` errors in either state.

### 18.5 Test coverage and evidence boundary

Status: `IMPLEMENTED` for protocol unit tests; end-to-end retry/loss coverage `UNVERIFIED`.

- Android `CzarProtocolTest` covers CRC vector, request offsets, ACK encoding, response decoding, fragmented/concatenated frames, CRC resynchronization, invalid lengths and response correlation. It does not exercise Android USB request timeout, transport reconnect, late response handling or ACK loss/retry as an integrated state machine.
- STM32 `test_czar_protocol.c` covers parser/codec behavior. The inspected tests and workflow inventory do not establish full firmware state-machine fault-injection coverage for lost response, lost ACK, repeated hard CDC submission failure, queued request promotion after retry exhaustion, or late duplicate after cache release.
- The documented SWD trace ring and counters provide observability for hardware bring-up, but their existence is not evidence that a hardware run has been performed.
- No evidence here proves a real Android-to-STM32 round trip, response retry timing, or command/STOP physical effect.

### 18.6 Audit conclusions

- `IMPLEMENTED`: Android has a single USB OUT owner and one application-level transaction owner; USB request completion is distinct from application response validation.
- `IMPLEMENTED`: STM32 caches and retransmits one response, uses a matching session/sequence ACK, and queues one distinct subsequent request while waiting.
- `IMPLEMENTED`: Android ACKs envelope-valid responses before interpreting application-level status/payload.
- `UNVERIFIED`: actual USB delivery, disconnect/cancel behavior, end-to-end ACK latency and hardware retry timing.
- `CONTRADICTION`: persistent non-BUSY CDC submission errors do not terminate or bound the pending response state, despite the bounded transaction/retry framing. The slot may remain occupied indefinitely.
- `UNVERIFIED`: late response after Android response timeout is not ACKed by the current correlation callback unless it coincidentally matches the last acknowledged transaction; firmware then relies on retries and eventually exhaustion.
- `UNVERIFIED`: behavior of a duplicate request arriving after retry exhaustion and cached-slot release.
- No code changes are made. These findings should be converted into deterministic host tests and explicit failure-state contract decisions before changing the implementation.


## 19. Android disconnect/reconnect, decoder continuity and queued control requests

Scope: static source inspection of MainActivity lifecycle, ImuUsbService transport teardown/reopen, CZAR StreamDecoder and Android priority scheduler. No device reconnect test was run.

### 19.1 USB disconnect aborts the waiter, but does not end the application control session

Status: `IMPLEMENTED`; reconnect safety policy `CONTRADICTION` / `UNDEFINED`.

Sources:
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/MainActivity.java`
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/ImuUsbService.java`

Observed:
- On USB state change to disconnected, MainActivity sets `pendingAborted=true` and wakes the thread waiting for the current CZAR response.
- On service disconnection, the same pending transaction abort is performed.
- The callback does not set `captureRunning=false`, cancel the heartbeat producer, clear the TX scheduler, rotate `sessionId`, reset the CZAR decoder, or enqueue a guaranteed STOP transaction.
- ImuUsbService disconnect closes and releases the active transport and RX generation. A later successful open creates a new transport object, but does not itself establish a new CZAR session.
- MainActivity generates a new random CZAR `sessionId` in `startCapture()`. It does not generate a new one in the USB disconnect/reconnect callback. Therefore reconnect during a still-running capture can continue using the same application session ID.
- The STM32 dispatcher session is keyed by CZAR session ID. A physical USB reconnect by itself is not a dispatcher session rollover if Android continues using the same ID.

### 19.2 CZAR response decoder is not reset at the transport boundary

Status: `IMPLEMENTED` behavior confirmed; cross-connection parser integrity `CONTRADICTION` with a clean-stream boundary expectation.

Observed:
- MainActivity owns one long-lived `CzarProtocol.StreamDecoder` instance.
- `StreamDecoder.reset()` exists and clears the buffered partial-frame size.
- The inspected MainActivity disconnect, service-disconnect, reconnect and USB data callbacks do not call `decoder.reset()`.
- StreamDecoder deliberately retains a possible partial MAGIC prefix or incomplete response frame between calls to `feed()`. This is correct for arbitrary USB packet fragmentation within one byte stream.
- Because transport teardown does not reset that buffer, bytes delivered by a newly opened USB transport can be appended to an incomplete candidate retained from the previous transport. A candidate may then be parsed across two physically distinct USB connection generations.
- This is a deterministic source-level boundary issue. Whether it can produce a valid false response in practice depends on the exact retained bytes and subsequent stream; no hardware reproduction or targeted unit test was found.
- Decoder counters also persist across reconnect because reset only clears buffered size. This may be intentional for lifetime diagnostics, but it is not documented as a connection-generation policy.

### 19.3 Queued control requests and STOP across disconnect

Status: `IMPLEMENTED` queue behavior; delivery/recovery semantics `UNDEFINED`.

Observed:
- `txScheduler.clear()` is called when a new USB capture starts, not from the USB disconnect callback.
- The TX owner dequeues control entries and executes each transaction serially. A dequeued STOP is no longer in the scheduler's pending STOP slot while the USB transaction is running.
- A disconnect aborts the current response waiter. The failed transaction is returned to its caller; there is no automatic application-level retransmission of that request using the same CZAR session/sequence.
- Pending scheduler entries are not explicitly cleared by the disconnect callback. Depending on TX-owner timing, queued entries may remain pending, or the owner may dequeue them while disconnected and report transaction failures. The source does not define a reconnect barrier that discards or revalidates those entries.
- In particular, a STOP queued near disconnect is not guaranteed by this Android path to survive as an application transaction until reconnect, nor is there an explicit rule to replay it after reconnect. The STM32 response cache only helps when the same request reaches STM32 and its response/ACK exchange is in progress; it cannot recover a request that Android never delivered.
- A failed `requestMotionStop()` transaction is not equivalent to an acknowledged STOP. The UI/API queue acceptance and USB request completion remain separate from STM32 application status and motion STOPPED feedback.

### 19.4 Session identity and sequence reset behavior

Status: `IMPLEMENTED`.

Observed:
- `sessionId` is initialized once when MainActivity is constructed and is rotated in `startCapture()`.
- `sequence` is reset to zero in `startCapture()`; request sequence is allocated for each raw CZAR transaction.
- Disconnect/reconnect alone does not rotate session or reset sequence. This means the current code does not force the STM32 dispatcher through ResetSession solely because the USB cable was detached and reattached.
- If a new capture is explicitly started after a disconnect, it rotates session and clears scheduler queues and local pending ACK state. This is different from automatic reconnection while capture remains active.
- The STM32 session rollover behavior described in section 17 therefore remains relevant: when Android does eventually rotate session, the first recognized control message determines the dispatcher reset path, and the reset can clear a pending STOP or command lease without invoking controller stop.

### 19.5 Required tests / unresolved policy

No code changes are made. Required deterministic tests:
1. Feed a partial response frame to StreamDecoder, simulate transport generation change, reset/retain according to the chosen contract, then feed bytes from the next generation. Assert no cross-generation frame assembly.
2. Disconnect while a CZAR request is waiting for response; reconnect without restarting capture. Assert the intended session ID, sequence, decoder and pending transaction state.
3. Disconnect with STOP in the scheduler pending slot. Assert whether STOP is discarded, retained, or transformed into a fresh-session safety request. The behavior must be explicit, not timing-dependent.
4. Disconnect after TX owner polls STOP but before response validation. Assert that no UI/API status labels USB completion as accepted or stopped, and define recovery if delivery is ambiguous.
5. Disconnect while queued SET_MOTION and HEARTBEAT entries exist. Assert no stale command is transmitted after reconnect unless the product contract explicitly permits it.
6. Reconnect after STM32 accepted a request but Android missed its response. Verify duplicate-request replay, ACK behavior and application command deduplication under the selected session policy.

### 19.6 Audit conclusions

- `CONFIRMED`: USB disconnect aborts the active Android response waiter.
- `CONFIRMED`: disconnect does not itself rotate CZAR session ID, clear the TX scheduler, reset the response decoder or stop the capture state.
- `CONFIRMED`: StreamDecoder has a reset method, but no reset call exists in the inspected MainActivity transport lifecycle.
- `CONTRADICTION`: a clean parser-stream boundary is not enforced across USB transport generations; partial old-stream bytes may be retained and combined with new-stream bytes.
- `UNDEFINED`: policy for pending STOP/control entries across disconnect and reconnect.
- `UNDEFINED`: whether automatic reconnect is intended to preserve or replace the CZAR application session.
- `UNVERIFIED`: actual occurrence of cross-generation frame assembly, request delivery ambiguity and reconnect timing on Android hardware.
- No code changes are made. A transport-generation boundary and an explicit reconnect/session policy are required before treating USB reconnect as safe continuation of a motion-control session.


## 20. ARM/DISARM, bench control and relay-permit path

Status: `IMPLEMENTED` for the software command path; physical E-STOP/contact feedback and INA226 supervision remain `DOCUMENTED_ONLY` / `UNVERIFIED`.

Sources inspected:
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/MainActivity.java`
- `modules/robot_motion_payload/src/main/java/io/github/wiewior289/robotmotion/protocol/BenchControlV1.java`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_bench.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_firmware_app.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_controller.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_estop_relay.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_platform_adapter.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/gpio.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_estop_relay.h`
- `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md`
- `docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md`
- `protocol/ROBOT_CONTROL_LINK_V1.md`
- `docs/STM32_INTEGRATIONS/test_robot_motion_controller.c`
- `docs/STM32_INTEGRATIONS/test_robot_stm32_vacuum_platform_adapter.c`

### Android command path

Observed:
- Android manual console exposes separate ARM, DISARM and P0 STOP controls.
- ARM queues a HEARTBEAT and starts the heartbeat producer before queuing BENCH_CONTROL ARM.
- ARM/DISARM are encoded by `BenchControlV1` as application message type 0x19, with operation 1/2, request ID and message ID correlation.
- P0 STOP is a separate MOTION_COMMAND/STOP path. It is not encoded as DISARM.
- Android decodes BENCH_CONTROL_RESPONSE and displays accepted/rejected, controller state, armed flag, reason and fault flags.
- Android does not write PC1 or directly switch the relay.

### STM32 bench handler and controller

Observed:
- Application router classifies BENCH_CONTROL_COMMAND as a distinct route.
- `RobotMotionBench_ProcessWithTrace()` validates the 20-byte request and calls the registered control handler for operation 1 (ARM) or 2 (DISARM).
- `FirmwareBenchControl()` is registered against the live `motion_controller`.
- ARM calls `RobotMotionController_ArmWithReason()`. The controller checks initialized/fault/stop state, nonzero and internally consistent configuration, readable feedback, platform_ready, interlocks_ok, platform fault flags, stopped (subject to the initial bench exception), and link watchdog.
- If controller ARM succeeds, the handler calls `RobotEstopRelay_RequestPermit(1U, 1U)`. These arguments are constants, not independently sampled local-arm or physical-interlock inputs.
- If relay permit request fails, the handler disarms the controller and returns an interlock-open reason.
- DISARM calls `RobotMotionController_Disarm()`, then `RobotEstopRelay_Disable()`, and reports accepted.
- The controller's DISARM clears armed/readiness and requests local stop when READY or MOVING. If already STOPPING, it preserves the stop sequence and changes its terminal state to SAFE_STANDBY.
- The live firmware app initializes the vacuum adapter and L298N drive, starts PWM carriers at zero, initializes the controller with a nonzero bench profile and registers the bench handler. This differs from older documentation that describes the adapter as uninitialized and controller readiness as permanently false; that older status is stale relative to this branch snapshot.

### Local ARM input

Observed:
- CubeMX GPIO config sets PC13 / LOCAL_ARM_BTN as GPIO input with pull-down.
- The inspected runtime initialization and ARM handler do not read PC13 or debounce it.
- ARM arrives from Android over USB and the relay handler is passed `local_arm_valid=1U` as a constant.
- Therefore the current implementation has no verified local-button authorization in the ARM path. PC13 is allocated/configured but not integrated into the decision.

### Relay output and physical E-STOP boundary

Observed:
- `RobotEstopRelay_Init()` calls Disable; Disable writes PC1 / ESTOP_RELAY_EN LOW and clears a software request flag.
- RequestPermit rejects unless both arguments are nonzero; otherwise it writes PC1 HIGH and records `relay_permit_requested=1`.
- The module header explicitly says PC1 is an external relay-coil-driver logic request, LOW=de-energized, HIGH=request permit; physical NC E-STOP must interrupt coil power independently. The module has no contact feedback and is not a certified safety function.
- The firmware app disables the relay on controller FAULT.
- No call from STOP, link-watchdog expiry or command-lease expiry directly disables the relay. These paths request local motion stop. Scheduler overrun calls controller DISARM and local Step, but does not itself call relay Disable; relay disable occurs if controller subsequently reports FAULT.
- DISARM through BENCH_CONTROL explicitly disables PC1.
- The GPIO configuration initializes PC1 LOW before configuring it as push-pull output.

### INA226 post-relay bus-voltage observation

Hardware documentation states the intended topology:
- Both INA226 VBUS inputs are intended to observe the common MAINBOARD bus downstream of the relay NO contact.
- Both INA226 VCC/I2C logic supplies are intended to remain on always-on STM32 board VCC, independent of the switched MAINBOARD battery rail and USB-C connector VBUS.
- The documentation explicitly distinguishes post-relay bus voltage from mechanical relay auxiliary-contact feedback. Bus voltage can indicate that the monitored rail remains energized after an OFF request, but cannot prove relay armature/contact position.
- Capacitance, discharge time, alternate supplies, backfeed paths, exact VBUS node, sensor validity/age and VCC independence require physical verification before thresholds or welded-contact diagnosis.
- The firmware source tree inspected for this audit contains no INA226 acquisition driver. Therefore no runtime voltage check, voltage-based relay interlock, stuck-contact detector or telemetry path is established by current code.

Inference boundary:
- If the intended post-relay VBUS wiring and always-on INA226 supply are physically confirmed, a valid low VBUS reading can report that the monitored downstream rail has fallen below the measured range. It does not uniquely identify why the rail fell, and a missing/unpowered sensor must not be interpreted as a valid zero.
- No claim is made that the physical E-STOP circuit is absent or ineffective. The code simply does not receive independent NC-contact or relay-contact feedback in the inspected path.

### STOP / DISARM / watchdog behavior distinction

| Trigger | Controller behavior found in source | Relay PC1 behavior found in source |
|---|---|---|
| Application P0 STOP | Queues/consumes STOP and begins local stop toward SAFE_STANDBY | No direct Disable call |
| BENCH_CONTROL DISARM | Clears armed/readiness; requests or preserves local stop toward SAFE_STANDBY | Disable called directly by handler |
| Link watchdog expiry | Begins local stop toward SAFE_STANDBY | No direct Disable call |
| Command lease expiry | Begins local stop toward STOPPED | No direct Disable call |
| Scheduler overrun | Calls controller DISARM and local Step; scheduler fault remains latched | No direct Disable call unless controller enters FAULT |
| Controller FAULT | Fault state remains latched | Application service calls Disable |
| Physical NC E-STOP opening | Relay coil supply is intended to be interrupted independently of MCU | Physical relay de-energization is intended; MCU has no contact-state feedback |

This difference is implemented in the inspected source. Whether the relay should remain energized after STOP/watchdog/lease expiry is a product-level safety decision not resolved by this code inspection.

### Test coverage and gaps

Observed:
- Controller host tests cover STOP while disarmed, STOP preemption of active motion, DISARM during STOPPING, stop-feedback timeout to FAULT, command lease expiry, link-watchdog stop to SAFE_STANDBY and fault-latched re-arm rejection.
- Adapter host tests cover software feedback/readiness and stop qualification, but do not validate physical relay contacts, NC E-STOP continuity, actual GPIO timing, INA226 bus voltage or motor power interruption.
- No inspected test drives the actual PC1 relay GPIO and validates electrical relay/contact behavior.
- No inspected test proves PC13 is required for ARM.
- No INA226 runtime driver or hardware test was found in the inspected firmware source.

### Findings / classifications

1. `IMPLEMENTED`: Android BENCH_CONTROL ARM/DISARM to STM32 handler and controller calls.
2. `IMPLEMENTED`: PC1 relay request module and direct Disable on BENCH_CONTROL DISARM / controller FAULT.
3. `CONTRADICTION`: current ARM handler passes constant true values to `RobotEstopRelay_RequestPermit()`, while the relay API names them `local_arm_valid` and `safety_interlocks_ok`. No local PC13 state or physical NC-contact feedback is sampled in this path.
4. `IMPLEMENTED`: STOP, DISARM, link watchdog and command lease expiry have distinct controller state/stop reasons.
5. `IMPLEMENTED`: STOP, link watchdog and lease expiry do not directly revoke relay permit; DISARM and controller FAULT do. Product-level intent for relay state after ordinary STOP/watchdog remains `UNDEFINED`.
6. `DOCUMENTED_ONLY`: post-relay INA226 VBUS supervision topology.
7. `UNVERIFIED`: physical NC E-STOP interruption, relay contact opening under actual battery load, downstream bus discharge and any alternate/backfeed paths.
8. `UNVERIFIED`: electrical behavior on relay-module power loss, USB VBUS removal and MCU reset while the relay is energized.

No source code was modified during this section. This entry records static source/documentation findings only; no physical commissioning or hardware test is claimed.

## 21. ARM/DISARM integration boundary and contract drift (2026-12-19)

Status: source paths inspected; hardware relay behavior remains unverified.

### Current firmware ARM path

Sources:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_firmware_app.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_controller.c`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_estop_relay.c`

Observed:
- The live firmware registers `FirmwareBenchControl()` as the MotionBench control handler.
- BENCH_CONTROL operation 1 invokes `RobotMotionController_ArmWithReason()`.
- ARM checks controller initialization, latched FAULT, active stop request, nonzero/consistent motion configuration, readable feedback, platform readiness, software interlocks, platform fault flags, stopped feedback (except the configured initial bench exception), and link-watchdog validity.
- If controller ARM succeeds, the firmware calls `RobotEstopRelay_RequestPermit(1U, 1U)`. The two relay API arguments are constant true values, not sampled local ARM or independent safety-interlock inputs.
- If the relay-permit request fails, the handler calls controller DISARM and returns an interlock-open rejection.
- The firmware initializes the relay module by forcing PC1 LOW before runtime operation.
- Successful ARM sets the controller armed/READY and dispatcher motion readiness, then requests PC1 HIGH. The relay module only records the software request; it does not read contact position.

### Current firmware DISARM path

Observed:
- BENCH_CONTROL operation 2 calls `RobotMotionController_Disarm()`, then `RobotEstopRelay_Disable()`, and returns accepted.
- Controller DISARM clears `armed` and dispatcher readiness immediately.
- If controller state is READY or MOVING, DISARM calls the local platform `request_stop` path and enters STOPPING with terminal state SAFE_STANDBY.
- If already STOPPING, DISARM preserves the active stop sequence and changes its terminal state to SAFE_STANDBY.
- If not moving/stopping and not FAULT, controller state becomes SAFE_STANDBY.
- The relay disable request is issued by the BENCH_CONTROL handler independently of completion of the controlled stop. Therefore software DISARM revokes PC1 permit while the controller may still be in STOPPING; physical behavior depends on the external power topology and is not proven by host tests.

### PC13 local ARM input

Observed:
- PC13 / LOCAL_ARM_BTN is configured as a pulled-down GPIO input in CubeMX.
- The inspected live ARM handler does not read PC13, debounce it, or require a local button edge.
- Remote Android BENCH_CONTROL ARM is currently the active software ARM request path.
- The relay request call passes `local_arm_valid=1U` as a constant. This is not a verified local authorization input.

Classification:
- `IMPLEMENTED`: Android BENCH_CONTROL ARM/DISARM request reaches the live firmware handler.
- `IMPLEMENTED`: controller checks and state transitions described above.
- `IMPLEMENTED`: DISARM explicitly requests PC1 LOW.
- `CONTRADICTION`: relay API argument names imply local ARM/interlock validation, but the live handler passes constant true values.
- `DOCUMENTED_ONLY`: PC13 local-button ARM/debounce policy exists in hardware/protocol documentation but is not implemented in the inspected ARM call path.

### STOP, watchdog, scheduler and relay-permit coupling

Observed:
- Application P0 STOP enters the controller stop path and does not directly call `RobotEstopRelay_Disable()`.
- Link-watchdog expiry clears armed/readiness and begins a local stop to SAFE_STANDBY; it does not directly disable PC1.
- Command-lease expiry begins a local stop to STOPPED; it does not directly disable PC1.
- Scheduler overrun calls controller DISARM and immediately steps the controller, but the scheduler-overrun branch does not directly call relay Disable.
- The application service disables PC1 when controller state is FAULT.
- Thus current relay-permit behavior is not uniform across STOP, DISARM, watchdog, lease and FAULT. This is a source fact, not a recommendation that the relay should remain energized after any particular event.

### Contract drift

`protocol/ROBOT_CONTROL_LINK_V1.md` section 9A contains older text stating that V1 has no Android ARM message and no remote path to set ARMED, and describes PC13 local ARM as the intended route. The current firmware/application code and Android console implement BENCH_CONTROL ARM/DISARM over the application link. This is a documentation/code contradiction unless the section is explicitly historical or superseded elsewhere in the contract.

The product-level decision note `docs/audit/PRODUCT_SAFETY_POLICY_DECISIONS_2026-12-19.md` records the intended separation of STOP, DISARM and E-STOP and the differing vacuum/mower event policy. It must not be used to relabel current firmware behavior as already implemented.

### Test coverage gap

- `test_robot_motion_controller.c` exercises the portable controller with a fake platform. It covers controller ARM preconditions, STOP, DISARM during STOPPING, watchdog/lease behavior and fault handling.
- `test_robot_firmware_motion_path.c` exercises CZAR → MotionBench → dispatcher/controller with an all-zero fail-closed configuration. It does not execute the HAL-bound static `FirmwareBenchControl()` handler.
- No inspected host test executes the actual ARM handler and asserts PC1 GPIO transitions for ARM, DISARM, relay-permit rejection, STOP, watchdog, scheduler overrun and FAULT.
- No inspected test validates PC13 sampling/debounce or the physical relay contact state.
- Hardware power interruption and contact feedback remain unverified.

### Next audit items

1. Inspect Android BENCH_CONTROL request/response lifecycle and retry/duplicate behavior against the STM32 handler.
2. Inspect all controller and application call sites that can alter `armed`, dispatcher readiness and PC1, then build a transition matrix with exact event ordering.
3. Identify the smallest HAL-independent seam needed to host-test the ARM/DISARM-to-relay policy without pretending to test physical GPIO or contacts.
4. Keep product-specific E-STOP policy separate from current generic controller STOP/DISARM implementation until its contract and tests are agreed.

No source code was modified for this section.

## 22. Android BENCH_CONTROL lifecycle and verification boundary (2026-12-19)

Sources:
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/src/main/java/com/example/stm32usbprobe/MainActivity.java`
- `modules/robot_motion_payload/src/main/java/io/github/wiewior289/robotmotion/protocol/BenchControlV1.java`
- `modules/robot_motion_payload/src/test/java/io/github/wiewior289/robotmotion/protocol/BenchControlV1Test.java`
- `modules/robot_motion_payload/src/test/java/io/github/wiewior289/robotmotion/protocol/RobotControlPrioritySchedulerTest.java`

Observed:
- Android manual console exposes separate ARM, DISARM and P0 STOP buttons. ARM/DISARM use BENCH_CONTROL; STOP uses the distinct motion STOP command.
- Before queuing ARM, MainActivity offers a HEARTBEAT and starts the heartbeat producer. It then queues BENCH_CONTROL through the existing control scheduler and TX Owner.
- The scheduler test verifies BENCH_CONTROL ordering, and that a pending P0 STOP blocks a later BENCH_CONTROL request. It also verifies that STOP cannot interrupt an item already polled by TX Owner.
- `sendBenchControl()` creates message/request IDs, encodes the request, executes the existing CZAR transaction path and validates the response against both IDs.
- On an accepted DISARM response, Android clears `manualControlSessionActive` and cancels its heartbeat producer. The STM32 handler has already executed the DISARM and PC1 Disable before generating the response; Android does not switch PC1.
- The Android codec tests validate exact command layout, response layout, enum/reserved-byte validation and correlation. They do not execute the MainActivity lifecycle or physical STM32 handler.

Verification boundary:
- `IMPLEMENTED`: Android UI → scheduler → TX Owner → BENCH_CONTROL codec/CZAR transaction path is present in source.
- `IMPLEMENTED`: portable Java codec and scheduler unit tests cover serialization/correlation and queue ordering.
- `UNVERIFIED`: full Android UI lifecycle under concurrent capture, reconnect, transaction timeout, repeated ARM/DISARM and STOP racing with BENCH_CONTROL.
- `UNVERIFIED`: cross-language end-to-end ARM/DISARM response equivalence under malformed/duplicate/replayed requests.
- `UNVERIFIED`: actual relay GPIO/contact transition and power-stage response.

## 23. Audit-branch CI status at this update

- Android workflow run 629 for commit `2ce6bf1f4e469f5c2ce97e160843546dfc798640` was observed as `in_progress` at the time of inspection. Do not mark this commit's Android CI as passed until the run completes successfully.
- The STM32 firmware workflow push branch filter does not include `audit/traction-as-built-2026-12-19`; therefore a push to this audit branch does not automatically run that workflow. Its pull-request trigger is path-filtered and has no branch allowlist.
- The two commits recorded in this audit pass change documentation only. No firmware or Android source was changed, and no new hardware test was run.

No source code was modified for these sections.


### CI follow-up after section 23 was written

A subsequent Actions read showed:
- Run 628, commit `c51aa68deaa31fe10b1e48a98a9609d7e7dd5831`: completed `success`.
- Run 629, commit `2ce6bf1f4e469f5c2ce97e160843546dfc798640`: `in_progress`.
- Run 630, commit `40129ae3f4ef161177b5fc6b2c398996799d3a58`: `queued`.

All three commits in this continuation are documentation-only. No STM32 workflow push run is expected for this audit branch because the branch is absent from that workflow's push allowlist.

## 24. Complete ARM / DISARM / STOP / FAULT / PC1 transition map (2026-12-19)

Scope: all relevant runtime call sites in the current STM32F405 firmware tree were inspected, including the controller, firmware application, dispatcher, relay module, GPIO initialization and main loop. This is a source-level map, not a physical timing or contact test.

### 24.1 Ownership and mutation points

| State / output | Mutation owner | Source-level mutation points |
|---|---|---|
| `controller.armed` | `robot_motion_controller.c` | Init zeroing; ARM sets 1; DISARM sets 0; STOP consumption sets 0; watchdog expiry sets 0; fault entry sets 0; safe-standby stop completion sets 0 |
| `dispatcher.motion_controller_ready` | Controller via dispatcher API; app Init also explicitly sets 0 | Controller Init=0; ARM success=1; DISARM=0; STOP consumption=0; watchdog expiry=0; FAULT entry=0; safe-standby stop completion=0; app Init=0 |
| PC1 / `ESTOP_RELAY_EN` | Relay module plus GPIO boot initialization | GPIO initialization LOW; `RobotEstopRelay_Init()` -> Disable/LOW; successful BENCH_CONTROL ARM -> RequestPermit/HIGH; failed RequestPermit -> Disable/LOW; BENCH_CONTROL DISARM -> Disable/LOW; controller FAULT observed by app service -> Disable/LOW |
| Relay software flag `relay_permit_requested` | `robot_estop_relay.c` | Set 0 by Disable; set 1 by successful RequestPermit; read-only through IsPermitRequested |

No other direct PC1 write or relay API call site was found in the inspected firmware source tree. PC13 is configured as a pulled-down input in `gpio.c`; no runtime read/debounce/edge qualification was found in the ARM path.

### 24.2 Runtime transition table

| Trigger | Controller armed / readiness | Local stop action | PC1 request |
|---|---|---|---|
| Boot / relay init | Controller starts SAFE_STANDBY; readiness 0 | Adapter/drive initialized; PWM carrier starts at zero duty | LOW |
| BENCH_CONTROL ARM accepted | ARM validation passes; armed=1, readiness=1, state READY | No stop request | HIGH requested after controller accepts |
| BENCH_CONTROL ARM rejected before relay call | No successful new ARM transition | No new stop request from handler | No explicit LOW request in this rejection branch; prior relay request state is not changed by this branch |
| Relay RequestPermit rejects | Controller is immediately DISARMED; readiness 0; stop path requested if READY/MOVING | Controlled stop may remain in progress | LOW requested by relay module |
| BENCH_CONTROL DISARM | armed=0, readiness=0; READY/MOVING enters STOPPING -> SAFE_STANDBY; existing STOPPING terminal state changed to SAFE_STANDBY | Local `request_stop` via controller | LOW requested immediately by handler, not after stop completion |
| P0 STOP consumed by controller | armed=0, readiness=0; STOPPING -> SAFE_STANDBY | Local `request_stop`; controller later waits for feedback | No direct PC1 change |
| Link watchdog expiry | armed=0, readiness=0; stop terminal state SAFE_STANDBY | Local `request_stop` | No direct PC1 change |
| Command lease expiry while MOVING | Existing implementation begins stop to STOPPED; armed/readiness are not explicitly cleared in this branch | Local `request_stop`; state STOPPING -> STOPPED | No direct PC1 change |
| Scheduler overrun | App calls controller DISARM then Step; armed/readiness cleared and stop requested | Local stop path; scheduler fault remains latched | No direct PC1 change in overrun branch itself |
| Controller enters FAULT | armed=0, readiness=0; fault latched | Best-effort local `request_stop` | App service observes FAULT and requests LOW |
| STOPPING reaches SAFE_STANDBY | armed=0, readiness=0 | Stop sequence completes on software feedback | No additional PC1 action |
| STOPPING reaches STOPPED after lease expiry | Current state becomes STOPPED; this branch does not clear armed/readiness | Stop sequence completes on software feedback | No PC1 action |

### 24.3 Important consequences and policy gaps

1. **PC1 is not currently a direct mirror of `controller.armed`.** P0 STOP and link-watchdog expiry clear `armed` and dispatcher readiness but do not call relay Disable. The relay permit can therefore remain requested while the controller is disarmed and executing a controlled stop. This is a source fact; whether that is correct is a product-policy decision.
2. **DISARM is different.** The explicit BENCH_CONTROL DISARM handler requests PC1 LOW immediately, while controlled stopping may still be in progress. The physical result depends on relay/power topology; software does not wait for STOPPED before disabling the permit.
3. **Scheduler overrun is not equivalent to the explicit DISARM handler for PC1.** It calls controller DISARM but not `RobotEstopRelay_Disable()`. PC1 is only subsequently disabled if the controller enters FAULT and the app's FAULT check observes it. A normal successful stop to SAFE_STANDBY does not itself clear PC1.
4. **Lease expiry is distinct from link watchdog expiry.** Lease expiry while MOVING starts stop to STOPPED without explicitly clearing `armed` or dispatcher readiness. The controller may remain armed after reaching STOPPED; the relay request remains unchanged. This behavior needs a deliberate policy decision, not an assumption that all stop paths disarm.
5. **Dispatcher readiness=0 clears queued command slots and the command lease.** This includes the dispatcher STOP slot. Explicit DISARM does not depend on a queued STOP because it calls controller `begin_stop()` directly. However, the broad slot clear is relevant to races between a pending P0 STOP and a concurrent readiness change; the runtime is cooperative, but exact ingress/service interleaving still requires a targeted test.
6. **ARM rejection does not itself call relay Disable.** In ordinary boot/disarmed flow PC1 is already LOW. The handler does not establish a general invariant that every rejected ARM forces PC1 LOW. That invariant must not be claimed without either a code path or a test proving it.
7. **No E-STOP state exists in this controller enum/path.** Current controller states are SAFE_STANDBY, READY, MOVING, STOPPING, STOPPED and FAULT. BENCH_CONTROL supports ARM/DISARM only; REARM is rejected. P0 STOP is a controlled-stop command. The new product decision note's E-STOP semantics are design intent, not implemented firmware behavior.

### 24.4 Configuration reality and documentation contradictions

The live `robot_firmware_app.c` defines a nonzero `RobotMotionControllerConfig`:
- link watchdog 1,500,000 us;
- stop timeout 1,000,000 us;
- max command validity 500 ms;
- max linear velocity 120 mm/s;
- max angular velocity 600 mrad/s;
- forward/reverse preset 100 mm/s;
- turn preset 400 mrad/s;
- `bench_allow_initial_arm_without_stop_proof=1`.

It also initializes the adapter, attaches and starts the L298N drive, initializes the controller, registers the live BENCH_CONTROL handler and runs the fixed-phase motion scheduler in `RobotFirmwareApp_Service()`.

This directly contradicts current status statements in:
- `docs/PROJECT_STATE_AND_HANDOFF.md` current reconciled snapshot and traction runtime section, which still say controller configuration is zero, adapter is not initialized, no runtime ARM caller/relay-permit path exists and PWM/L298N are not initialized;
- `protocol/ROBOT_CONTROL_LINK_V1.md` status banner and section 9A, which still describe readiness false, adapter uninitialized, no Android ARM and PC13 ARM as the intended current route;
- `protocol/BENCH_CONTROL_V1.md` paragraphs that say the current firmware is uncommissioned with zero configuration and ARM is expected to reject, while the current source has nonzero bench configuration and live adapter/drive initialization;
- `docs/STM32_DRIVE_PRESET_AND_EVENT_POLICY.md` sections 2 and 8, which describe no active adapter initialization/Service and no production ARM caller.

These are not merely wording differences. They describe a previous firmware snapshot and must be reconciled against the exact branch/commit before being used as current handoff instructions. The current source establishes software initialization and command-path integration, but does not establish physical commissioning or measured motor performance.

### 24.5 Required tests before changing the implementation

The smallest useful host-test seam is the application policy boundary that maps controller events to relay-permit requests. Existing controller unit tests alone cannot prove this mapping because the relay call is in the HAL-bound application handler/service.

Required tests:
1. ARM accepted -> controller READY/armed and relay permit requested.
2. ARM rejected -> assert intended PC1/permit behavior explicitly (currently no forced disable in that branch).
3. Relay permit rejection -> controller DISARM path and permit remains disabled.
4. Explicit DISARM from READY, MOVING and STOPPING -> permit disabled; controlled-stop terminal state SAFE_STANDBY.
5. P0 STOP from READY/MOVING -> controller disarmed, stop requested, relay request remains unchanged under current code.
6. Link watchdog expiry -> same explicit assertions as STOP, including relay behavior.
7. Command lease expiry -> verify whether controller is intended to remain armed/ready after STOPPED; current source does not clear those fields in this branch.
8. Scheduler overrun -> assert controller and PC1 behavior separately; do not assume it is identical to explicit DISARM.
9. FAULT from feedback loss, interlock loss, stop timeout and output fault -> fault latch, local stop attempt and relay Disable.
10. Pending P0 STOP concurrent with a readiness clear/session event -> verify no safety stop is lost or silently cleared.
11. Confirm PC13 remains unused by runtime ARM until a separate local-input policy is explicitly implemented.

No code was modified for this section. No physical relay or motor behavior is claimed.


## 25. Agreed STOP / DISARM / lease / scheduler relay semantics (2026-12-19)

Status: `POLICY_DECIDED` (user decision recorded; implementation and tests not yet changed).

The following policy decisions were explicitly made for the current indoor vacuum/test platform. They are decisions about intended software semantics, not evidence that the implementation already satisfies them.

| Event | Agreed policy | PC1 / relay-permit expectation |
|---|---|---|
| P0 STOP | Controlled stop. It must not implicitly become DISARM. | Leave PC1 permit request active. |
| Link watchdog expiry | Behave as STOP, not DISARM. The platform may later add a product-specific delayed transition to DISARM after a configurable time X while waiting for possible command/link resumption. | Leave PC1 permit request active during the STOP/wait period. Delayed DISARM is future mower policy, not part of this decision's current implementation. |
| Command lease expiry | Stop the active motion command but remain armed. A new valid command may be accepted without a new ARM, subject to the remaining controller/dispatcher rules. | Leave PC1 permit request active. |
| Scheduler overrun | Do not force PC1 LOW solely because an overrun occurred. | PC1 LOW only if the controller enters FAULT and the application executes the FAULT relay-disable path. |

### 25.1 Semantic distinction

- STOP means terminate motion through the controlled local stop path while retaining the relay permit request.
- DISARM means revoke the armed permission and explicitly request PC1 LOW.
- Lease expiry ends the current command lease and stops motion; it does not revoke the armed state.
- Scheduler overrun is a timing fault condition. Under the agreed policy it does not, by itself, revoke PC1; a resulting FAULT does.

The link-watchdog implementation currently clears `controller.armed` and `dispatcher.motion_controller_ready` while beginning a stop to SAFE_STANDBY, but does not directly disable PC1. Therefore the agreed "watchdog behaves as STOP" policy is specifically about not issuing the DISARM/relay-disable action and retaining PC1 permit; it does not mean that the existing controller's internal `armed` flag remains set. This distinction must remain explicit in future contracts and tests.

The lease-expiry implementation currently stops to STOPPED without clearing `armed` or dispatcher readiness. This matches the agreed armed-state policy at source level, but needs a targeted test that checks the full transition and subsequent command acceptance.

The scheduler-overrun path currently calls controller DISARM, but does not directly disable PC1. Under this policy, that is acceptable only if the stop completes without FAULT; if FAULT is entered, the application FAULT path must request PC1 LOW. The name DISARM in the controller call must not be used to imply that the relay permit was actually revoked in this branch.

### 25.2 Required tests derived from the decisions

1. P0 STOP while PC1 is requested HIGH: controller executes controlled stop; PC1 request remains HIGH.
2. Link watchdog expiry while PC1 is requested HIGH: controller executes controlled stop to SAFE_STANDBY; PC1 request remains HIGH.
3. Lease expiry while MOVING: controlled stop reaches STOPPED; controller remains armed and ready; PC1 request remains HIGH; a subsequent valid command is accepted without another ARM, if all other prerequisites remain valid.
4. Scheduler overrun followed by successful stop without FAULT: PC1 request remains HIGH.
5. Scheduler overrun followed by FAULT: application FAULT handling requests PC1 LOW.
6. Explicit BENCH_CONTROL DISARM: controller disarms and PC1 request becomes LOW. This remains distinct from STOP and lease expiry.

### 25.3 PWM initialization wording clarification

The boot transition in section 24 uses "drive initialized / PWM carrier starts at zero duty". This must not be interpreted as the motors having started or as proof of applied motor torque.

The source-level meaning is:
- timer/PWM channel initialization and start calls are made;
- the initial compare/duty value is zero;
- the L298N control interface is initialized and attached to the traction adapter;
- zero duty means no commanded drive output at that point. The motors are expected to remain stationary.

Use the precise description **"PWM interface started with zero duty; traction output initialized but no drive command applied"**. The runtime flag `drive_started` indicates software/platform initialization success, not wheel motion, motor rotation or physical drive-stage validation.

No source code or runtime contract was modified by recording this policy. The next implementation step is to add a HAL-independent application-policy seam and tests for the transitions above, then reconcile the live protocol/handoff contracts. Do not silently change the current firmware until those tests expose the exact delta.


## 26. HAL-independent relay-permit policy seam (2026-12-19)

Status: `IMPLEMENTED` (shared policy module and firmware call sites added); host-test execution and target build remain pending CI.

### Files added

- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_relay_permit_policy.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_relay_permit_policy.c`
- `docs/STM32_INTEGRATIONS/test_robot_relay_permit_policy.c`

### Integration

`robot_firmware_app.c` now supplies the policy module with two injected operations:
- enable callback delegates to `RobotEstopRelay_RequestPermit(1U, 1U)` and propagates its success/failure;
- disable callback delegates to `RobotEstopRelay_Disable()`.

The live BENCH_CONTROL ARM handler uses the shared `ARM_ACCEPTED` policy event after controller ARM succeeds. If the relay request fails, the existing controller DISARM rollback remains. Explicit BENCH_CONTROL DISARM uses the shared `DISARM` event. The motion service uses the shared `FAULT` event when the controller is in FAULT.

The policy maps:
- ARM_ACCEPTED -> ENABLE;
- DISARM and FAULT -> DISABLE;
- STOP, LINK_WATCHDOG, COMMAND_LEASE_EXPIRED, SCHEDULER_OVERRUN and ARM_REJECTED -> KEEP.

The existing relay module remains the HAL boundary. No GPIO register or HAL behavior was moved into the portable policy module.

### Test coverage and limits

The host test injects fake relay operations and checks every event mapping plus callback dispatch and invalid-policy rejection. The same policy implementation is linked into firmware and host test.

This test does not execute the full HAL-bound `FirmwareBenchControl()` handler, does not simulate controller state transitions, and does not observe physical PC1 or relay contacts. In particular:
- the policy test proves that the shared policy maps STOP/watchdog/lease/overrun to KEEP; it does not yet prove that each controller transition reaches that event in a full application-level integration test;
- ARM_REJECTED maps to KEEP, matching the current handler's no-explicit-disable behavior. If PC1 was already requested HIGH before a rejected ARM, this policy leaves it HIGH. That edge case remains a deliberate visible behavior, not a proven safety invariant;
- the FAULT callback can be invoked on every service tick while FAULT remains latched, matching the existing repeated disable request behavior.

### CI wiring

The STM32 firmware workflow now compiles and runs `test_robot_relay_permit_policy.c` with `-Wall -Wextra -Werror -pedantic`. The firmware build script automatically includes the new source because it enumerates all C files under Core/Src.

The audit branch is not in the STM32 workflow's push allowlist, so this edit alone does not guarantee an automatic run. The test and target build must be observed in an eligible workflow run or PR before marking them passed.

No motor-control algorithm, PWM configuration, controller state machine, relay electrical implementation or hardware safety circuit was changed by this seam.


## 27. Controller + relay policy transition integration test (2026-12-19)

Status: `IMPLEMENTED`; CI result pending at commit time.

Added `docs/STM32_INTEGRATIONS/test_robot_relay_controller_integration.c`. It links the production
`robot_motion_controller.c`, `robot_control_dispatcher.c`, `robot_control_link_v1.c` and the
same `robot_relay_permit_policy.c` used by firmware. Fake platform and relay callbacks provide
observable host-side outputs.

Covered transitions:
1. P0 STOP: controller enters local STOPPING path; relay policy KEEP preserves permit request.
2. Link watchdog: controller performs stop to SAFE_STANDBY; relay policy KEEP preserves permit request. Current controller semantics clear `armed` and dispatcher readiness on this event; PC1 permit remains requested. This test makes that distinction explicit.
3. Command lease expiry: controller reaches STOPPED while `armed`, dispatcher readiness and relay permit remain set.
4. Scheduler overrun: controller DISARM/stop path is exercised while scheduler-overrun policy keeps permit; a subsequent controller FAULT causes policy DISABLE.

The test does not yet verify re-acceptance of a new motion command after lease expiry, nor full application glue invocation. It verifies the current controller/policy composition at host level, not HAL GPIO or physical relay state.

The CI workflow includes this test and is enabled for the audit branch. Results must be read from the matching commit's STM32 workflow run before marking it `CONFIRMED`.



## 28. CZAR → application router → ARM → motion positive-path coverage gap (2026-12-19)

Status: `CONTRADICTION` (test naming/description overstates exercised behavior); positive-path integration remains `UNVERIFIED`.

A fresh source inspection of `docs/STM32_INTEGRATIONS/test_robot_firmware_motion_path.c` shows that the test named `test_czar_to_controller_fail_closed()` currently:

1. initializes `RobotMotionBench`;
2. initializes `RobotMotionController` with an all-zero configuration;
3. verifies that direct ARM is rejected and dispatcher readiness remains false;
4. sends a valid CZAR-framed SET_MOTION request through `CzarParser_Feed()`, `RobotMotionBench_Accept()` and `RobotMotionBench_ProcessWithTrace()`;
5. verifies that the command is not accepted and no platform apply callback occurs.

The second test verifies that a bad-CRC transaction is surfaced as a CZAR transport error and does not reach application command dispatch.

This is useful fail-closed and transport-error coverage. It does **not** exercise:
- `RobotMotionBench_SetControlHandler()` with a production-equivalent ARM/DISARM callback;
- BENCH_CONTROL ARM request/response through the CZAR parser and bench router;
- accepted HEARTBEAT followed by accepted SET_MOTION in an armed session;
- controller Step consuming the accepted command and calling the platform apply callback;
- MOTION_STATUS state/command correlation after motion;
- P0 STOP through the same full path and subsequent stop completion.

The test's fake `read_feedback()` always reports `stopped=1`; this is suitable for the existing fail-closed test but cannot model a moving-to-stopped transition. A positive-path fixture must make feedback state controllable and must keep the actual production codecs, application router, dispatcher and controller in the call chain. It must not directly set dispatcher readiness or call the controller command-apply path as a substitute for application dispatch.

### Required next test

Add a separate positive-path test rather than weakening or renaming the existing fail-closed regression. Use a nonzero, bounded supervised bench configuration matching the current firmware profile; install a test control callback that calls the real `RobotMotionController_ArmWithReason()`; feed CZAR-wrapped application messages through the real parser and `RobotMotionBench`; and observe fake platform callbacks and encoded responses.

At minimum, test:
1. valid heartbeat establishes the session heartbeat;
2. BENCH_CONTROL ARM is accepted only after the real controller checks pass;
3. SET_MOTION is accepted by the real dispatcher only after ARM;
4. controller Step applies the resulting target through `RobotMotionPlatformOps.apply_body_velocity()`;
5. a subsequent status-bearing request reports the actual controller state and active command correlation;
6. P0 STOP is accepted and starts the local stop callback independently of readiness;
7. controlled stop completes only after feedback reports stopped, not merely after a zero target is written.

Use the actual current codec constraints. In particular, STOP must encode zero linear/angular velocity and zero lease duration; do not weaken codec validation to accommodate a test helper.

### Evidence boundary

The latest checked CI at commit `5534be639229f171393759562d2c281710c24b4f` completed successfully: STM32F405 firmware build run 180 and Android build/unit-test run 654. Those results validate the tests and sources that were actually included in those runs; they do not fill the positive-path coverage gap above.

No firmware behavior was changed by this audit note. No physical motor, relay, encoder, or stop-distance behavior is inferred from host CI.


## 29. Positive CZAR motion-path test added (2026-12-19)

Status: `IMPLEMENTED`, execution `UNVERIFIED` pending matching CI evidence.

A separate positive-path scenario was added to `docs/STM32_INTEGRATIONS/test_robot_firmware_motion_path.c`.
The original fail-closed and bad-CRC tests remain in place.

The new scenario:
1. sends a valid HEARTBEAT through CZAR parser → bench accept → application router → dispatcher;
2. sends BENCH_CONTROL ARM through the same CZAR/bench path; the registered test callback invokes the real `RobotMotionController_ArmWithReason()`;
3. sends SET_MOTION through the production control-link codec and dispatcher;
4. invokes the real controller Step and checks the fake platform's applied linear/angular target;
5. sends another HEARTBEAT and checks MOTION_STATUS reports MOVING and the active command ID;
6. sends P0 STOP through the dispatcher and checks the controller starts the platform stop callback;
7. verifies STOPPING persists while fake feedback reports not stopped, then verifies transition to SAFE_STANDBY only after feedback reports stopped.

The fixture uses the bounded supervised bench controller values already present in the firmware profile: watchdog 1.5 s, stop timeout 1 s, command validity 500 ms, max linear 120 mm/s, max angular 600 mrad/s, presets 100 mm/s and 400 mrad/s, and the documented initial bench ARM exception. The fake feedback marks the platform ready and interlocks valid; this validates software routing and state transitions only.

The workflow step label was updated to describe both fail-closed and positive-path coverage. `tests/README.md` documents the test and its evidence boundary.

### Verification boundary

The source changes are committed, but no matching GitHub Actions run has yet been returned for the latest test/workflow commits. Therefore the new test is not marked PASS and the positive path remains `UNVERIFIED` until a matching workflow run completes successfully. No physical traction behavior is inferred.



## 30. Session rollover: source-level confirmation and unresolved motion-continuity hazard (2026-12-19)

Status: `CONFIRMED` for the described source behavior; runtime transition coverage remains `UNVERIFIED`.

A follow-up inspection of `robot_control_dispatcher.c` confirms the section 17 finding:

- `RobotControlDispatcher_ResetSession()` clears STOP and SET_MOTION slots, heartbeat history, command replay history and command lease.
- It explicitly preserves `motion_controller_ready`.
- It does not notify or stop `RobotMotionController`, and does not change controller state or revoke its `armed` field.
- A HEARTBEAT received in the new session resets session state and immediately establishes a fresh heartbeat timestamp/counter.
- With no active command lease after reset, `RobotControlDispatcher_IsCommandLeaseExpired()` returns false.
- The controller's link watchdog can therefore become satisfied by the first new-session HEARTBEAT while the old controller state is still MOVING. The reset itself does not force a stop.

This is not merely a missing test: it is a source-level continuity property. A new transport/session identity does not currently imply a motion stop or a new ARM boundary. It can allow the pre-session motion state to persist across a session rollover if the first accepted message is a valid HEARTBEAT and the controller remains armed/ready.

A separate, related effect is also confirmed: a pending STOP slot is cleared by `ResetSession()`. Whether the controller has already consumed the STOP determines whether a stop request survives. If STOP is still only queued in the dispatcher, the reset removes it. No session-reset hook in the inspected dispatcher invokes the controller stop path.

### Required disposition

Do not silently treat session rollover as safe-stop behavior. Before product use, the contract must choose one explicit policy:

1. **Stop-on-session-change:** session change triggers a local controller stop/disarm independently of the first new-session payload; or
2. **Session continuity:** motion may continue across a session change, but this must be an explicit, justified and tested policy with an authenticated/authorized session transition boundary.

For the current indoor bench platform, the safer testable default is to stop on session change and require a fresh ARM before accepting new motion. This is a recommendation, not an implemented behavior or user-approved policy change.

### Minimum regression tests

1. While MOVING with a live lease, change CZAR session and send HEARTBEAT first. Assert the selected stop/continuity policy.
2. While MOVING, queue P0 STOP but do not call controller Step; change session. Assert STOP is not silently lost.
3. After session change, send SET_MOTION as the first message without HEARTBEAT. Assert watchdog/lease ordering and that no stale motion is applied.
4. Verify command ID replay history resets across sessions, while stale/duplicate command IDs within one session remain rejected or replayed according to the existing contract.

No production code was changed for this finding. The proposed stop-on-session-change behavior is not yet implemented. Host CI for the positive CZAR motion-path test is separately pending after its include dependency correction; no physical stop behavior is inferred.


## 31. Dispatcher session-reset regression test (2026-12-19)

Status: test source added; CI execution pending at time of this entry.

Added to `docs/STM32_INTEGRATIONS/test_robot_control_dispatcher.c`:
`test_session_reset_clears_pending_stop_but_preserves_readiness()`.

The regression test uses the production dispatcher and Control Link C codec. It exercises this sequence:

1. Set dispatcher motion readiness.
2. Establish heartbeat in session A.
3. Queue SET_MOTION, then queue P0 STOP before the controller takes it.
4. Reset dispatcher to session B.
5. Assert that STOP and SET_MOTION slots are cleared, command lease/replay state is cleared, but `motion_controller_ready` remains set.
6. Assert watchdog is expired immediately after reset and no queued command remains.
7. Send first HEARTBEAT in session B and assert link watchdog becomes live again while readiness remains set and no new motion command/lease exists.

This test makes the section 17/30 reset behavior executable and protects against accidental reinterpretation of dispatcher reset as an implicit STOP.

Evidence boundary:
- The test confirms dispatcher state transitions only. It does not instantiate or stop a live Motion Controller and does not prove a physical motor stop.
- The separate full firmware motion-path test confirms normal command/controller flow, but this new test does not yet combine active MOVING state with a session rollover.
- The product policy for session changes remains unresolved. The test deliberately records current behavior rather than implementing a stop-on-session-change policy.

The test is compiled by the STM32 firmware workflow's existing dispatcher host-test step. Mark execution `UNVERIFIED` until the run for this commit completes successfully.


### CI wiring follow-up

The initial review found that `test_robot_control_dispatcher.c` was not listed in the STM32 workflow path filters and had no dedicated compile/run step. This meant the new regression would not be exercised by the STM32 workflow even though the file existed.

Corrected in commit `5298ad4`:
- Added the dispatcher test file to both push and pull-request path filters.
- Added a dedicated `Robot Control Dispatcher host tests` step compiling the production Control Link codec and dispatcher with the test.
- Added the local invocation and evidence boundary to `tests/README.md`.

The workflow run for this wiring/test change is required before marking the regression executed. The Android workflow is not evidence for this C dispatcher test.



## 32. Rekomendowany kontrakt odzyskiwania po utracie USB i zmianie sesji (2026-12-19)

Status: `RECOMMENDATION`; decyzja architektoniczna do przyjęcia przed implementacją. Bez zmian w kodzie produkcyjnym.

### 32.1 Dlaczego potrzebne są dwie niezależne generacje

Obecny Android Service ma licznik `rxGeneration`, który odcina stary worker RX od nowej instancji transportu. To zabezpiecza część ścieżki odbiorczej, ale nie jest pełnym identyfikatorem generacji całej transakcji:
- TX caller pobiera bieżący `transport` i wywołuje `send()`; brak wspólnego tokenu generacji przenoszonego przez cały cykl producent → scheduler → TX owner → odpowiedź;
- `MainActivity` posiada długowieczny `StreamDecoder`; jego `reset()` istnieje, ale nie jest wywoływany w ścieżce disconnect;
- callback `onUsbData()` nie przekazuje identyfikatora generacji do Activity;
- disconnect ustawia `pendingAborted` i budzi oczekującego klienta, ale sam ten sygnał nie kończy wszystkich producentów i nie dowodzi anulowania transferu OUT, który już wystartował;
- po timeout rozpoczętego OUT bufor/request pozostają własnością transportu do completion/cancel. Wynik timeoutu nie dowodzi, że STM32 nie otrzymał bajtów;
- CZAR SESSION_ID jest identyfikatorem sesji protokołu, a nie generacją fizycznego obiektu USB.

Dlatego należy rozdzielić:
1. **transportGeneration** — lokalny, monotoniczny identyfikator każdej instancji/epoki połączenia USB w Android Service;
2. **czarSessionId** — istniejący 32-bitowy identyfikator sesji protokołu CZAR, generowany ponownie dla nowej sesji aplikacyjnej.

Nie zmieniać formatu zamrożonego CZAR V1. transportGeneration pozostaje metadanymi lokalnymi Androida.

### 32.2 Normatywny przebieg disconnect

Po wykryciu detach, fatalnego błędu requestWait, overflow lub zamknięcia transportu:
1. Atomowo unieważnić aktualną transportGeneration przed zwalnianiem zasobów.
2. Przełączyć stan linku na `DISCONNECTED/INVALID`; nie przedstawiać poprzedniego stanu STM32 jako aktualnego.
3. Zatrzymać producentów IMU, heartbeat, testów automatycznych i komend ruchu dla tej generacji. Zablokować przyjmowanie nowych TX.
4. Oznaczyć wszystkie transakcje oczekujące jako przerwane z przyczyną `TRANSPORT_LOST`. Wyczyścić niewysłane kolejki i ACK-retry starej generacji.
5. Rozpocząć zamykanie transportu. Dla OUT już rozpoczętego zachować dotychczasowe zasady własności bufora i requestu aż do zakończenia/cancel; nie udawać, że timeout cofnął transfer.
6. Zresetować parser strumienia i całą korelację odpowiedzi starej generacji. Spóźnione callbacki i odpowiedzi muszą być ignorowane na podstawie transportGeneration, nie tylko porównania SESSION_ID/SEQUENCE.
7. Nie wysyłać STOP jako jedynej reakcji na fizyczny disconnect: nie ma wtedy kanału, którym można zagwarantować jego dostarczenie. Oczekiwanym zabezpieczeniem ruchu jest lokalny watchdog STM32.

STOP wywołany przez użytkownika tuż przed utratą linku pozostaje stanem `STOP_REQUESTED_UNCONFIRMED`, dopóki STM32 nie dostarczy późniejszego, skorelowanego potwierdzenia stanu. Nie wolno zamienić go w `STOPPED` na podstawie USB OUT completion ani lokalnego timeoutu.

### 32.3 Normatywny przebieg reconnect

Nowa instancja USB:
1. Otrzymuje nowy transportGeneration; stary nigdy nie jest reaktywowany.
2. Otwiera CDC i uruchamia RX/TX dopiero dla tej generacji.
3. Resetuje StreamDecoder, pending transaction, response ACK retry, sequence/replay cache po stronie Androida oraz stan parsera aplikacyjnego.
4. Generuje nowy czarSessionId i zeruje sequence dla nowej sesji.
5. Wykonuje synchronizację wyłącznie odczytową: heartbeat/status/diagnostyka zgodnie z dostępnymi komunikatami i ich rzeczywistą implementacją. Nie wysyła automatycznie ARM, SET_MOTION ani odtworzenia komend sprzed disconnect.
6. Pokazuje stan kontrolera uzyskany z aktualnej odpowiedzi STM32. Do czasu poprawnej odpowiedzi stan jest `UNKNOWN`, nie `STOPPED`.
7. Ruch może być ponownie zainicjowany dopiero po spełnieniu wymagań świeżej sesji i jawnej decyzji operatora. Brak dowodu zatrzymania blokuje wznowienie.

Nowy SESSION_ID nie jest mechanizmem uwierzytelniania. Nie należy traktować losowego 32-bitowego identyfikatora jako kontroli dostępu ani dowodu, że poprzedni właściciel sesji przestał działać.

### 32.4 Rekomendowana reakcja STM32 na zmianę sesji

Rekomendowany wybór dla obecnej platformy indoor/test: **STOP-on-session-change**, bez automatycznego DISARM/wyłączenia PC1. To utrzymuje odrębność uzgodnionej semantyki PC1:
- zmiana sesji wywołuje lokalny kontrolowany STOP;
- nie jest sama w sobie E-STOP;
- nie wyłącza PC1 tylko z powodu zmiany sesji;
- nie może pozostawić starego celu ruchu aktywnego;
- nowa sesja nie może przywrócić starego ruchu przez samo HEARTBEAT.

Ważne: nie wystarczy wywołać obecnego `RobotControlDispatcher_ResetSession()`, ponieważ funkcja czyści slot STOP/SET_MOTION i lease, zachowuje `motion_controller_ready` i nie zatrzymuje Motion Controller. Wymagana jest jedna jawna operacja na granicy aplikacji/firmware, wykonywana w deterministycznym kontekście:
- wykrycie zmiany sesji;
- unieważnienie starych komend i replay state;
- przekazanie zdarzenia do Motion Controller / lokalnego stop path;
- utrzymanie blokady przyjmowania SET_MOTION i ARM do zakończenia lokalnego stopu;
- potwierdzenie stanu zatrzymania przez istniejący feedback kwalifikujący, a nie przez samo przyjęcie żądania;
- dopiero potem ustanowienie nowej sesji sterującej i wymaganie świeżego ARM.

Nie wykonywać długich operacji ani oczekiwania na fizyczne zatrzymanie w parserze USB/ISR. Granica sesji ma zgłosić zdarzenie; lokalny scheduler/controller ma wykonać stop w swoim cyklu.

Jeżeli stop nie uzyska wymaganego feedbacku przed istniejącym limitem, wejść w FAULT według istniejącej polityki. Nie definiować tu nowych czasów ani progów. PC1 zachowuje obecną politykę FAULT/DISARM, a nie nową specjalną ścieżkę.

### 32.5 Rozróżnienie poziomów potwierdzenia

Android UI i log muszą odróżniać co najmniej:
- `TX_QUEUED`: lokalnie umieszczono żądanie w kolejce;
- `USB_OUT_COMPLETED`: zakończył się transfer OUT, bez dowodu interpretacji przez STM32;
- `CZAR_RESPONSE_VALIDATED`: odpowiedź transportowa ma poprawny CRC i korelację sesja/sekwencja;
- `APPLICATION_ACCEPTED/REJECTED`: aplikacyjny wynik komendy z MOTION_STATUS;
- `CONTROLLER_STOPPING/STOPPED/FAULT`: stan kontrolera zgłoszony przez STM32, przy czym STOPPED wymaga istniejącego lokalnego feedbacku.

Po utracie linku każda rozpoczęta komenda ruchu ma wynik niejednoznaczny, jeśli nie otrzymano aplikacyjnego wyniku. Nie wolno jej automatycznie retransmitować w nowej sesji. Dla komend nieidempotentnych obowiązuje ten sam zakaz; dla STOP można ponowić żądanie dopiero w nowej, zsynchronizowanej sesji, ale nadal nie jest ono dowodem zatrzymania bez odpowiedzi STM32.

### 32.6 Wymagane testy przed implementacją/akceptacją

Android JVM/instrumentation tests z kontrolowanym fake transportem:
1. Disconnect przed rozpoczęciem OUT: żądanie usunięte z kolejki i zakończone jako przerwane.
2. Disconnect po rozpoczęciu OUT, przed completion: stary request zachowuje własność bufora; completion nie może zatwierdzić transakcji nowej generacji.
3. Spóźniony RX/response starej generacji po reconnect: odrzucony przed korelacją i przed przekazaniem do parsera aplikacyjnego.
4. Fragment CZAR MAGIC/header z generacji A + bajty generacji B: nigdy nie tworzą wspólnej ramki; decoder resetowany na granicy generacji.
5. Disconnect podczas oczekiwania na response i podczas ACK retry: waiter zwolniony, stare ACK nie trafia do nowej kolejki.
6. Reconnect: nowy transportGeneration i SESSION_ID; brak automatycznego ARM/SET_MOTION/odtwarzania starej kolejki.
7. Activity detach/rebind bez fizycznego disconnect: nie tworzy nowej sesji transportowej ani nie resetuje działającego streamu.

STM32 host integration tests:
1. Zmiana SESSION_ID podczas MOVING z aktywnym lease wywołuje dokładnie jeden lokalny STOP.
2. HEARTBEAT jako pierwsza wiadomość nowej sesji nie przywraca starego ruchu.
3. STOP oczekujący w dispatcherze nie znika bez wywołania lokalnego stop path przy zmianie sesji.
4. SET_MOTION przed zakończeniem stopu jest odrzucany.
5. Nowy ARM przed potwierdzonym STOPPED jest odrzucany; po STOPPED może być przyjęty zgodnie z normalnymi warunkami ARM.
6. Stop timeout/utrata feedbacku prowadzi do FAULT; relay permit zachowuje już zdefiniowaną politykę.
7. Duplikaty/stare odpowiedzi i command ID z poprzedniej sesji nie są akceptowane jako odpowiedzi nowej sesji.

### 32.7 Granica tej rekomendacji

To rekomendacja architektoniczna oparta na aktualnym kodzie i kontraktach, nie opis istniejącego zachowania. Nie zmienia:
- zamrożonego formatu CZAR V1;
- priorytetów STOP/sterowanie/telemetria;
- uzgodnionej polityki PC1 dla STOP, watchdog, lease, scheduler overrun, DISARM i FAULT;
- sprzętowego watchdog/stop path;
- aktualnych limitów i timingów;
- fizycznej interpretacji USB OUT completion.

Najpierw dodać testy reprodukujące aktualne zachowanie i rekomendowane zachowanie w oddzielnych przypadkach. Następnie wprowadzać małe zmiany w STM32 i Androidzie, każdą z testem regresyjnym. Nie łączyć tej pracy z refaktoryzacją protokołu ani zmianą parametrów ruchu.


## 33. Wdrożenie ochrony generacji USB i STOP przy zmianie sesji (2026-12-19)

Status implementacji: `IMPLEMENTED`; Android CI dla aktualnego HEAD zakończone PASS (run `50519531050`). STM32 host/integration tests i pełny build zakończyły się PASS na commitcie `df8c1462` (run `50519384515`); późniejszy HEAD nie zawiera zmian firmware poza dokumentacją/Androidem. Nie oznacza to jeszcze weryfikacji na fizycznym Android USB/STM32.

### Android
- Dodano `UsbTransportGeneration`: monotoniczna lokalna generacja transportu, oddzielona od CZAR SESSION_ID.
- `ImuUsbService` rozpoczyna nową generację po otwarciu transportu i unieważnia ją przy rozłączeniu. Worker RX sprawdza generację i tożsamość obiektu transportu przed dostarczeniem danych.
- Callbacki stanu i RX przekazują generację; `MainActivity` odrzuca callbacki starszej generacji i resetuje StreamDecoder na granicy zdarzenia transportowego.
- Disconnect anuluje oczekującą transakcję, heartbeat producer, synthetic producer, opróżnia kolejkę próbek i scheduler TX oraz zatrzymuje capture.
- TX zwykłych transakcji CZAR i ACK jest związany z generacją zapisaną przed wysłaniem. Service odrzuca TX, jeśli oczekiwana generacja nie jest aktualna; stary TX nie może pobrać nowego obiektu transportu po reconnect.
- Dodano testy JVM dla monotoniczności generacji, invalidation i braku składania fragmentów ramki przez granicę generacji.

Granice:
- Testy JVM nie symulują Android UsbRequest, fizycznego detach, sterowników USB ani zachowania request.cancel()/connection.close() na konkretnym urządzeniu.
- OUT rozpoczęty przed disconnect nadal może dotrzeć do STM32. Wynik pozostaje niejednoznaczny; nie jest traktowany jako rollback.
- Testy nie zastępują testu obciążenia i reconnect na docelowym telefonie.

### STM32
- `RobotControlDispatcher_ResetSession()` wykrywa zmianę istniejącej sesji, ustawia `session_change_pending`, czyści stare sloty i lease oraz natychmiast odbiera readiness dla nowych komend ruchu.
- Pierwszy HEARTBEAT nowej sesji nie przywraca readiness.
- `RobotMotionController_ArmWithReason()` odrzuca ARM, gdy zdarzenie zmiany sesji oczekuje na obsługę.
- W cyklu motion scheduler firmware konsumuje zdarzenie i wywołuje `RobotMotionController_StopForSessionChange()`. Dla READY/MOVING uruchamiany jest lokalny stop path; aktywny STOPPING otrzymuje terminalny SAFE_STANDBY. Kontroler zostaje rozbrojony, a readiness pozostaje wyłączone.
- PC1 nie jest wyłączany tylko z powodu zmiany sesji. Zachowana jest ustalona polityka permitu: stop sesji utrzymuje permit; FAULT nadal wyłącza permit przez istniejący handler.
- Dodano test integracyjny zmiany sesji podczas MOVING: stary ruch jest zatrzymywany, ARM jest blokowany do obsługi zdarzenia, permit pozostaje aktywny, a po feedbacku STOPPED kontroler przechodzi do SAFE_STANDBY.

### Testy i CI
- Rozszerzono test dispatchera o odebranie readiness i jednokrotne zgłoszenie zmiany sesji.
- Test integracyjny korzysta z produkcyjnego dispatcher/controller i fake platform/relay.
- Końcowy commit tej serii firmware: `df8c1462` (testy STM32 run `50519384515`); Android transport-generation został następnie poprawiony do HEAD `385277d77f1b46c30103e17826a823274206d075`.
- Wcześniejsze runy zakończyły się błędami w trakcie iteracji; nie są dowodem końcowego PASS. W szczególności wykryto i poprawiono: niezmieniony symbol nazwy testu dispatchera oraz brak generacji w początkowym callbacku `setListener()`.
- Status CI dla bieżącego HEAD: Android `CONFIRMED` (run `50519531050`). STM32 firmware/integration testy: `CONFIRMED` dla ostatniego commita zawierającego zmiany STM32 (run `50519384515`); brak osobnego uruchomienia STM32 na HEAD wynika z braku zmian pasujących do path filter workflow.



## 34. Reconciliation CI i granice dowodu na HEAD 2026-12-19

Bieżący HEAD gałęzi `audit/traction-as-built-2026-12-19`: `385277d77f1b46c30103e17826a823274206d075`.
Gałąź źródłowa `work/traction-bringup-contract-2026-12-18` pozostaje bazą porównania; porównanie wykazuje 73 commity ahead, 0 behind. Zmiany audytowe pozostają na gałęzi audytowej.

### 34.1 CI

- Android workflow run `50519531050`, commit dokładnie `385277d77f1b46c30103e17826a823274206d075`: PASS. Job `android`: setup JDK/SDK/Gradle, CZAR V1 host tests oraz `testDebugUnitTest assembleDebug` zakończone sukcesem.
- STM32 workflow run `50519384515`, commit `df8c1462`: PASS. Job `build` obejmuje dispatcher, controller, pełny CZAR-to-motion path, adapter, L298N, relay policy/integration tests oraz kompilację i linkowanie STM32F405. Job `static-observer-contract`: PASS.
- Na HEAD nie ma nowego runu STM32, ponieważ po ostatnim commitcie STM32 zmiany dotyczą Androida/dokumentacji i workflow ma path filters. Nie należy opisywać tego jako ponownego builda firmware na HEAD.

### 34.2 Android test boundary

- Test `UsbTransportGenerationTest` przechodzi w Android CI.
- Plik testu znajduje się w katalogu `src/test/java/com/example/sondastm32usb/`, ale deklaruje package `com.example.stm32usbprobe`. Gradle/Javac akceptuje deklarację i test działa, lecz ścieżka katalogu nie odpowiada package. To nie jest błąd funkcjonalny wykryty przez CI, ale jest niespójnością organizacyjną do poprawienia przy porządkowaniu testów.
- Obecny test generacji sprawdza monotoniczność, invalidation i reset dekodera na granicy generacji. Nie jest testem integracyjnym Android UsbRequest ani fizycznego reconnect.
- TX rozpoczęty przed disconnect pozostaje niejednoznaczny pod względem dostarczenia. Generation token blokuje użycie nowego obiektu transportu przez stary TX, ale nie może cofnąć transferu, który już rozpoczął się na starym połączeniu.

### 34.3 STM32 session rollover test boundary

- Testy dispatchera potwierdzają zgłoszenie zmiany sesji, odebranie readiness i brak ponownego uzbrojenia readiness przez HEARTBEAT nowej sesji.
- Test integracyjny potwierdza lokalny stop kontrolera i utrzymanie permitu PC1 dla zmiany sesji podczas MOVING.
- Test integracyjny wywołuje dispatcher/controller wprost na fake platform. Nie przechodzi przez pełny `RobotFirmwareApp_Service()` i rzeczywisty scheduler/TIM2/USB ingress. Integracja zdarzenia w firmware jest zbudowana i firmware linkuje, ale pełna ścieżka app-level pozostaje `UNVERIFIED` testowo.
- Testy hostowe nie potwierdzają fizycznego zatrzymania silników, reakcji przekaźnika, NC E-STOP ani czasu zatrzymania.

### 34.4 Rozbieżności dokumentacji wymagające dalszego uzgodnienia

- README zawiera starsze akapity mówiące, że adapter nie jest inicjalizowany, L298N/PWM nie są podłączone/uruchomione i kontroler pozostaje stale fail-closed. Są sprzeczne z bieżącym `robot_firmware_app.c` oraz kontraktem BENCH CONTROL V1, które opisują aktywną inicjalizację adaptera, przyłączenie L298N, start PWM carrierów z duty=0 i niezerową konfigurację bench.
- `docs/PROJECT_STATE_AND_HANDOFF.md` nadal ma snapshot z 2026-12-17 i historyczne statusy. Nie jest wiarygodnym opisem bieżącego HEAD bez nowego snapshotu.
- ROBOT CONTROL LINK V1 zawiera historyczny opis nieaktywnego watchdog/lease/controller path. Należy zachować historię kontraktu, ale oznaczyć status implementacji w osobnej aktualizacji, bez zmiany zamrożonych pól/wire format.
- Prawidłowy bieżący opis: firmware ma zintegrowany software motion path i może przyjąć bench ARM po spełnieniu runtime checks; PWM interface jest uruchomiony z duty=0 podczas init. Nie jest to dowód ruchu, kwalifikacji sprzętu ani certyfikowanej funkcji bezpieczeństwa.

### 34.5 Status końcowy

- Android compile/unit tests: `CONFIRMED` dla HEAD.
- STM32 host tests + pełny firmware build: `CONFIRMED` dla ostatniego commit-a STM32 `df8c1462`; nie ponowione na HEAD, bo brak zmian firmware po tym commicie.
- Android USB lifecycle na fizycznym telefonie: `UNVERIFIED`.
- Pełny app-level session rollover przez rzeczywisty scheduler/USB ingress: `UNVERIFIED` testowo.
- Fizyczne traction, stop distance, relay contact feedback i safety interlocks: `UNVERIFIED` / niecommissioned.


## 35. Dokumentacyjna synchronizacja po audycie CI

Po zapisaniu sekcji 34 wykonano wyłącznie korekty dokumentacji:
- README: usunięto bieżące twierdzenie, że ruch nie jest w ogóle zintegrowany, i zastąpiono je rozróżnieniem software bench bring-up vs fizyczne commissioning.
- README: starszy opis adaptera nieinicjalizowanego/L298N niepodłączonego oznaczono jako historyczny i superseded.
- PROJECT_STATE_AND_HANDOFF: dodano snapshot bieżącego audytu i jawne odwołanie do sekcji 33-34.

Bieżący HEAD po tych zmianach dokumentacyjnych: `f5ffd6b67f405b076ad130f5d4b662d7c489eb25`. Kod Android/STM32 nie zmienił się po odpowiednich runach CI: Android PASS `50519531050`; STM32 PASS `50519384515` na ostatnim commitcie firmware. Te dokumentacyjne commity nie wymagają ponownego builda, ale nie są nowym dowodem testowym.

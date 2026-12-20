# Repository audit — 2026-12-20

**Repository:** Wiewior289/robot_motion_stack_clear_usbreq  
**Working branch:** audit/traction-as-built-2026-12-19  
**Source HEAD inspected:** 8b012205c1c51dac2d5b4b6b99ec1f1ec1e8d5b2  
**Documentation staging commit:** dfe0fac4b0ee722a6b534ba7128f772bb711cfea  
**Mode:** read-only source audit followed by documentation-only cleanup

## 1. Method and limits

The recursive Git tree was inspected at the source HEAD (607 entries, 471 blobs). README, current audit/handoff documents, protocol index, module contracts, relevant architecture/hardware documents, firmware runtime/controller/dispatcher/adapter sources, Android USB service/MainActivity/session-generation code and test documentation were inspected.

This audit does not claim that every one of the 471 blobs was line-by-line reviewed. The detailed source scope is identified below. No firmware, Android Java, protocol codec, generated CubeMX file or hardware configuration source was changed in the cleanup.

## 2. Confirmed current firmware path

The inspected robot_firmware_app.c:
- starts the relay output in its disabled state;
- starts TIM2, initializes service timing and the 1,000 µs / 250 µs motion scheduler;
- initializes TIM5 wheel capture;
- initializes RobotStm32VacuumPlatformAdapter;
- initializes L298N on TIM1_CH1 and TIM3_CH2, attaches it, then starts the PWM carriers at zero duty;
- initializes RobotMotionController with a nonzero supervised bench configuration;
- on scheduler DUE, refreshes encoder feedback, consumes pending session-change state, calls StopForSessionChange(), steps the controller, and calls the adapter traction service when the adapter/drive are started and a target is valid;
- on scheduler overrun, disarms and steps the local controller stop path.

This disproves older current-state statements that the adapter initialization, scheduler integration, L298N attachment and PWM carrier startup were absent.

## 3. Confirmed controller and dispatcher behavior

The dispatcher detects a changed CZAR session, sets session_change_pending, clears old command/lease/replay state and withholds new motion readiness. P0 STOP can be queued independently of motion readiness.

The firmware motion tick consumes session_change_pending and invokes StopForSessionChange(). The controller revokes armed/readiness state and initiates a local stop from READY/MOVING; an existing STOPPING sequence is assigned SAFE_STANDBY as terminal state. A new-session HEARTBEAT does not restore the prior motion authority.

The controller's stopped check uses platform feedback. In the current vacuum adapter this derives from never-applied initial outputs or encoder quiet qualification after output has been applied. This is software feedback, not independent zero-speed measurement.

## 4. Confirmed Android path

The inspected ImuUsbService uses a monotonic UsbTransportGeneration distinct from CZAR SESSION_ID. Transport open creates a generation; disconnect invalidates it. RX carries the generation and is rejected if its generation or transport object is stale. USB OUT submission checks the expected generation.

MainActivity resets its decoder on transport state changes, rejects stale RX callbacks, aborts pending transactions and clears queues/producers/ACK retry state on disconnect. Manual ARM/DISARM and motion commands are scheduled through the application TX owner.

The UsbTransportGeneration host test covers begin/invalidation and decoder reset at a generation boundary. It does not model Android UsbRequest cancellation/close, physical detach or an OUT transfer already in flight.

## 5. Confirmed safety limitation

The production relay-enable callback currently calls RobotEstopRelay_RequestPermit(1U, 1U). The adapter's interlocks_ok is computed from drive attachment/start and software output/traction fault flags. The inspected path therefore does not demonstrate independent physical E-STOP or interlock input validation.
The board map assigns PC13 as LOCAL_ARM_BTN, but the inspected application runtime does not read or debounce PC13; the local ARM button path is mapped but NOT IMPLEMENTED in the current runtime. Android BENCH_CONTROL is the implemented bench ARM/DISARM path.

The accepted ARM handler applies the relay-permit policy after controller acceptance. PC1 is a request output, not contact feedback. The physical NC E-STOP power break is a separate hardware path and has not been physically qualified in the evidence reviewed here.

This must remain a named open safety gap. Do not silently relabel software readiness as physical safety interlock status.

## 6. Documentation drift found

- README referred to info/ raw logs, but info/ was deleted by the source HEAD commit 8b012205; the tree contains no info/ directory.
- PROJECT_STATE_AND_HANDOFF.md still declares an audit snapshot dated 2026-12-17 and contains old chronology/status.
- REPOSITORY_AUDIT_2026-12-17.md audits another branch/HEAD and predates the current live traction runtime.
- ROBOT_MOTION_DATA_PATH, MODULAR_MOTION_CONTROLLER, STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER and STM32_LOCAL_AUTONOMY_AND_ESTOP retain current-state paragraphs claiming adapter/scheduler/PWM or ARM integration is absent.
- ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT still describes the manual console UI as not implemented, whereas the Android MainActivity contains manual direction and bench ARM/DISARM controls. The event engine and production telemetry are still separate future stages.
- protocol/README.md mixes the normative wire registry with stale implementation-status claims. Protocol path/layout authority must not depend on volatile source status.
- BENCH_CONTROL_V1.md incorrectly says accepted ARM does not assert PC1, while the firmware applies the relay-permit policy after ARM acceptance.
- The previous audit's “current HEAD” identifier has aged; historical CI records remain valid only for the exact commit/run they name.

## 7. Documentation staging performed

The following 23 documents were moved without content edits into docs/_buffer_2026-12-20/ for reconciliation and later archival:

- PROJECT_STATE_AND_HANDOFF.md
- REPOSITORY_AUDIT_2026-12-17.md
- architecture/ANDROID_USB_CDC_QUEUE_LATENCY.md
- architecture/MODULAR_MOTION_CONTROLLER.md
- architecture/NOTATKA_STM32_HARDWARE.md
- architecture/REPOSITORY_LAYOUT.md
- architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md
- architecture/ROBOT_MOTION_DATA_PATH.md
- architecture/ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT.md
- architecture/ROBOT_TEST_PLATFORM_HARDWARE.md
- architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md
- architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md
- architecture/TRACTION_BRINGUP_AND_OPERATOR_CONSOLE_CONTRACT_2026-12-18.md
- STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md
- STM32_ACTUATOR_CONTROL_IMPLEMENTATION.md
- STM32_DIFFERENTIAL_DRIVE_CONTROL.md
- STM32_DRIVE_PRESET_AND_EVENT_POLICY.md
- STM32_L298N_DRIVE_ADAPTER.md
- STM32_PROVISIONAL_TEST_TIMING_PROFILE.md
- STM32_WHEEL_ENCODER_CAPTURE.md
- STM32_WHEEL_STARTUP_ACQUISITION.md
- STM32_INTEGRATIONS/README.md
- STM32_INTEGRATIONS/ROBOT_MOTION_PAYLOAD_V1_HANDOFF.md

The copy-forward/move commit is dfe0fac4b0ee722a6b534ba7128f772bb711cfea. The pre-cleanup state is also preserved on backup/audit-traction-as-built-2026-12-20-before-doc-cleanup.

## 8. Scope not audited as current implementation

The Android YOLO/NCNN/Vulkan performance documentation, generated CubeMX project internals outside the reviewed runtime sources, all sensor-fusion mathematics, all peripheral backend code and full hardware wiring were not comprehensively re-audited in this pass. They remain outside the scope of the new motion/control status claims unless separately cited.

## 9. Conclusion

The source has advanced beyond the previous architecture status descriptions: traction control is integrated into the STM32 service schedule, and Android bench control/session-generation logic is present. The project is still not physically commissioned. The next engineering work should be based on the canonical contracts and the open evidence gates, not the historical status statements that have now been staged.

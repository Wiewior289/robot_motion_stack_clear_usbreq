# Project state and handoff

**Audit date:** 2026-12-15  
**Audited base:** `feature/stm32-test-platform-adapter-v1`  
**Base commit:** `220f81891b91f88252796066bb76efab9877acd5`  
**Initial reconciliation HEAD:** `c59c177fa2c9b7026ee56fba4c4d8788dae605ce`  
**Audit branch:** `work/repository-contract-audit-2026-12-15`  
**Document role:** factual handoff snapshot. It does not replace protocol contracts, hardware contracts or test fixtures.

> Read this file before continuing implementation or changing a contract. It records the distinction between code that exists, code on the active runtime path, on-target evidence and hardware commissioning. Do not promote a proposal to a requirement by copying it into code.

## 1. Evidence and status vocabulary

Use these labels in documentation and handoffs. A status applies to a specific capability, not to an entire module.

| Label | Meaning |
|---|---|
| `PROPOSAL` | Discussed or documented as a possible design. Not a binding interface or implemented behavior. |
| `DECIDED` | Explicitly agreed requirement. The decision source and scope must be linked. |
| `FROZEN` | Normative interface/format. Changes require an additive version or an explicit migration decision. |
| `IMPLEMENTED` | Source code exists. This alone does not mean it is called by the firmware/application. |
| `HOST_TESTED` | A host-side test exists and was run successfully in a recorded test result. A test source file alone is not proof of a recent passing run. |
| `INTEGRATED` | The implementation is called from the actual application/runtime path. |
| `VERIFIED_ON_TARGET` | A recorded test was performed on the named physical target and the evidence is linked. |
| `COMMISSIONED` | Physical wiring, polarity, limits, feedback and acceptance criteria have been measured and approved for the stated operating envelope. |
| `SUPERSEDED` | Historical information. Kept for traceability, but must not be used to implement current behavior. |

Do not use an unqualified word such as “done”, “supported” or “verified” where the distinction above matters.

## 2. Current repository boundaries

The repository is one source-control unit, not one executable.

- `modules/`: reusable, transport-independent or platform-independent logic.
- `integrations/`: Android applications and target-specific firmware integrations.
- `protocol/`: normative transport, common application header/core payload, control-link and platform-telemetry contracts plus literal golden vectors.
- `docs/architecture/`: responsibility boundaries and system-level integration plan.
- `docs/measurements/` and `info/`: measurements and raw evidence. Preserve raw evidence; put interpretations in documentation.
- `tests/`, test sources under modules, and `.github/workflows/`: verification sources and CI.

Do not move CubeMX-generated sources, change the `.ioc`, or reorganize integration projects as a documentation-only cleanup.

## 3. Verified implementation snapshot

The table describes the audited source tree. “Implemented” does not mean commissioned.

| Area | Audited state | Important boundary |
|---|---|---|
| CZAR V1 transport | `FROZEN`; C framing/parser and Android transport implementation exist | CZAR payload is opaque. Do not merge application semantics into the transport parser. |
| Robot Motion payload V1 | Java and C codecs and payload golden-vector files exist | Keep codecs independent of USB/CZAR. Verify both codecs against literal fixtures; do not generate fixtures from the codec under test. |
| Android IMU acquisition | Reusable `android_imu_probe` module exists; Motion Probe and USB Probe consume the acquisition functionality in separate applications | Requested sensor periods are not measured event cadence. Preserve event timestamp, callback timestamp and delivery delay separately. |
| Android USB CDC | Current USB Probe transport uses `UsbRequest`, not the old `bulkTransfer()` implementation | One IN request, one TX owner, one completion dispatcher calling `requestWait()` for IN and OUT; RX completion delivery is separate. |
| Android TX scheduling | Bounded control and telemetry queues exist in the USB Probe; STOP has a dedicated priority slot | STOP can preempt queued work, not an item already owned by the TX worker or a USB transfer already in flight. |
| Android HEARTBEAT / STOP / SET_MOTION producers | Producer and response-correlation paths exist in the USB Probe | They exercise host scheduling and transport. They do not make the running STM32 motion path executable. |
| STM32 USB/CZAR/IMU bench path | README and firmware baseline record a physical-board test on 2026-12-14 | This evidence validates the diagnostic USB/IMU/result path, not motor motion or physical stopping. |
| STM32 control dispatcher | Module and bench routing exist: heartbeat freshness, command freshness/replay protection, P0 STOP, P1 motion slot and lease/watchdog state | The running firmware does not mark the motion controller ready. A dispatcher API is not a motor executor. |
| STM32 RobotMotionController | Portable state machine and platform-ops interface exist | It is not instantiated/stepped by the current firmware application. |
| PWM and L298N low-level drivers | STM32 PWM primitive and signed-duty L298N driver exist | They are not instantiated in the active firmware application. Binding/configuring a timer is not permission to energize a motor. |
| Wheel pulse capture and speed estimate | TIM5 CH1/CH2 capture and atomic left/right snapshot with TIM2 sample timestamp; age-qualified estimator and per-wheel direction epoch are consumed by the vacuum adapter; host tests exist. | Single-channel optical inputs infer direction from applied H-bridge state; no-edge/stale is not physical STOP. Adapter is not yet in the firmware runtime. |
| Differential kinematics and wheel PI | Adapter computes left/right targets and runs separate PI states only with valid dual-wheel feedback; host tests cover target and PI gating | Signed duty requests are not yet applied to L298N; startup acquisition, output sequencing and tuning remain incomplete. |
| Peripheral command manager | Generic command/replay/lease/interlock/readback manager exists; the bench routes PERIPHERAL_COMMAND and emits PERIPHERAL_STATUS | The default bench backend reports channels unavailable. No physical peripheral output is enabled by that backend. |
| INA226 | Hardware allocation is documented | No INA226 acquisition/driver path was found in the active STM32 firmware tree during this audit. |
| Event procedure engine | Not found as an integrated production state machine | Detector output is not an actuator procedure. Event execution is a later stage. |
| YOLO11 | Separate Android Camera2/AHardwareBuffer/NCNN/Vulkan test application exists | Its legacy STM32 packet builder is not connected to a transport. YOLO is not integrated into the canonical USB/CZAR control path. |

### 3.1 Actual data paths

Current diagnostic data path:

```text
Android SensorManager
  -> android_imu_probe
  -> USB Probe sample/batch handling
  -> Robot Motion payload V1 codec
  -> Android TX scheduler / single TX owner
  -> UsbRequest bulk OUT
  -> CZAR V1
  -> STM32 USB CDC RX ring / CZAR parser
  -> RobotMotionBench / payload codec / detector
  -> MOTION_RESULT
  -> CZAR V1 / USB CDC IN
  -> Android response decoder / diagnostics
```

This path is separate from the unfinished motion execution path:

```text
MOTION_COMMAND or DRIVE_PRESET
  -> RobotControlDispatcher
  -> [NOT CONNECTED IN ACTIVE FIRMWARE]
  -> RobotMotionController
  -> RobotMotionPlatformOps
  -> STM32F405 platform adapter
  -> encoder feedback + differential kinematics + wheel PI
  -> L298N driver + measured feedback
```

The current firmware deliberately rejects motion execution while controller readiness is false. Do not change that gate merely to make a command return ACCEPTED.

Peripheral path:

```text
PERIPHERAL_COMMAND
  -> RobotMotionBench
  -> RobotPeripheralController
  -> default bench callbacks: unavailable / UNKNOWN / rejected
```

A physical backend must replace the unavailable callbacks only after its mapping, polarity, feedback and interlocks are commissioned.

## 4. Hardware capability and mapping baseline

The current hardware contract describes the first test platform as a differential-drive vacuum-robot chassis. It is not the later mower platform. Do not reuse mower blade/ESC assumptions in this adapter.

### 4.1 Logical MOSFET channels

The hardware contract assigns the four-channel module as follows:

| Module channel | Logical function | Current software representation |
|---|---|---|
| CH1 | Main brush | Actuator ID 1 |
| CH2 | Both side-brush motors connected in parallel | One logical actuator, ID 2 |
| CH3 | Vacuum | Actuator ID 3 |
| CH4 | Not used for E-STOP | Actuator MOSFET module is powered directly from 4S1P; relay module is powered from USB-side +5 V and PC1 drives S directly |

There are three logical peripheral actuators, not four independently controllable motors. The side-brush pair has one command/state and switches together. Do not create left/right software controls for this physical CH2 arrangement.

### 4.2 Current CubeMX allocation (not proof of physical commissioning)

The firmware baseline records these current project allocations:

| MCU signal | Current project allocation |
|---|---|
| PA11 / PA12 | USB FS DM / DP |
| PB10 / PB11 | I2C2 SCL / SDA |
| PB12–PB15 | L298N traction direction GPIOs |
| PA8 / TIM1_CH1 | PWM |
| PA7 / TIM3_CH2 | PWM |
| PC6 / TIM8_CH1 | PWM |
| PA0 / TIM5_CH1 | Left single-channel wheel pulse input |
| PA1 / TIM5_CH2 | Right single-channel wheel pulse input |
| PC0 | Shared side-brush enable label |
| PC1 | `ESTOP_RELAY_EN` direct 3.3 V logic command to relay-module S input; onboard Q1 drives coil |
| PC2 | Main-brush enable label |
| TIM2 | 1 MHz application timebase |

These are generated-project allocations. They are not a substitute for checking the assembled connector wiring, electrical polarity, board topology, current/thermal limits and actual waveforms. The hardware contract still describes physical pin-map commissioning as outstanding. A prior proposal in `NOTATKA_STM32_HARDWARE.md` differs from the current `.ioc`; do not wire from that proposal.

### 4.3 Current monitor allocation

The accepted logical INA226 assignments are `0x41` (A1=GND, A0=VS) for main-brush current and `0x44` (A1=VS, A0=GND) for vacuum-motor current. Traction and side-brush current channels are not assigned. The R100 shunt range is documented as approximately ±0.8192 A at the INA226 shunt input; verify actual current and resistor dissipation before using any threshold.

INA226 is supervisory measurement, not a fast hardware short-circuit trip. Branch protection and physical isolation must not depend solely on the I2C measurement path.

## 5. Contract status and known reconciliation work

### 5.1 Transport and application contracts

- `protocol/CZAR_V1.md` is the canonical frozen transport envelope. Its payload remains opaque to CZAR.
- `protocol/ROBOT_MOTION_PAYLOAD_V1.md` is the separate application payload contract. Keep its Java and C codecs independent of transport.
- `protocol/ROBOT_CONTROL_LINK_V1.md` defines HEARTBEAT, MOTION_COMMAND/MOTION_STATUS, DRIVE_PRESET and PERIPHERAL_COMMAND/PERIPHERAL_STATUS. `protocol/PLATFORM_TELEMETRY_V1.md` separately defines the polled telemetry pair 0x15/0x16. Wire contracts are defined; runtime integration and telemetry codecs remain incomplete.
- VISION_EVENT (0x20) remains a proposal/reserved type; no complete body contract, codecs, golden vectors or active producer/consumer path exist. Do not transmit it.
- CZAR transport ACK confirms transport response receipt; it is not application command acceptance and is not physical stop completion.

### 5.2 Contract reconciliation status after the 2026-12-15 documentation pass

The following conflicts were reconciled in the current work branch:

| Area | Reconciliation |
|---|---|
| Application message registry | `ROBOT_MOTION_PAYLOAD_V1.md` now lists control messages defined by `ROBOT_CONTROL_LINK_V1.md` and telemetry messages defined by `PLATFORM_TELEMETRY_V1.md`. The common header and original IMU_BATCH/MOTION_RESULT bodies remain unchanged. |
| Telemetry | Added `PLATFORM_TELEMETRY_V1.md` with request 0x15 / response 0x16 and a 72-byte response body; added literal payload vectors. C/Java codecs and runtime routing remain outstanding. |
| Transport ownership | Control-link docs now describe the active UsbRequest implementation, one TX Owner and one completion dispatcher. The old bulkTransfer latency note is explicitly historical. |
| Android console | The manual-control UI is an additional tab in the existing USB Probe app, not a separate APK or a second USB writer. |
| ARM | No Android ARM command. First-stage re-arm is a deliberate local operator reset/re-arm action; physical control is allocated to the WeAct onboard USER KEY on PC13 (`LOCAL_ARM_BTN`, active HIGH, input with pull-down); firmware integration remains pending. Reset/re-arm never resumes motion automatically. |
| E-STOP | PC1 connects directly to the Songle relay module S input; the onboard Q1 drives the coil. Module + is fed from USB-side +5 V through the physical NC E-STOP, module - is common GND, and MOSFET CH4 is unused. The external-transistor-stage proposal is superseded. |
| Feedback terminology | The first platform uses single-channel optical pulse sensors, not quadrature/Hall feedback. Direction is inferred from H-bridge command. INA226 assignments cover main-brush and vacuum current only; no traction-current channel is assigned. |

Remaining documentation review items:

| File / area | Remaining work |
|---|---|
| `docs/architecture/NOTATKA_STM32_HARDWARE.md` | Historical proposal only; retain as evidence and ensure its superseded status remains unmistakable. |
| `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md` | Roadmap refreshed; continue keeping its snapshot metadata aligned with the current handoff and physical commissioning status. |
| `modules/robot_motion_payload/MODULE_CONTRACT.md` | Telemetry codec responsibility is documented; implementation and tests remain pending. |
| Protocol implementation | Add C/Java codecs and independent tests for 0x15/0x16 using the literal vectors. |
| Fault registry | `FAULT_FLAGS` remains an opaque aggregate mask; its bit meanings need one canonical registry before the Android UI assigns labels. |

### 5.3 Legacy/proposal sources

- `docs/architecture/NOTATKA_STM32_HARDWARE.md` is a supporting hardware note. The current CubeMX allocation and firmware pin map are authoritative in `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md`; resolve any discrepancy against the live `.ioc` and the current hardware contract.
- The old YOLO `STM32UartProtocol.kt` builds an AA55/CRC16 packet, but the inspected `sendToSTM32()` path does not write that packet to a USB/UART transport. Current callers pass `eStop=false`. This is not an active vision transport or emergency-stop path.
- The two YOLO project copies are nearly identical: 56 of 59 paths have identical blob hashes; only `MainActivity.kt`, `TelemetryServer.kt` and `dashboard.html` differ. Treat them as two maintained variants until their intended relationship is decided. Do not delete one by filename alone.

## 6. Safety boundaries that must remain explicit

1. A successful USB transfer or CZAR ACK is not proof that STM32 accepted or executed a motion command.
2. A MOTION_STATUS ACCEPTED result is not proof that wheels physically stopped.
3. The current dispatcher STOP slot is not a physical emergency stop because no active MotionController/platform adapter consumes it.
4. The current firmware app does not instantiate the L298N driver or start motor PWM for movement.
5. The current peripheral backend rejects all actuator channels as unavailable.
6. No INA226 acquisition/threshold path was found in the active firmware.
7. SUPERSEDED: MOSFET CH4 relay-coil switching. Current path is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. The relay NO power contact disconnects the battery feed to MAINBOARD; STM32 remains powered from Android USB. The physical NC E-STOP contact interrupts relay energization independently of MCU.
8. YOLO must not be treated as a safety dependency or as a source of physical STOP until a versioned vision message, freshness semantics, transport path and STM32-local action policy are specified and tested.
9. Do not enable outputs by setting dispatcher readiness true. Readiness must follow a commissioned adapter with valid, age-qualified feedback and interlocks.

## 7. Implementation order

Use the staged order already present in `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`. This handoff clarifies the exit gates; it does not invent a replacement architecture.

### Stage 0 — Reconcile contracts and hardware capability

- Keep the contract registry synchronized: CZAR V1 transport; ROBOT MOTION V1 common header/core messages; ROBOT CONTROL LINK V1 control/peripheral messages; PLATFORM TELEMETRY V1 poll/response. Update the registry and golden vectors with every additive message.
- Keep historical proposals `SUPERSEDED`; do not copy old pin, transport or relay assumptions into active contracts.
- Freeze the actuator MOSFET channels: CH1 main brush, CH2 side-brush pair, CH3 vacuum. CH4 is not used for E-STOP; retain one logical side-brush actuator.
- Verify the assembled-board wiring and connector mapping against the schematic and the current `.ioc`.
- Record active polarity, logic levels, motor-driver/MOSFET topology, PWM capability and branch protection. Preserve USB, I2C2 and TIM2 allocations.
- Keep traction and peripheral outputs unavailable.

**Exit gate:** there is one reviewed mapping from logical channels to MCU pins/connectors, with unknown electrical values explicitly marked unresolved. No guessed polarity or current limit.

### Stage 1 — Complete the STM32F405 motion platform adapter

- Use the existing TIM5 pulse-capture module; add age/validity logic and a wheel-speed estimator from pulse count/period.
- Establish zero-speed/stale-signal semantics. No pulse edge must not automatically become valid zero speed.
- Calibrate counts/revolution and rolling circumference on the assembled wheels.
- Use the existing differential kinematics and integer PI primitives.
- Implement adapter feedback through `RobotMotionPlatformOps`.
- Bind the existing L298N driver only after its actual pin mapping and polarity are confirmed.
- Implement non-blocking coast/quiet/deadtime direction reversal and fault behavior.
- Keep the adapter HAL/pin-specific; do not put GPIO numbers or L298N details into the portable controller.

**Exit gate:** adapter host tests pass; hardware tests begin with motor power isolated, then one wheel lifted and current-limited; feedback age, direction inference, coast/brake and stop behavior are measured. No chassis operation yet.

### Stage 2 — Integrate RobotMotionController into firmware

- Instantiate the controller and adapter in static firmware-owned storage.
- Keep ARM out of the Android protocol. The local input is PC13 `LOCAL_ARM_BTN` on the WeAct onboard USER KEY. The `.ioc` assignment exists; firmware debounce, edge qualification and ARM invocation remain pending. Current `RobotMotionController_Arm()` rejects `FAULT` and no fault-clear API exists, so fault acknowledgement/recovery must be designed separately. A reset/re-arm must not resume motion automatically.
- Call `RobotMotionController_Step()` from the measured deterministic service schedule.
- Connect dispatcher readiness/status to controller/adapter validity, not a hardcoded success flag.
- Exercise command freshness, replay rejection, lease expiry, heartbeat timeout, STOP priority, disarm and fault latch.
- Keep outputs disabled on invalid/stale feedback or failed interlocks.

**Exit gate:** command-to-controller-to-adapter path is measured with wheels lifted; STOP/watchdog produces a locally measured stop; no implicit arming or restart.

### Stage 3 — Commission peripheral hardware and current supervision

- Implement hardware callbacks for Main brush (CH1), Side-brush Pair (CH2) and Vacuum (CH3). CH4 has no E-STOP role.
- Keep the side-brush pair as one logical actuator; CH4 is not allocated to E-STOP.
- Implement truthful availability, interlock, set and readback behavior.
- Add INA226 `0x41` main-brush and `0x44` vacuum acquisition with sample validity/age, calibration, filtering and channel-specific overload policy.
- Do not claim traction or side-brush current feedback without hardware and a data path; vacuum current is assigned to INA226 `0x44`.
- Treat INA226 as supervisory sensing, not the independent fast protection path.

**Exit gate:** each logical channel has verified OFF/ON/PWM behavior as applicable, truthful readback, local lease/interlock handling, measured current range and independent branch protection.

### Stage 4 — Build the Android operator console and close telemetry runtime

- Add motion control as a separate tab in the existing USB Probe app. Reuse its USB session, service, scheduler, TX Owner and response dispatcher; do not create a second writer or USB connection. Keep Motion Probe and YOLO apps separate.
- Reuse the canonical CZAR V1 transport owner and transport-independent codecs.
- Add/finish Android producers and UI for DRIVE_PRESET and PERIPHERAL_COMMAND using the reconciled contracts/codecs; route all traffic through the existing scheduler and single TX Owner.
- Implement C/Java codecs and tests for PLATFORM_TELEMETRY_REQUEST (0x15) and PLATFORM_TELEMETRY (0x16) against the literal vectors.
- Implement a coherent STM32 telemetry snapshot producer and the correlated P2 poll/response path. Polling must never delay P0 STOP or P1 control/heartbeat.
- Display transport completion, application acceptance and physical execution as separate states.
- Display the fields defined by PLATFORM_TELEMETRY V1 with validity and age. Show INA226 current/peripheral state as unavailable until their own telemetry fields and acquisition paths exist. Map controller-owned FAULT_FLAGS bits using `protocol/ROBOT_FAULT_FLAGS_V1.md`; show platform-adapter bits as raw values until the active adapter contract allocates them.
- Keep one TX owner and the existing completion ownership rules.

**Exit gate:** manual control, STOP priority, telemetry correlation/freshness, lease expiry and reconnect pass on a constrained test setup; no value is shown as valid without source feedback.

### Stage 5 — Implement STM32-local event procedures

- Define a complete event/action table from agreed project requirements and existing tests.
- Separate sensor candidate, confirmation, classification, latch/rearm and action execution.
- Correlate IMU with active motion, encoder/current feedback and platform interlocks.
- Use bounded non-blocking procedure phases, explicit preemption, timeout, cancellation and safe terminal state.
- A procedure may not bypass interlocks, restart after a fault, or resurrect an expired command lease.
- Keep all final decisions and execution local to STM32.

**Exit gate:** deterministic host replay plus injected STOP/fault/communication loss tests; then controlled hardware validation with observable phase and feedback records.

### Stage 6 — Integrate YOLO/vision observations

- Keep the current YOLO detector independent while manual platform control is commissioned.
- Define VISION_EVENT completely: class/track, confidence, coordinate frame, capture timestamp, observation age, sequence/loss policy and stale-data rejection.
- Implement the same contract in the Android producer and STM32 consumer, with golden vectors and tests.
- Route vision through the existing priority scheduler and one TX owner. Vision must never starve STOP/HEARTBEAT.
- Vision observations are not direct actuator commands. STM32 owns the final state, interlocks and action.

**Exit gate:** measured vision freshness and bounded latency under full IMU/control load; local safe behavior when the camera, YOLO process or Android link disappears.



- Keep the current YOLO detector independent while manual platform control is commissioned.
- Define VISION_EVENT completely: class/track, confidence, coordinate frame, capture timestamp, observation age, sequence/loss policy and stale-data rejection.
- Implement the same contract in the Android producer and STM32 consumer, with golden vectors and tests.
- Route vision through the existing priority scheduler and one TX owner. Vision must never starve STOP/HEARTBEAT.
- Vision observations are not direct actuator commands. STM32 owns the final state, interlocks and action.

**Exit gate:** measured vision freshness and bounded latency under full IMU/control load; local safe behavior when the camera, YOLO process or Android link disappears.

## 8. Required verification inventory

Before declaring a stage complete, link:
- exact commit SHA;
- exact build/test command and result;
- test target (host, Android emulator/device, STM32 target);
- physical hardware revision and wiring/configuration used;
- raw logs/CSV or measurement reference;
- known limitations and remaining commissioning values.

At the earlier repository audit, no status checks or workflow runs were returned and the work branch was not included in the observed push filters. CI status and branch filters were not re-queried during this documentation-only contract reconciliation pass. Do not claim current CI is green from the existence of workflow files; recheck before treating CI as a gate.

## 9. Repository cleanup policy

- The 51 tracked STM32 `.bak` snapshots were removed in the audit branch after the explicit cleanup decision. Their removal is recorded in the branch diff; do not restore them as active source files.
- Do not deduplicate all identical blobs mechanically. Some are intentional Gradle wrappers, mirrored protocol notes or model assets.
- Keep the two YOLO project variants separate until the three changed files and their intended purpose are reviewed.
- Treat `android/debug.keystore` as a debug artifact only; never use it as a production signing identity.
- Do not change generated CubeMX files, the `.ioc`, timer allocation or pin mapping without a dedicated hardware review and a separate commit.

## 10. Handoff procedure for any LLM/code session

At the start of every session:

1. Read this file and the root README.
2. Read the canonical contract(s) for the module being changed and their golden vectors.
3. Read the relevant module/hardware contract and the current implementation file(s).
4. Check the current branch, HEAD, worktree/working changes, and relevant CI/test status.
5. Confirm that the proposed change is not already implemented under another module or branch.
6. State the target behavior, exact files to change, dependency boundary and acceptance tests before editing.

Before ending or handing off a session, update this file with:
- current commit SHA and branch;
- files actually changed;
- commands actually run and their results;
- tests not run;
- decisions made (with source);
- open questions and next exact task.

Do not write a planned change as completed. Do not leave an agreed decision in a “proposal” paragraph. Move resolved proposals to the canonical contract/decision record, then remove or mark the old proposal as superseded.

---

**Audit limitation:** this is a repository/source audit of the stated commit and selected architecture, protocol, hardware and integration files. It is not a fresh local build, a physical hardware test, a complete line-by-line audit of every source file, or approval to energize hardware.


## 11. Hardware-map update and E-STOP relay

The 2026-12-15 hardware allocation is the accepted production logical pin/channel map for the current test platform. PC1 is allocated as `ESTOP_RELAY_EN`. Current firmware uses PC1 as the relay permit output. The `.ioc` now additionally assigns PC13 as `LOCAL_ARM_BTN`, using the WeAct onboard USER KEY. The pin is configured as an input with pull-down; the application does not yet sample/debounce it or connect it to `RobotMotionController_Arm()`. No runtime path currently uses the button to request relay energization.

Physical E-STOP architecture: a normally-closed E-STOP contact must interrupt the relay coil circuit independently of the MCU. Relay de-energized is the default power-off state. A normally-open power contact interrupts the battery feed to MAINBOARD. STM32 remains powered independently from Android USB. The contact topology, DC rating, motor inrush/stall capability, coil driver, flyback suppression, external PC1 pull-down and actual N-MOSFET output topology must be reviewed before connecting power. PC1 is a permit request, not physical contact feedback and not a certified safety function.

### INA226 address records

The hardware contract records two address strap configurations on I2C2 PB10/PB11:
- A1=GND, A0=VS (A0 jumper): 7-bit address `0x41`.
- A1=VS, A0=GND (A1 jumper): 7-bit address `0x44`.

Accepted logical assignment is INA226 `0x41` (A1=GND, A0=VS) = main-brush current and INA226 `0x44` (A1=VS, A0=GND) = vacuum-motor current. Physical module straps and I2C scan must still be checked before firmware address constants are committed.

## 12. Local autonomy and command/event responsibility

Android is a supervisor/operator and sensor/vision producer, not a motor-level controller. It sends bounded, versioned requests and timestamped observations. It does not write GPIO, PWM, direction pins or relay outputs directly.

STM32 owns command validation, session/sequence/replay checks and lease expiry; the local command-to-action table and state transitions; deterministic motion control, encoder feedback and local current supervision; local E-STOP/relay permission, watchdog and fault latch; event confirmation, procedure execution, preemption and safe terminal state; and safe behavior when USB/Android disappears.

The intended pipeline is:

```text
Android sensors / YOLO / operator
  -> timestamp + sequence + validity
  -> bounded priority scheduler
  -> one USB TX owner / UsbRequest completion dispatcher
  -> USB CDC / CZAR V1 framing, CRC and transaction ACK
  -> STM32 parser + bounded ingress
  -> ROBOT CONTROL LINK V1 validation / session / sequence / lease
  -> local command/event table
  -> deterministic STM32 state machine
  -> motion controller / platform adapter / peripheral controller
  -> local GPIO/PWM/relay/driver actions
  -> feedback, status and timestamped telemetry
```

CZAR ACK means transport transaction receipt only. Application ACCEPTED means the local dispatcher accepted a request only. Neither proves physical motion or physical stop. Physical STOP completion must be based on local outputs and measured wheel state.

When Android link is lost, STM32 does not wait for Android to decide what to do: command leases expire locally, traction command is invalidated, outputs transition to the locally defined safe state, peripheral leases expire, and the fault/stop state remains latched until the explicit local recovery/ARM procedure succeeds. No automatic re-arm or continuation from a stale command is allowed.

The detailed policy table, service priority model and implementation stages are maintained in `docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md`.


## 13. Accepted production hardware decisions (2026-12-15)

| Item | Accepted allocation / behavior |
|---|---|
| PC0 -> MOSFET CH2 | Both side-brush motors in parallel, one logical actuator |
| PC1 `ESTOP_RELAY_EN` -> relay-module S | Direct 3.3 V logic input; onboard Q1 drives coil |
| PC2 -> MOSFET CH1 | Main brush |
| PC6 / TIM8_CH1 -> MOSFET CH3 | Vacuum PWM |
| INA226 `0x41` (A1=GND, A0=VS) | Main-brush current |
| INA226 `0x44` (A1=VS, A0=GND) | Vacuum-motor current |
| Relay power contact | NO contact in series with battery feed to MAINBOARD |
| STM32 power | Android USB, independent of MAINBOARD battery feed |
| Physical E-STOP | NC contact in series with relay-coil supply, independent of MCU |

SUPERSEDED inventory assumption: the earlier unidentified Omron relay was replaced by the photographed Songle SRD-05VDC-SL-C relay module. Its printed DC ratings and inductive-load suitability require separate verification.

The relay path is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. The `.ioc` now assigns PC13 as the local ARM input, but active firmware still lacks button sampling/debounce and the ARM source integration, complete FB/interlock predicate, runtime relay-permit integration, STOP/fault/watchdog wiring and post-relay VBUS acquisition. No physical E-STOP test or firmware build is claimed by this documentation update.

Android supplies bounded requests and timestamped observations only. STM32 makes all decisions to accept/reject actuator commands using local feedback, interlocks, freshness/lease and fault state. Android cannot directly command GPIO/PWM/MOSFET outputs or decide the final actuator permission. The physical NC E-STOP loop remains independent of Android and firmware.


## 14. Contract reconciliation update (2026-12-15)

The following documents were updated on this branch to carry the accepted hardware and ownership decisions consistently: `README.md`, `docs/PROJECT_STATE_AND_HANDOFF.md`, `docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md`, `docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md`, `docs/architecture/NOTATKA_STM32_HARDWARE.md`, `docs/architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md`, `docs/architecture/ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT.md`, `docs/STM32_DRIVE_PRESET_AND_EVENT_POLICY.md`, `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md` and `protocol/ROBOT_CONTROL_LINK_V1.md`.

The selected production logical GPIO allocation is accepted: PA0/TIM5_CH1 left encoder; PA1/TIM5_CH2 right encoder; PA8/TIM1_CH1 L298N ENA; PA7/TIM3_CH2 L298N ENB; PB12-PB15 L298N IN1-IN4; PC0 MOSFET CH2 side-brush pair; PC1 ESTOP_RELAY_EN directly to relay-module S; onboard Q1 drives the coil; PC2 MOSFET CH1 main brush; PC6/TIM8_CH1 MOSFET CH3 vacuum; PB10/PB11 I2C2; PA11/PA12 USB FS; TIM2 1 MHz 32-bit timebase.

Accepted INA226 assignment is `0x41` (A1=GND, A0=VS) main brush and `0x44` (A1=VS, A0=GND) vacuum. These logical assignments are accepted; physical strap confirmation and I2C scan remain commissioning checks.

SUPERSEDED: E-STOP topology is no longer PC1 -> MOSFET CH4 -> bare relay coil. Current prototype path is USB-side +5 V through physical NC E-STOP to module +, module - to common GND, and PC1 directly to S. The onboard Q1 drives the relay coil. The relay NO contact remains in series with the battery feed to MAINBOARD; STM32 remains USB-powered; physical NC E-STOP interrupts relay energization independently.

Android only sends bounded requests and timestamped observations. STM32 owns command acceptance/rejection and execution decisions based on local FB, interlocks, ARM state, leases, watchdogs and fault state. No Android-originated command can directly energize a GPIO/PWM/MOSFET output or bypass STM32-local validation.

Verification performed for this update: GitHub branch comparison and source-file readback for the ten documents listed above. No local build, host tests, firmware flash, I2C scan, relay test or physical commissioning was performed.
## 15. Accepted sensing and perception decisions (2026-12-15)

### INA226 post-relay MAINBOARD voltage observation

The intended topology is:

- INA226 #1 (0x41) and INA226 #2 (0x44) retain their accepted logical current-monitor assignments: main brush and vacuum respectively.
- Both INA226 VBUS inputs are intended to observe the common MAINBOARD supply rail downstream of the relay's normally-open power contact.
- Both INA226 VCC supplies and their I2C logic remain on the always-on STM32/USB-side supply, independent of the switched MAINBOARD battery rail.
- This adds post-relay bus-voltage feedback. It does not provide mechanical auxiliary-contact feedback and cannot, by itself, prove that relay contacts physically opened. A persistent downstream voltage with relay permission OFF is an isolation anomaly, subject to validated discharge time, thresholds, backfeed analysis and sensor validity.
- The VBUS wiring, common-node topology, VCC supply domain, capacitor discharge and possible alternate/backfeed paths have not yet been physically verified. No thresholds, delays or fault timing are frozen.

### Relay module identification

A photographed single-channel relay module carries a Songle SRD-05VDC-SL-C relay. Its case markings include 10 A at 30 VDC and 10 A at 28 VDC, in addition to 10 A AC ratings. This supersedes the earlier assumption that the only available relay was an unidentified Omron part. The complete board is a relay-driver module, not a bare relay: the 3-pin control header, trigger polarity, supply requirements and terminal order must be verified from board markings/continuity before wiring. The selected prototype topology is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. MOSFET CH4 is not used. The module's onboard Q1 (J3Y) is the NPN coil driver, R1 marking 151 is 150 ohm, LED1 is in the input/base path and D1 is the flyback diode. The module interface decision is closed; bench commissioning remains. The printed DC rating is not sufficient by itself to approve motor-load interruption; verify inductive-load rating, actual battery voltage, inrush/stall current, suppression and module thermal limits.

### Lift, impact and vision anomaly policy

- Lift/tip detection is a latched safety event, especially for the mower/blade platform. An accelerometer can detect a transient change in specific force/orientation; it does not measure static height. A lift candidate must be confirmed from a time window and then latched until explicit local re-arm. Blade and drive actions remain platform-specific and must be specified in the mower adapter contract.
- Strong impact is a separate event class. Preserve signed XYZ acceleration and gyro observations over a window; do not infer physical impact direction from a single signed accelerometer sample before mounting/sign validation.
- A vision-derived anomaly is not confirmed from one YOLO frame. The agreed policy is temporal persistence across multiple frames. If the visual tracking reference is lost, acquire a new reference and require consistent observations against it before confirming the anomaly. The exact N-of-M/consecutive-frame rule, time window, confidence threshold and reacquisition criteria are not yet selected.
- YOLO object detection and visual odometry are separate functions. YOLO class/box detections alone do not measure robot displacement or yaw. Visual odometry requires a distinct tracking/motion-estimation stage.
- Visual odometry is deliberately deferred until the Exynos 9810 PCB and camera have their final physical mounting and angle. The current priority is the base hardware, safe actuation and local feedback.
- When implemented, compare age-qualified visual motion against timestamped Android command history and, where available, wheel odometry and IMU gyro. Preserve source timestamps/clock domains and sequence/reference identity. A disagreement is a supervisory anomaly input; STM32 retains final stop/latch authority. Stale frames or a lost reference cannot independently confirm a motion anomaly.

### Current implementation boundary

These are accepted design decisions and hardware observations, not implemented firmware behavior. No INA226 VBUS acquisition path, lift/impact event state machine, visual odometry pipeline or multi-frame vision confirmation is claimed as integrated or commissioned. The photographed relay board has not been electrically characterized or approved for battery isolation.
## 16. Documentation reconciliation: relay module, INA226 VBUS and staged vision (2026-12-15)

### Decisions recorded

- Use the complete photographed single-channel Songle SRD-05VDC-SL-C relay module as the selected relay hardware; do not extract the relay from the Omron assembly. The board's input pinout, active level, supply and contact terminal mapping still require electrical verification.
- Both INA226 VBUS inputs are intended to monitor the common MAINBOARD rail downstream of the relay contact. Both INA226 VCC/I2C supplies remain on the always-on STM32/USB-side supply. This is post-relay bus-voltage feedback, not mechanical relay-contact feedback.
- Lift/tip is a latched event requiring explicit local re-arm. Strong impact remains a separate event and requires a signed XYZ/gyro time window and physical sign validation.
- Vision-derived anomalies require persistence across multiple frames. After loss of visual reference, reacquire a reference and require consistent observations before confirmation. Numeric frame counts, thresholds and time windows remain open.
- YOLO object detection is distinct from visual odometry. Visual odometry is deferred until the Exynos 9810 PCB/camera have final mounting geometry; base hardware and local feedback take priority. STM32 remains the final stop/latch authority.

### Files changed in this documentation batch

- README.md
- docs/PROJECT_STATE_AND_HANDOFF.md
- docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md
- docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md
- docs/architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md
- docs/architecture/ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT.md
- docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md

No firmware source, CubeMX configuration, protocol bytes, codec, golden vector or GPIO allocation was changed. Historical Omron/bare-coil descriptions are superseded for the selected relay inventory; do not use them as wiring instructions for the relay module.

### Verification and limitations

- Confirmed the work branch exists and is 25 commits ahead / 0 behind the audited base before this documentation batch. The base commit was 220f81891b91f88252796066bb76efab9877acd5.
- Re-read the current README, handoff, hardware, local autonomy, control-link, console/event and STM32 baseline documents before editing.
- Re-read the updated files after each documentation batch. The latest correction replaces the earlier external-transistor-stage proposal with direct PC1-to-S wiring based on the supplied module schematic and close-up board marking.
- No local build, host tests, Android build, firmware flash, I2C scan, relay electrical test, VBUS continuity test or physical commissioning was performed.
- SUPERSEDED wiring question: PC1-direct-to-IN versus CH4 relay path. The accepted prototype wiring is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly; CH4 is not used. No external transistor is required; the module has onboard NPN Q1 (J3Y), R1=150 ohm, LED1 and flyback diode D1.

The commit at the end of the preceding documentation batch was b0c55e1c9494155276515b575810669990490c35; this handoff update is a subsequent documentation commit on the same work branch.
## 17. Corrected E-STOP relay-control topology (2026-12-15)

The user confirmed the actuator MOSFET module is powered directly from the 4S1P pack. Consequently its CH4 cannot serve as an independent relay-control supply and is removed from the E-STOP path.

Accepted block-level topology:

1. 4S1P powers the actuator MOSFET module and actuator power domain.
2. STM32 USB-side +5 V supplies the relay-control domain independently of the 4S1P-powered actuator module.
3. STM32 PC1 (ESTOP_RELAY_EN, 3.3 V) connects directly to the relay module S input.
4. The relay module's onboard NPN Q1 (J3Y) drives the coil; R1 marking 151 is 150 ohm in the LED/base path and D1 is the flyback diode.
5. A physical NC E-STOP contact interrupts relay energization independently of firmware.
6. The relay NO power contact disconnects the battery feed to MAINBOARD. STM32 remains USB-powered and can continue observing post-relay INA226 VBUS.

This supersedes the previous PC1 -> MOSFET CH4 -> bare Omron coil path and all descriptions assigning CH4 to E-STOP. PC1 remains named ESTOP_RELAY_EN; the firmware default-LOW behavior remains appropriate at the logical level. No firmware, GPIO allocation or CubeMX file was changed in this documentation update.

SUPERSEDED checklist: the external-transistor-stage questions are closed by the module schematic and direct S-input wiring recorded in §18. Remaining prototype commissioning checks are listed in §18; no external transistor is part of the selected wiring.

Documentation files updated for this correction: README.md, docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md, docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md, and docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md. No build or physical test was performed.

## 18. Final relay-module interface decision for the prototype (2026-12-15)

The relay module wiring decision is closed for the prototype. The supplied schematic and close-up board markings establish the onboard driver; no external transistor stage is added.

- Module +: STM32 USB-side +5 V, with the physical NC E-STOP contact in series with this supply feed.
- Module -: common logic GND shared with STM32.
- Module S: direct connection to STM32 PC1 ESTOP_RELAY_EN (3.3 V logic).
- Onboard Q1 marked J3Y: NPN low-side relay-coil driver.
- R1 marked 151: 150 ohm, in the input LED/base path.
- LED1: input indicator; D1: coil flyback diode.
- Relay NO contact: series interruption of the 4S1P battery feed to MAINBOARD.
- MOSFET actuator module CH4: not used for E-STOP.
- INA226 VBUS: intended post-relay MAINBOARD bus observation; INA226 VCC/I2C remain on the always-on STM32/USB-side supply.

This supersedes the earlier external-transistor-stage proposal. The prototype interface design is closed; only bench commissioning remains: verify the board's + / - / S and COM/NO/NC markings by inspection/continuity, test S activation from 3.3 V, test physical NC interruption, verify post-relay VBUS decay/backfeed behavior, and confirm the relay's DC/inductive-load capability for the actual MAINBOARD current. No electrical or load test is claimed by this documentation change.


## 19. Contract reconciliation and user decisions (2026-12-15)

The user approved the following implementation decisions:

1. Extend the existing Android USB Probe with a separate motion-control tab. Do not put motion controls on the existing diagnostic screen and do not create a second USB transport owner.
2. First-stage ARM/re-arm is local and manual. There is no Android ARM message. The local physical control is the onboard WeAct USER KEY on PC13 (`LOCAL_ARM_BTN`); firmware debounce and ARM integration remain pending. Reset, reconnect, HEARTBEAT and event-latch clear must not automatically resume movement.
3. Add detailed traction telemetry as an additive application message family. Because the current CZAR adapter is stop-and-wait, telemetry is polled: PLATFORM_TELEMETRY_REQUEST (0x15, Android -> STM32) and PLATFORM_TELEMETRY (0x16, STM32 -> Android). P2 polling shares the existing TX Owner. The 72-byte telemetry body reports command/state, requested and estimated velocities, pulse counts, wheel velocities, feedback ages, validity, interlocks and aggregate fault flags.
4. Keep the existing CZAR V1 frame and core IMU_BATCH/MOTION_RESULT bytes unchanged. The shared registry now includes control/peripheral types 0x03 and 0x10–0x14, polled telemetry 0x15/0x16, configuration 0x30/0x31 and result V2 0x32/0x33. VISION_EVENT 0x20 remains a proposal. See `protocol/README.md` for the canonical index.
5. The shared FAULT_FLAGS bit registry is defined in `protocol/ROBOT_FAULT_FLAGS_V1.md`; controller-owned bits are mapped and platform-specific lower 24 bits remain reserved for the future adapter.
6. The selected E-STOP prototype wiring is direct PC1 -> relay-module S; the module's onboard Q1 drives the coil. Module + is fed from USB-side +5 V through the physical NC E-STOP, module - is common GND, and MOSFET CH4 is unused. No external transistor stage is required.
7. The current wheel sensors are single-channel optical pulse sensors. Direction is inferred from the applied H-bridge direction; it is not measured quadrature direction.

This pass changed documentation/contracts only. No C/Java codec, firmware runtime, Android UI, CubeMX file, GPIO allocation or hardware wiring was changed. No local build, host test, Android build, firmware flash or physical commissioning was performed. The new telemetry wire contract and vectors are defined but not yet implemented.

## 20. CubeMX PC13 regeneration and firmware build (2026-12-15)

The user regenerated the STM32F405 CubeMX project after assigning the onboard WeAct USER KEY to PC13 and pushed the generated files to the work branch.

- Repository branch: `work/repository-contract-audit-2026-12-15`
- Commit: `ebfd3a835e5759f29d6991c4b096624883ff6346` (`CubeMX_build_PC13`)
- The commit updates `Core/Inc/main.h`, `Core/Src/gpio.c`, the CubeMX `.ioc`, and the CubeMX configuration report/text export.
- Generated symbol: `LOCAL_ARM_BTN_Pin = GPIO_PIN_13`, `LOCAL_ARM_BTN_GPIO_Port = GPIOC`.
- Generated GPIO configuration: PC13 input, internal pull-down, no EXTI.
- The output initialization still writes PC0/PC1/PC2 and PB12–PB15 LOW before configuring them as push-pull outputs.
- The repository comparison against `feature/stm32-test-platform-adapter-v1` is 138 commits ahead / 0 behind.

User-reported STM32CubeIDE build result:
- Target: `STM32F405_USB_CDC.elf`
- Result: 0 errors, 1 warning.
- `.text`: 88,480 B; `.data`: 336 B; `.bss`: 37,968 B; total: 126,784 B.
- Sole warning: `robot_peripheral_controller.c:71: fill_status defined but not used (-Wunused-function)`.

Source audit confirms `fill_status()` is a file-local static helper with no call sites in the current `robot_peripheral_controller.c`. It is dead code and does not prevent linking. Track its removal or intentional reuse as a small warning-cleanup task; do not suppress the compiler warning globally.

Evidence boundary: the build result and size figures are user-reported from STM32CubeIDE. The repository state, generated PC13 configuration and unused helper were independently read back from GitHub. No independent local cross-build, flash, or physical PC13 button test was performed.

PC13 is now allocated and generated, but local ARM behavior is still not implemented: no debounce, startup released-state qualification, fresh-edge handling or call into `RobotMotionController_Arm()` exists yet. The ARM input is not an E-STOP and must not clear arbitrary controller faults.

Next implementation stage remains the concrete STM32F405 vacuum-platform adapter (Stage 1 in `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`). Before enabling any controller readiness or ARM path, close the adapter feedback contract: age-qualified wheel-speed estimates, stale/no-pulse semantics, differential kinematics, PI integration, L298N output sequencing and coherent platform feedback. The local PC13 ARM path belongs in the subsequent controller-integration stage and must remain a permission input, not a direct actuator/relay output.

## 21. Stage 1 slice: HAL-independent wheel-speed estimator (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_speed_estimator.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_speed_estimator.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_speed_estimator.c`

The estimator consumes a HAL-independent projection of one wheel's encoder snapshot. It uses
the existing `RobotWheelEncoderMath_ComputeSpeedMmS()` primitive with one pulse per measured
period, then applies age qualification using TIM2's 1 MHz timestamp domain.

Statuses:
- `NO_EDGE`: no edge since capture initialization.
- `NO_PERIOD`: first edge received, no complete pulse interval yet.
- `VALID`: fresh edge, nonzero period and known inferred direction.
- `DIRECTION_UNKNOWN`: pulse magnitude available, but direction was passed as zero.
- `STALE`: edge age exceeded the caller-supplied threshold; speed outputs are zero.
- `INVALID`: capture inactive or no usable estimate.

The estimator never reports physical STOP. No-edge/stale feedback must remain invalid for
closed-loop control and stop-completion proof. Direction is not measured by the single-channel
optical sensor; the future adapter must pass a sign only when the applied H-bridge direction is
known to have remained stable throughout the measured pulse interval. During coast/reversal or
an uncertain direction epoch, pass zero.

Configuration requires caller-supplied counts/revolution, wheel circumference in micrometres,
and maximum edge age. The 720 counts/revolution / 191640 um scale remains nominal hardware-note
data; the 100000 us value in the host fixture is test-only. No production speed scale, freshness
timeout, minimum pulse rate or stop threshold has been commissioned.

### Verification

Host test command is recorded in `tests/README.md`. The estimator source and test were compiled
with `cc -std=c99 -Wall -Wextra -Werror -pedantic`; the recorded run output was:

```
ROBOT WHEEL SPEED ESTIMATOR tests: PASS
```

The test covers no-edge startup, first edge/no period, forward/reverse inferred sign, active
pulse with unknown direction, stale rejection, age boundary across TIM2 uint32 wrap, invalid
configuration/arguments and inactive capture. The STM32 GitHub Actions workflow now includes
this host-test compile/run step before the firmware cross-build; no Actions run for this branch
has been observed yet.

The CubeIDE project has recursive `Core` source entries and the repository build script discovers
all `.c` files under `Core/Src`, so the new source is in the existing source-tree inclusion
pattern. No CubeIDE rebuild of this new commit, ARM cross-build, firmware flash or physical
encoder test has yet been performed.

### Remaining Stage 1 work

1. Build per-wheel estimator inputs from the atomic TIM5 snapshot.
2. Define how the adapter proves direction stability across each pulse interval, especially
   during coast and reversal.
3. Select measured/commissioned geometry and freshness parameters; keep nominal values separate.
4. Implement differential target generation, PI state, bounded control cadence and L298N output
   sequencing with non-blocking coast/quiet/deadtime handling.
5. Produce coherent feedback validity, interlocks, faults and measured stopped-state semantics.

No adapter is instantiated, no PWM is started, no motion controller is integrated, and no traction
output behavior changed in this slice.



## 22. Stage 1 slice: H-bridge direction epoch tracker (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_direction_tracker.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_direction_tracker.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_direction_tracker.c`

The helper records the timestamp of each change in adapter-confirmed applied direction
(-1, coast/unknown 0, +1). It supplies a nonzero inferred sign only when the latest transition
is strictly earlier than the complete pulse interval represented by the ending TIM2 edge
timestamp and TIM5 pulse-period duration. A transition within the interval, after the ending
edge, or an interval above INT32_MAX returns unknown direction. Unsigned subtraction handles
TIM2 wrap; the comparison is conservative when uint32 ordering is ambiguous.

### Existing source contract confirmed

- `RobotWheelEncoder_GetSnapshot()` masks interrupts around the complete left+right
  snapshot and now captures `snapshot_timestamp_us` from TIM2 inside that same critical section.
  The adapter uses this timestamp for age qualification, avoiding a pre-snapshot caller timestamp
  racing with a new capture ISR.
- `RobotWheelSpeedEstimator_Estimate()` remains HAL-independent and receives each wheel's
  projected fields separately.
- `RobotDifferentialDrive_UpdateWheelPI()` is the existing PI primitive; there is no separate
  `robot_wheel_speed_pi.c/.h` module.
- `RobotL298nDrive_SetWheel()` rejects a direct nonzero sign reversal, zeros PWM, and returns
  `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`. The adapter must explicitly represent coast,
  perform its non-blocking quiet/deadtime sequence, then apply the new direction.
- `RobotMotionPlatformFeedback.stopped` is contractually a physically validated stop threshold,
  not a zero setpoint or zero PWM indication.

### Verification and boundary

The helper has a host test for startup unknown state, forward/reverse direction, transition
inside the pulse interval, transition after the ending edge, coast, uint32 timestamp wrap,
invalid direction and ambiguous pulse duration. The STM32 workflow now includes this test and
adds the active work branch to its push filters; the earlier workflow branch list did not include
this work branch, so push-triggered CI would not have run there.

The helper is not yet called by a concrete platform adapter. No PI, L298N, PWM, motion-controller
or firmware runtime path was changed. No physical test or commissioning was performed.

### Remaining Stage 1 work

1. Project the atomic left/right encoder snapshot into separate estimator inputs and run the
   direction tracker for each wheel.
2. Implement target generation, PI gating on valid feedback, and a startup strategy that does
   not silently reinterpret invalid encoder feedback as measured zero speed.
3. Implement independent per-wheel non-blocking coast/quiet/deadtime/reversal states.
4. Define commissioning-only geometry, control cadence, freshness, quiet/stop thresholds and
   PI/startup parameters; leave adapter readiness false while required values are absent.
5. Produce one coherent feedback snapshot with validity, interlocks, faults and a defensible
   stopped-state threshold before integrating `RobotMotionController`.


## 23. Stage 1 slice: vacuum-platform encoder feedback adapter (2026-12-15)

Implementation refinement: `RobotWheelEncoderSnapshot` now carries a TIM2 sample timestamp read
inside the same interrupt-masked critical section as both wheel channels. The adapter no longer
accepts a caller-supplied `now_us` that could predate an encoder ISR occurring during snapshot
acquisition. Host fixtures set this snapshot timestamp explicitly.


### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_stm32_vacuum_platform_adapter.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_platform_adapter.c`
- `docs/STM32_INTEGRATIONS/test_robot_stm32_vacuum_platform_adapter.c`
- `tests/stm32_host_stubs/stm32f4xx_hal.h`

The adapter binds an already initialized `RobotWheelEncoder` capture owner and requires
caller-supplied estimator configuration for both wheels. Each update obtains exactly one
`RobotWheelEncoder_GetSnapshot()` result, projects the left and right channels independently,
uses the matching direction tracker, and invokes the existing age-qualified estimator.

The published feedback contains both wheel estimates, the sample timestamp, a per-wheel
validity mask, `snapshot_valid` and aggregate `feedback_valid`. The latter is true only when
both wheel estimates are `VALID`. A successful snapshot read is not conflated with valid wheel
feedback. A failed snapshot read clears the published snapshot so an old valid pair cannot be
reused as current data.

### Host verification

The adapter host test uses a mock implementation of the encoder snapshot provider and a minimal
HAL type stub. It covers separate left/right projections and signs, independent invalidation
when only one wheel crosses a direction epoch, stale/no-edge states, and snapshot-read failure.
The local host compile used C99 with `-Wall -Wextra -Werror -pedantic`; the equivalent
adapter/estimator/tracker integration scenarios passed. The repository workflow now contains
the same compile/run test command before the STM32 cross-build and includes both test and stub
paths in push and pull-request filters.

This host test does not execute the real TIM5 ISR or prove the interrupt-masked snapshot on
hardware. It validates the adapter logic against a deterministic snapshot provider.

### Explicit implementation boundary

This adapter slice is not yet a complete `RobotMotionPlatformOps` implementation. It does not
generate differential wheel targets, run PI, bind/start PWM, sequence L298N outputs, infer
physical stopped state, or run from `RobotFirmwareApp_Service()`. It does not change any motor
output behavior. Estimator scaling and freshness values are supplied by the caller; test fixture
values are not production configuration.

### Remaining Stage 1 work

1. Add differential target generation using the existing `RobotDifferentialDrive` primitive.
2. Define a safe startup/open-loop acquisition phase so invalid encoder feedback is never
   silently treated as measured zero by PI.
3. Add PI updates with bounded cadence and explicit invalid-feedback behavior.
4. Bind L298N and implement per-wheel non-blocking coast, quiet qualification, deadtime and
   direction application.
5. Define commissioned stop threshold/quiet duration and produce the final
   `RobotMotionPlatformFeedback` validity, readiness, interlock, fault and stopped semantics.
6. Only after those are tested, connect the adapter to `RobotMotionController`; keep firmware
   outputs disabled until the separate commissioning stage.


## 24. Stage 1 adapter host verification and CI reconciliation (2026-12-15)

GitHub Actions run `49600034261` executed the repository's host test steps after the adapter
slice was added:
- wheel-speed estimator host tests: PASS;
- wheel direction tracker host tests: PASS;
- vacuum-platform adapter encoder-feedback host tests: PASS.

The job then failed in the pre-existing static LCD observer contract test, before the STM32
cross-build step. The two reported assertions are outside the motion adapter:
- `test_main_observer_does_not_invent_motion_state` expects `LCD_DiagnosticInit();` directly
  in `main.c`, while the current entrypoint delegates initialization to
  `RobotFirmwareApp_Init()` and the LCD initialization is owned there;
- `test_mapping_is_fail_closed_until_verified` expects
  `LCD2004_PCF8574_MAPPING_VERIFIED 0U`, while the current board config sets it to `1U`
  based on the separately documented board-trace mapping decision.

These assertions require their own contract reconciliation. They were not changed as part of
the motion adapter work. The workflow was reordered so the STM32 compile/link step runs before
the unrelated LCD observer contract test; subsequent run `49600420719` passed the estimator, direction-tracker and adapter encoder-feedback host tests and passed the STM32F405 compile/link step. The LCD observer contract test then failed, so artifact upload was skipped. This cross-build evidence covers the encoder-feedback adapter slice, not the later differential-target/PI additions.

## 25. Stage 1 slice: differential wheel targets and feedback-gated PI (2026-12-15)

### Repository implementation

Extended `robot_stm32_vacuum_platform_adapter` with:
- caller-supplied `RobotDifferentialDriveConfig`;
- `SetBodyVelocityTarget()`, using the existing differential kinematics primitive;
- independent `RobotDifferentialDriveWheelState` for left and right PI;
- `UpdateWheelControl()`, which only updates PI when both wheel estimates are valid and the
  elapsed sample interval is nonzero and within `max_update_interval_us`;
- `GetControlOutput()`, returning wheel targets, signed duty requests and a separate
  `control_valid` qualifier.

A target sign change resets that wheel's integral state. Invalid feedback resets both PI states,
zeros both duty requests and invalidates the control output. The first valid feedback sample
establishes the PI time origin and produces no duty request; a later valid sample is required
before PI can run. The adapter still does not call L298N or start PWM.

### Explicit startup limitation

No open-loop startup/breakaway duty or startup timeout is selected. Therefore the current PI path
deliberately does not initiate movement from an invalid/no-edge standstill estimate. This avoids
silently treating missing encoder feedback as measured zero speed, but means a separate bounded
startup acquisition policy is required before closed-loop motion can begin. Its values must be
commissioned, not inferred from nominal motor data.

### Verification status

The adapter host test now covers differential wheel targets, PI output calculation with separate
signed wheel measurements, first-sample time-origin behavior, and PI inhibition/reset when one
wheel's direction epoch becomes ambiguous. The CI host-test compile command links
`robot_differential_drive.c` with the adapter. The test fixture values (300 mm track width,
500 mm/s wheel limit, proportional gain Q8=256 and zero integral gain) are test-only, not
production tuning.

No L298N/PWM operation, motion-controller callback, runtime scheduling, startup strategy,
physical stopped-state proof or hardware commissioning is included in this slice.

## 26. Differential/PI host-test link correction (2026-12-15)

The first CI run of the differential-target/PI adapter test (`49600926338`) exposed a test
command defect, not a C implementation defect: the adapter test linked the adapter source but
omitted the existing `robot_differential_drive.c` implementation, producing unresolved
references to the differential target and PI functions. The source was initially added to the
direction-tracker test command by an imprecise workflow edit. The workflow and
`tests/README.md` were corrected so `robot_differential_drive.c` is linked by the adapter test
only. Corrected run `49601411660` completed the wheel-speed estimator, direction-tracker and adapter
target/PI host tests successfully and passed the STM32F405 compile/link step. The same unrelated
LCD observer contract test then failed after the build, so artifact upload was skipped. This
verifies the differential-target/PI code compiles for the STM32 target and its host test passes;
it does not verify motor behavior or commissioning.

## 28. Stage 1 slice: non-blocking wheel-output reversal sequencer (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_output_sequencer.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_output_sequencer.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_output_sequencer.c`

The portable per-wheel sequencer plans `COAST`, `WAIT`, `APPLY` and `HOLD` actions. A
nonzero sign reversal first requires a confirmed coast; it then waits for the caller-supplied
reversal deadtime before allowing the latest requested sign to be applied. First-ever
energization does not require reversal deadtime. Zero duty coasts an energized wheel and holds
an already coasted wheel. All state transitions are explicit and non-blocking.

Hardware confirmation is intentionally separate from planning:
- call `ConfirmCoast()` only after `RobotL298nDrive_Coast()` reports success;
- call `ConfirmApplied()` only after `RobotL298nDrive_SetWheel()` reports success;
- if the L298N driver unexpectedly reports `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`, record
  the resulting coast and restart the deadtime.

The adapter now binds the sequencer to `RobotL298nDrive` through explicit attach/start/apply
APIs. `StartDrive()` is separate from adapter initialization and starts both PWM channels at
zero. `ApplyDriveOutput()` executes coast/deadtime/apply actions without blocking, confirms
sequencer state only after the driver reports success, and latches output faults. The deadtime is
not a physical stopped-state proof and no production value has been selected; it must be measured
and commissioned for the actual motors/chassis before reversal is enabled.

### Verification

The portable host test covers first energization, coast-before-reversal, exact deadtime boundary,
latest requested direction during the wait, same-direction duty update, zero-duty coast/hold,
uint32 timer wrap and invalid inputs. A C99 `-Wall -Wextra -Werror -pedantic` local compile/run
passed using an equivalent harness; the repository workflow now includes the host test before
the STM32 compile/link step. No L298N hardware operation or physical test is claimed.

## 29. Stage 1 slice: L298N binding in vacuum-platform adapter (2026-12-15)

### Repository implementation

The adapter now accepts an initialized but not-started `RobotL298nDrive` through
`AttachDrive()`. It requires a caller-supplied reversal deadtime in the unambiguous uint32
half-range. `StartDrive()` explicitly calls `RobotL298nDrive_StartZero()`; no adapter init
function starts PWM.

`ApplyDriveOutput()` processes each wheel independently:
- valid PI output is passed to the per-wheel output sequencer; invalid control feedback requests
  coast;
- `COAST` calls `RobotL298nDrive_Coast()`, then confirms coast and records direction zero;
- `WAIT`/ `HOLD` perform no blocking work;
- `APPLY` calls `RobotL298nDrive_SetWheel()`, then confirms the applied sign and updates the
  direction epoch only after success;
- an unexpected `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED` is treated as driver-confirmed coast;
- other driver errors latch `output_fault` and request `RobotL298nDrive_Stop()`.

TIM2 is sampled after the hardware operation to timestamp the applied direction. The adapter does
not call the L298N driver from ISR context and contains no delay loop.

### Remaining functional gate

This integration is not yet an operational drive path. With the current safety policy, PI requires
valid encoder feedback, but a stationary wheel has no valid pulse period. Therefore the robot
cannot initiate movement from rest using PI duty alone. A bounded startup acquisition policy is
required before runtime integration: per-wheel startup duty, acquisition timeout, feedback
handoff, and fault behavior must be explicit and parameterized. No values are selected here.
Also still missing are final `RobotMotionPlatformFeedback` stop/readiness semantics,
`RobotMotionPlatformOps` callbacks and `RobotFirmwareApp_Service()` integration.

# Project state and handoff

**Audit date:** 2026-12-15  
**Audited base:** `feature/stm32-test-platform-adapter-v1`  
**Base commit:** `220f81891b91f88252796066bb76efab9877acd5`  
**Initial reconciliation HEAD:** `c59c177fa2c9b7026ee56fba4c4d8788dae605ce`  
**Audit branch:** `work/repository-contract-audit-2026-12-15`  
**Document role:** factual handoff snapshot. It does not replace protocol contracts, hardware contracts or test fixtures.

> Read this file before continuing implementation or changing a contract. It records the distinction between code that exists, code on the active runtime path, on-target evidence and hardware commissioning. Do not promote a proposal to a requirement by copying it into code.

## 1. Evidence and status vocabulary

Use these labels in documentation and handoffs. A status applies to a specific capability, not to an entire module.

| Label | Meaning |
|---|---|
| `PROPOSAL` | Discussed or documented as a possible design. Not a binding interface or implemented behavior. |
| `DECIDED` | Explicitly agreed requirement. The decision source and scope must be linked. |
| `FROZEN` | Normative interface/format. Changes require an additive version or an explicit migration decision. |
| `IMPLEMENTED` | Source code exists. This alone does not mean it is called by the firmware/application. |
| `HOST_TESTED` | A host-side test exists and was run successfully in a recorded test result. A test source file alone is not proof of a recent passing run. |
| `INTEGRATED` | The implementation is called from the actual application/runtime path. |
| `VERIFIED_ON_TARGET` | A recorded test was performed on the named physical target and the evidence is linked. |
| `COMMISSIONED` | Physical wiring, polarity, limits, feedback and acceptance criteria have been measured and approved for the stated operating envelope. |
| `SUPERSEDED` | Historical information. Kept for traceability, but must not be used to implement current behavior. |

Do not use an unqualified word such as “done”, “supported” or “verified” where the distinction above matters.

## 2. Current repository boundaries

The repository is one source-control unit, not one executable.

- `modules/`: reusable, transport-independent or platform-independent logic.
- `integrations/`: Android applications and target-specific firmware integrations.
- `protocol/`: normative transport, common application header/core payload, control-link and platform-telemetry contracts plus literal golden vectors.
- `docs/architecture/`: responsibility boundaries and system-level integration plan.
- `docs/measurements/` and `info/`: measurements and raw evidence. Preserve raw evidence; put interpretations in documentation.
- `tests/`, test sources under modules, and `.github/workflows/`: verification sources and CI.

Do not move CubeMX-generated sources, change the `.ioc`, or reorganize integration projects as a documentation-only cleanup.

## 3. Verified implementation snapshot

The table describes the audited source tree. “Implemented” does not mean commissioned.

| Area | Audited state | Important boundary |
|---|---|---|
| CZAR V1 transport | `FROZEN`; C framing/parser and Android transport implementation exist | CZAR payload is opaque. Do not merge application semantics into the transport parser. |
| Robot Motion payload V1 | Java and C codecs and payload golden-vector files exist | Keep codecs independent of USB/CZAR. Verify both codecs against literal fixtures; do not generate fixtures from the codec under test. |
| Android IMU acquisition | Reusable `android_imu_probe` module exists; Motion Probe and USB Probe consume the acquisition functionality in separate applications | Requested sensor periods are not measured event cadence. Preserve event timestamp, callback timestamp and delivery delay separately. |
| Android USB CDC | Current USB Probe transport uses `UsbRequest`, not the old `bulkTransfer()` implementation | One IN request, one TX owner, one completion dispatcher calling `requestWait()` for IN and OUT; RX completion delivery is separate. |
| Android TX scheduling | Bounded control and telemetry queues exist in the USB Probe; STOP has a dedicated priority slot | STOP can preempt queued work, not an item already owned by the TX worker or a USB transfer already in flight. |
| Android HEARTBEAT / STOP / SET_MOTION producers | Producer and response-correlation paths exist in the USB Probe | They exercise host scheduling and transport. They do not make the running STM32 motion path executable. |
| STM32 USB/CZAR/IMU bench path | README and firmware baseline record a physical-board test on 2026-12-14 | This evidence validates the diagnostic USB/IMU/result path, not motor motion or physical stopping. |
| STM32 control dispatcher | Module and bench routing exist: heartbeat freshness, command freshness/replay protection, P0 STOP, P1 motion slot and lease/watchdog state | The running firmware does not mark the motion controller ready. A dispatcher API is not a motor executor. |
| STM32 RobotMotionController | Portable state machine and platform-ops interface exist | It is not instantiated/stepped by the current firmware application. |
| PWM and L298N low-level drivers | STM32 PWM primitive and signed-duty L298N driver exist | They are not instantiated in the active firmware application. Binding/configuring a timer is not permission to energize a motor. |
| Wheel pulse capture and speed estimate | TIM5 CH1/CH2 capture and atomic left/right snapshot with TIM2 sample timestamp; age-qualified estimator and per-wheel direction epoch are consumed by the vacuum adapter; host tests exist. | Single-channel optical inputs infer direction from applied H-bridge state; no-edge/stale is not physical STOP. Adapter is not yet in the firmware runtime. |
| Differential kinematics and wheel PI | Adapter computes left/right targets and runs separate PI states only with valid dual-wheel feedback; host tests cover target and PI gating | Signed duty requests are not yet applied to L298N; startup acquisition, output sequencing and tuning remain incomplete. |
| Peripheral command manager | Generic command/replay/lease/interlock/readback manager exists; the bench routes PERIPHERAL_COMMAND and emits PERIPHERAL_STATUS | The default bench backend reports channels unavailable. No physical peripheral output is enabled by that backend. |
| INA226 | Hardware allocation is documented | No INA226 acquisition/driver path was found in the active STM32 firmware tree during this audit. |
| Event procedure engine | Not found as an integrated production state machine | Detector output is not an actuator procedure. Event execution is a later stage. |
| YOLO11 | Separate Android Camera2/AHardwareBuffer/NCNN/Vulkan test application exists | Its legacy STM32 packet builder is not connected to a transport. YOLO is not integrated into the canonical USB/CZAR control path. |

### 3.1 Actual data paths

Current diagnostic data path:

```text
Android SensorManager
  -> android_imu_probe
  -> USB Probe sample/batch handling
  -> Robot Motion payload V1 codec
  -> Android TX scheduler / single TX owner
  -> UsbRequest bulk OUT
  -> CZAR V1
  -> STM32 USB CDC RX ring / CZAR parser
  -> RobotMotionBench / payload codec / detector
  -> MOTION_RESULT
  -> CZAR V1 / USB CDC IN
  -> Android response decoder / diagnostics
```

This path is separate from the unfinished motion execution path:

```text
MOTION_COMMAND or DRIVE_PRESET
  -> RobotControlDispatcher
  -> [NOT CONNECTED IN ACTIVE FIRMWARE]
  -> RobotMotionController
  -> RobotMotionPlatformOps
  -> STM32F405 platform adapter
  -> encoder feedback + differential kinematics + wheel PI
  -> L298N driver + measured feedback
```

The current firmware deliberately rejects motion execution while controller readiness is false. Do not change that gate merely to make a command return ACCEPTED.

Peripheral path:

```text
PERIPHERAL_COMMAND
  -> RobotMotionBench
  -> RobotPeripheralController
  -> default bench callbacks: unavailable / UNKNOWN / rejected
```

A physical backend must replace the unavailable callbacks only after its mapping, polarity, feedback and interlocks are commissioned.

## 4. Hardware capability and mapping baseline

The current hardware contract describes the first test platform as a differential-drive vacuum-robot chassis. It is not the later mower platform. Do not reuse mower blade/ESC assumptions in this adapter.

### 4.1 Logical MOSFET channels

The hardware contract assigns the four-channel module as follows:

| Module channel | Logical function | Current software representation |
|---|---|---|
| CH1 | Main brush | Actuator ID 1 |
| CH2 | Both side-brush motors connected in parallel | One logical actuator, ID 2 |
| CH3 | Vacuum | Actuator ID 3 |
| CH4 | Not used for E-STOP | Actuator MOSFET module is powered directly from 4S1P; relay module is powered from USB-side +5 V and PC1 drives S directly |

There are three logical peripheral actuators, not four independently controllable motors. The side-brush pair has one command/state and switches together. Do not create left/right software controls for this physical CH2 arrangement.

### 4.2 Current CubeMX allocation (not proof of physical commissioning)

The firmware baseline records these current project allocations:

| MCU signal | Current project allocation |
|---|---|
| PA11 / PA12 | USB FS DM / DP |
| PB10 / PB11 | I2C2 SCL / SDA |
| PB12–PB15 | L298N traction direction GPIOs |
| PA8 / TIM1_CH1 | PWM |
| PA7 / TIM3_CH2 | PWM |
| PC6 / TIM8_CH1 | PWM |
| PA0 / TIM5_CH1 | Left single-channel wheel pulse input |
| PA1 / TIM5_CH2 | Right single-channel wheel pulse input |
| PC0 | Shared side-brush enable label |
| PC1 | `ESTOP_RELAY_EN` direct 3.3 V logic command to relay-module S input; onboard Q1 drives coil |
| PC2 | Main-brush enable label |
| TIM2 | 1 MHz application timebase |

These are generated-project allocations. They are not a substitute for checking the assembled connector wiring, electrical polarity, board topology, current/thermal limits and actual waveforms. The hardware contract still describes physical pin-map commissioning as outstanding. A prior proposal in `NOTATKA_STM32_HARDWARE.md` differs from the current `.ioc`; do not wire from that proposal.

### 4.3 Current monitor allocation

The accepted logical INA226 assignments are `0x41` (A1=GND, A0=VS) for main-brush current and `0x44` (A1=VS, A0=GND) for vacuum-motor current. Traction and side-brush current channels are not assigned. The R100 shunt range is documented as approximately ±0.8192 A at the INA226 shunt input; verify actual current and resistor dissipation before using any threshold.

INA226 is supervisory measurement, not a fast hardware short-circuit trip. Branch protection and physical isolation must not depend solely on the I2C measurement path.

## 5. Contract status and known reconciliation work

### 5.1 Transport and application contracts

- `protocol/CZAR_V1.md` is the canonical frozen transport envelope. Its payload remains opaque to CZAR.
- `protocol/ROBOT_MOTION_PAYLOAD_V1.md` is the separate application payload contract. Keep its Java and C codecs independent of transport.
- `protocol/ROBOT_CONTROL_LINK_V1.md` defines HEARTBEAT, MOTION_COMMAND/MOTION_STATUS, DRIVE_PRESET and PERIPHERAL_COMMAND/PERIPHERAL_STATUS. `protocol/PLATFORM_TELEMETRY_V1.md` separately defines the polled telemetry pair 0x15/0x16. Wire contracts are defined; runtime integration and telemetry codecs remain incomplete.
- VISION_EVENT (0x20) remains a proposal/reserved type; no complete body contract, codecs, golden vectors or active producer/consumer path exist. Do not transmit it.
- CZAR transport ACK confirms transport response receipt; it is not application command acceptance and is not physical stop completion.

### 5.2 Contract reconciliation status after the 2026-12-15 documentation pass

The following conflicts were reconciled in the current work branch:

| Area | Reconciliation |
|---|---|
| Application message registry | `ROBOT_MOTION_PAYLOAD_V1.md` now lists control messages defined by `ROBOT_CONTROL_LINK_V1.md` and telemetry messages defined by `PLATFORM_TELEMETRY_V1.md`. The common header and original IMU_BATCH/MOTION_RESULT bodies remain unchanged. |
| Telemetry | Added `PLATFORM_TELEMETRY_V1.md` with request 0x15 / response 0x16 and a 72-byte response body; added literal payload vectors. C/Java codecs and runtime routing remain outstanding. |
| Transport ownership | Control-link docs now describe the active UsbRequest implementation, one TX Owner and one completion dispatcher. The old bulkTransfer latency note is explicitly historical. |
| Android console | The manual-control UI is an additional tab in the existing USB Probe app, not a separate APK or a second USB writer. |
| ARM | No Android ARM command. First-stage re-arm is a deliberate local operator reset/re-arm action; physical control is allocated to the WeAct onboard USER KEY on PC13 (`LOCAL_ARM_BTN`, active HIGH, input with pull-down); firmware integration remains pending. Reset/re-arm never resumes motion automatically. |
| E-STOP | PC1 connects directly to the Songle relay module S input; the onboard Q1 drives the coil. Module + is fed from USB-side +5 V through the physical NC E-STOP, module - is common GND, and MOSFET CH4 is unused. The external-transistor-stage proposal is superseded. |
| Feedback terminology | The first platform uses single-channel optical pulse sensors, not quadrature/Hall feedback. Direction is inferred from H-bridge command. INA226 assignments cover main-brush and vacuum current only; no traction-current channel is assigned. |

Remaining documentation review items:

| File / area | Remaining work |
|---|---|
| `docs/architecture/NOTATKA_STM32_HARDWARE.md` | Historical proposal only; retain as evidence and ensure its superseded status remains unmistakable. |
| `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md` | Roadmap refreshed; continue keeping its snapshot metadata aligned with the current handoff and physical commissioning status. |
| `modules/robot_motion_payload/MODULE_CONTRACT.md` | Telemetry codec responsibility is documented; implementation and tests remain pending. |
| Protocol implementation | Add C/Java codecs and independent tests for 0x15/0x16 using the literal vectors. |
| Fault registry | `FAULT_FLAGS` remains an opaque aggregate mask; its bit meanings need one canonical registry before the Android UI assigns labels. |

### 5.3 Legacy/proposal sources

- `docs/architecture/NOTATKA_STM32_HARDWARE.md` is a supporting hardware note. The current CubeMX allocation and firmware pin map are authoritative in `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md`; resolve any discrepancy against the live `.ioc` and the current hardware contract.
- The old YOLO `STM32UartProtocol.kt` builds an AA55/CRC16 packet, but the inspected `sendToSTM32()` path does not write that packet to a USB/UART transport. Current callers pass `eStop=false`. This is not an active vision transport or emergency-stop path.
- The two YOLO project copies are nearly identical: 56 of 59 paths have identical blob hashes; only `MainActivity.kt`, `TelemetryServer.kt` and `dashboard.html` differ. Treat them as two maintained variants until their intended relationship is decided. Do not delete one by filename alone.

## 6. Safety boundaries that must remain explicit

1. A successful USB transfer or CZAR ACK is not proof that STM32 accepted or executed a motion command.
2. A MOTION_STATUS ACCEPTED result is not proof that wheels physically stopped.
3. The current dispatcher STOP slot is not a physical emergency stop because no active MotionController/platform adapter consumes it.
4. The current firmware app does not instantiate the L298N driver or start motor PWM for movement.
5. The current peripheral backend rejects all actuator channels as unavailable.
6. No INA226 acquisition/threshold path was found in the active firmware.
7. SUPERSEDED: MOSFET CH4 relay-coil switching. Current path is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. The relay NO power contact disconnects the battery feed to MAINBOARD; STM32 remains powered from Android USB. The physical NC E-STOP contact interrupts relay energization independently of MCU.
8. YOLO must not be treated as a safety dependency or as a source of physical STOP until a versioned vision message, freshness semantics, transport path and STM32-local action policy are specified and tested.
9. Do not enable outputs by setting dispatcher readiness true. Readiness must follow a commissioned adapter with valid, age-qualified feedback and interlocks.

## 7. Implementation order

Use the staged order already present in `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`. This handoff clarifies the exit gates; it does not invent a replacement architecture.

### Stage 0 — Reconcile contracts and hardware capability

- Keep the contract registry synchronized: CZAR V1 transport; ROBOT MOTION V1 common header/core messages; ROBOT CONTROL LINK V1 control/peripheral messages; PLATFORM TELEMETRY V1 poll/response. Update the registry and golden vectors with every additive message.
- Keep historical proposals `SUPERSEDED`; do not copy old pin, transport or relay assumptions into active contracts.
- Freeze the actuator MOSFET channels: CH1 main brush, CH2 side-brush pair, CH3 vacuum. CH4 is not used for E-STOP; retain one logical side-brush actuator.
- Verify the assembled-board wiring and connector mapping against the schematic and the current `.ioc`.
- Record active polarity, logic levels, motor-driver/MOSFET topology, PWM capability and branch protection. Preserve USB, I2C2 and TIM2 allocations.
- Keep traction and peripheral outputs unavailable.

**Exit gate:** there is one reviewed mapping from logical channels to MCU pins/connectors, with unknown electrical values explicitly marked unresolved. No guessed polarity or current limit.

### Stage 1 — Complete the STM32F405 motion platform adapter

- Use the existing TIM5 pulse-capture module; add age/validity logic and a wheel-speed estimator from pulse count/period.
- Establish zero-speed/stale-signal semantics. No pulse edge must not automatically become valid zero speed.
- Calibrate counts/revolution and rolling circumference on the assembled wheels.
- Use the existing differential kinematics and integer PI primitives.
- Implement adapter feedback through `RobotMotionPlatformOps`.
- Bind the existing L298N driver only after its actual pin mapping and polarity are confirmed.
- Implement non-blocking coast/quiet/deadtime direction reversal and fault behavior.
- Keep the adapter HAL/pin-specific; do not put GPIO numbers or L298N details into the portable controller.

**Exit gate:** adapter host tests pass; hardware tests begin with motor power isolated, then one wheel lifted and current-limited; feedback age, direction inference, coast/brake and stop behavior are measured. No chassis operation yet.

### Stage 2 — Integrate RobotMotionController into firmware

- Instantiate the controller and adapter in static firmware-owned storage.
- Keep ARM out of the Android protocol. The local input is PC13 `LOCAL_ARM_BTN` on the WeAct onboard USER KEY. The `.ioc` assignment exists; firmware debounce, edge qualification and ARM invocation remain pending. Current `RobotMotionController_Arm()` rejects `FAULT` and no fault-clear API exists, so fault acknowledgement/recovery must be designed separately. A reset/re-arm must not resume motion automatically.
- Call `RobotMotionController_Step()` from the measured deterministic service schedule.
- Connect dispatcher readiness/status to controller/adapter validity, not a hardcoded success flag.
- Exercise command freshness, replay rejection, lease expiry, heartbeat timeout, STOP priority, disarm and fault latch.
- Keep outputs disabled on invalid/stale feedback or failed interlocks.

**Exit gate:** command-to-controller-to-adapter path is measured with wheels lifted; STOP/watchdog produces a locally measured stop; no implicit arming or restart.

### Stage 3 — Commission peripheral hardware and current supervision

- Implement hardware callbacks for Main brush (CH1), Side-brush Pair (CH2) and Vacuum (CH3). CH4 has no E-STOP role.
- Keep the side-brush pair as one logical actuator; CH4 is not allocated to E-STOP.
- Implement truthful availability, interlock, set and readback behavior.
- Add INA226 `0x41` main-brush and `0x44` vacuum acquisition with sample validity/age, calibration, filtering and channel-specific overload policy.
- Do not claim traction or side-brush current feedback without hardware and a data path; vacuum current is assigned to INA226 `0x44`.
- Treat INA226 as supervisory sensing, not the independent fast protection path.

**Exit gate:** each logical channel has verified OFF/ON/PWM behavior as applicable, truthful readback, local lease/interlock handling, measured current range and independent branch protection.

### Stage 4 — Build the Android operator console and close telemetry runtime

- Add motion control as a separate tab in the existing USB Probe app. Reuse its USB session, service, scheduler, TX Owner and response dispatcher; do not create a second writer or USB connection. Keep Motion Probe and YOLO apps separate.
- Reuse the canonical CZAR V1 transport owner and transport-independent codecs.
- Add/finish Android producers and UI for DRIVE_PRESET and PERIPHERAL_COMMAND using the reconciled contracts/codecs; route all traffic through the existing scheduler and single TX Owner.
- Implement C/Java codecs and tests for PLATFORM_TELEMETRY_REQUEST (0x15) and PLATFORM_TELEMETRY (0x16) against the literal vectors.
- Implement a coherent STM32 telemetry snapshot producer and the correlated P2 poll/response path. Polling must never delay P0 STOP or P1 control/heartbeat.
- Display transport completion, application acceptance and physical execution as separate states.
- Display the fields defined by PLATFORM_TELEMETRY V1 with validity and age. Show INA226 current/peripheral state as unavailable until their own telemetry fields and acquisition paths exist. Map controller-owned FAULT_FLAGS bits using `protocol/ROBOT_FAULT_FLAGS_V1.md`; show platform-adapter bits as raw values until the active adapter contract allocates them.
- Keep one TX owner and the existing completion ownership rules.

**Exit gate:** manual control, STOP priority, telemetry correlation/freshness, lease expiry and reconnect pass on a constrained test setup; no value is shown as valid without source feedback.

### Stage 5 — Implement STM32-local event procedures

- Define a complete event/action table from agreed project requirements and existing tests.
- Separate sensor candidate, confirmation, classification, latch/rearm and action execution.
- Correlate IMU with active motion, encoder/current feedback and platform interlocks.
- Use bounded non-blocking procedure phases, explicit preemption, timeout, cancellation and safe terminal state.
- A procedure may not bypass interlocks, restart after a fault, or resurrect an expired command lease.
- Keep all final decisions and execution local to STM32.

**Exit gate:** deterministic host replay plus injected STOP/fault/communication loss tests; then controlled hardware validation with observable phase and feedback records.

### Stage 6 — Integrate YOLO/vision observations

- Keep the current YOLO detector independent while manual platform control is commissioned.
- Define VISION_EVENT completely: class/track, confidence, coordinate frame, capture timestamp, observation age, sequence/loss policy and stale-data rejection.
- Implement the same contract in the Android producer and STM32 consumer, with golden vectors and tests.
- Route vision through the existing priority scheduler and one TX owner. Vision must never starve STOP/HEARTBEAT.
- Vision observations are not direct actuator commands. STM32 owns the final state, interlocks and action.

**Exit gate:** measured vision freshness and bounded latency under full IMU/control load; local safe behavior when the camera, YOLO process or Android link disappears.



- Keep the current YOLO detector independent while manual platform control is commissioned.
- Define VISION_EVENT completely: class/track, confidence, coordinate frame, capture timestamp, observation age, sequence/loss policy and stale-data rejection.
- Implement the same contract in the Android producer and STM32 consumer, with golden vectors and tests.
- Route vision through the existing priority scheduler and one TX owner. Vision must never starve STOP/HEARTBEAT.
- Vision observations are not direct actuator commands. STM32 owns the final state, interlocks and action.

**Exit gate:** measured vision freshness and bounded latency under full IMU/control load; local safe behavior when the camera, YOLO process or Android link disappears.

## 8. Required verification inventory

Before declaring a stage complete, link:
- exact commit SHA;
- exact build/test command and result;
- test target (host, Android emulator/device, STM32 target);
- physical hardware revision and wiring/configuration used;
- raw logs/CSV or measurement reference;
- known limitations and remaining commissioning values.

At the earlier repository audit, no status checks or workflow runs were returned and the work branch was not included in the observed push filters. CI status and branch filters were not re-queried during this documentation-only contract reconciliation pass. Do not claim current CI is green from the existence of workflow files; recheck before treating CI as a gate.

## 9. Repository cleanup policy

- The 51 tracked STM32 `.bak` snapshots were removed in the audit branch after the explicit cleanup decision. Their removal is recorded in the branch diff; do not restore them as active source files.
- Do not deduplicate all identical blobs mechanically. Some are intentional Gradle wrappers, mirrored protocol notes or model assets.
- Keep the two YOLO project variants separate until the three changed files and their intended purpose are reviewed.
- Treat `android/debug.keystore` as a debug artifact only; never use it as a production signing identity.
- Do not change generated CubeMX files, the `.ioc`, timer allocation or pin mapping without a dedicated hardware review and a separate commit.

## 10. Handoff procedure for any LLM/code session

At the start of every session:

1. Read this file and the root README.
2. Read the canonical contract(s) for the module being changed and their golden vectors.
3. Read the relevant module/hardware contract and the current implementation file(s).
4. Check the current branch, HEAD, worktree/working changes, and relevant CI/test status.
5. Confirm that the proposed change is not already implemented under another module or branch.
6. State the target behavior, exact files to change, dependency boundary and acceptance tests before editing.

Before ending or handing off a session, update this file with:
- current commit SHA and branch;
- files actually changed;
- commands actually run and their results;
- tests not run;
- decisions made (with source);
- open questions and next exact task.

Do not write a planned change as completed. Do not leave an agreed decision in a “proposal” paragraph. Move resolved proposals to the canonical contract/decision record, then remove or mark the old proposal as superseded.

---

**Audit limitation:** this is a repository/source audit of the stated commit and selected architecture, protocol, hardware and integration files. It is not a fresh local build, a physical hardware test, a complete line-by-line audit of every source file, or approval to energize hardware.


## 11. Hardware-map update and E-STOP relay

The 2026-12-15 hardware allocation is the accepted production logical pin/channel map for the current test platform. PC1 is allocated as `ESTOP_RELAY_EN`. Current firmware uses PC1 as the relay permit output. The `.ioc` now additionally assigns PC13 as `LOCAL_ARM_BTN`, using the WeAct onboard USER KEY. The pin is configured as an input with pull-down; the application does not yet sample/debounce it or connect it to `RobotMotionController_Arm()`. No runtime path currently uses the button to request relay energization.

Physical E-STOP architecture: a normally-closed E-STOP contact must interrupt the relay coil circuit independently of the MCU. Relay de-energized is the default power-off state. A normally-open power contact interrupts the battery feed to MAINBOARD. STM32 remains powered independently from Android USB. The contact topology, DC rating, motor inrush/stall capability, coil driver, flyback suppression, external PC1 pull-down and actual N-MOSFET output topology must be reviewed before connecting power. PC1 is a permit request, not physical contact feedback and not a certified safety function.

### INA226 address records

The hardware contract records two address strap configurations on I2C2 PB10/PB11:
- A1=GND, A0=VS (A0 jumper): 7-bit address `0x41`.
- A1=VS, A0=GND (A1 jumper): 7-bit address `0x44`.

Accepted logical assignment is INA226 `0x41` (A1=GND, A0=VS) = main-brush current and INA226 `0x44` (A1=VS, A0=GND) = vacuum-motor current. Physical module straps and I2C scan must still be checked before firmware address constants are committed.

## 12. Local autonomy and command/event responsibility

Android is a supervisor/operator and sensor/vision producer, not a motor-level controller. It sends bounded, versioned requests and timestamped observations. It does not write GPIO, PWM, direction pins or relay outputs directly.

STM32 owns command validation, session/sequence/replay checks and lease expiry; the local command-to-action table and state transitions; deterministic motion control, encoder feedback and local current supervision; local E-STOP/relay permission, watchdog and fault latch; event confirmation, procedure execution, preemption and safe terminal state; and safe behavior when USB/Android disappears.

The intended pipeline is:

```text
Android sensors / YOLO / operator
  -> timestamp + sequence + validity
  -> bounded priority scheduler
  -> one USB TX owner / UsbRequest completion dispatcher
  -> USB CDC / CZAR V1 framing, CRC and transaction ACK
  -> STM32 parser + bounded ingress
  -> ROBOT CONTROL LINK V1 validation / session / sequence / lease
  -> local command/event table
  -> deterministic STM32 state machine
  -> motion controller / platform adapter / peripheral controller
  -> local GPIO/PWM/relay/driver actions
  -> feedback, status and timestamped telemetry
```

CZAR ACK means transport transaction receipt only. Application ACCEPTED means the local dispatcher accepted a request only. Neither proves physical motion or physical stop. Physical STOP completion must be based on local outputs and measured wheel state.

When Android link is lost, STM32 does not wait for Android to decide what to do: command leases expire locally, traction command is invalidated, outputs transition to the locally defined safe state, peripheral leases expire, and the fault/stop state remains latched until the explicit local recovery/ARM procedure succeeds. No automatic re-arm or continuation from a stale command is allowed.

The detailed policy table, service priority model and implementation stages are maintained in `docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md`.


## 13. Accepted production hardware decisions (2026-12-15)

| Item | Accepted allocation / behavior |
|---|---|
| PC0 -> MOSFET CH2 | Both side-brush motors in parallel, one logical actuator |
| PC1 `ESTOP_RELAY_EN` -> relay-module S | Direct 3.3 V logic input; onboard Q1 drives coil |
| PC2 -> MOSFET CH1 | Main brush |
| PC6 / TIM8_CH1 -> MOSFET CH3 | Vacuum PWM |
| INA226 `0x41` (A1=GND, A0=VS) | Main-brush current |
| INA226 `0x44` (A1=VS, A0=GND) | Vacuum-motor current |
| Relay power contact | NO contact in series with battery feed to MAINBOARD |
| STM32 power | Android USB, independent of MAINBOARD battery feed |
| Physical E-STOP | NC contact in series with relay-coil supply, independent of MCU |

SUPERSEDED inventory assumption: the earlier unidentified Omron relay was replaced by the photographed Songle SRD-05VDC-SL-C relay module. Its printed DC ratings and inductive-load suitability require separate verification.

The relay path is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. The `.ioc` now assigns PC13 as the local ARM input, but active firmware still lacks button sampling/debounce and the ARM source integration, complete FB/interlock predicate, runtime relay-permit integration, STOP/fault/watchdog wiring and post-relay VBUS acquisition. No physical E-STOP test or firmware build is claimed by this documentation update.

Android supplies bounded requests and timestamped observations only. STM32 makes all decisions to accept/reject actuator commands using local feedback, interlocks, freshness/lease and fault state. Android cannot directly command GPIO/PWM/MOSFET outputs or decide the final actuator permission. The physical NC E-STOP loop remains independent of Android and firmware.


## 14. Contract reconciliation update (2026-12-15)

The following documents were updated on this branch to carry the accepted hardware and ownership decisions consistently: `README.md`, `docs/PROJECT_STATE_AND_HANDOFF.md`, `docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md`, `docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md`, `docs/architecture/NOTATKA_STM32_HARDWARE.md`, `docs/architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md`, `docs/architecture/ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT.md`, `docs/STM32_DRIVE_PRESET_AND_EVENT_POLICY.md`, `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md` and `protocol/ROBOT_CONTROL_LINK_V1.md`.

The selected production logical GPIO allocation is accepted: PA0/TIM5_CH1 left encoder; PA1/TIM5_CH2 right encoder; PA8/TIM1_CH1 L298N ENA; PA7/TIM3_CH2 L298N ENB; PB12-PB15 L298N IN1-IN4; PC0 MOSFET CH2 side-brush pair; PC1 ESTOP_RELAY_EN directly to relay-module S; onboard Q1 drives the coil; PC2 MOSFET CH1 main brush; PC6/TIM8_CH1 MOSFET CH3 vacuum; PB10/PB11 I2C2; PA11/PA12 USB FS; TIM2 1 MHz 32-bit timebase.

Accepted INA226 assignment is `0x41` (A1=GND, A0=VS) main brush and `0x44` (A1=VS, A0=GND) vacuum. These logical assignments are accepted; physical strap confirmation and I2C scan remain commissioning checks.

SUPERSEDED: E-STOP topology is no longer PC1 -> MOSFET CH4 -> bare relay coil. Current prototype path is USB-side +5 V through physical NC E-STOP to module +, module - to common GND, and PC1 directly to S. The onboard Q1 drives the relay coil. The relay NO contact remains in series with the battery feed to MAINBOARD; STM32 remains USB-powered; physical NC E-STOP interrupts relay energization independently.

Android only sends bounded requests and timestamped observations. STM32 owns command acceptance/rejection and execution decisions based on local FB, interlocks, ARM state, leases, watchdogs and fault state. No Android-originated command can directly energize a GPIO/PWM/MOSFET output or bypass STM32-local validation.

Verification performed for this update: GitHub branch comparison and source-file readback for the ten documents listed above. No local build, host tests, firmware flash, I2C scan, relay test or physical commissioning was performed.
## 15. Accepted sensing and perception decisions (2026-12-15)

### INA226 post-relay MAINBOARD voltage observation

The intended topology is:

- INA226 #1 (0x41) and INA226 #2 (0x44) retain their accepted logical current-monitor assignments: main brush and vacuum respectively.
- Both INA226 VBUS inputs are intended to observe the common MAINBOARD supply rail downstream of the relay's normally-open power contact.
- Both INA226 VCC supplies and their I2C logic remain on the always-on STM32/USB-side supply, independent of the switched MAINBOARD battery rail.
- This adds post-relay bus-voltage feedback. It does not provide mechanical auxiliary-contact feedback and cannot, by itself, prove that relay contacts physically opened. A persistent downstream voltage with relay permission OFF is an isolation anomaly, subject to validated discharge time, thresholds, backfeed analysis and sensor validity.
- The VBUS wiring, common-node topology, VCC supply domain, capacitor discharge and possible alternate/backfeed paths have not yet been physically verified. No thresholds, delays or fault timing are frozen.

### Relay module identification

A photographed single-channel relay module carries a Songle SRD-05VDC-SL-C relay. Its case markings include 10 A at 30 VDC and 10 A at 28 VDC, in addition to 10 A AC ratings. This supersedes the earlier assumption that the only available relay was an unidentified Omron part. The complete board is a relay-driver module, not a bare relay: the 3-pin control header, trigger polarity, supply requirements and terminal order must be verified from board markings/continuity before wiring. The selected prototype topology is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. MOSFET CH4 is not used. The module's onboard Q1 (J3Y) is the NPN coil driver, R1 marking 151 is 150 ohm, LED1 is in the input/base path and D1 is the flyback diode. The module interface decision is closed; bench commissioning remains. The printed DC rating is not sufficient by itself to approve motor-load interruption; verify inductive-load rating, actual battery voltage, inrush/stall current, suppression and module thermal limits.

### Lift, impact and vision anomaly policy

- Lift/tip detection is a latched safety event, especially for the mower/blade platform. An accelerometer can detect a transient change in specific force/orientation; it does not measure static height. A lift candidate must be confirmed from a time window and then latched until explicit local re-arm. Blade and drive actions remain platform-specific and must be specified in the mower adapter contract.
- Strong impact is a separate event class. Preserve signed XYZ acceleration and gyro observations over a window; do not infer physical impact direction from a single signed accelerometer sample before mounting/sign validation.
- A vision-derived anomaly is not confirmed from one YOLO frame. The agreed policy is temporal persistence across multiple frames. If the visual tracking reference is lost, acquire a new reference and require consistent observations against it before confirming the anomaly. The exact N-of-M/consecutive-frame rule, time window, confidence threshold and reacquisition criteria are not yet selected.
- YOLO object detection and visual odometry are separate functions. YOLO class/box detections alone do not measure robot displacement or yaw. Visual odometry requires a distinct tracking/motion-estimation stage.
- Visual odometry is deliberately deferred until the Exynos 9810 PCB and camera have their final physical mounting and angle. The current priority is the base hardware, safe actuation and local feedback.
- When implemented, compare age-qualified visual motion against timestamped Android command history and, where available, wheel odometry and IMU gyro. Preserve source timestamps/clock domains and sequence/reference identity. A disagreement is a supervisory anomaly input; STM32 retains final stop/latch authority. Stale frames or a lost reference cannot independently confirm a motion anomaly.

### Current implementation boundary

These are accepted design decisions and hardware observations, not implemented firmware behavior. No INA226 VBUS acquisition path, lift/impact event state machine, visual odometry pipeline or multi-frame vision confirmation is claimed as integrated or commissioned. The photographed relay board has not been electrically characterized or approved for battery isolation.
## 16. Documentation reconciliation: relay module, INA226 VBUS and staged vision (2026-12-15)

### Decisions recorded

- Use the complete photographed single-channel Songle SRD-05VDC-SL-C relay module as the selected relay hardware; do not extract the relay from the Omron assembly. The board's input pinout, active level, supply and contact terminal mapping still require electrical verification.
- Both INA226 VBUS inputs are intended to monitor the common MAINBOARD rail downstream of the relay contact. Both INA226 VCC/I2C supplies remain on the always-on STM32/USB-side supply. This is post-relay bus-voltage feedback, not mechanical relay-contact feedback.
- Lift/tip is a latched event requiring explicit local re-arm. Strong impact remains a separate event and requires a signed XYZ/gyro time window and physical sign validation.
- Vision-derived anomalies require persistence across multiple frames. After loss of visual reference, reacquire a reference and require consistent observations before confirmation. Numeric frame counts, thresholds and time windows remain open.
- YOLO object detection is distinct from visual odometry. Visual odometry is deferred until the Exynos 9810 PCB/camera have final mounting geometry; base hardware and local feedback take priority. STM32 remains the final stop/latch authority.

### Files changed in this documentation batch

- README.md
- docs/PROJECT_STATE_AND_HANDOFF.md
- docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md
- docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md
- docs/architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md
- docs/architecture/ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT.md
- docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md

No firmware source, CubeMX configuration, protocol bytes, codec, golden vector or GPIO allocation was changed. Historical Omron/bare-coil descriptions are superseded for the selected relay inventory; do not use them as wiring instructions for the relay module.

### Verification and limitations

- Confirmed the work branch exists and is 25 commits ahead / 0 behind the audited base before this documentation batch. The base commit was 220f81891b91f88252796066bb76efab9877acd5.
- Re-read the current README, handoff, hardware, local autonomy, control-link, console/event and STM32 baseline documents before editing.
- Re-read the updated files after each documentation batch. The latest correction replaces the earlier external-transistor-stage proposal with direct PC1-to-S wiring based on the supplied module schematic and close-up board marking.
- No local build, host tests, Android build, firmware flash, I2C scan, relay electrical test, VBUS continuity test or physical commissioning was performed.
- SUPERSEDED wiring question: PC1-direct-to-IN versus CH4 relay path. The accepted prototype wiring is USB-side +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly; CH4 is not used. No external transistor is required; the module has onboard NPN Q1 (J3Y), R1=150 ohm, LED1 and flyback diode D1.

The commit at the end of the preceding documentation batch was b0c55e1c9494155276515b575810669990490c35; this handoff update is a subsequent documentation commit on the same work branch.
## 17. Corrected E-STOP relay-control topology (2026-12-15)

The user confirmed the actuator MOSFET module is powered directly from the 4S1P pack. Consequently its CH4 cannot serve as an independent relay-control supply and is removed from the E-STOP path.

Accepted block-level topology:

1. 4S1P powers the actuator MOSFET module and actuator power domain.
2. STM32 USB-side +5 V supplies the relay-control domain independently of the 4S1P-powered actuator module.
3. STM32 PC1 (ESTOP_RELAY_EN, 3.3 V) connects directly to the relay module S input.
4. The relay module's onboard NPN Q1 (J3Y) drives the coil; R1 marking 151 is 150 ohm in the LED/base path and D1 is the flyback diode.
5. A physical NC E-STOP contact interrupts relay energization independently of firmware.
6. The relay NO power contact disconnects the battery feed to MAINBOARD. STM32 remains USB-powered and can continue observing post-relay INA226 VBUS.

This supersedes the previous PC1 -> MOSFET CH4 -> bare Omron coil path and all descriptions assigning CH4 to E-STOP. PC1 remains named ESTOP_RELAY_EN; the firmware default-LOW behavior remains appropriate at the logical level. No firmware, GPIO allocation or CubeMX file was changed in this documentation update.

SUPERSEDED checklist: the external-transistor-stage questions are closed by the module schematic and direct S-input wiring recorded in §18. Remaining prototype commissioning checks are listed in §18; no external transistor is part of the selected wiring.

Documentation files updated for this correction: README.md, docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md, docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md, and docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md. No build or physical test was performed.

## 18. Final relay-module interface decision for the prototype (2026-12-15)

The relay module wiring decision is closed for the prototype. The supplied schematic and close-up board markings establish the onboard driver; no external transistor stage is added.

- Module +: STM32 USB-side +5 V, with the physical NC E-STOP contact in series with this supply feed.
- Module -: common logic GND shared with STM32.
- Module S: direct connection to STM32 PC1 ESTOP_RELAY_EN (3.3 V logic).
- Onboard Q1 marked J3Y: NPN low-side relay-coil driver.
- R1 marked 151: 150 ohm, in the input LED/base path.
- LED1: input indicator; D1: coil flyback diode.
- Relay NO contact: series interruption of the 4S1P battery feed to MAINBOARD.
- MOSFET actuator module CH4: not used for E-STOP.
- INA226 VBUS: intended post-relay MAINBOARD bus observation; INA226 VCC/I2C remain on the always-on STM32/USB-side supply.

This supersedes the earlier external-transistor-stage proposal. The prototype interface design is closed; only bench commissioning remains: verify the board's + / - / S and COM/NO/NC markings by inspection/continuity, test S activation from 3.3 V, test physical NC interruption, verify post-relay VBUS decay/backfeed behavior, and confirm the relay's DC/inductive-load capability for the actual MAINBOARD current. No electrical or load test is claimed by this documentation change.


## 19. Contract reconciliation and user decisions (2026-12-15)

The user approved the following implementation decisions:

1. Extend the existing Android USB Probe with a separate motion-control tab. Do not put motion controls on the existing diagnostic screen and do not create a second USB transport owner.
2. First-stage ARM/re-arm is local and manual. There is no Android ARM message. The local physical control is the onboard WeAct USER KEY on PC13 (`LOCAL_ARM_BTN`); firmware debounce and ARM integration remain pending. Reset, reconnect, HEARTBEAT and event-latch clear must not automatically resume movement.
3. Add detailed traction telemetry as an additive application message family. Because the current CZAR adapter is stop-and-wait, telemetry is polled: PLATFORM_TELEMETRY_REQUEST (0x15, Android -> STM32) and PLATFORM_TELEMETRY (0x16, STM32 -> Android). P2 polling shares the existing TX Owner. The 72-byte telemetry body reports command/state, requested and estimated velocities, pulse counts, wheel velocities, feedback ages, validity, interlocks and aggregate fault flags.
4. Keep the existing CZAR V1 frame and core IMU_BATCH/MOTION_RESULT bytes unchanged. The shared registry now includes control/peripheral types 0x03 and 0x10–0x14, polled telemetry 0x15/0x16, configuration 0x30/0x31 and result V2 0x32/0x33. VISION_EVENT 0x20 remains a proposal. See `protocol/README.md` for the canonical index.
5. The shared FAULT_FLAGS bit registry is defined in `protocol/ROBOT_FAULT_FLAGS_V1.md`; controller-owned bits are mapped and platform-specific lower 24 bits remain reserved for the future adapter.
6. The selected E-STOP prototype wiring is direct PC1 -> relay-module S; the module's onboard Q1 drives the coil. Module + is fed from USB-side +5 V through the physical NC E-STOP, module - is common GND, and MOSFET CH4 is unused. No external transistor stage is required.
7. The current wheel sensors are single-channel optical pulse sensors. Direction is inferred from the applied H-bridge direction; it is not measured quadrature direction.

This pass changed documentation/contracts only. No C/Java codec, firmware runtime, Android UI, CubeMX file, GPIO allocation or hardware wiring was changed. No local build, host test, Android build, firmware flash or physical commissioning was performed. The new telemetry wire contract and vectors are defined but not yet implemented.

## 20. CubeMX PC13 regeneration and firmware build (2026-12-15)

The user regenerated the STM32F405 CubeMX project after assigning the onboard WeAct USER KEY to PC13 and pushed the generated files to the work branch.

- Repository branch: `work/repository-contract-audit-2026-12-15`
- Commit: `ebfd3a835e5759f29d6991c4b096624883ff6346` (`CubeMX_build_PC13`)
- The commit updates `Core/Inc/main.h`, `Core/Src/gpio.c`, the CubeMX `.ioc`, and the CubeMX configuration report/text export.
- Generated symbol: `LOCAL_ARM_BTN_Pin = GPIO_PIN_13`, `LOCAL_ARM_BTN_GPIO_Port = GPIOC`.
- Generated GPIO configuration: PC13 input, internal pull-down, no EXTI.
- The output initialization still writes PC0/PC1/PC2 and PB12–PB15 LOW before configuring them as push-pull outputs.
- The repository comparison against `feature/stm32-test-platform-adapter-v1` is 138 commits ahead / 0 behind.

User-reported STM32CubeIDE build result:
- Target: `STM32F405_USB_CDC.elf`
- Result: 0 errors, 1 warning.
- `.text`: 88,480 B; `.data`: 336 B; `.bss`: 37,968 B; total: 126,784 B.
- Sole warning: `robot_peripheral_controller.c:71: fill_status defined but not used (-Wunused-function)`.

Source audit confirms `fill_status()` is a file-local static helper with no call sites in the current `robot_peripheral_controller.c`. It is dead code and does not prevent linking. Track its removal or intentional reuse as a small warning-cleanup task; do not suppress the compiler warning globally.

Evidence boundary: the build result and size figures are user-reported from STM32CubeIDE. The repository state, generated PC13 configuration and unused helper were independently read back from GitHub. No independent local cross-build, flash, or physical PC13 button test was performed.

PC13 is now allocated and generated, but local ARM behavior is still not implemented: no debounce, startup released-state qualification, fresh-edge handling or call into `RobotMotionController_Arm()` exists yet. The ARM input is not an E-STOP and must not clear arbitrary controller faults.

Next implementation stage remains the concrete STM32F405 vacuum-platform adapter (Stage 1 in `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`). Before enabling any controller readiness or ARM path, close the adapter feedback contract: age-qualified wheel-speed estimates, stale/no-pulse semantics, differential kinematics, PI integration, L298N output sequencing and coherent platform feedback. The local PC13 ARM path belongs in the subsequent controller-integration stage and must remain a permission input, not a direct actuator/relay output.

## 21. Stage 1 slice: HAL-independent wheel-speed estimator (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_speed_estimator.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_speed_estimator.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_speed_estimator.c`

The estimator consumes a HAL-independent projection of one wheel's encoder snapshot. It uses
the existing `RobotWheelEncoderMath_ComputeSpeedMmS()` primitive with one pulse per measured
period, then applies age qualification using TIM2's 1 MHz timestamp domain.

Statuses:
- `NO_EDGE`: no edge since capture initialization.
- `NO_PERIOD`: first edge received, no complete pulse interval yet.
- `VALID`: fresh edge, nonzero period and known inferred direction.
- `DIRECTION_UNKNOWN`: pulse magnitude available, but direction was passed as zero.
- `STALE`: edge age exceeded the caller-supplied threshold; speed outputs are zero.
- `INVALID`: capture inactive or no usable estimate.

The estimator never reports physical STOP. No-edge/stale feedback must remain invalid for
closed-loop control and stop-completion proof. Direction is not measured by the single-channel
optical sensor; the future adapter must pass a sign only when the applied H-bridge direction is
known to have remained stable throughout the measured pulse interval. During coast/reversal or
an uncertain direction epoch, pass zero.

Configuration requires caller-supplied counts/revolution, wheel circumference in micrometres,
and maximum edge age. The 720 counts/revolution / 191640 um scale remains nominal hardware-note
data; the 100000 us value in the host fixture is test-only. No production speed scale, freshness
timeout, minimum pulse rate or stop threshold has been commissioned.

### Verification

Host test command is recorded in `tests/README.md`. The estimator source and test were compiled
with `cc -std=c99 -Wall -Wextra -Werror -pedantic`; the recorded run output was:

```
ROBOT WHEEL SPEED ESTIMATOR tests: PASS
```

The test covers no-edge startup, first edge/no period, forward/reverse inferred sign, active
pulse with unknown direction, stale rejection, age boundary across TIM2 uint32 wrap, invalid
configuration/arguments and inactive capture. The STM32 GitHub Actions workflow now includes
this host-test compile/run step before the firmware cross-build; no Actions run for this branch
has been observed yet.

The CubeIDE project has recursive `Core` source entries and the repository build script discovers
all `.c` files under `Core/Src`, so the new source is in the existing source-tree inclusion
pattern. No CubeIDE rebuild of this new commit, ARM cross-build, firmware flash or physical
encoder test has yet been performed.

### Remaining Stage 1 work

1. Build per-wheel estimator inputs from the atomic TIM5 snapshot.
2. Define how the adapter proves direction stability across each pulse interval, especially
   during coast and reversal.
3. Select measured/commissioned geometry and freshness parameters; keep nominal values separate.
4. Implement differential target generation, PI state, bounded control cadence and L298N output
   sequencing with non-blocking coast/quiet/deadtime handling.
5. Produce coherent feedback validity, interlocks, faults and measured stopped-state semantics.

No adapter is instantiated, no PWM is started, no motion controller is integrated, and no traction
output behavior changed in this slice.



## 22. Stage 1 slice: H-bridge direction epoch tracker (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_direction_tracker.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_direction_tracker.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_direction_tracker.c`

The helper records the timestamp of each change in adapter-confirmed applied direction
(-1, coast/unknown 0, +1). It supplies a nonzero inferred sign only when the latest transition
is strictly earlier than the complete pulse interval represented by the ending TIM2 edge
timestamp and TIM5 pulse-period duration. A transition within the interval, after the ending
edge, or an interval above INT32_MAX returns unknown direction. Unsigned subtraction handles
TIM2 wrap; the comparison is conservative when uint32 ordering is ambiguous.

### Existing source contract confirmed

- `RobotWheelEncoder_GetSnapshot()` masks interrupts around the complete left+right
  snapshot and now captures `snapshot_timestamp_us` from TIM2 inside that same critical section.
  The adapter uses this timestamp for age qualification, avoiding a pre-snapshot caller timestamp
  racing with a new capture ISR.
- `RobotWheelSpeedEstimator_Estimate()` remains HAL-independent and receives each wheel's
  projected fields separately.
- `RobotDifferentialDrive_UpdateWheelPI()` is the existing PI primitive; there is no separate
  `robot_wheel_speed_pi.c/.h` module.
- `RobotL298nDrive_SetWheel()` rejects a direct nonzero sign reversal, zeros PWM, and returns
  `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`. The adapter must explicitly represent coast,
  perform its non-blocking quiet/deadtime sequence, then apply the new direction.
- `RobotMotionPlatformFeedback.stopped` is contractually a physically validated stop threshold,
  not a zero setpoint or zero PWM indication.

### Verification and boundary

The helper has a host test for startup unknown state, forward/reverse direction, transition
inside the pulse interval, transition after the ending edge, coast, uint32 timestamp wrap,
invalid direction and ambiguous pulse duration. The STM32 workflow now includes this test and
adds the active work branch to its push filters; the earlier workflow branch list did not include
this work branch, so push-triggered CI would not have run there.

The helper is not yet called by a concrete platform adapter. No PI, L298N, PWM, motion-controller
or firmware runtime path was changed. No physical test or commissioning was performed.

### Remaining Stage 1 work

1. Project the atomic left/right encoder snapshot into separate estimator inputs and run the
   direction tracker for each wheel.
2. Implement target generation, PI gating on valid feedback, and a startup strategy that does
   not silently reinterpret invalid encoder feedback as measured zero speed.
3. Implement independent per-wheel non-blocking coast/quiet/deadtime/reversal states.
4. Define commissioning-only geometry, control cadence, freshness, quiet/stop thresholds and
   PI/startup parameters; leave adapter readiness false while required values are absent.
5. Produce one coherent feedback snapshot with validity, interlocks, faults and a defensible
   stopped-state threshold before integrating `RobotMotionController`.


## 23. Stage 1 slice: vacuum-platform encoder feedback adapter (2026-12-15)

Implementation refinement: `RobotWheelEncoderSnapshot` now carries a TIM2 sample timestamp read
inside the same interrupt-masked critical section as both wheel channels. The adapter no longer
accepts a caller-supplied `now_us` that could predate an encoder ISR occurring during snapshot
acquisition. Host fixtures set this snapshot timestamp explicitly.


### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_stm32_vacuum_platform_adapter.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_platform_adapter.c`
- `docs/STM32_INTEGRATIONS/test_robot_stm32_vacuum_platform_adapter.c`
- `tests/stm32_host_stubs/stm32f4xx_hal.h`

The adapter binds an already initialized `RobotWheelEncoder` capture owner and requires
caller-supplied estimator configuration for both wheels. Each update obtains exactly one
`RobotWheelEncoder_GetSnapshot()` result, projects the left and right channels independently,
uses the matching direction tracker, and invokes the existing age-qualified estimator.

The published feedback contains both wheel estimates, the sample timestamp, a per-wheel
validity mask, `snapshot_valid` and aggregate `feedback_valid`. The latter is true only when
both wheel estimates are `VALID`. A successful snapshot read is not conflated with valid wheel
feedback. A failed snapshot read clears the published snapshot so an old valid pair cannot be
reused as current data.

### Host verification

The adapter host test uses a mock implementation of the encoder snapshot provider and a minimal
HAL type stub. It covers separate left/right projections and signs, independent invalidation
when only one wheel crosses a direction epoch, stale/no-edge states, and snapshot-read failure.
The local host compile used C99 with `-Wall -Wextra -Werror -pedantic`; the equivalent
adapter/estimator/tracker integration scenarios passed. The repository workflow now contains
the same compile/run test command before the STM32 cross-build and includes both test and stub
paths in push and pull-request filters.

This host test does not execute the real TIM5 ISR or prove the interrupt-masked snapshot on
hardware. It validates the adapter logic against a deterministic snapshot provider.

### Explicit implementation boundary

This adapter slice is not yet a complete `RobotMotionPlatformOps` implementation. It does not
generate differential wheel targets, run PI, bind/start PWM, sequence L298N outputs, infer
physical stopped state, or run from `RobotFirmwareApp_Service()`. It does not change any motor
output behavior. Estimator scaling and freshness values are supplied by the caller; test fixture
values are not production configuration.

### Remaining Stage 1 work

1. Add differential target generation using the existing `RobotDifferentialDrive` primitive.
2. Define a safe startup/open-loop acquisition phase so invalid encoder feedback is never
   silently treated as measured zero by PI.
3. Add PI updates with bounded cadence and explicit invalid-feedback behavior.
4. Bind L298N and implement per-wheel non-blocking coast, quiet qualification, deadtime and
   direction application.
5. Define commissioned stop threshold/quiet duration and produce the final
   `RobotMotionPlatformFeedback` validity, readiness, interlock, fault and stopped semantics.
6. Only after those are tested, connect the adapter to `RobotMotionController`; keep firmware
   outputs disabled until the separate commissioning stage.


## 24. Stage 1 adapter host verification and CI reconciliation (2026-12-15)

GitHub Actions run `49600034261` executed the repository's host test steps after the adapter
slice was added:
- wheel-speed estimator host tests: PASS;
- wheel direction tracker host tests: PASS;
- vacuum-platform adapter encoder-feedback host tests: PASS.

The job then failed in the pre-existing static LCD observer contract test, before the STM32
cross-build step. The two reported assertions are outside the motion adapter:
- `test_main_observer_does_not_invent_motion_state` expects `LCD_DiagnosticInit();` directly
  in `main.c`, while the current entrypoint delegates initialization to
  `RobotFirmwareApp_Init()` and the LCD initialization is owned there;
- `test_mapping_is_fail_closed_until_verified` expects
  `LCD2004_PCF8574_MAPPING_VERIFIED 0U`, while the current board config sets it to `1U`
  based on the separately documented board-trace mapping decision.

These assertions require their own contract reconciliation. They were not changed as part of
the motion adapter work. The workflow was reordered so the STM32 compile/link step runs before
the unrelated LCD observer contract test; subsequent run `49600420719` passed the estimator, direction-tracker and adapter encoder-feedback host tests and passed the STM32F405 compile/link step. The LCD observer contract test then failed, so artifact upload was skipped. This cross-build evidence covers the encoder-feedback adapter slice, not the later differential-target/PI additions.

## 25. Stage 1 slice: differential wheel targets and feedback-gated PI (2026-12-15)

### Repository implementation

Extended `robot_stm32_vacuum_platform_adapter` with:
- caller-supplied `RobotDifferentialDriveConfig`;
- `SetBodyVelocityTarget()`, using the existing differential kinematics primitive;
- independent `RobotDifferentialDriveWheelState` for left and right PI;
- `UpdateWheelControl()`, which only updates PI when both wheel estimates are valid and the
  elapsed sample interval is nonzero and within `max_update_interval_us`;
- `GetControlOutput()`, returning wheel targets, signed duty requests and a separate
  `control_valid` qualifier.

A target sign change resets that wheel's integral state. Invalid feedback resets both PI states,
zeros both duty requests and invalidates the control output. The first valid feedback sample
establishes the PI time origin and produces no duty request; a later valid sample is required
before PI can run. The adapter still does not call L298N or start PWM.

### Explicit startup limitation

No open-loop startup/breakaway duty or startup timeout is selected. Therefore the current PI path
deliberately does not initiate movement from an invalid/no-edge standstill estimate. This avoids
silently treating missing encoder feedback as measured zero speed, but means a separate bounded
startup acquisition policy is required before closed-loop motion can begin. Its values must be
commissioned, not inferred from nominal motor data.

### Verification status

The adapter host test now covers differential wheel targets, PI output calculation with separate
signed wheel measurements, first-sample time-origin behavior, and PI inhibition/reset when one
wheel's direction epoch becomes ambiguous. The CI host-test compile command links
`robot_differential_drive.c` with the adapter. The test fixture values (300 mm track width,
500 mm/s wheel limit, proportional gain Q8=256 and zero integral gain) are test-only, not
production tuning.

No L298N/PWM operation, motion-controller callback, runtime scheduling, startup strategy,
physical stopped-state proof or hardware commissioning is included in this slice.

## 26. Differential/PI host-test link correction (2026-12-15)

The first CI run of the differential-target/PI adapter test (`49600926338`) exposed a test
command defect, not a C implementation defect: the adapter test linked the adapter source but
omitted the existing `robot_differential_drive.c` implementation, producing unresolved
references to the differential target and PI functions. The source was initially added to the
direction-tracker test command by an imprecise workflow edit. The workflow and
`tests/README.md` were corrected so `robot_differential_drive.c` is linked by the adapter test
only. Corrected run `49601411660` completed the wheel-speed estimator, direction-tracker and adapter
target/PI host tests successfully and passed the STM32F405 compile/link step. The same unrelated
LCD observer contract test then failed after the build, so artifact upload was skipped. This
verifies the differential-target/PI code compiles for the STM32 target and its host test passes;
it does not verify motor behavior or commissioning.

## 28. Stage 1 slice: non-blocking wheel-output reversal sequencer (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_output_sequencer.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_output_sequencer.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_output_sequencer.c`

The portable per-wheel sequencer plans `COAST`, `WAIT`, `APPLY` and `HOLD` actions. A
nonzero sign reversal first requires a confirmed coast; it then waits for the caller-supplied
reversal deadtime before allowing the latest requested sign to be applied. First-ever
energization does not require reversal deadtime. Zero duty coasts an energized wheel and holds
an already coasted wheel. All state transitions are explicit and non-blocking.

Hardware confirmation is intentionally separate from planning:
- call `ConfirmCoast()` only after `RobotL298nDrive_Coast()` reports success;
- call `ConfirmApplied()` only after `RobotL298nDrive_SetWheel()` reports success;
- if the L298N driver unexpectedly reports `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`, record
  the resulting coast and restart the deadtime.

The adapter now binds the sequencer to `RobotL298nDrive` through explicit attach/start/apply
APIs. `StartDrive()` is separate from adapter initialization and starts both PWM channels at
zero. `ApplyDriveOutput()` executes coast/deadtime/apply actions without blocking, confirms
sequencer state only after the driver reports success, and latches output faults. The deadtime is
not a physical stopped-state proof and no production value has been selected; it must be measured
and commissioned for the actual motors/chassis before reversal is enabled.

### Verification

The portable host test covers first energization, coast-before-reversal, exact deadtime boundary,
latest requested direction during the wait, same-direction duty update, zero-duty coast/hold,
uint32 timer wrap and invalid inputs. A C99 `-Wall -Wextra -Werror -pedantic` local compile/run
passed using an equivalent harness; the repository workflow now includes the host test before
the STM32 compile/link step. No L298N hardware operation or physical test is claimed.

## 29. Stage 1 slice: L298N binding in vacuum-platform adapter (2026-12-15)

### Repository implementation

The adapter now accepts an initialized but not-started `RobotL298nDrive` through
`AttachDrive()`. It requires a caller-supplied reversal deadtime in the unambiguous uint32
half-range. `StartDrive()` explicitly calls `RobotL298nDrive_StartZero()`; no adapter init
function starts PWM.

`ApplyDriveOutput()` processes each wheel independently:
- valid PI output is passed to the per-wheel output sequencer; invalid control feedback requests
  coast;
- `COAST` calls `RobotL298nDrive_Coast()`, then confirms coast and records direction zero;
- `WAIT`/ `HOLD` perform no blocking work;
- `APPLY` calls `RobotL298nDrive_SetWheel()`, then confirms the applied sign and updates the
  direction epoch only after success;
- an unexpected `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED` is treated as driver-confirmed coast;
- other driver errors latch `output_fault` and request `RobotL298nDrive_Stop()`.

TIM2 is sampled after the hardware operation to timestamp the applied direction. The adapter does
not call the L298N driver from ISR context and contains no delay loop.

### Remaining functional gate

This integration is not yet an operational drive path. With the current safety policy, PI requires
valid encoder feedback, but a stationary wheel has no valid pulse period. Therefore the robot
cannot initiate movement from rest using PI duty alone. A bounded startup acquisition policy is
required before runtime integration: per-wheel startup duty, acquisition timeout, feedback
handoff, and fault behavior must be explicit and parameterized. No values are selected here.
Also still missing are final `RobotMotionPlatformFeedback` stop/readiness semantics,
`RobotMotionPlatformOps` callbacks and `RobotFirmwareApp_Service()` integration.

The adapter host test now uses mocked L298N and TIM2 providers to verify explicit zero-duty
start, per-wheel independent operation, coast-before-reversal, exact deadtime boundary, direction
epoch updates, invalid-feedback coast, stale PI-duty expiry, rejected re-init with a started
drive, PWM-start failure and latched output failure. The STM32 workflow compiles this test with
the real adapter/sequencer and mocked HAL/L298N boundary. No motor output was enabled by this
source change. No physical test or commissioning is claimed.
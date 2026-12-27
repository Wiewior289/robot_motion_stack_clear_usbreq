# MOTION DIAGNOSTIC EVENT CHANNEL V1

Status: ADDITIVE APPLICATION CONTRACT; SOURCE IMPLEMENTED; CI PASS; HARDWARE VALIDATION PENDING.
Transport: unchanged CZAR V1, one request/one response, existing ACK/retry.
Application header: unchanged 12-byte ROBOT MOTION application header.
Purpose: bounded causal event capture for ARM/DISARM, relay permit, motion controller,
traction adapter and low-level drive output diagnosis. This is not a control channel.

## 1. Design constraints

- No new USB endpoint, USB writer, unsolicited frame, printf output or blocking I/O.
- Android uses the existing USB TX Owner and CZAR transaction path.
- Diagnostic polling is opt-in and runs only while the Android diagnostic recorder is active.
- Diagnostic polling is lowest scheduling priority: below STOP, SET_MOTION, HEARTBEAT,
  BENCH_CONTROL and IMU_BATCH. A queued diagnostic poll is coalesced to one pending request.
- Polling must not change ARM, relay, PWM, motion, watchdog, lease or IMU behavior.
- STM32 event production is a bounded, non-blocking ring-buffer write. No formatting,
  allocation, USB call, lock wait or printf occurs in a producer.
- Events are observations of software decisions and output requests. A GPIO write/readback
  is not proof of relay contact state. A PWM register snapshot is not proof of motor torque.
- The CZAR response ACK confirms receipt of the response only.

## 2. Message registry

| Type | Name | Direction | Body |
|---:|---|---|---:|
| 0x1B | MOTION_DIAGNOSTIC_REQUEST | Android -> STM32 | 4 bytes |
| 0x1C | MOTION_DIAGNOSTIC_RESPONSE | STM32 -> Android | 20 + 32*N bytes |

Values 0x1B and 0x1C are unassigned in the current canonical application registry.
They are allocated by this contract. The existing 0x15/0x16 platform telemetry and
0x17/0x18 service timing pairs remain unchanged.

## 3. MOTION_DIAGNOSTIC_REQUEST (0x1B)

Body exactly 4 bytes, little-endian:

| Offset | Size | Type | Field | Rule |
|---:|---:|---|---|---|
| 0 | 1 | u8 | MAX_RECORDS | 1..8 |
| 1 | 1 | u8 | REQUEST_FLAGS | Must be zero in V1 |
| 2 | 2 | u16 | RESERVED | Must be zero |

A request returns up to MAX_RECORDS oldest queued records. An empty response is valid.
There is no destructive reset operation. Diagnostic event sequence numbers are monotonic
within one STM32 boot and let Android detect gaps across polling/transport loss.

Polling target: 10 Hz; allowed implementation range 2..20 Hz. This is an Android scheduling
policy, not a guaranteed service rate. Do not enqueue another poll while one is queued or
in flight. Do not poll when recording is stopped.

## 4. MOTION_DIAGNOSTIC_RESPONSE (0x1C)

Body header exactly 20 bytes, followed by RECORD_COUNT records:

| Offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID |
| 4 | 4 | u32 | FIRST_RECORD_SEQUENCE |
| 8 | 4 | u32 | LAST_RECORD_SEQUENCE |
| 12 | 4 | u32 | TOTAL_RING_DROPS |
| 16 | 1 | u8 | RECORD_COUNT |
| 17 | 1 | u8 | RESPONSE_FLAGS |
| 18 | 2 | u16 | RESERVED |

RESPONSE_FLAGS bit 0 is RING_OVERFLOW_SEEN since boot; other bits are zero.
When RECORD_COUNT is zero, FIRST_RECORD_SEQUENCE and LAST_RECORD_SEQUENCE are zero.
Otherwise they match the first and last records in this response. The body length must equal
20 + RECORD_COUNT*32. RECORD_COUNT must not exceed the requested MAX_RECORDS or 8.

### Event record (32 bytes)

| Offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | RECORD_SEQUENCE |
| 4 | 4 | u32 | STM32_TIMESTAMP_US |
| 8 | 2 | u16 | EVENT_CODE |
| 10 | 1 | u8 | SOURCE_ID |
| 11 | 1 | u8 | EVENT_FLAGS |
| 12 | 4 | u32 | COMMAND_ID |
| 16 | 4 | i32 | ARG0 |
| 20 | 4 | i32 | ARG1 |
| 24 | 4 | u32 | ARG2 |
| 28 | 4 | u32 | ARG3 |

All fields are little-endian. STM32_TIMESTAMP_US is the local TIM2 time domain.
Android must preserve it as a separate clock domain and must not subtract it from
Android elapsedRealtimeNanos. Correlation uses CZAR SESSION_ID/SEQUENCE, application
MESSAGE_ID and RECORD_SEQUENCE.

EVENT_FLAGS bit 0 means the event carries a valid hardware-register snapshot in ARG2/ARG3
according to its EVENT_CODE; bit 1 means an associated value is invalid/unavailable.
Other bits are zero.

## 5. Source IDs

| Value | Name |
|---:|---|
| 1 | FIRMWARE_APP |
| 2 | CONTROL_DISPATCHER |
| 3 | MOTION_CONTROLLER |
| 4 | RELAY_PERMIT_POLICY |
| 5 | ESTOP_RELAY_GPIO |
| 6 | VACUUM_PLATFORM_ADAPTER |
| 7 | WHEEL_ENCODER |
| 8 | WHEEL_ESTIMATOR_PI |
| 9 | L298N_OUTPUT |
| 10 | STM32_TIMER_GPIO |

Unknown source IDs must be retained numerically by Android.

## 6. Event codes

| Value | Name | ARG0 | ARG1 | ARG2 | ARG3 |
|---:|---|---|---|---|---|
| 0x0001 | ARM_REQUEST | ARM reason/request code | controller state | armed | fault flags |
| 0x0002 | ARM_RESULT | accepted (0/1) | ARM reason | controller state | fault flags |
| 0x0003 | DISARM_REQUEST | request code | controller state | armed | fault flags |
| 0x0004 | DISARM_RESULT | accepted (0/1) | controller state | armed | fault flags |
| 0x0005 | RELAY_PERMIT_ACTION | policy action | policy call result (0/1) | PC1 requested level | GPIO readback/unknown |
| 0x0006 | HEARTBEAT_STATE | accepted/expired | heartbeat sequence | session low 32 bits | watchdog age/unknown |
| 0x0007 | MOTION_COMMAND_RESULT | command code | dispatcher result | controller state | fault flags |
| 0x0008 | CONTROLLER_STATE | previous state | new state | stop reason or 0xFFFFFFFF if unavailable | fault flags |
| 0x0009 | FEEDBACK_READ | result | feedback_valid | stopped | fault flags |
| 0x000A | WHEEL_FEEDBACK | wheel ID (0 left, 1 right) | signed speed mm/s | pulse count low 32 | feedback age ms |
| 0x000B | WHEEL_CONTROL_MODE | wheel ID | control mode | estimator valid | RobotWheelStartupAcquisition status |
| 0x000C | WHEEL_TARGET | wheel ID | target speed mm/s | requested duty permille | control_valid |
| 0x000D | PI_OUTPUT | wheel ID | measured speed mm/s | duty permille | update interval us |
| 0x000E | DIRECTION_PREPARE | wheel ID | direction (-1/0/+1) | output action | result |
| 0x000F | SET_WHEEL_RESULT | wheel ID | signed command | driver result | timer CCR snapshot |
| 0x0010 | OUTPUT_FAULT | fault source | driver result | fault flags | output state |
| 0x0011 | PWM_REGISTER_SNAPSHOT | timer/channel ID | CCR value | CCER | BDTR/MOE or 0 if unavailable |
| 0x0012 | GPIO_REGISTER_SNAPSHOT | port/pin ID | ODR bit | IDR bit | mode/config or 0 if unavailable |
| 0x0013 | SESSION_CHANGE | old session low 32 bits | new session low 32 bits | controller state | armed or 0xFFFFFFFF if unavailable |
| 0x0014 | WATCHDOG_EXPIRED | watchdog type | age us | controller state | fault flags |
| 0x0015 | COMMAND_LEASE_EXPIRED | command ID | age us | controller state | fault flags |
| 0x0016 | COMMAND_DEQUEUED | command code | valid_for_ms | CZAR session ID | accepted_at_us |
| 0x0017 | APPLY_BODY_VELOCITY_RESULT | requested linear mm/s | requested angular mrad/s | platform result (0=OK) | 0xFFFFFFFF unavailable |
| 0x0018 | STARTUP_OUTPUT_APPLIED | wheel ID (0 left, 1 right) | signed startup command permille | L298N driver result (0=OK) | startup acquisition status |
| 0x0019 | DISPATCH_QUEUE_STATE | command code | dispatcher result | packed slot state: STOP bit0, SET_MOTION bit8, controller-ready bit16 | controller state |
| 0x001A | SCHEDULER_OVERRUN | stage (1=Poll late, 2=execution overrun) | measured lateness/execution us | missed deadline count | execution overrun count |
| 0x001B | CONTROLLER_STEP_ENTER | controller state before Step | armed | packed slot state: STOP bit0, SET_MOTION bit8, controller-ready bit16 | scheduler fault latched |
| 0x001C | CONTROLLER_STEP_EXIT | controller state after Step | armed | packed slot state: STOP bit0, SET_MOTION bit8, controller-ready bit16 | controller fault flags |
| 0x001D | SCHEDULER_REARM_ATTEMPT | controller state | armed | missed deadline count | execution overrun count |
| 0x001E | SERVICE_STAGE_TIMING | stage ID | last duration us | max duration us | sample count in 1 s window |
| 0x001F | TRACTION_FAULT_SNAPSHOT | fault cause ID | packed wheel/acquisition/mode/estimator state | packed left duty/period | packed right duty/period |

COMMAND_DEQUEUED is emitted only after RobotMotionController takes a queued command.
APPLY_BODY_VELOCITY_RESULT is emitted around the platform callback and distinguishes a
controller dequeue from successful target acceptance by the platform adapter. Its EVENT_FLAGS
bit 1 is set because ARG3 is unavailable. STARTUP_OUTPUT_APPLIED is emitted only after
RobotL298nDrive_SetWheel returns OK and the output sequencer confirms the applied command;
it is an MCU software/driver observation, not a physical voltage or motor-motion measurement. It is emitted once per wheel startup epoch, not once per 1 ms traction service call.
COMMAND_ID is 0xFFFFFFFF for STARTUP_OUTPUT_APPLIED because the adapter does not own the
application command identity; correlate it by timestamp with the controller events.

Scheduler/command-path event behavior:
- DISPATCH_QUEUE_STATE is emitted after dispatcher processing and reports actual STOP/SET_MOTION slot occupancy after P0 priority and pending SET_MOTION cancellation have been applied.
- CONTROLLER_STEP_ENTER and CONTROLLER_STEP_EXIT bracket only controller steps where a STOP or SET_MOTION slot was pending at entry. These events are not emitted for idle 1 kHz ticks.
- SCHEDULER_OVERRUN is emitted once on the first latched overrun. Stage 1 is Poll rejecting a late cycle start; ARG1 is now_us - next_deadline_us. Stage 2 is Complete detecting execution longer than the configured period; ARG1 is now_us - cycle_started_us. ARG2 and ARG3 are cumulative missed-deadline and execution-overrun counters.
- SCHEDULER_REARM_ATTEMPT marks an ARM request received while the scheduler fault latch remains set. It reports the condition and does not change ARM policy.
- SERVICE_STAGE_TIMING is emitted at most once per stage per one-second reporting window and only if samples exist. COMMAND_ID is 0xFFFFFFFF; EVENT_FLAGS is zero. ARG0 is the stage ID, ARG1 is last duration in microseconds, ARG2 is maximum duration in the window, and ARG3 is sample count. Durations use TIM2's 1 MHz counter and unsigned wrap-safe subtraction. Repeated calls accumulate within the reporting window. Stage 1 is an envelope around the scheduler/control block and overlaps its detailed sub-stages; do not sum it with those sub-stages.

### Service stage IDs

| ID | Stage |
|---:|---|
| 1 | CONTROL_SCHEDULER_BLOCK (envelope; overlaps sub-stages) |
| 2 | ENCODER_FEEDBACK_UPDATE |
| 3 | MOTION_CONTROLLER_STEP |
| 4 | TRACTION_ADAPTER_SERVICE |
| 5 | SCHEDULER_FAULT_STOP_SERVICE (stop-only maintenance, including first fault stop) |
| 6 | PERIPHERAL_SERVICE |
| 7 | LED_SERVICE |
| 8 | CZAR_TX_PUMP |
| 9 | CZAR_RX_PARSE (overflow handling, CDC read and parser feed) |
| 10 | I2C_TRANSPORT_SERVICE |
| 11 | LCD_OBSERVE_SOURCES |
| 12 | LCD_RENDERER_SERVICE |
| 13 | LCD2004_SERVICE |

These durations describe main-loop work observed at the instrumentation points. They do not prove
that a particular stage caused a missed scheduler deadline. The main-loop service remains
cooperative; stop-only maintenance continues local stop qualification after a scheduler fault but
does not clear the scheduler latch or permit a new ARM. Recovery requires a controlled firmware/MCU restart.

The event list is additive. Unknown future EVENT_CODE values must be preserved by Android. EVENT_FLAGS bit 1 marks fields whose value is unavailable; 0xFFFFFFFF is used as the numeric sentinel for unavailable u32 fields.
Do not log every PI tick or every encoder edge. Emit state transitions and rate-limited
samples only. Suggested maximum production rate is 100 events/s; the ring and poll policy
must expose overflow rather than blocking a producer.

TRACTION_FAULT_SNAPSHOT (0x001F) is emitted once, immediately before the first traction-fault
latch mutates or clears the adapter state. Its source is VACUUM_PLATFORM_ADAPTER and COMMAND_ID
is 0xFFFFFFFF. ARG0 cause IDs are: 1 feedback snapshot failed; 2 service-clock interval invalid;
3 active closed-loop feedback lost; 4 a READY wheel lost feedback while a peer was acquiring;
5 first-edge timeout; 6 pulse-period timeout; 7 invalid startup-acquisition result; 8 shared PI
handoff failed; 9 PI update interval invalid; 10 PI calculation failed; 11 wheel output application
failed.

ARG1 is a packed u32: bits 0..1 failing wheel (0 left, 1 right, 2 global/unknown); bits 2..4 left
startup-acquisition status; bits 5..7 right startup-acquisition status; bits 8..9 left wheel
control mode; bits 10..11 right wheel control mode; bits 12..14 left estimator status; bits 15..17
right estimator status; remaining bits are zero. ARG2 and ARG3 describe left and right wheel
respectively: low 16 bits are the signed applied duty permille in two's-complement form; high
16 bits are the last captured pulse period in 10 us units (zero means no period was captured,
otherwise the value saturates at 0xFFFF). The packed values are copied before startup state, PI
state and duty outputs are cleared.

### Important interpretation limits

- RELAY_PERMIT_ACTION reports policy and GPIO request. It cannot prove relay contact state.
- GPIO_REGISTER_SNAPSHOT reports MCU GPIO register state, not voltage at the pin or relay contacts.
- PWM_REGISTER_SNAPSHOT reports timer register state only. It does not prove L298N input voltage,
  motor current, torque or physical movement.
- WHEEL_FEEDBACK is estimator/encoder telemetry; one-channel optical pulse input does not
  independently measure direction.
- FEEDBACK_READ result and feedback_valid are distinct. Invalid per-wheel estimator state
  must not be rewritten as a failed whole-platform snapshot.

## 7. Ring buffer and delivery semantics

STM32 owns a fixed-size single-producer/single-consumer ring (capacity 128 records).
The queue is FIFO and does not overwrite old records.

Normal event producers may occupy at most 127 records. The final physical slot is reserved
for a critical fault snapshot. A normal push made while 127 records are queued drops the
newest normal record, increments TOTAL_RING_DROPS and sets RING_OVERFLOW_SEEN. A dedicated
critical push may use the reserved 128th slot, so the first latched traction-fault snapshot
is retained even when normal diagnostic traffic has filled its quota. The critical push does
not evict or reorder any older record. If the reserved slot is already occupied, further
pushes drop newest using the same counter/flag behavior.

A record sequence is allocated for every push attempt, including dropped records. Therefore
a rejected normal record leaves a sequence gap; Android must combine sequence-gap accounting
with TOTAL_RING_DROPS. Neither normal nor critical producers wait for the consumer, format
text, allocate memory, perform USB I/O or overwrite a record being copied.

The request handler copies up to MAX_RECORDS complete oldest records into the response buffer
and advances the ring tail only after the copy is complete. The CZAR transport caches and
retransmits the exact response until ACK/retry exhaustion, so a retransmission must not drain
the ring a second time. If all retries are exhausted, those copied records may be absent from
Android's CSV; the next received RECORD_SEQUENCE exposes the gap. Android must also log
TOTAL_RING_DROPS and local missing sequence counts.

A disconnect/session change does not clear the ring or reset RECORD_SEQUENCE. A reboot resets
the sequence and ring; Android starts a new diagnostic file/session and records the new
CZAR SESSION_ID. No old-session diagnostic poll may be sent on a new transport generation.

## 8. Scheduling

- Diagnostic request is a separate scheduler kind, not SERVICE_TIMING and not IMU_BATCH.
- Priority is below every existing P0/P1 message and below IMU_BATCH (P2).
- Only one diagnostic request may be queued/in flight; newer poll requests coalesce with it.
- A diagnostic request must never occupy the P0 stop slot or control FIFO.
- The existing CZAR stop-and-wait transaction remains the only transaction owner.
- A diagnostic response is bounded to 20 + 8*32 = 276 application-body bytes.
- The scheduler must re-check P0/P1 queues before dequeuing a diagnostic request.
- No diagnostic request is allowed to hold the USB TX owner while waiting for the poll interval.

## 9. Android CSV requirements

Android writes a separate file under the app-specific diagnostic directory, for example:
motion_diagnostic_YYYYMMDD_HHMMSS.csv.

One row per event record. Required columns:

android_elapsed_ns,android_wall_time_ms,transport_generation,czar_session_id,czar_sequence,request_message_id,response_message_id,record_sequence,stm32_timestamp_us,source_id,source_name,event_code,event_name,event_flags,command_id,arg0,arg1,arg2,arg3,ring_drop_total,local_sequence_gap,transport_rtt_ns,stm32_processing_us

Also emit metadata rows (or a companion metadata file) for:
- START/STOP recorder action and Android reason/source;
- transport attach/detach and transport generation;
- poll queued/dequeued/completed/error;
- response validation errors and unexpected message types;
- CSV writer failures and writer queue drops;
- STM32 ring-drop counter changes.

CSV writing must use its own bounded asynchronous queue and dedicated writer thread. Never write/flush the file from USB completion, sensor callback, UI or TX-owner threads. Writer overflow increments a visible Android-side drop counter. CSV escaping follows RFC 4180. STOP & SAVE drains the writer queue, flushes/closes the file and reports the final row/drop counts.

## 10. Required tests

C:
- ring full/drop-newest and monotonic sequence behavior;
- concurrent/atomic record publication assumptions;
- response codec exact layout, bounds, reserved fields and empty response;
- response copy does not mutate ring on encode failure;
- one request drains records once; CZAR retry reuses cached response;
- session change preserves sequence/ring as specified.

Java:
- request/response codec golden vectors and malformed input rejection;
- max record count and exact body length;
- sequence wrap-aware gap accounting;
- one pending diagnostic poll coalescing;
- diagnostic poll always loses to P0/P1 and IMU_BATCH;
- CSV RFC 4180 escaping, asynchronous writer overflow, flush/close.

Integration:
- diagnostic recording start/stop independent of IMU capture;
- ARM/DISARM/STOP/heartbeat and relay events appear in one correlated CSV;
- USB detach/reconnect separates transport generations and never replays old queued commands;
- diagnostic polling under maximum IMU load does not delay P0 STOP/P1 HEARTBEAT beyond existing scheduler behavior.

## 11. Implementation status (2026-12-21)

Status: SOURCE IMPLEMENTED; STM32/ANDROID CI PASS; HARDWARE VALIDATION PENDING.

Implemented on feature/motion-diagnostic-csv-2026-12-20:
- 128-record fixed STM32 ring, drop-newest overflow accounting and sequence numbers.
- C request decoder/response encoder for 0x1B/0x1C, with bounded 8-record responses.
- RobotMotionBench route handling and cached-response-compatible polling path.
- Ring survives CZAR session rollover; sequence/ring are not reset by session change.
- ARM/DISARM request/result, relay permit, GPIOC PC1 register snapshot, heartbeat,
  motion command result, controller state, session change, watchdog and command lease events.
- Rate-limited wheel feedback, wheel mode/startup state, target, PI duty, L298N command/
  direction state, output fault and timer CCR/CCER/BDTR snapshots.
- Java codec with strict length, correlation, reserved-field and sequence-bound checks.
- Android scheduler slot separate from SERVICE_TIMING; diagnostic polling remains below
  STOP/SET_MOTION/HEARTBEAT/BENCH_CONTROL and IMU_BATCH.
- Top-level START DRIVE DIAGNOSTICS and STOP & SAVE controls; separate bounded asynchronous
  CSV writer and metadata for transport generation, polling lifecycle, errors and drops.

New command-path events:
- COMMAND_DEQUEUED records the controller taking a command from the dispatcher slot.
- APPLY_BODY_VELOCITY_RESULT records the platform callback result separately from dispatcher acceptance.
- STARTUP_OUTPUT_APPLIED records successful nonzero startup duty application through the L298N driver and output sequencer.
- DISPATCH_QUEUE_STATE records the actual STOP/SET_MOTION slot state after dispatcher processing.
- CONTROLLER_STEP_ENTER/EXIT bracket controller Step only when a command was pending.
- SCHEDULER_OVERRUN records the first latched Poll/Complete failure and both cumulative scheduler counters.
- SCHEDULER_REARM_ATTEMPT records ARM requests received while the scheduler latch is set.

Known interpretation limits:
- L298N direction/SetWheel status is sampled from applied driver state; the direct driver
  return code is not yet exposed by a trace callback, so those records set EVENT_FLAGS bit 1.
- PC1 ODR/IDR/MODER and PWM timer registers are MCU register snapshots, not physical voltage,
  relay-contact, bridge-input or motor-torque measurements.
- CSV is stored under the Android app-private files directory. Export/share UX is not part
  of this V1 implementation.

CI evidence: STM32 static observer, STM32 host tests/build/link and Android unit tests/APK assembly PASS for source commit `05513633abd019603764380366a29fd1328536ef`. The additive command-path event implementation also passed STM32 CI run `50903073158` and Android CI run `50903073245` for source commit `be9927f4b5fe4ee02c282ef87e1d5ddf79331846`. Hardware validation remains pending. Hardware validation remains pending:
USB detach/reconnect during a poll, response retry/ACK exhaustion, sustained IMU load,
ring overflow accounting, and oscilloscope verification of PC1/ENA/ENB/IN1..IN4/PWM.

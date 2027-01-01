# UART diagnostic trace V1 (RDL1)

A separate TX-only stream, not CZAR, not an application message ID. RDL1 frames are 40 bytes. RDS1 frames (below) can share the same stream. TCP reads may split or combine any number of frames.

| Offset | Size | Meaning |
|---:|---:|---|
| 0 | 4 | ASCII RDL1 = 52 44 4c 31 |
| 4 | 32 | Exactly the little-endian event record of MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1 |
| 36 | 4 | CRC-32/ISO-HDLC over bytes 0..35 inclusive, little-endian |

CRC parameters: reflected polynomial 0xedb88320, init and xorout 0xffffffff,
refin/refout true. Equivalent Python zlib.crc32. Receiver searches for magic,
validates CRC, advances one byte on invalid CRC, retains partial magic/frame.
Unknown event/source IDs stay numeric. Record_sequence is shared with USB;
starts at 1 per MCU boot and wraps 0xffffffff -> 1. Gaps can indicate UART queue
overflow, UART/ESP/TCP loss or a reset. First observed sequence need not be 1.
No session/boot ID in V1; reconnect/reset ambiguity is intentional and must be
marked by capture tooling/operator. TIM2 local microseconds wrap at 2^32.
Host capture UTC is receipt time, not acquisition time. No ACK, retries,
commands or retransmission in this stream. No guarantee of full capture.

RDL1 does not introduce new event codes or change the USB record
schema. UART-specific queue drop counter is visible via SWD and RDS1; the event CSV detects interior
gaps but cannot infer missing trailing records.

## Paired wheel snapshot V1 (RDS1, 164 bytes)

Distinct UART-only frame, no CZAR ID, no USB sequence consumption. All multibyte
fields little-endian. Same CRC as RDL1, over bytes 0..159; CRC at offset 160.

| Offset | Type | Field |
|---:|---|---|
| 0 | 4 bytes | ASCII RDS1 |
| 4 | u32 | snapshot_sequence, starts 1; wrap to 1; increments per offer even on full queue |
| 8 | u32 | capture_us, TIM2 after traction service |
| 12 | u32 | feedback_us, timestamp of most recent atomic pair |
| 16 | u32 | active command ID |
| 20 | u32 | controller fault flags |
| 24 | u32 | status flags (below) |
| 28,32 | u32 each | UART RDL1 drops, UART RDS1 drops (cumulative) |
| 36,38 | u16 each | queue counts RDL1/RDS1 before admission |
| 40,100 | 60 bytes each | left, right wheel block |
| 160 | u32 | CRC32 |

Flags bits 0=feedback snapshot valid, 1=target valid, 2=control valid,
3=drive started, 4=traction fault latched, 5=output fault, 6=scheduler fault,
7=armed, 8..9=feedback active mask, 10..11=feedback valid mask,
12=feedback control valid, 13=complete pair feedback valid. Remaining bits
reserved zero. In either mask bit 0 is left, bit 1 right.

Wheel-relative offsets:

| Offset | Type | Field |
|---:|---|---|
| 0,4 | i32 each | target, measured signed speed (mm/s) |
| 8,12,16,20 | u32 each | expected period, measured period, edge age (us), pulse count |
| 24,26 | i16 each | requested duty from current mode/state, driver accepted signed duty (permille) |
| 28 | u16 | configured startup baseline (permille) |
| 30,31,32,33 | u8 each | wheel mode, startup status, feedback status, correction kind |
| 34 | i16 | last eligible correction actual magnitude delta (permille) |
| 36 | u32 | correction timestamp (TIM2); at Begin, handoff timestamp |
| 40,44,48 | u32 each | actual normal increase, normal decrease, recovery counts |
| 52,56 | u32 each | PWM CCR and ARR register readback (0 if unavailable) |

Correction kind: 0 none, 1 normal increase, 2 normal decrease, 3 overdue-edge
recovery. Delta is magnitude change, regardless of wheel direction; saturated
eligible corrections may have zero delta and do not increment counts.
Counts/kind reset at each adaptive Begin/Reset; use mode/validity to interpret
them. Expected period is 0 for invalid/zero target; measured speed requires
valid feedback, not merely nonzero counts. Requested duty is reconstructed
from the current control state; accepted drive command and CCR are software/
register observations, not proof of actual torque or physical motion.

At most one snapshot per 10 ms when traction trace runs; no catch-up samples.
Idle and fault behavior follows traction trace call sites (during scheduler fault
maintenance snapshots are only produced with an extant target). Use timestamps
to detect unsampled intervals independently of sequence gaps. Queue capacity
8, separate from 64 RDL1 events; drop newest. Event frames have submission
priority; DMA buffer immutable until completion. RDS1 nominal payload
16,400 B/s = 164,000 wire bit/s (8N1), 17.8% of 921600 baud, before events.
No guarantee of lossless capture or sufficient MCU scheduling margin until tested.
For isolation, build with ROBOT_UART_TRACE_ENABLE=1 and ROBOT_UART_SNAPSHOT_ENABLE=0
(script or compiler define) to keep RDL1 while stopping RDS1 production.

Capture tool writes existing event CSV unchanged and a separate
`<stem>_wheels.csv` (override `--wheels-csv`), independent sequence status,
common host receipt UTC. Older firmware only produces event rows. Mixed-frame
decoder resynchronizes using both magics and CRC. No ESP32 firmware change.

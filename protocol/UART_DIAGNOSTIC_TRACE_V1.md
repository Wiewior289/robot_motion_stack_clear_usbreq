# UART diagnostic trace V1 (RDL1)

A separate TX-only stream, not CZAR, not an application message ID. Every frame is
40 bytes. TCP reads may split or combine any number of frames.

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

The initial logger does not introduce new event codes or change the USB record
schema. UART-specific queue drop counter is local (SWD); CSV detects interior
gaps but cannot infer missing trailing records.

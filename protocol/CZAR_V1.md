# CZAR V1 wire contract

Status: frozen. This file is the canonical repository-level contract. Android and STM32 implementations must match it exactly.

## Frame constants

- MAGIC: ASCII `CZAR`, bytes `43 5A 41 52`.
- VERSION: `0x01`.
- REQUEST: `0x01`.
- RESPONSE: `0x02`.
- Maximum payload: 2,048 bytes.
- Multi-byte integers: little-endian.
- CRC: CRC-32/ISO-HDLC, reflected polynomial `0xEDB88320`, initial value `0xFFFFFFFF`, final XOR `0xFFFFFFFF`. Stored little-endian.
- CRC coverage: VERSION through the last payload byte. Excludes MAGIC and the CRC field.

PAYLOAD is an opaque byte string to the CZAR V1 transport layer. CZAR validates its
length and CRC but does not inspect application fields or assign application meaning.
The application contract carried inside PAYLOAD is versioned independently.

## Request layout

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | MAGIC |
| 4 | 1 | VERSION |
| 5 | 1 | TYPE = REQUEST |
| 6 | 4 | SESSION_ID |
| 10 | 4 | SEQUENCE |
| 14 | 2 | PAYLOAD_LEN |
| 16 | 8 | ANDROID_TX_NS |
| 24 | N | PAYLOAD |
| 24 + N | 4 | CRC32 |

Total request size: 28 + N bytes.

## Response layout

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | MAGIC |
| 4 | 1 | VERSION |
| 5 | 1 | TYPE = RESPONSE |
| 6 | 4 | SESSION_ID |
| 10 | 4 | SEQUENCE |
| 14 | 2 | PAYLOAD_LEN |
| 16 | 4 | STM32_RX_US |
| 20 | 4 | STM32_TX_US |
| 24 | 1 | STATUS |
| 25 | N | PAYLOAD |
| 25 + N | 4 | CRC32 |

Total response size: 29 + N bytes.

## Status values

| Value | Name | Meaning |
|---:|---|---|
| 0x00 | OK | Transport frame accepted; application result is defined by the payload contract |
| 0x01 | LENGTH_ERROR | Invalid/empty request length |
| 0x02 | PAYLOAD_ERROR | Application payload rejected by the application adapter |
| 0x03 | UNSUPPORTED_TYPE | Unsupported outer frame type or application message type, as mapped by the adapter |
| 0x04 | CRC_ERROR | Frame CRC mismatch |

The status byte is part of the existing response header. It is not a replacement for
application-level result fields. For example, a valid MOTION_RESULT with EVENT_TYPE=NONE
is a successful analysis and uses STATUS=OK.

## Reference vectors

CRC input ASCII `123456789` produces numeric CRC `0xCBF43926`, wire bytes `26 39 F4 CB`.

Golden request:

```
43 5A 41 52 01 01 12 34 56 78 09 0A 0B 0C
02 00 01 02 03 04 05 06 07 08 29 3A B9 9E B1 38
```

Golden response:

```
43 5A 41 52 01 02 12 34 56 78 09 0A 0B 0C
02 00 44 33 22 11 99 33 22 11 00 29 3A 07 DA 90 10
```

## Timing interpretation

- Android captures `ANDROID_TX_NS` immediately before sending.
- STM32 captures `STM32_RX_US` after receiving a complete request.
- STM32 captures `STM32_TX_US` immediately before submitting the response to USB CDC.
- Android captures response arrival time when the bulk-IN read completes.
- STM32 processing time is unsigned modulo-2^32 `STM32_TX_US - STM32_RX_US`, valid for intervals shorter than one TIM2 wrap.
- Android RTT minus STM32 processing time is not pure USB wire time. It includes Android scheduling, USB stack and device transport effects.

## Transport rules

USB bulk transfer boundaries are arbitrary stream fragments, not CZAR frame boundaries. Decoders must tolerate fragmented and concatenated frames and MAGIC bytes inside payloads.

The current diagnostic benchmark is stop-and-wait: one outstanding request. This is not a contract for concurrent full-duplex streaming.

## Response acknowledgement extension

The outer CZAR V1 frame layout and CRC rules remain unchanged. The Android/STM32
stop-and-wait session uses one reserved REQUEST payload as a transport-control
acknowledgement for a previously received RESPONSE:

- TYPE: REQUEST (0x01).
- SESSION_ID: same session as the RESPONSE being acknowledged.
- SEQUENCE: same sequence as the RESPONSE being acknowledged.
- PAYLOAD_LEN: 4.
- PAYLOAD bytes: FF 41 43 4B (reserved marker 0xFF followed by ASCII "ACK").
- ANDROID_TX_NS: a fresh Android monotonic timestamp.
- CRC: calculated using the normal CZAR V1 REQUEST rules.

This marker is outside the Robot Motion application payload namespace (which starts
with schema version 0x01). Firmware must intercept it before
RobotMotionBench_Accept(); it must never be passed to the motion detector.

After the first RESPONSE IN transfer completes, STM32 waits 100 ms for the matching
ACK. If none arrives, it retransmits the exact cached RESPONSE frame, without rerunning
RobotMotionBench_Process(). The current diagnostic policy permits three
retransmissions. The cached response remains owned by the active stop-and-wait slot
until ACK or retry exhaustion. A duplicate REQUEST with the same session and sequence
also replays the cached response.

A distinct subsequent REQUEST is not treated as an ACK. Firmware copies it into a
one-entry pending-request slot and processes it only after the previous response has
been acknowledged or its retry budget is exhausted. This avoids inferring delivery
from a later OUT request, which could be misleading after a partial USB OUT failure.

## Application payload boundary

CZAR V1 remains unchanged. The application message contract is defined separately in
[ROBOT_MOTION_PAYLOAD_V1.md](ROBOT_MOTION_PAYLOAD_V1.md), with payload-only fixtures in
[ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md](ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md).

The current contract defines IMU_BATCH and MOTION_RESULT. It specifies sensor IDs, units,
binary32 encoding, sample and message sequences, timestamps, validity flags, drop counters
and response correlation. The application codec must remain independent of CZAR and USB.

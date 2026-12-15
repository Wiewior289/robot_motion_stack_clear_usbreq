# PLATFORM TELEMETRY V1 golden vectors

All vectors are complete application payloads, excluding the enclosing CZAR frame.
All multi-byte values are little-endian. The common application header is 12 bytes.
These are literal reference bytes; do not generate or update them from the codecs under test.

## PLATFORM_TELEMETRY_REQUEST

- MESSAGE_ID: 0x11223344
- MAX_SNAPSHOT_AGE_MS: 1000
- RESERVED: zero
- Total length: 16 bytes

```
01 15 00 00 04 00 00 00 44 33 22 11
E8 03 00 00
```

## PLATFORM_TELEMETRY

- MESSAGE_ID: 0x55667788
- IN_REPLY_TO_MESSAGE_ID: 0x11223344
- SNAPSHOT_ID: 0x01020304
- SNAPSHOT_TIMESTAMP_US: 0x55667788
- ACTIVE_COMMAND_ID: 0xA1B2C3D4
- SNAPSHOT_AGE_MS: 25
- MOTION_STATE: MOVING (0x02)
- ARM_STATE: ARMED (0x01)
- FEEDBACK_FLAGS: 0x03FF (bits 0..9 set for this fully valid/inferred-direction example)
- REQUESTED_LINEAR_VELOCITY_MM_S: +250
- REQUESTED_ANGULAR_VELOCITY_MRAD_S: -120
- ESTIMATED_BODY_LINEAR_VELOCITY_MM_S: +240
- ESTIMATED_BODY_ANGULAR_VELOCITY_MRAD_S: -110
- LEFT_ENCODER_PULSE_COUNT: 123456
- RIGHT_ENCODER_PULSE_COUNT: 654321
- LEFT_WHEEL_VELOCITY_MM_S: +245
- RIGHT_WHEEL_VELOCITY_MM_S: -235
- LEFT_FEEDBACK_AGE_MS: 4
- RIGHT_FEEDBACK_AGE_MS: 7
- INTERLOCK_FLAGS: 0
- FAULT_FLAGS: 0
- Reserved fields: zero
- Total length: 84 bytes

```
01 16 00 00 48 00 00 00 88 77 66 55
44 33 22 11 04 03 02 01 88 77 66 55
D4 C3 B2 A1 19 00 02 01 FF 03 00 00
FA 00 00 00 88 FF FF FF F0 00 00 00
92 FF FF FF 40 E2 01 00 F1 FB 09 00
F5 00 00 00 15 FF FF FF 04 00 07 00
00 00 00 00 00 00 00 00 00 00 00 00
```

The example uses a single-channel encoder direction estimate; FEEDBACK_FLAGS bit 9
(WHEEL_DIRECTION_INFERRED) is therefore set. The example is a serialization fixture,
not a claim that the current hardware has produced these measurements.

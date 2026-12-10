# ROBOT MOTION payload V1 golden vectors

Status: normative byte-exact application payload fixtures.

These vectors contain application messages only. They do not contain CZAR MAGIC, CZAR
headers or CZAR CRC bytes. The same bytes must be accepted by the Android Java codec and
the STM32 C codec, regardless of which transport carries them.

All multi-byte values are little-endian. Float values are IEEE-754 binary32 little-endian.

## 1. IMU_BATCH: one uncalibrated accelerometer sample

Input values:
- SCHEMA_VERSION = 1
- MESSAGE_TYPE = IMU_BATCH (1)
- MESSAGE_ID = 0x01020304
- STREAM_ID = 0x55667788
- first/last timestamp = 0x0102030405060708 ns
- record count = 1
- ring overwrites = 0
- TX queue drops = 0
- SENSOR_ID = 1 (ACCELEROMETER_UNCALIBRATED)
- SAMPLE_SEQUENCE = 0x11223344
- ACCURACY = 3 (HIGH)
- VALUE_FORMAT = 1 (F32_LE)
- VALUE_COUNT = 6
- SAMPLE_FLAGS = 1 (bias components present)
- VALUES = [1.0, -2.0, 0.5, 0.1, -0.2, 0.3]

Lengths:
- record length = 44 bytes (0x002C)
- IMU_BATCH body length = 76 bytes (0x004C)
- complete application payload length = 88 bytes (0x0058)

Complete application payload, 88 bytes:

```
01 01 00 00 4C 00 00 00 04 03 02 01 88 77 66 55
08 07 06 05 04 03 02 01 08 07 06 05 04 03 02 01
01 00 00 00 00 00 00 00 00 00 00 00
2C 00 01 00 44 33 22 11 08 07 06 05 04 03 02 01
03 01 06 01
00 00 80 3F 00 00 00 C0 00 00 00 3F
CD CC CC 3D CD CC 4C BE 9A 99 99 3E
```

Field checkpoints:
- bytes 0..11: application header;
- bytes 12..43: IMU_BATCH body header;
- bytes 44..63: fixed sensor-record header;
- bytes 64..87: six F32_LE values.

## 2. MOTION_RESULT: impact, one LED pulse

Input values:
- SCHEMA_VERSION = 1
- MESSAGE_TYPE = MOTION_RESULT (2)
- MESSAGE_ID = 0xA1B2C3D4
- body length = 40 bytes (0x0028)
- IN_REPLY_TO_MESSAGE_ID = 0x01020304
- EVENT_ID = 7
- DETECTOR_ID = 1 (BENCH_THRESHOLD_V1)
- EVENT_TYPE = 1 (IMPACT)
- TRIGGER_SENSOR_ID = 1 (ACCELEROMETER_UNCALIBRATED)
- RESULT_FLAGS = 3 (decision valid + LED action scheduled)
- TRIGGER_SAMPLE_SEQUENCE = 0x11223344
- TRIGGER_EVENT_TIMESTAMP_NS = 0x0102030405060708
- ANALYSIS_DURATION_US = 125
- RECORDS_RECEIVED = 1
- RECORDS_USED = 1
- RECORDS_REJECTED = 0
- LED_ACTION = 1 (SINGLE_PULSE)

Complete application payload, 52 bytes:

```
01 02 00 00 28 00 00 00 D4 C3 B2 A1
04 03 02 01 07 00 00 00 01 00 01 00
01 00 03 00 44 33 22 11 08 07 06 05 04 03 02 01
7D 00 00 00 01 00 01 00 00 00 01 00
```

Field checkpoints:
- bytes 0..11: application header;
- bytes 12..51: MOTION_RESULT body;
- response body bytes 0..3 correlate to the input MESSAGE_ID;
- ANALYSIS_DURATION_US is a local STM32 duration, not a cross-device timestamp.

## 3. Required negative tests

Both language implementations must reject:
- message shorter than 12 bytes;
- unsupported SCHEMA_VERSION;
- nonzero common FLAGS or RESERVED;
- MESSAGE_BODY_LEN not equal to the actual body length;
- message length above 2,048 bytes;
- IMU_BATCH body shorter than 32 bytes;
- RECORD_COUNT equal to zero or above 32;
- truncated record header or record extending past the body;
- RECORD_LEN inconsistent with VALUE_FORMAT=F32_LE and VALUE_COUNT;
- VALUE_COUNT outside 1..16;
- nonzero record reserved flag bits;
- unsorted event timestamps or batch first/last timestamps inconsistent with records;
- nonzero reserved fields in IMU_BATCH or MOTION_RESULT.

Both implementations must preserve and skip a structurally valid record with an unknown SENSOR_ID.
A valid record with a known sensor ID but NONFINITE_VALUE_PRESENT must be preserved and
excluded from numeric detector input.

## 4. Golden-vector policy

Do not regenerate these fixtures from the codec under test. They are fixed reference bytes.
Tests must parse the literal bytes above and independently serialize the same logical fields
back to exactly the same byte sequence.

# ROBOT MOTION application payload V1

Status: FROZEN V1 COMMON HEADER AND CORE MESSAGES; ADDITIVE V1 MESSAGE FAMILIES ARE DEFINED IN COMPANION CONTRACTS.

Canonical source for the common application header and the original IMU_BATCH / MOTION_RESULT
core messages. The complete application message registry is shared with the companion
control-link and platform-telemetry contracts. This contract is independent of USB, CDC-ACM,
CZAR framing, Android classes, STM32 HAL, compiler structure packing and any specific transport.

## 1. Layer boundary

The application layer exchanges one complete binary message at a time. A transport adapter
carries the exact application-message bytes and reports the message boundary to the codec.

For the current Android-to-STM32 USB integration:

- one CZAR V1 REQUEST carries exactly one application message in CZAR PAYLOAD;
- the matching CZAR V1 RESPONSE carries exactly one application response message in its PAYLOAD;
- CZAR SESSION_ID and SEQUENCE correlate transport requests and responses;
- application MESSAGE_ID correlates application messages and remains independent of CZAR SEQUENCE.

No application field is stored in the CZAR header. No CZAR field is duplicated merely to
make the application codec depend on USB. A different carrier may transport these same
application-message bytes without changing this contract.

CZAR V1 framing, offsets, CRC, status byte and golden wire vectors remain unchanged.
The current USB adapter uses one outstanding CZAR request at a time. That is an adapter
scheduling rule, not a requirement that the application codec know about USB.

## 2. Binary rules

- Schema version: 1.
- Maximum complete application message: 2,048 bytes.
- All multi-byte integers: unsigned little-endian unless explicitly marked otherwise.
- Floating-point values: IEEE-754 binary32 little-endian.
- No compiler-native C struct may be copied directly to or from the wire.
- Serialize and deserialize fields explicitly by offset.
- MESSAGE_BODY_LEN excludes the 12-byte application header.
- Reserved fields and reserved flag bits must be zero in V1.
- A decoder must reject truncated, oversized or internally inconsistent messages.
- One application message is complete and self-contained. V1 does not define application
  fragmentation. A transport adapter must deliver the complete message or report failure.
- Unknown MESSAGE_TYPE values are unsupported. Unknown SENSOR_ID values inside a
  structurally valid IMU record may be skipped using RECORD_LEN.

The application codec must not include USB, Android, HAL or CZAR headers.

## 3. Common application header

Every V1 message starts with this 12-byte header.

| Offset | Size | Type | Field | V1 rule |
|---:|---:|---|---|---|
| 0 | 1 | u8 | SCHEMA_VERSION | 0x01 |
| 1 | 1 | u8 | MESSAGE_TYPE | See message registry |
| 2 | 2 | u16 | FLAGS | Must be zero |
| 4 | 2 | u16 | MESSAGE_BODY_LEN | Exact number of body bytes |
| 6 | 2 | u16 | RESERVED | Must be zero |
| 8 | 4 | u32 | MESSAGE_ID | Sender-local application sequence |

The total message length must equal 12 + MESSAGE_BODY_LEN and must not exceed 2,048 bytes.

MESSAGE_ID is generated independently by each sender. It increments for each newly created
application message and wraps modulo 2^32. It is not the CZAR frame SEQUENCE. A response
uses its own sender-side MESSAGE_ID and carries the request MESSAGE_ID in its body.

## 4. Message registry

| Value | Name | Direction | V1 definition |
|---:|---|---|---|
| 0x01 | IMU_BATCH | Android -> STM32 | Defined below |
| 0x02 | MOTION_RESULT | STM32 -> Android | Defined below |
| 0x03 | MOTION_STATUS | STM32 -> Android | Defined in [ROBOT_CONTROL_LINK_V1.md](ROBOT_CONTROL_LINK_V1.md) |
| 0x10 | HEARTBEAT | Android -> STM32 | Defined in [ROBOT_CONTROL_LINK_V1.md](ROBOT_CONTROL_LINK_V1.md) |
| 0x11 | MOTION_COMMAND | Android -> STM32 | Defined in [ROBOT_CONTROL_LINK_V1.md](ROBOT_CONTROL_LINK_V1.md) |
| 0x12 | PERIPHERAL_COMMAND | Android -> STM32 | Defined in [ROBOT_CONTROL_LINK_V1.md](ROBOT_CONTROL_LINK_V1.md) |
| 0x13 | PERIPHERAL_STATUS | STM32 -> Android | Defined in [ROBOT_CONTROL_LINK_V1.md](ROBOT_CONTROL_LINK_V1.md) |
| 0x14 | DRIVE_PRESET | Android -> STM32 | Defined in [ROBOT_CONTROL_LINK_V1.md](ROBOT_CONTROL_LINK_V1.md) |
| 0x15 | PLATFORM_TELEMETRY_REQUEST | Android -> STM32 | Defined in [PLATFORM_TELEMETRY_V1.md](PLATFORM_TELEMETRY_V1.md) |
| 0x16 | PLATFORM_TELEMETRY | STM32 -> Android | Defined in [PLATFORM_TELEMETRY_V1.md](PLATFORM_TELEMETRY_V1.md) |
| 0x17 | SERVICE_TIMING_REQUEST | Android -> STM32 | Defined in [ROBOT_SERVICE_TIMING_V1.md](ROBOT_SERVICE_TIMING_V1.md) |
| 0x18 | SERVICE_TIMING_RESPONSE | STM32 -> Android | Defined in [ROBOT_SERVICE_TIMING_V1.md](ROBOT_SERVICE_TIMING_V1.md) |
| 0x19 | BENCH_CONTROL_COMMAND | Android -> STM32 | Defined in [BENCH_CONTROL_V1.md](BENCH_CONTROL_V1.md) |
| 0x1A | BENCH_CONTROL_RESPONSE | STM32 -> Android | Defined in [BENCH_CONTROL_V1.md](BENCH_CONTROL_V1.md) |
| 0x1B | MOTION_DIAGNOSTIC_REQUEST | Android -> STM32 | Defined in [MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1.md](MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1.md) |
| 0x1C | MOTION_DIAGNOSTIC_RESPONSE | STM32 -> Android | Defined in [MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1.md](MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1.md) |
| 0x1D | TRACTION_STARTUP_DUTY_COMMAND | Android -> STM32 | Defined in [TRACTION_STARTUP_DUTY_V1.md](TRACTION_STARTUP_DUTY_V1.md) |
| 0x1E | TRACTION_STARTUP_DUTY_RESPONSE | STM32 -> Android | Defined in [TRACTION_STARTUP_DUTY_V1.md](TRACTION_STARTUP_DUTY_V1.md) |
| 0x20 | VISION_EVENT | Android -> STM32 | Reserved proposal; no complete body contract or codec |
| 0x30 | CONFIG_COMMAND | Android -> STM32 | Defined in [ROBOT_MOTION_CONFIG_V1.md](ROBOT_MOTION_CONFIG_V1.md) |
| 0x31 | CONFIG_RESPONSE | STM32 -> Android | Defined in [ROBOT_MOTION_CONFIG_V1.md](ROBOT_MOTION_CONFIG_V1.md) |
| 0x32 | MOTION_RESULT_V2 | STM32 -> Android | Defined in [ROBOT_MOTION_RESULT_V2.md](ROBOT_MOTION_RESULT_V2.md) |
| 0x33 | MOTION_RESULT_V2_DIAGNOSTIC | STM32 -> Android | Defined in [ROBOT_MOTION_RESULT_V2.md](ROBOT_MOTION_RESULT_V2.md)

Message bodies for 0x03, 0x10–0x1C are specified by the companion control-link, telemetry, service-timing, bench-control and diagnostic-event contracts; 0x30/0x31 and 0x32/0x33 are specified by the configuration and result-V2 contracts.
VISION_EVENT (0x20) remains reserved and must not be transmitted until its body layout,
semantics, codecs and golden vectors are complete. Adding a message type does not change the
common header.

## 5. IMU_BATCH (MESSAGE_TYPE = 0x01)

Direction: Android -> STM32.

The body begins with a 32-byte batch header followed by RECORD_COUNT variable-length
sensor records.

### 5.1 IMU_BATCH body header

| Body offset | Size | Type | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | u32 | STREAM_ID | Identifier for one continuous Android sensor-capture run |
| 4 | 8 | u64 | FIRST_EVENT_TIMESTAMP_NS | Minimum record event timestamp in this batch |
| 12 | 8 | u64 | LAST_EVENT_TIMESTAMP_NS | Maximum record event timestamp in this batch |
| 20 | 2 | u16 | RECORD_COUNT | Number of complete records following |
| 22 | 2 | u16 | RESERVED | Must be zero |
| 24 | 4 | u32 | RING_OVERWRITE_TOTAL | Cumulative overwritten samples in selected Android sensor rings since this stream began |
| 28 | 4 | u32 | TX_QUEUE_DROP_TOTAL | Cumulative IMU_BATCH messages dropped by the Android transmit queue since this stream began |
| 32 | variable | bytes | RECORDS | RECORD_COUNT concatenated records |

The body length must be at least 32 bytes. RECORD_COUNT must be in the range 1..32.
The complete application message must remain within 2,048 bytes.

STREAM_ID changes whenever Android starts a new sensor-capture run. Per-sensor sample
sequences restart at zero for the new STREAM_ID.

FIRST_EVENT_TIMESTAMP_NS and LAST_EVENT_TIMESTAMP_NS are computed from the records,
not from batch-construction or USB-send time. Records are sorted by EVENT_TIMESTAMP_NS
in nondecreasing order. Equal timestamps are allowed.

RING_OVERWRITE_TOTAL is the sum of the overwrite-counter deltas for the sensor rings
included in this stream. TX_QUEUE_DROP_TOTAL counts complete IMU_BATCH messages that
were discarded locally before transport submission. Both counters are cumulative and
wrap modulo 2^32.

MESSAGE_ID increments for every created IMU_BATCH, including a batch later discarded by
the local transmit queue. Therefore a MESSAGE_ID gap is evidence of a missing application
message, while SAMPLE_SEQUENCE gaps identify missing samples within an individual sensor
stream.

### 5.2 Sensor record

Each record starts with a 20-byte fixed header followed by VALUE_COUNT float values.

| Record offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 2 | u16 | RECORD_LEN |
| 2 | 2 | u16 | SENSOR_ID |
| 4 | 4 | u32 | SAMPLE_SEQUENCE |
| 8 | 8 | u64 | EVENT_TIMESTAMP_NS |
| 16 | 1 | u8 | ACCURACY |
| 17 | 1 | u8 | VALUE_FORMAT |
| 18 | 1 | u8 | VALUE_COUNT |
| 19 | 1 | u8 | SAMPLE_FLAGS |
| 20 | 4 * VALUE_COUNT | f32[] | VALUES |

RECORD_LEN includes the complete 20-byte record header and all value bytes. For
VALUE_FORMAT = 0x01, RECORD_LEN must equal 20 + (4 * VALUE_COUNT).
VALUE_COUNT must be in the range 1..16.

For the known V1 SENSOR_ID values, the codec also validates the expected array size:
- uncalibrated accelerometer, gyroscope and magnetic field: exactly 6 values;
- calibrated accelerometer, gyroscope, magnetic field, gravity and linear acceleration:
  exactly 3 values;
- pressure: exactly 1 value;
- rotation vector and game rotation vector: 3..5 values, preserving the exact reported
  Android array length and component order.

Unknown SENSOR_ID values may use any VALUE_COUNT from 1 through 16. The receiver validates
their record boundary and generic flags, preserves the record, and may skip its values.

VALUE_FORMAT registry:

| Value | Name | Meaning |
|---:|---|---|
| 0x01 | F32_LE | IEEE-754 binary32, little-endian |

SAMPLE_SEQUENCE is a separate counter for each SENSOR_ID. It increments for every
SensorEvent delivered to the Android acquisition module, before batching and transmit
queue admission. It starts at zero for a new STREAM_ID and wraps modulo 2^32.

EVENT_TIMESTAMP_NS is copied from Android SensorEvent.timestamp. It is the sensor event
time, in nanoseconds, in Android's elapsed-realtime time base. It is not callback time,
batch time or USB transmit time.

ACCURACY uses Android's standard sensor accuracy values:

| Value | Meaning |
|---:|---|
| 0 | SENSOR_STATUS_UNRELIABLE |
| 1 | SENSOR_STATUS_ACCURACY_LOW |
| 2 | SENSOR_STATUS_ACCURACY_MEDIUM |
| 3 | SENSOR_STATUS_ACCURACY_HIGH |
| 0xFF | Not available / not applicable |

SAMPLE_FLAGS:

| Bit | Name | Meaning |
|---:|---|---|
| 0 | BIAS_COMPONENTS_PRESENT | VALUES contains trailing bias components |
| 1 | NONFINITE_VALUE_PRESENT | At least one value is NaN or infinity |
| 2..7 | Reserved | Must be zero |

For a non-finite value, the receiver preserves the record but must exclude that record from
numeric event analysis. Known uncalibrated sensor records must set BIAS_COMPONENTS_PRESENT;
other known V1 sensor records must clear it. For an unknown SENSOR_ID, the receiver does not
infer bias layout from the identifier and preserves the flag for the application-specific
consumer. All records must set NONFINITE_VALUE_PRESENT exactly when one or more values are
NaN or infinity.

### 5.3 V1 SENSOR_ID registry

SENSOR_ID is an application-level stable identifier. It is not the Android Sensor.TYPE
integer and is not a vendor handle.

| SENSOR_ID | Name | Android Sensor.TYPE | VALUES order | Unit |
|---:|---|---:|---|---|
| 0x0001 | ACCELEROMETER_UNCALIBRATED | 35 | X, Y, Z, biasX, biasY, biasZ | m/s^2 |
| 0x0002 | GYROSCOPE_UNCALIBRATED | 16 | X, Y, Z, biasX, biasY, biasZ | rad/s |
| 0x0003 | GAME_ROTATION_VECTOR | 15 | Exact Android event array order; preserve all reported components | dimensionless |
| 0x0004 | ACCELEROMETER | 1 | X, Y, Z | m/s^2 |
| 0x0005 | GYROSCOPE | 4 | X, Y, Z | rad/s |
| 0x0006 | MAGNETIC_FIELD_UNCALIBRATED | 14 | X, Y, Z, biasX, biasY, biasZ | microtesla |
| 0x0007 | MAGNETIC_FIELD | 2 | X, Y, Z | microtesla |
| 0x0008 | ROTATION_VECTOR | 11 | Exact Android event array order; preserve all reported components | dimensionless |
| 0x0009 | GRAVITY | 9 | X, Y, Z | m/s^2 |
| 0x000A | LINEAR_ACCELERATION | 10 | X, Y, Z | m/s^2 |
| 0x000B | PRESSURE | 6 | Pressure | hPa |

For uncalibrated accelerometer, gyroscope and magnetic field records, the first three values
are the measurement and the next three are the Android-reported bias components. Do not
silently subtract bias in the serializer.

For rotation-vector records, preserve the complete array and its component order. Do not
treat the components as Cartesian XYZ and do not apply a component-wise arithmetic mean.
The receiver must use the exact reported VALUE_COUNT; it must not synthesize a missing
quaternion component.

A receiver may skip an unknown SENSOR_ID after validating the record boundary and length.
It increments its rejected/unsupported-record counter and continues with the next record.

## 6. MOTION_RESULT (MESSAGE_TYPE = 0x02)

Direction: STM32 -> Android. This is the application response to one IMU_BATCH.

The body is exactly 40 bytes.

| Body offset | Size | Type | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID | MESSAGE_ID of the input IMU_BATCH |
| 4 | 4 | u32 | EVENT_ID | STM32 event ID; zero when EVENT_TYPE is NONE |
| 8 | 2 | u16 | DETECTOR_ID | Detector implementation identifier |
| 10 | 2 | u16 | EVENT_TYPE | Result enum |
| 12 | 2 | u16 | TRIGGER_SENSOR_ID | SENSOR_ID that triggered the result; zero for NONE |
| 14 | 2 | u16 | RESULT_FLAGS | Result validity / LED scheduling flags |
| 16 | 4 | u32 | TRIGGER_SAMPLE_SEQUENCE | Source sample sequence; zero for NONE |
| 20 | 8 | u64 | TRIGGER_EVENT_TIMESTAMP_NS | Original Android event timestamp; zero for NONE |
| 28 | 4 | u32 | ANALYSIS_DURATION_US | Detector execution duration measured on STM32 |
| 32 | 2 | u16 | RECORDS_RECEIVED | Structurally decoded records in the input batch |
| 34 | 2 | u16 | RECORDS_USED | Records actually used by the detector |
| 36 | 2 | u16 | RECORDS_REJECTED | Valid records skipped by the detector |
| 38 | 1 | u8 | LED_ACTION | Non-blocking LED pattern scheduled by STM32 |
| 39 | 1 | u8 | RESERVED | Must be zero |

DETECTOR_ID values:

| Value | Name |
|---:|---|
| 0x0001 | BENCH_THRESHOLD_V1 |

EVENT_TYPE values:

| Value | Name | Bench meaning |
|---:|---|---|
| 0x0000 | NONE | No threshold event in this batch |
| 0x0001 | IMPACT | Synthetic short-impulse trigger |
| 0x0002 | LIFT_Z | Synthetic sustained Z-axis trigger |

RESULT_FLAGS:

| Bit | Name | Meaning |
|---:|---|---|
| 0 | DECISION_VALID | Detector completed and produced a valid result |
| 1 | LED_ACTION_SCHEDULED | LED_ACTION was accepted by the LED pattern state machine |
| 2..15 | Reserved | Must be zero |

LED_ACTION values:

| Value | Name | Bench meaning |
|---:|---|---|
| 0x00 | NONE | No LED action |
| 0x01 | SINGLE_PULSE | One non-blocking pulse |
| 0x02 | DOUBLE_PULSE | Two non-blocking pulses |

Bench mapping when scheduling succeeds: IMPACT -> SINGLE_PULSE; LIFT_Z -> DOUBLE_PULSE;
NONE -> NONE. For an IMPACT or LIFT_Z result, the detector result remains valid even when
the LED state machine cannot accept a new pattern: in that case LED_ACTION = NONE and
LED_ACTION_SCHEDULED remains clear. When LED_ACTION is nonzero, the scheduled flag must
be set and the action must match the event mapping. This mapping validates the test loop
only. It is not a production safety policy.

For EVENT_TYPE = NONE:
- EVENT_ID = 0;
- TRIGGER_SENSOR_ID = 0;
- TRIGGER_SAMPLE_SEQUENCE = 0;
- TRIGGER_EVENT_TIMESTAMP_NS = 0;
- LED_ACTION = NONE;
- DECISION_VALID is set when the batch was successfully analyzed.

For EVENT_TYPE other than NONE, TRIGGER_EVENT_TIMESTAMP_NS must be nonzero. Any
TRIGGER_SAMPLE_SEQUENCE value in the full u32 range is valid; 0xFFFFFFFF is not reserved.

For EVENT_TYPE other than NONE, EVENT_ID is nonzero and increments for each emitted event.
The counter starts at 1 and wraps from 0xFFFFFFFF to 1; zero is reserved for NONE.
DETECTOR_ID must be 0x0001 (BENCH_THRESHOLD_V1) in this V1 implementation profile.
TRIGGER_SENSOR_ID, TRIGGER_SAMPLE_SEQUENCE and TRIGGER_EVENT_TIMESTAMP_NS identify the
exact input record that triggered the event. For EVENT_TYPE = NONE, the event type and
zero trigger sensor ID identify the absence of a trigger; the sequence field is set to zero.
This avoids reserving a legitimate per-sensor SAMPLE_SEQUENCE value at wraparound.

RECORDS_RECEIVED = RECORDS_USED + RECORDS_REJECTED.
ANALYSIS_DURATION_US measures only the detector function, from immediately before its
execution to immediately after it returns. It excludes USB RX, frame parsing, application
decoding, response serialization, USB TX and the LED pulse duration.

The MOTION_RESULT common header MESSAGE_ID is generated by STM32 independently.
IN_REPLY_TO_MESSAGE_ID must equal the input IMU_BATCH header MESSAGE_ID.

## 7. Application result and transport status

When IMU_BATCH is structurally valid and analyzed, the outer transport response status is
OK and its response payload contains a MOTION_RESULT message. EVENT_TYPE = NONE is a
successful analysis result, not a transport error.

Application validation failures use the carrier's application/payload error mapping. For
the current CZAR V1 adapter:
- malformed application header/body, unsupported schema version or malformed record:
  CZAR STATUS_PAYLOAD_ERROR with an empty response payload;
- unsupported MESSAGE_TYPE: CZAR STATUS_UNSUPPORTED_TYPE with an empty response payload;
- valid IMU_BATCH: CZAR STATUS_OK with a MOTION_RESULT payload.

CRC and outer frame errors remain owned by CZAR V1. Do not reinterpret a CZAR CRC error
as an application error.

A successful MOTION_RESULT payload is not required to echo or match the request payload.
Echo is only a diagnostic application policy used by the existing USB benchmark.

## 8. Timing and clock domains

Android timestamps:
- EVENT_TIMESTAMP_NS: original SensorEvent event time;
- callback timestamp: retained by Android diagnostics, not required in the V1 wire record;
- ANDROID_TX_NS: CZAR adapter send time for the enclosing frame.

STM32 timestamps:
- CZAR STM32_RX_US: local time after a complete request frame is available to the parser callback;
- detector start/end: local STM32 timer samples around the detector function;
- CZAR STM32_TX_US: local time immediately before response serialization/submission.

Android SensorEvent timestamps and STM32 timer values are independent clock domains.
Never subtract Android nanoseconds from STM32 microseconds. Android may calculate
ANDROID_TX_NS - EVENT_TIMESTAMP_NS because both use the Android elapsed-realtime base.
STM32 may calculate its own unsigned modulo-2^32 timer deltas.

## 9. V1 implementation profile for the bench

The first end-to-end bench profile uses:
- SENSOR_ID 0x0001: uncalibrated accelerometer;
- SENSOR_ID 0x0002: uncalibrated gyroscope;
- SENSOR_ID 0x0003: game rotation vector;
- initial batch window target: 20 ms, configurable in Android and not part of the wire contract;
- one CZAR request outstanding at a time in the first USB adapter;
- bounded Android sample and batch queues;
- no sensor callback waiting for USB;
- no resampling, fusion, calibration or classifier decision inside the serializer.

The exact batch window and queue capacities are implementation parameters. Event timestamps,
sample sequences, STREAM_ID, MESSAGE_ID and drop counters are the normative data.

## 10. Versioning and change control

V1 is frozen. Do not alter field offsets, widths, byte order, enum values, units, reserved-bit
rules or golden vectors in place.

An additive message type may be specified separately if it uses the unchanged common
header and does not alter existing V1 messages. Any incompatible change to IMU_BATCH,
sensor record layout, MOTION_RESULT or common-header semantics requires a new application
schema version.

The Android Java codec and STM32 C codec must pass the same payload-only golden vectors.
The CZAR framing tests remain separate and continue to test only the transport envelope.

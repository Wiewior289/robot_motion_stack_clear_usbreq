# ROBOT MOTION RESULT V2

Additive application payload carried inside an unchanged CZAR V1 response.
This message does not modify or reinterpret the frozen ROBOT MOTION PAYLOAD V1
MOTION_RESULT (type 0x02).

## Message registry

| Type | Value | Direction |
|---|---:|---|
| MOTION_RESULT_V2 | 0x32 | STM32 -> Android |

The common 12-byte application header is unchanged. The body is exactly 44 bytes.
All integers are little-endian. AXIS_ID is followed by CONFIG_ID; both fields belong only to this additive V2 message.

## Body layout

| Body offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID |
| 4 | 4 | u32 | EVENT_ID |
| 8 | 2 | u16 | DETECTOR_ID |
| 10 | 2 | u16 | EVENT_TYPE |
| 12 | 2 | u16 | TRIGGER_SENSOR_ID |
| 14 | 2 | u16 | RESULT_FLAGS |
| 16 | 4 | u32 | TRIGGER_SAMPLE_SEQUENCE |
| 20 | 8 | u64 | TRIGGER_EVENT_TIMESTAMP_NS |
| 28 | 4 | u32 | ANALYSIS_DURATION_US |
| 32 | 2 | u16 | RECORDS_RECEIVED |
| 34 | 2 | u16 | RECORDS_USED |
| 36 | 2 | u16 | RECORDS_REJECTED |
| 38 | 1 | u8 | LED_ACTION |
| 39 | 1 | u8 | AXIS_ID |
| 40 | 4 | u32 | CONFIG_ID | Active STM32 detector configuration used for this decision |

## Detector and event IDs

- DETECTOR_ID 0x0002 = BENCH_ADAPTIVE_V2.
- EVENT_TYPE 0 = NONE.
- EVENT_TYPE 1 = IMPACT.
- EVENT_TYPE 2 = AXIS_DEVIATION.
- EVENT_TYPE 3 = TILT.

AXIS_ID:
- 0 = NONE / not applicable.
- 1 = +X, 2 = +Y, 3 = +Z.
- 4 = -X, 5 = -Y, 6 = -Z.

For IMPACT, AXIS_ID is the dominant signed sensor-frame axis when a valid XYZ
window is available; 0 remains valid when no usable vector profile exists.
AXIS_DEVIATION uses 1..6. TILT continues to use 1..3 because its axis is the
unsigned sensor-frame swing axis of the gravity-direction change, not a signed
acceleration direction. Rotation about gravity (yaw) is excluded from the TILT
activation metric.

Signed AXIS_ID is expressed in the Android sensor coordinate frame. It is not
yet a robot-frame direction: the phone-to-robot mounting transform must be
configured and validated before interpreting +Z/-Z as physical lift/lower.

## LED_ACTION

- 0 = NONE.
- 1 = one pulse.
- 2 = two pulses.
- 3 = three pulses.

Mapping: IMPACT -> one pulse; X+/X- -> one; Y+/Y- -> two; Z+/Z- -> three. TILT axes use the unsigned X/Y/Z family.
The LED scheduling flag means the non-blocking pulse pattern was accepted, not
that the pulse has completed.

## Flags and counters

RESULT_FLAGS bit 0 is DECISION_VALID; bit 1 is LED_ACTION_SCHEDULED. Other bits
must be zero. EVENT_ID is zero for NONE and nonzero for events. The trigger
timestamp is zero for NONE and nonzero for events. RECORDS_RECEIVED must equal
RECORDS_USED + RECORDS_REJECTED.

MOTION_RESULT_V2 is emitted only after a valid temporary CONFIG_SET activates
BENCH_ADAPTIVE_V2. Before that, the STM32 continues to emit the frozen
MOTION_RESULT V1 message (type 0x02) from BENCH_THRESHOLD_V1.

`CONFIG_ID` is nonzero for both NONE and event results, so every batch result identifies the configuration used by STM32.


## Adaptive detector diagnostic response (type 0x33)

Type `0x33` is an additive diagnostic envelope. It is returned only while
adaptive V2 is active. Its first 44 body bytes are byte-for-byte the
`MOTION_RESULT_V2` body described above. The message therefore carries the
complete decision, EVENT_ID, trigger metadata, LED action and CONFIG_ID; an
event is never replaced by a diagnostics-only reply.

The STM32 returns this envelope every 8 accepted IMU batch responses, and
immediately for any non-NONE event. All other adaptive batches retain the
original type `0x32` response. The CZAR V1 envelope and request/response
sequencing are unchanged. The additional 48-byte snapshot is sent at a
bounded rate, not on every sensor sample.

### Diagnostic body extension

The common 12-byte application header is unchanged. The body is exactly
92 bytes: the first 44 bytes use the V2 layout above, followed by:

| Body offset | Size | Type | Field |
|---:|---:|---|---|
| 44 | 4 | u32 | LAST_ACCEL_SAMPLE_SEQUENCE |
| 48 | 4 | u32 | LAST_ROTATION_SAMPLE_SEQUENCE |
| 52 | 12 | f32[3] | BASELINE_XYZ |
| 64 | 12 | f32[3] | RESIDUAL_XYZ |
| 76 | 4 | f32 | TILT_REFERENCE_DOT_ABS |
| 80 | 2 | u16 | REARM_COUNT |
| 82 | 2 | u16 | COOLDOWN_REMAINING_MS |
| 84 | 3 | u8[3] | AXIS_TRIGGER_COUNT_XYZ |
| 87 | 1 | u8 | IMPACT_TRIGGER_COUNT |
| 88 | 1 | u8 | STATE_FLAGS |
| 89 | 1 | u8 | REARM_BLOCK_MASK |
| 90 | 1 | u8 | CANDIDATE_MASK |
| 91 | 1 | u8 | HISTORY_COUNT |

The sequences correlate the last processed sensor records with the raw IMU
CSV. The adaptive detector now uses Android TYPE_LINEAR_ACCELERATION
(sensor ID 0x000A) as its primary X,Y,Z motion signal. Android has already
removed the gravity component from this virtual sensor. BASELINE_XYZ is the
idle bias estimate for that stream; RESIDUAL_XYZ is the baseline-corrected
linear-acceleration vector.

For compatibility, raw accelerometer records (IDs 0x0001 and 0x0004) remain
accepted when TYPE_LINEAR_ACCELERATION has not been seen in the session. If a
recent TYPE_GRAVITY record (ID 0x0009) is available, the detector subtracts
that gravity vector from raw acceleration. Without either virtual sensor, it
falls back to the idle baseline; that legacy path is not equivalent to full
gravity compensation. Once the direct linear-acceleration stream is seen,
raw accelerometer records no longer drive event classification.

STATE_FLAGS: bit 0 LATCHED, bit 1 TILT_ACTIVE, bit 2 REFERENCE_VALID,
bit 3 BASELINE_READY, bit 4 LAST_ROTATION_VALID, bit 5 COOLDOWN_ACTIVE,
bit 6 LAST_ACCEL_VALID. Bit 7 is reserved.

REARM_BLOCK_MASK is a simultaneous blocker bitmask: bit 0 X, bit 1 Y, bit 2 Z,
bit 3 IMPACT magnitude, bit 4 TILT, bit 5 COOLDOWN. More than one bit may be set.
CANDIDATE_MASK describes current residuals above rearm thresholds: bit 0 X,
bit 1 Y, bit 2 Z, bit 3 IMPACT magnitude. HISTORY_COUNT is 0..64.

`TILT_REFERENCE_DOT_ABS` is the absolute quaternion dot product against the
reference quaternion captured by the current detector session. Android can
convert it to an approximate full-orientation separation using
`angle = 2 * acos(clamp(dot, 0, 1))`. This diagnostic includes yaw and is not
the TILT activation metric. TILT activation uses the angle between the current
and reference gravity directions in the sensor frame. The reference-valid flag
determines whether the quaternion diagnostic is meaningful.

### Adaptive event-window behavior

The detector maintains a five-sample rolling XYZ linear-acceleration window
and a timestamped five-sample Rotation Vector window. A configured threshold
crossing starts a pending event; it does not immediately set the global
latch. With the default trigger count of two, the first two consecutive
threshold samples seed the window, and subsequent samples complete the
five-sample window. If Rotation Vector has established a reference, the
classifier also collects five Rotation Vector samples. A 200 ms timeout
prevents an unavailable or stalled stream from blocking classification
indefinitely; after timeout the available samples are used.

At classification, per-axis linear-acceleration energy is normalized by the
configured threshold squared. The strongest triggered lateral axis wins.
A triggered Z axis has priority over X/Y so that the robot-side Z STOP policy
is not hidden by a larger lateral score. IMPACT retains priority over an axis
event when the impact-magnitude trigger is present. If there is no linear
acceleration candidate, a Rotation Vector candidate produces TILT, with its
dominant gravity-direction swing axis.

The global latch is set only after classification. Rearm requires every
linear-acceleration axis to return below its configured rearm threshold, the
vector magnitude to return below the impact rearm threshold, the orientation
to clear the TILT hysteresis edge, the rearm sample count to be satisfied,
and cooldown to expire. Baseline learning is suspended while a candidate or
latched event is active, so movement cannot be absorbed into the idle baseline.

The current implementation uses independently counted, timestamped sensor
windows; it does not yet interpolate Rotation Vector samples onto each
linear-acceleration timestamp. The 200 ms timeout and five-sample policy are
initial engineering values and require validation against the target handset's
actual event rates and jitter.

The diagnostic snapshot is observational only: it does not change detector
thresholds, baseline updates, latching, rearm rules or event decisions.


### Integrated gyroscope channel

GYROSCOPE_UNCALIBRATED (or calibrated GYROSCOPE) is consumed independently of
the acceleration and quaternion streams. For the uncalibrated sensor, the
reported bias vector is subtracted before integration. STM32 integrates the
angular-rate vector using trapezoidal integration and sensor event timestamps.
Intervals above 50 ms are treated as transport/data gaps and are not integrated.

The integrated angular displacement magnitude is compared with the configured
TILT angle threshold (degrees converted to radians). A 60% hysteresis edge clears
the gyro tilt state after the integrated angle returns toward its origin. This
is an integrated-angle detector, not an instantaneous angular-rate threshold.
It can therefore detect net rotation without a fresh quaternion record, but it
does not yet implement a separately configurable high-rate / low-angle trip.

Gyro and quaternion tilt states are independent inputs to the combined TILT
safety state. A gyro-only TILT result uses the integrated gyro axis as its
reported dominant axis. The threshold is an engineering starting parameter and
must be calibrated against measured sensor traces before any safety use.

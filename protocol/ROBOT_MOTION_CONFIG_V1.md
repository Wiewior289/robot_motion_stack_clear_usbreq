# ROBOT MOTION CONFIG V1

This is an application payload carried inside an unchanged CZAR V1 frame.
It is separate from IMU_BATCH and MOTION_RESULT. All integers and IEEE-754
binary32 floats are little-endian.

## Message types

| TYPE | Value | Direction |
|---|---:|---|
| CONFIG_COMMAND | 0x30 | Android -> STM32 |
| CONFIG_RESPONSE | 0x31 | STM32 -> Android |

Both use the common 12-byte Robot Motion header. The body is exactly 50 bytes.

## Body layout

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | COMMAND: SET=1, GET=2 |
| 1 | 1 | STATUS; command must send zero |
| 2 | 4 | CONFIG_ID; ignored on SET, assigned by STM32 |
| 6 | 12 | AXIS_THRESHOLD_X/Y/Z_MPS2 |
| 18 | 12 | AXIS_REARM_X/Y/Z_MPS2 |
| 30 | 4 | IMPACT_THRESHOLD_MPS2 |
| 34 | 4 | IMPACT_REARM_MPS2 |
| 38 | 4 | TILT_THRESHOLD_DEG |
| 42 | 2 | BASELINE_WINDOW_SAMPLES |
| 44 | 2 | TRIGGER_SAMPLES |
| 46 | 2 | REARM_SAMPLES |
| 48 | 2 | COOLDOWN_MS |

All offsets above are relative to the body start. The three float thresholds and other parameter fields occupy 48 bytes; COMMAND and STATUS add 2 bytes, so total body size is 50 bytes.

## Command semantics

- GET returns current active configuration without changing it.
- SET validates the complete parameter set atomically. Invalid settings are rejected
  and the previous active configuration remains unchanged.
- Successful SET increments CONFIG_ID on STM32 and returns the complete accepted
  configuration in CONFIG_RESPONSE.
- Configuration is RAM-only. MCU reset restores firmware defaults.
- A new CZAR session ID also restores defaults before accepting the first request
  of that session. Android must create a fresh session ID after USB reconnect.
- A physical cable disconnect without a new CZAR session is not observable by this
  application layer and therefore cannot itself reset the RAM configuration.

## Initial bounds

- Axis thresholds: > 0 and <= 100 m/s².
- Axis rearm: >= 0 and strictly below corresponding axis threshold.
- Impact threshold: > 0 and <= 150 m/s².
- Impact rearm: >= 0 and strictly below impact threshold.
- Tilt threshold: 1..180 degrees.
- Baseline window: 3..64 samples.
- Trigger samples: 1..20.
- Rearm samples: 1..100.
- Cooldown: 0..10000 ms.

Defaults are bench values, not calibrated safety limits.

## Tilt threshold semantics

`TILT_THRESHOLD_DEG` is the full orientation angle measured from the reference
quaternion captured by the detector. For normalized quaternions the absolute
dot product is `abs(dot(q, reference)) = cos(angle / 2)`; firmware converts the
configured angle accordingly before comparing dot products. With the default
25-degree threshold, TILT asserts at an angular separation of 25 degrees or
greater. Hysteresis clears the TILT state only after the angular separation
falls below 60% of the configured threshold (15 degrees by default).

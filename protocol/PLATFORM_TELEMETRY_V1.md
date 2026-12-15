# PLATFORM TELEMETRY V1

Status: ADDITIVE APPLICATION CONTRACT V1; FIELD LAYOUT FROZEN FOR THE FIRST IMPLEMENTATION.
Transport: unchanged CZAR V1.
Common header: the 12-byte ROBOT MOTION application header.

This contract defines a polled, correlated telemetry response. It does not define unsolicited
STM32 transmissions. The current USB/CZAR adapter has one outstanding request and one matching
response; telemetry polling must use the existing single TX owner and P2 scheduler priority.

## 1. Message registry

| MESSAGE_TYPE | Value | Direction | Body |
|---|---:|---|---|
| PLATFORM_TELEMETRY_REQUEST | 0x15 | Android -> STM32 | 4 bytes |
| PLATFORM_TELEMETRY | 0x16 | STM32 -> Android | 72 bytes |

These values are allocated by this contract. They were checked against the current protocol
registry and the C/Java control codecs; neither value is assigned elsewhere in the audited tree.

## 2. PLATFORM_TELEMETRY_REQUEST (0x15)

The request asks STM32 to return its latest coherent platform snapshot.

Body, exactly 4 bytes:

| Body offset | Size | Type | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 2 | u16 | MAX_SNAPSHOT_AGE_MS | Maximum acceptable snapshot age; zero means return the latest available snapshot without an age limit |
| 2 | 2 | u16 | RESERVED | Must be zero |

The response is always correlated using IN_REPLY_TO_MESSAGE_ID. A snapshot older than
MAX_SNAPSHOT_AGE_MS is still returned; Android must inspect SNAPSHOT_AGE_MS and must not
present an over-age snapshot as current. A value of zero requests the latest available snapshot.

Polling is P2. It must not delay queued P0 STOP or P1 control/heartbeat work. The requested
poll rate is an Android scheduling policy, not a guaranteed STM32 sampling or USB response rate.

## 3. PLATFORM_TELEMETRY (0x16)

Direction: STM32 -> Android. Response to one PLATFORM_TELEMETRY_REQUEST.

Body, exactly 72 bytes. All multi-byte fields are little-endian.

| Body offset | Size | Type | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID | MESSAGE_ID of the request |
| 4 | 4 | u32 | SNAPSHOT_ID | STM32-local snapshot sequence, incremented for each new snapshot and wrapping modulo 2^32 |
| 8 | 4 | u32 | SNAPSHOT_TIMESTAMP_US | TIM2 timestamp at snapshot creation |
| 12 | 4 | u32 | ACTIVE_COMMAND_ID | Current command ID; zero when no command is active |
| 16 | 2 | u16 | SNAPSHOT_AGE_MS | Age calculated by STM32 when the response is built; 0xFFFF means unknown/unavailable |
| 18 | 1 | u8 | MOTION_STATE | Same enum as MOTION_STATUS |
| 19 | 1 | u8 | ARM_STATE | Local arming state |
| 20 | 2 | u16 | FEEDBACK_FLAGS | Per-field validity and readiness flags |
| 22 | 2 | u16 | RESERVED | Must be zero |
| 24 | 4 | i32 | REQUESTED_LINEAR_VELOCITY_MM_S | Last accepted body-velocity linear setpoint |
| 28 | 4 | i32 | REQUESTED_ANGULAR_VELOCITY_MRAD_S | Last accepted body-velocity angular setpoint |
| 32 | 4 | i32 | ESTIMATED_BODY_LINEAR_VELOCITY_MM_S | Body linear velocity estimated from wheel feedback |
| 36 | 4 | i32 | ESTIMATED_BODY_ANGULAR_VELOCITY_MRAD_S | Body angular velocity estimated from wheel feedback |
| 40 | 4 | u32 | LEFT_ENCODER_PULSE_COUNT | Cumulative accepted left encoder pulses |
| 44 | 4 | u32 | RIGHT_ENCODER_PULSE_COUNT | Cumulative accepted right encoder pulses |
| 48 | 4 | i32 | LEFT_WHEEL_VELOCITY_MM_S | Estimated signed left wheel velocity |
| 52 | 4 | i32 | RIGHT_WHEEL_VELOCITY_MM_S | Estimated signed right wheel velocity |
| 56 | 2 | u16 | LEFT_FEEDBACK_AGE_MS | Age of last accepted left encoder edge; 0xFFFF if unknown |
| 58 | 2 | u16 | RIGHT_FEEDBACK_AGE_MS | Age of last accepted right encoder edge; 0xFFFF if unknown |
| 60 | 4 | u32 | INTERLOCK_FLAGS | Current local interlock/blocker bitmask |
| 64 | 4 | u32 | FAULT_FLAGS | Same aggregate fault bitmask as MOTION_STATUS |
| 68 | 4 | u32 | RESERVED | Must be zero |

### MOTION_STATE

| Value | Name |
|---:|---|
| 0x00 | SAFE_STANDBY |
| 0x01 | READY |
| 0x02 | MOVING |
| 0x03 | STOPPING |
| 0x04 | STOPPED |
| 0x05 | FAULT |

### ARM_STATE

| Value | Name | Meaning |
|---:|---|---|
| 0x00 | DISARMED | Local motion authority is not armed |
| 0x01 | ARMED | Local arming checks passed |
| 0x02 | ARM_BLOCKED | Local arming was requested but a readiness/interlock condition blocks it |
| 0x03 | FAULT_LATCHED | A latched fault prevents arming |

No Android message can set ARM_STATE to ARMED. V1 uses a local operator reset/re-arm action only.
The exact physical control/input and GPIO assignment are not allocated by this contract.
Reset/re-arm must never start motion automatically; a fresh, valid motion command is required.

### FEEDBACK_FLAGS

| Bit | Name | Meaning |
|---:|---|---|
| 0 | LEFT_WHEEL_SPEED_VALID | Left wheel speed estimate is valid |
| 1 | RIGHT_WHEEL_SPEED_VALID | Right wheel speed estimate is valid |
| 2 | BODY_VELOCITY_VALID | Both body-velocity estimates are valid |
| 3 | STOPPED_CONFIRMED | STM32 has confirmed the commissioned stopped condition |
| 4 | REQUESTED_SETPOINT_VALID | Requested velocity fields represent the last accepted setpoint |
| 5 | LEFT_ENCODER_COUNT_VALID | Left pulse count is valid since acquisition initialization |
| 6 | RIGHT_ENCODER_COUNT_VALID | Right pulse count is valid since acquisition initialization |
| 7 | PLATFORM_READY | Platform adapter reports ready |
| 8 | LOCALLY_ARMED | Local ARM state is ARMED |
| 9 | WHEEL_DIRECTION_INFERRED | Wheel velocity signs are inferred from the commanded/applied H-bridge direction |
| 10..15 | Reserved | Must be zero |

A clear validity bit means the corresponding numeric field must not be interpreted as a
measured zero. STOPPED_CONFIRMED must not be asserted from a zero setpoint alone.

### INTERLOCK_FLAGS

A set bit reports the named condition. The Effect column distinguishes a motion-blocking condition from an informational limitation.

| Bit | Name | Effect |
|---:|---|
| 0 | LOCAL_ARM_REQUIRED | Blocks ARM/motion |
| 1 | PLATFORM_NOT_READY | Blocks ARM/motion |
| 2 | LEFT_ENCODER_INVALID | Blocks closed-loop traction |
| 3 | RIGHT_ENCODER_INVALID | Blocks closed-loop traction |
| 4 | LEFT_ENCODER_STALE | Blocks closed-loop traction |
| 5 | RIGHT_ENCODER_STALE | Blocks closed-loop traction |
| 6 | STOP_NOT_CONFIRMED | Blocks re-arm/restart |
| 7 | ESTOP_CONTACT_FEEDBACK_UNAVAILABLE | Informational; does not prove E-STOP active |
| 8 | DRIVER_FAULT | Blocks ARM/motion |
| 9 | CURRENT_MONITOR_FAULT | Blocks only where that monitor is required by the active platform policy |
| 10 | LINK_WATCHDOG_EXPIRED | Revokes remote motion authority |
| 11 | COMMAND_LEASE_EXPIRED | Stops the expired motion command |
| 12 | LOCAL_STOP_LATCHED | Blocks motion until local recovery |
| 13..31 | Reserved; must be zero |

ESTOP_CONTACT_FEEDBACK_UNAVAILABLE is intentionally distinct from E-STOP active. The current
prototype has no auxiliary-contact input and no welded-contact feedback. PC1 is a relay permit
command, not proof of relay contact position. Firmware must not claim that the E-STOP contact
is closed/open from PC1 alone.

### Encoder and velocity semantics

The current wheel sensors are single-channel optical pulse sensors, not quadrature encoders.
Pulse counts are unsigned cumulative counts since acquisition initialization and wrap modulo
2^32. They do not encode direction. Signed wheel velocities use the adapter's inferred
H-bridge direction and must set WHEEL_DIRECTION_INFERRED. They must never be labelled as
independently measured quadrature direction.

Body velocity is estimated from wheel velocities and calibrated differential-drive geometry.
It is not independent ground-speed measurement and can disagree with actual chassis motion
under wheel slip. Invalid or stale feedback must clear the corresponding validity bit; do not
substitute a plausible zero.

SNAPSHOT_TIMESTAMP_US is in the STM32 TIM2 clock domain. Android timestamps must not be
subtracted from it. SNAPSHOT_AGE_MS and per-wheel feedback ages are calculated locally by STM32.

FAULT_FLAGS is the same aggregate mask exposed by MOTION_STATUS. Its shared bit assignments
are defined in `ROBOT_FAULT_FLAGS_V1.md`. Android may label controller-owned bits from that
registry; platform-adapter bits remain raw until the active platform contract defines them.

## 4. Transport and scheduling rules

- One CZAR REQUEST carries one complete PLATFORM_TELEMETRY_REQUEST application message.
- Its matching CZAR RESPONSE carries one complete PLATFORM_TELEMETRY application message.
- IN_REPLY_TO_MESSAGE_ID must match the request MESSAGE_ID; CZAR SESSION_ID/SEQUENCE correlation
  remains independently mandatory.
- CZAR ACK confirms response receipt only. It is not proof that the snapshot is fresh or that
  any actuator physically changed state.
- Telemetry requests use P2 scheduling and may be coalesced when a newer poll is pending.
- STOP remains P0. SET_MOTION and HEARTBEAT remain P1.
- The initial implementation remains stop-and-wait. No unsolicited/asynchronous telemetry
  frame is defined by this V1 contract.

## 5. Implementation boundary

This document freezes the wire layout and semantics only. It does not claim that the telemetry
snapshot, encoder speed estimator, controller integration, or Android display is implemented.
The STM32 adapter must provide a coherent snapshot; Android must show validity and age beside
each value. No value may be synthesized for an unimplemented sensor or unavailable feedback.

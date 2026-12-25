# TRACTION STARTUP DUTY V1

Status: additive V1 application contract.

This contract adds temporary independent startup duty values for the left and right traction wheels. It does not modify CZAR V1, BENCH CONTROL V1, or ROBOT CONTROL LINK V1.

## Message registry
| Direction | Type | Name | Exact size |
|---|---:|---|---:|
| Android → STM32 | 0x1D | TRACTION_STARTUP_DUTY_COMMAND | 20 bytes |
| STM32 → Android | 0x1E | TRACTION_STARTUP_DUTY_RESPONSE | 36 bytes |

Both messages use the common 12-byte application header, schema version 1, zero flags/reserved header bytes and little-endian fields.

## Command body (8 bytes)
| Offset | Width | Field |
|---:|---:|---|
| 0 | u32 | request_id |
| 4 | u16 | left_startup_duty_permille |
| 6 | u16 | right_startup_duty_permille |

Values are inclusive 0..1000. Malformed length/header or out-of-range values are payload errors and do not call the setting handler.

## Response body (24 bytes)
| Offset | Width | Field |
|---:|---:|---|
| 0 | u32 | in_reply_to_message_id |
| 4 | u32 | request_id |
| 8 | u8 | result: 0 rejected, 1 accepted |
| 9 | u8 | reason |
| 10 | u8 | state: 0 SAFE_STANDBY, 1 READY, 2 MOVING, 3 STOPPING, 4 STOPPED, 5 FAULT |
| 11 | u8 | armed |
| 12 | u16 | requested_left_permille |
| 14 | u16 | requested_right_permille |
| 16 | u16 | applied_left_permille |
| 18 | u16 | applied_right_permille |
| 20 | u32 | fault_flags |

Reasons: 0 NONE, 1 NOT_INITIALIZED, 2 NOT_SAFE_STATE, 3 ARMED, 4 STOP_IN_PROGRESS, 5 FAULT_LATCHED, 6 NOT_STOPPED, 7 BAD_DUTY, 8 PLATFORM_FAULT, 255 HANDLER_UNAVAILABLE. Accepted requires reason 0; rejected requires a nonzero reason. The response message ID is in the common header. Applied values are authoritative STM32 runtime values even for a rejected request.

## Safety and lifetime semantics

STM32 accepts a setting only when the controller is DISARMED in SAFE_STANDBY, no STOP or SET_MOTION is pending, no session rollover is pending, no controller/scheduler/platform fault is latched, platform interlocks and live feedback are valid, the adapter confirms both wheels inactive, prepared directions/output commands zero, and stopped feedback. STOPPED while armed is not a valid configuration state.

The setting changes only the two startup_duty_permille members in the adapter's runtime RAM configuration. It never writes PWM/GPIO, Flash, EEPROM, or external storage. The existing adapter remains the sole PWM/output owner.

MCU reset restores 200/200 permille from immutable boot config. USB/CZAR session rollover restores 200/200 when firmware consumes the session-change condition and performs its local session stop. Values are not carried into the next operator session.

Zero is a valid diagnostic setting. It does not bypass startup acquisition: for a nonzero motion target, absence of an encoder edge still causes the existing first-edge timeout/fault. PI gains, speed limits, leases, watchdogs, and timeout intervals are unchanged.

## Literal golden vectors

Command, request ID 0x55667788, message ID 0x11223344, left 250, right 875:
```
01 1D 00 00 08 00 00 00 44 33 22 11
88 77 66 55 FA 00 6B 03
```

Accepted response, response message ID 9, same correlation, SAFE_STANDBY, disarmed, applied values 250/875, no faults:
```
01 1E 00 00 18 00 00 00 09 00 00 00
44 33 22 11 88 77 66 55 01 00 00 00
FA 00 6B 03 FA 00 6B 03 00 00 00 00
```

# BENCH CONTROL V1

Status: STM32 and Android bench request/response paths implemented; host tests exist. Physical traction commissioning and cross-language golden-vector verification remain separate evidence gates.

This is a bench-scoped extension for the vacuum-robot test platform. It does not alter CZAR V1, ROBOT MOTION application V1 common header, or frozen ROBOT CONTROL LINK V1 message bodies. The operator console uses the existing USB CDC/CZAR transaction owner.

## Message registry

- `0x19 BENCH_CONTROL_COMMAND`: Android -> STM32.
- `0x1A BENCH_CONTROL_RESPONSE`: STM32 -> Android.

Both messages use the common 12-byte ROBOT MOTION application header. All integers are little-endian. Body lengths are exact. Common flags, common reserved field and request reserved bytes must be zero.

## BENCH_CONTROL_COMMAND (0x19)

Body length: 8 bytes; total application message: 20 bytes.

| Body offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | REQUEST_ID |
| 4 | 1 | u8 | OPERATION |
| 5 | 3 | bytes | RESERVED, all zero |

The body begins at absolute application offset 12. OPERATION is at absolute offset 16.

- 1 ARM: request that the STM32 Motion Controller grant motion authority.
- 2 DISARM: revoke motion authority and start/retain the local stop sequence.
- Other values, including 3 REARM, are unsupported and must not be interpreted as ARM. REARM is withheld until fault-clear and recovery conditions have their own implementation and tests.

## BENCH_CONTROL_RESPONSE (0x1A)

Body length: 20 bytes; total application message: 32 bytes.

| Body offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID |
| 4 | 4 | u32 | REQUEST_ID |
| 8 | 1 | u8 | OPERATION |
| 9 | 1 | u8 | RESULT: 0 REJECTED, 1 ACCEPTED |
| 10 | 1 | u8 | CONTROLLER_STATE |
| 11 | 1 | u8 | REASON_CODE |
| 12 | 1 | u8 | ARMED: 0 false, 1 true |
| 13 | 3 | bytes | RESERVED, zero |
| 16 | 4 | u32 | FAULT_FLAGS |

CONTROLLER_STATE: 0 SAFE_STANDBY, 1 READY, 2 MOVING, 3 STOPPING, 4 STOPPED, 5 FAULT. Other values are invalid.

REASON_CODE: 0 NONE; 1 NOT_INITIALIZED; 2 FAULT_LATCHED; 3 STOP_IN_PROGRESS; 4 BAD_CONFIGURATION; 5 FEEDBACK_INVALID; 6 PLATFORM_NOT_READY; 7 INTERLOCK_OPEN; 8 PLATFORM_FAULT; 9 NOT_STOPPED; 10 LINK_WATCHDOG; 0xFE UNSUPPORTED_OPERATION; 0xFF CONTROL_HANDLER_UNAVAILABLE.

For accepted requests REASON_CODE is NONE. DISARM is idempotent and reports the controller's actual state after the request. ARM is not an optimistic Android state transition: the controller validates its configuration, feedback callback validity, platform readiness, interlock predicate, platform fault flags, stopped feedback and heartbeat watchdog. The response reports the result and state observed synchronously in the firmware request handler.

The current firmware initializes the vacuum platform adapter, attaches the L298N driver, starts both PWM carriers at zero duty, and initializes the Motion Controller with a supervised bench configuration. The adapter reports software readiness from successful initialization/attachment; this is not proof of physical motor operation, encoder direction, stop performance or commissioned interlocks. ARM may pass the software checks when live feedback is valid and the initial zero-output boot exception applies. A successful ARM response is not evidence that the physical traction system is commissioned.

## Literal payload vectors

All bytes below are application payload bytes, including the 12-byte common header.

ARM request: MESSAGE_ID 0x11223344, REQUEST_ID 0x55667788.

```text
01 19 00 00 08 00 00 00 44 33 22 11
88 77 66 55 01 00 00 00
```

Rejected ARM response: MESSAGE_ID 9, IN_REPLY_TO_MESSAGE_ID 0x11223344, REQUEST_ID 0x55667788, SAFE_STANDBY, BAD_CONFIGURATION, not armed, no fault flags.

```text
01 1A 00 00 14 00 00 00 09 00 00 00
44 33 22 11 88 77 66 55 01 00 00 04
00 00 00 00 00 00 00 80
```

## Safety and execution rules

- This extension is separate from ROBOT CONTROL LINK V1. Do not add ARM fields to HEARTBEAT, MOTION_COMMAND, DRIVE_PRESET, reserved bytes or frozen golden vectors.
- Android sends requests through the existing priority scheduler and single CZAR TX owner; it must not write USB directly.
- A matching CZAR response plus matching application MESSAGE_ID and REQUEST_ID is required before the UI displays a confirmed result.
- DISARM does not bypass an in-progress STOPPING sequence.
- P0 STOP remains the independent highest-priority stop request and must remain usable when motion readiness is false.
- ARM does not initialize the adapter, attach PWM or start the L298N driver. Those are firmware initialization responsibilities.
- On accepted ARM, the current firmware invokes the relay-permit policy, which requests PC1 through RobotEstopRelay_RequestPermit(). PC1 is a logic request, never contact feedback. The physical NC E-STOP path remains independent; a successful ARM response does not confirm relay contact state, E-STOP integrity or MAINBOARD power state.
- The current adapter interlocks_ok predicate is software-derived from drive readiness and adapter/traction fault flags. The relay-enable callback currently supplies constant true arguments. This is not independent physical interlock sensing.
- No automatic ARM or motion restart follows USB reconnect, MCU reset, STOP, E-STOP, watchdog expiry or FAULT.
- REARM/fault clear is unsupported until a separate reviewed recovery policy exists.

## Current implementation boundary

STM32 implements the router, bench callback, ARM/DISARM dispatch and response body. The controller exposes ARM rejection reasons. Host tests cover response correlation fields, accepted ARM/DISARM callback results, reserved-byte rejection and REARM rejection. Java codec and manual Android ARM/DISARM/direction UI are implemented. The C bench route and Java codec have unit tests. Cross-language assertions against the same literal vectors remain pending.

Firmware initializes the traction adapter and L298N PWM interface, but no physical motion, direction, current limit, stop distance or safety interlock has been verified on the target. Treat the current configuration as supervised bench bring-up only, not a commissioned robot drive.

# ROBOT SERVICE TIMING V1

Status: ADDITIVE APPLICATION CONTRACT V1.
Transport: unchanged CZAR V1.
Application header: the 12-byte ROBOT MOTION application header.

This message family exposes the passive STM32 `RobotServiceTimingProbe` snapshot. It does
not change the timing probe, schedule control, enable motion, or emit unsolicited data.

## Message registry

| Type | Name | Direction | Body |
|---:|---|---|---:|
| 0x17 | SERVICE_TIMING_REQUEST | Android -> STM32 | 4 bytes |
| 0x18 | SERVICE_TIMING_RESPONSE | STM32 -> Android | 32 bytes |

Both types are allocated by the shared application registry.

## SERVICE_TIMING_REQUEST (0x17)

Body, exactly 4 bytes:

| Offset | Size | Type | Field | Rule |
|---:|---:|---|---|---|
| 0 | 1 | u8 | OPERATION | 0x01 SNAPSHOT, 0x02 RESET |
| 1 | 3 | bytes | RESERVED | Must be zero |

A SNAPSHOT request returns the latest completed probe statistics. A RESET request returns
the pre-reset snapshot and schedules a reset at the beginning of a later
`RobotFirmwareApp_Service()` invocation, before the next timing probe Begin. Reset is not
performed inside the active service call. The response result 0x01 means RESET_SCHEDULED,
not that the reset has already occurred. The host must wait for the response ACK and then
issue a new SNAPSHOT request to verify the reset.

## SERVICE_TIMING_RESPONSE (0x18)

Body, exactly 32 bytes. All multi-byte fields are little-endian.

| Offset | Size | Type | Field |
|---:|---:|---|---|
| 0 | 4 | u32 | IN_REPLY_TO_MESSAGE_ID |
| 4 | 1 | u8 | OPERATION |
| 5 | 1 | u8 | RESULT: 0x00 OK, 0x01 RESET_SCHEDULED |
| 6 | 2 | u16 | RESERVED, zero |
| 8 | 4 | u32 | SAMPLE_COUNT |
| 12 | 4 | u32 | LAST_EXECUTION_US |
| 16 | 4 | u32 | MAX_EXECUTION_US |
| 20 | 4 | u32 | LAST_ENTRY_INTERVAL_US |
| 24 | 4 | u32 | MAX_ENTRY_INTERVAL_US |
| 28 | 4 | u32 | INVALID_CALL_COUNT |

The table body length is 32 bytes (the six u32 counters occupy offsets 8..31).

The values are copied from the probe snapshot. They describe completed service calls only.
The execution measurement includes the probe Begin/End overhead and all work inside
`RobotFirmwareApp_Service()`. Entry interval is measured between the first TIM2 reads at
successive service entries. All intervals use unsigned modulo-2^32 subtraction and are
meaningful only when the actual interval is shorter than one TIM2 counter wrap.

A SNAPSHOT does not reset or pause measurement. A RESET does not affect an active call.
The request is processed in the main loop, but reset is deferred until the next service
entry before Begin. The response contains the pre-reset counters so the host can retain the
completed measurement window.

## Transport

One CZAR REQUEST carries one complete SERVICE_TIMING_REQUEST. Its matching CZAR RESPONSE
carries one SERVICE_TIMING_RESPONSE. Application MESSAGE_ID correlation and CZAR
SESSION_ID/SEQUENCE correlation are both mandatory. CZAR ACK retains its existing meaning:
it confirms receipt of the response, not measurement validity.

The diagnostics request uses the existing single stop-and-wait CZAR response owner. No
unsolicited telemetry, extra USB endpoint, printf output, or parallel TX path is defined.
This request is a diagnostic P2 operation and must not be used as a control deadline source.

## Safety and measurement boundary

The feature is read-only except for an explicit RESET of probe statistics. It does not
change RobotFirmwareApp_Service() work, scheduler cadence, IMU configuration, LCD behavior,
PWM, ARM, L298N, peripheral outputs or motion state. Do not send periodic requests during
the measurement window: request processing itself is part of the measured service workload.
Collect one SNAPSHOT after each measurement window. For a reset window, send RESET once,
wait for the correlated response and ACK, then send SNAPSHOT to verify zeroed counters.

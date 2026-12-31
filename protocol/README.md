# Protocol contract index

This directory contains normative wire contracts and literal golden vectors. Use this index before adding or changing any application message. The application message registry in ROBOT_MOTION_PAYLOAD_V1.md is the canonical shared registry; companion contracts define body layout and semantics for their message families.

Implementation status does not belong in this wire-contract index. Consult [Current repository state](../docs/CURRENT_STATE_2026-12-20.md) and [Test evidence](../docs/TEST_EVIDENCE.md) for branch-specific source/test status.

## Layer ownership

1. **CZAR V1** — frozen transport envelope: framing, session, frame sequence, timestamps, CRC and transport ACK/retry. CZAR PAYLOAD is one opaque application message.
2. **ROBOT MOTION PAYLOAD V1** — common 12-byte application header, core IMU_BATCH (0x01) / MOTION_RESULT (0x02) messages and shared message registry.
3. **ROBOT CONTROL LINK V1** — motion, heartbeat, status, preset and peripheral command/status messages.
4. **PLATFORM TELEMETRY V1** — polled platform telemetry request/response pair.
5. **ROBOT MOTION CONFIG V1** — configuration request/response messages.
6. **ROBOT MOTION RESULT V2** — additive adaptive-detector result V2 and diagnostic response formats.
7. **ROBOT FAULT FLAGS V1** — shared FAULT_FLAGS bitmask used by MOTION_STATUS and PLATFORM_TELEMETRY.
8. **ROBOT SERVICE TIMING V1** — read-only service timing diagnostics.
9. **BENCH CONTROL V1** — bench-only ARM/DISARM request and authoritative response; it does not modify frozen ROBOT CONTROL LINK V1 or CZAR V1.
10. **MOTION DIAGNOSTIC EVENT CHANNEL V1** — opt-in polled causal event log for controller, relay and traction output diagnostics.
11. **TRACTION STARTUP DUTY V1** — temporary independent left/right startup duty settings, RAM-only and accepted only in disarmed SAFE_STANDBY.

See [TRACTION STARTUP DUTY V1](TRACTION_STARTUP_DUTY_V1.md) for message types 0x1D/0x1E. This additive contract does not alter BENCH_CONTROL V1 or ROBOT CONTROL LINK V1.

Do not change CZAR V1 or existing core message bodies to add a new application feature. Use an additive message type with an explicit body contract and literal vectors, or introduce a new schema version only when an existing message's bytes/semantics must change.

## Complete message registry

| Type | Name | Direction | Normative body contract |
|---:|---|---|---|
| 0x01 | IMU_BATCH | Android → STM32 | ROBOT_MOTION_PAYLOAD_V1.md |
| 0x02 | MOTION_RESULT | STM32 → Android | ROBOT_MOTION_PAYLOAD_V1.md |
| 0x03 | MOTION_STATUS | STM32 → Android | ROBOT_CONTROL_LINK_V1.md |
| 0x10 | HEARTBEAT | Android → STM32 | ROBOT_CONTROL_LINK_V1.md |
| 0x11 | MOTION_COMMAND | Android → STM32 | ROBOT_CONTROL_LINK_V1.md |
| 0x12 | PERIPHERAL_COMMAND | Android → STM32 | ROBOT_CONTROL_LINK_V1.md |
| 0x13 | PERIPHERAL_STATUS | STM32 → Android | ROBOT_CONTROL_LINK_V1.md |
| 0x14 | DRIVE_PRESET | Android → STM32 | ROBOT_CONTROL_LINK_V1.md |
| 0x15 | PLATFORM_TELEMETRY_REQUEST | Android → STM32 | PLATFORM_TELEMETRY_V1.md |
| 0x16 | PLATFORM_TELEMETRY | STM32 → Android | PLATFORM_TELEMETRY_V1.md |
| 0x17 | SERVICE_TIMING_REQUEST | Android → STM32 | ROBOT_SERVICE_TIMING_V1.md |
| 0x18 | SERVICE_TIMING_RESPONSE | STM32 → Android | ROBOT_SERVICE_TIMING_V1.md |
| 0x19 | BENCH_CONTROL_COMMAND | Android → STM32 | BENCH_CONTROL_V1.md |
| 0x1A | BENCH_CONTROL_RESPONSE | STM32 → Android | BENCH_CONTROL_V1.md |
| 0x1B | MOTION_DIAGNOSTIC_REQUEST | Android → STM32 | MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1.md |
| 0x1C | MOTION_DIAGNOSTIC_RESPONSE | STM32 → Android | MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1.md |
| 0x20 | VISION_EVENT | Android → STM32 | No complete contract; reserved/proposal, must not be transmitted |
| 0x30 | CONFIG_COMMAND | Android → STM32 | ROBOT_MOTION_CONFIG_V1.md |
| 0x31 | CONFIG_RESPONSE | STM32 → Android | ROBOT_MOTION_CONFIG_V1.md |
| 0x32 | MOTION_RESULT_V2 | STM32 → Android | ROBOT_MOTION_RESULT_V2.md |
| 0x33 | MOTION_RESULT_V2_DIAGNOSTIC | STM32 → Android | ROBOT_MOTION_RESULT_V2.md |

FAULT_FLAGS in 0x03 and 0x16 uses ROBOT_FAULT_FLAGS_V1.md.

Types not listed are unassigned in this registry. Do not allocate a value based only on a search of one source file: update this registry, the shared message table, owning contract, literal golden vectors, C/Java codecs, dispatch routing and tests as one reviewed change.

## Golden-vector files

- ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md
- ROBOT_CONTROL_LINK_V1_GOLDEN_VECTORS.md
- PLATFORM_TELEMETRY_V1_GOLDEN_VECTORS.md
- ROBOT_SERVICE_TIMING_V1_GOLDEN_VECTORS.md
- Configuration and result-V2 fixtures are maintained with their respective contracts/tests; add a dedicated vector file if the current fixture location is unclear.

## Compatibility rules

- Application MESSAGE_ID, command ID, CZAR SESSION_ID and CZAR SEQUENCE are separate namespaces.
- All multibyte application fields are little-endian unless a contract explicitly says otherwise.
- Reserved fields and bits must be zero in V1.
- Java and C codecs must serialize fields explicitly; never copy native C structs to the wire.
- Golden vectors are literal, independent references. Never generate them from the codec under test.
- A CZAR ACK confirms transport response receipt only. It does not confirm command acceptance, physical motion, physical stop or actuator state.

**Separate read-only debug transport:** [UART diagnostic trace V1](UART_DIAGNOSTIC_TRACE_V1.md) (RDL1; outside the CZAR application registry).

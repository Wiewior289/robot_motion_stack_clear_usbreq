# Protocol contract index

This directory contains normative wire contracts and literal golden vectors. Use this index
before adding or changing any application message. The application message registry in
`ROBOT_MOTION_PAYLOAD_V1.md` is the canonical shared registry; companion contracts define
the body layout and semantics for their message families.

## Layer ownership

1. `CZAR_V1.md` is the frozen transport envelope: framing, session, frame sequence, timestamps,
   CRC and transport ACK/retry. CZAR PAYLOAD is one opaque application message.
2. `ROBOT_MOTION_PAYLOAD_V1.md` defines the common 12-byte application header and the core
   IMU_BATCH (0x01) / MOTION_RESULT (0x02) messages, plus the shared message registry.
3. `ROBOT_CONTROL_LINK_V1.md` defines motion, heartbeat, status, preset and peripheral
   command/status messages.
4. `PLATFORM_TELEMETRY_V1.md` defines the polled platform telemetry request/response pair.
5. `ROBOT_MOTION_CONFIG_V1.md` defines configuration request/response messages.
6. `ROBOT_MOTION_RESULT_V2.md` defines the additive adaptive-detector result V2 and diagnostic
   response formats.
7. `ROBOT_FAULT_FLAGS_V1.md` defines the shared FAULT_FLAGS bitmask used by MOTION_STATUS and
   PLATFORM_TELEMETRY.
8. `ROBOT_SERVICE_TIMING_V1.md` defines read-only service timing diagnostics.
9. `BENCH_CONTROL_V1.md` defines the bench-only ARM/DISARM request and authoritative response; it does not modify frozen ROBOT CONTROL LINK V1 or CZAR V1.

Do not change CZAR V1 or the existing core message bodies to add a new application feature.
Use an additive message type with an explicit body contract and literal vectors, or introduce a
new schema version only when an existing message's bytes/semantics must change.

## Complete message registry

| Type | Name | Direction | Normative body contract | Implementation status |
|---:|---|---|---|---|
| 0x01 | IMU_BATCH | Android -> STM32 | ROBOT_MOTION_PAYLOAD_V1.md | C/Java codecs and diagnostic runtime path exist |
| 0x02 | MOTION_RESULT | STM32 -> Android | ROBOT_MOTION_PAYLOAD_V1.md | C/Java codecs and diagnostic runtime path exist |
| 0x03 | MOTION_STATUS | STM32 -> Android | ROBOT_CONTROL_LINK_V1.md | C/Java codecs and dispatcher response path exist |
| 0x10 | HEARTBEAT | Android -> STM32 | ROBOT_CONTROL_LINK_V1.md | C/Java codecs and Android producer / STM32 dispatcher path exist |
| 0x11 | MOTION_COMMAND | Android -> STM32 | ROBOT_CONTROL_LINK_V1.md | C/Java codecs and Android producer / STM32 dispatcher path exist; no active motor executor |
| 0x12 | PERIPHERAL_COMMAND | Android -> STM32 | ROBOT_CONTROL_LINK_V1.md | C/Java codecs and bench manager route exist; physical backend unavailable |
| 0x13 | PERIPHERAL_STATUS | STM32 -> Android | ROBOT_CONTROL_LINK_V1.md | C/Java codecs and bench response path exist |
| 0x14 | DRIVE_PRESET | Android -> STM32 | ROBOT_CONTROL_LINK_V1.md | C/Java codecs and dispatcher mapping exist; no active motor executor |
| 0x15 | PLATFORM_TELEMETRY_REQUEST | Android -> STM32 | PLATFORM_TELEMETRY_V1.md | Contract and literal vector exist; codecs/runtime pending |
| 0x16 | PLATFORM_TELEMETRY | STM32 -> Android | PLATFORM_TELEMETRY_V1.md | Contract and literal vector exist; codecs/snapshot/runtime pending |
| 0x17 | SERVICE_TIMING_REQUEST | Android -> STM32 | ROBOT_SERVICE_TIMING_V1.md | C codec, STM32 bench route and host tests implemented |
| 0x18 | SERVICE_TIMING_RESPONSE | STM32 -> Android | ROBOT_SERVICE_TIMING_V1.md | C encoder, STM32 bench response and host tests implemented |
| 0x19 | BENCH_CONTROL_COMMAND | Android -> STM32 | BENCH_CONTROL_V1.md | STM32 bench route and controller callback implemented; Java codec/UI pending |
| 0x1A | BENCH_CONTROL_RESPONSE | STM32 -> Android | BENCH_CONTROL_V1.md | STM32 response implemented; Java codec/UI pending |
| 0x20 | VISION_EVENT | Android -> STM32 | No complete contract | Proposal/reserved; must not be transmitted |
| 0x30 | CONFIG_COMMAND | Android -> STM32 | ROBOT_MOTION_CONFIG_V1.md | C/Java implementation exists; see its tests/vectors |
| 0x31 | CONFIG_RESPONSE | STM32 -> Android | ROBOT_MOTION_CONFIG_V1.md | C/Java implementation exists; see its tests/vectors |
| 0x32 | MOTION_RESULT_V2 | STM32 -> Android | ROBOT_MOTION_RESULT_V2.md | C encoder and Java decoder exist; diagnostic runtime path exists |
| 0x33 | MOTION_RESULT_V2_DIAGNOSTIC | STM32 -> Android | ROBOT_MOTION_RESULT_V2.md | C diagnostic encoder/runtime exists; verify Java diagnostic consumer coverage separately |

`FAULT_FLAGS` in 0x03 and 0x16 uses `ROBOT_FAULT_FLAGS_V1.md`.

Types not listed are unassigned in this registry. Do not allocate a value based only on a
search of one source file: update this registry, the shared message table, the owning contract,
literal golden vectors, C/Java codecs, dispatch routing and tests as one reviewed change.

## Golden-vector files

- `ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md`
- `ROBOT_CONTROL_LINK_V1_GOLDEN_VECTORS.md`
- `PLATFORM_TELEMETRY_V1_GOLDEN_VECTORS.md`
- `ROBOT_SERVICE_TIMING_V1_GOLDEN_VECTORS.md`
- Configuration and result-V2 fixtures are maintained with their respective contracts/tests;
  add a dedicated vector file if the current fixture location is unclear.

## Compatibility rules

- Application MESSAGE_ID, command ID, CZAR SESSION_ID and CZAR SEQUENCE are separate namespaces.
- All multibyte application fields are little-endian unless a contract explicitly says otherwise.
- Reserved fields and bits must be zero in V1.
- Java and C codecs must serialize fields explicitly; never copy native C structs to the wire.
- Golden vectors are literal, independent references. Never generate them from the codec under test.
- A CZAR ACK confirms transport response receipt only. It does not confirm command acceptance,
  physical motion, physical stop or actuator state.

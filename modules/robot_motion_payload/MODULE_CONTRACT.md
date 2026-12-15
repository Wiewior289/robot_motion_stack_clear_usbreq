# Module contract: robot_motion_payload

Status: V1 core payload codecs plus ROBOT CONTROL LINK V1 control-message codecs. PLATFORM TELEMETRY V1 wire contract and literal vectors are defined; telemetry codecs and runtime integration are pending.

## Responsibility

This is the Android-side application-payload codec for ROBOT MOTION payload V1.

It owns:
- common 12-byte application header encoding/decoding;
- IMU_BATCH V1 record and body encoding/decoding;
- MOTION_RESULT V1 body encoding/decoding;
- MOTION_COMMAND, MOTION_STATUS, HEARTBEAT, DRIVE_PRESET, PERIPHERAL_COMMAND and PERIPHERAL_STATUS V1 encoding/decoding;
- future PLATFORM_TELEMETRY_REQUEST / PLATFORM_TELEMETRY codecs, once implemented and tested;
- bounded P0/P1/P2 priority arbitration core for control and telemetry work (without USB ownership);
- application field validation and byte-exact compatibility with shared golden vectors.

It does not:
- read Android sensors;
- depend on SensorManager or Android SensorEvent classes;
- own USB Host, CDC, bulk endpoints or permissions;
- depend on CZAR V1 frame classes;
- own USB Host, CDC endpoints, permissions or transport execution;
- send or receive bytes;
- perform event classification or robot control.

## Input and output

The codec accepts and returns byte arrays containing one complete application message.
Callers provide immutable model objects and transport those bytes using their own adapter.

Sensor values remain raw IEEE-754 binary32 values. The codec does not subtract sensor bias,
filter values, fuse sensors or change units.

## Contract source

Normative specifications:
- protocol/ROBOT_MOTION_PAYLOAD_V1.md
- protocol/ROBOT_CONTROL_LINK_V1.md
- protocol/PLATFORM_TELEMETRY_V1.md

Normative literal fixtures:
- protocol/ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md
- protocol/ROBOT_CONTROL_LINK_V1_GOLDEN_VECTORS.md
- protocol/PLATFORM_TELEMETRY_V1_GOLDEN_VECTORS.md

The golden vectors are independent of this implementation. Do not generate or update the
reference bytes from the codec under test.

## Error behavior

Malformed data, unsupported schema/message types, invalid lengths, nonzero reserved fields,
inconsistent timestamps and invalid records throw IllegalArgumentException.

Unknown SENSOR_ID values are retained as structurally valid records. The application
consumer may skip them while preserving record boundaries and accounting for them.

## Build and tests

From repository root:

    gradle -p android :robot_motion_payload:testDebugUnitTest --no-daemon

The module source uses only Java standard-library classes. Android library packaging is
used for integration into the repository's existing Gradle workspace; the codec itself has
no Android API dependency.

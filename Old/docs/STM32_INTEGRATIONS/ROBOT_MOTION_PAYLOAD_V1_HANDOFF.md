# STM32 implementation handoff: ROBOT MOTION payload V1

Historical implementation brief: the codec and diagnostic bench integration described
here have been delivered. Do not use the step-by-step instructions below as a statement of
remaining work. Current source/runtime status is recorded in
`docs/PROJECT_STATE_AND_HANDOFF.md`. The normative byte contract remains
`protocol/ROBOT_MOTION_PAYLOAD_V1.md`; the literal payload fixtures remain
`protocol/ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md`.

## 1. Keep the boundaries intact

There are three separate responsibilities:

1. CZAR V1 transport codec: framing, stream parsing, CRC, session/sequence and transport
   response serialization.
2. ROBOT MOTION payload V1 codec: application header, IMU_BATCH records and MOTION_RESULT.
3. STM32 bench application: buffer samples, run the synthetic detector, schedule LED pattern,
   collect timing/counters and hand the response to the transport adapter.

Do not merge these into one parser or one large main.c state machine.

The application codec must compile as plain C and depend only on standard integer/size
headers. It must not include STM32 HAL, USB CDC, Cube-generated headers or CZAR headers.
Its API should accept (pointer, length) and return decoded values/status; it must not know
where the bytes came from.

Suggested files:
- Core/Inc/robot_motion_payload_v1.h
- Core/Src/robot_motion_payload_v1.c
- host-side tests independent of the CubeIDE build.

Do not copy packed C structs to the wire. Decode each integer and float from explicit
little-endian bytes. Use memcpy or a well-defined conversion after assembling the 32-bit
float bit pattern; verify the target uses IEEE-754 binary32.

## 2. CZAR changes required at the transport boundary

The repository CZAR parser has already been separated from the diagnostic pattern:
CzarParser_Feed validates frame structure, outer type, length, VERSION and CRC, then
delivers PAYLOAD as opaque bytes. Czar_BuildResponse already accepts a caller-selected
response payload whose content and length may differ from the request.

Preserve that separation:
- do not reintroduce application payload-pattern validation into CzarParser_Feed;
- keep the diagnostic payload generator/validator local to the USB benchmark application
  or test harness;
- allow the application dispatcher to supply MOTION_RESULT as the response payload;
- preserve the response SESSION_ID and SEQUENCE correlation with the request;
- do not change CZAR V1 offsets, status byte, CRC coverage or wire golden vectors.

The standalone USB Probe benchmark remains an echo diagnostic. Its echo check belongs to
that benchmark's application policy, not to the CZAR transport codec.

## 3. Application decoder rules

Implement the exact application header and IMU_BATCH body offsets in the normative contract.

Decoder responsibilities:
- validate schema version, message type, flags, reserved fields and exact total length;
- validate IMU_BATCH header and RECORD_COUNT;
- validate each RECORD_LEN before reading any field/value;
- ensure each record is wholly contained in the declared body;
- validate F32_LE record length against VALUE_COUNT;
- preserve known raw values exactly; do not subtract bias;
- skip unknown SENSOR_ID records only after validating their outer record boundary;
- preserve non-finite values but exclude them from detector input;
- verify records are sorted by event timestamp and that first/last batch timestamps match;
- never read beyond the supplied payload length.

The decoder should return a small status enum such as OK, BAD_HEADER, BAD_LENGTH,
UNSUPPORTED_VERSION, UNSUPPORTED_TYPE and BAD_RECORD. Keep the mapping from this enum
to CZAR STATUS values in the adapter, not in the application codec.

## 4. Initial bench analyzer

The first detector is intentionally synthetic. It is not a mower safety classifier.

- Input is a decoded IMU_BATCH, not a USB byte stream.
- Use only the decoded records needed by the test detector.
- IMPACT produces EVENT_TYPE=1. If the LED state machine accepts the request, report
  LED_ACTION=SINGLE_PULSE and set LED_ACTION_SCHEDULED.
- Sustained positive/negative configured Z trigger produces EVENT_TYPE=2. If the LED
  state machine accepts the request, report LED_ACTION=DOUBLE_PULSE and set
  LED_ACTION_SCHEDULED. Threshold and persistence are bench parameters, not wire fields.
- No threshold crossing produces EVENT_TYPE=NONE and LED_ACTION=NONE.
- Keep the trigger SENSOR_ID, SAMPLE_SEQUENCE and original event timestamp. For EVENT_NONE,
  TRIGGER_SENSOR_ID, TRIGGER_SAMPLE_SEQUENCE and TRIGGER_EVENT_TIMESTAMP_NS are all zero.
- Increment EVENT_ID for non-NONE events; start at 1 and skip zero on wrap
  (0xFFFFFFFF -> 1). EVENT_ID=0 is reserved for NONE.
- Set RECORDS_RECEIVED, RECORDS_USED and RECORDS_REJECTED consistently.
- Set DECISION_VALID only after the detector completed successfully.

This detector must not control traction, blade, PWM, or any production safety output.

## 5. Timing requirements

Use the existing TIM2 1 MHz free-running counter for local duration measurements.

Capture:
- frame RX time in the CZAR adapter after a complete valid request is dispatched;
- detector start immediately before the detector call;
- detector end immediately after it returns;
- frame TX time immediately before response serialization/submission.

ANALYSIS_DURATION_US is unsigned modulo-2^32 (detector_end - detector_start).
The existing CZAR STM32_RX_US and STM32_TX_US fields remain local timer readings.
Do not subtract Android EVENT_TIMESTAMP_NS from STM32 timer values.

Keep decode time, detector time and total request service time separate in diagnostic logs.
Do not make ANALYSIS_DURATION_US include LED blinking, USB transmission or parser work.

## 6. LED behavior

LED pulse patterns must be non-blocking. Use a timer-driven or main-loop state machine.
Do not use HAL_Delay, busy waits or sleeps in the RX/parser/detector/TX path. A one-pulse
or two-pulse LED sequence must not stall receipt of the next USB bytes or bias the timing
measurements.

LED_ACTION_SCHEDULED is set only when the LED pattern state machine accepted the request.
The response reports scheduling, not physical completion of the full blink sequence.

## 7. Preserve the existing transport behavior for the first bench

The initial Android USB adapter keeps one outstanding CZAR request. It sends the next
IMU_BATCH only after the matching response has been decoded and correlated. Android sensor
callbacks continue independently and place samples/batches in bounded queues.

On STM32:
- keep the existing CDC RX byte ring and overflow/discontinuity handling;
- copy the application payload before the CZAR parser callback returns;
- keep a TX frame buffer immutable until the CDC IN transfer completes;
- do not reject valid application messages because their payload is not the diagnostic
  byte pattern;
- report RX overflow, queue overrun, parser errors and dropped records in counters.

Do not create a second response while the single response slot is pending or in flight.
Do not invent a multi-request scheduler in this first integration.

## 8. Required tests before hardware flashing

Host-side C tests must cover:
- both payload-only golden vectors;
- field endianness and binary32 values;
- unknown SENSOR_ID skip;
- non-finite record handling;
- every malformed length/reserved/count case listed in the golden-vector document;
- response MESSAGE_ID and IN_REPLY_TO_MESSAGE_ID correlation.

CZAR tests must separately cover:
- unchanged CZAR V1 shared request/response vectors;
- fragmented and concatenated stream chunks;
- CRC errors and resynchronization;
- MAGIC bytes inside arbitrary application payload;
- arbitrary non-pattern payload accepted as transport data;
- a STATUS_OK response with a different payload and different length from its request.

The same application payload vectors must pass on Android and STM32.

## 9. Required implementation sequence and commit boundaries

Implement in two independently reviewable steps.

### Step A: application codec only

Create:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_motion_payload_v1.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_payload_v1.c`
- `docs/STM32_INTEGRATIONS/test_robot_motion_payload_v1.c` (host-side C tests)

At this step:
- do not modify `main.c`, USB CDC callbacks, Cube-generated files or CZAR source;
- build the C codec with the host compiler, outside CubeIDE;
- pass both literal application golden vectors and all malformed-input tests;
- report the exact host compile/test command and output.

Do not proceed to firmware integration while the independent codec tests fail.

### Step B: bench integration

Only after Step A is green:
- add the application dispatcher to the STM32 main loop / request handler;
- copy parser-owned payload bytes before the CZAR callback returns;
- decode IMU_BATCH, run the synthetic detector and serialize MOTION_RESULT;
- supply the new response payload to Czar_BuildResponse;
- schedule the LED pattern through the non-blocking LED state machine;
- keep the existing one-response-in-flight rule and CDC RX overflow handling;
- add integration tests without changing the frozen payload or CZAR vectors.

Keep the application codec API transport-agnostic. The dispatcher is the only layer allowed
to know both the CZAR request object and the Robot Motion payload codec.

## 10. Explicit non-goals

Do not:
- modify CZAR V1 wire offsets, CRC, session or sequence rules;
- insert sensor-specific assumptions into the generic CZAR parser;
- add motor PWM, traction, blade or safety control;
- implement production collision/lift classification;
- add blocking LED delays;
- add YOLO or vision payloads in this change;
- change Android sensor acquisition units or subtract sensor bias in the serializer;
- alter the Android app architecture without coordinating against the application contract.

Implement only the application codec, bench processing and response path required by V1.

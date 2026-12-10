package io.github.wiewior289.robotmotion.protocol;

/** Decoder for the additive adaptive-detector result message type 0x32. */
public final class RobotMotionResultV2 {
    public static final int MESSAGE_TYPE = 0x32;
    public static final int BODY_SIZE = 44;
    public static final int EVENT_NONE = 0;
    public static final int EVENT_IMPACT = 1;
    public static final int EVENT_AXIS_DEVIATION = 2;
    public static final int EVENT_TILT = 3;
    public static final int AXIS_NONE = 0;
    public static final int AXIS_X = 1;
    public static final int AXIS_Y = 2;
    public static final int AXIS_Z = 3;
    public static final int AXIS_X_NEGATIVE = 4;
    public static final int AXIS_Y_NEGATIVE = 5;
    public static final int AXIS_Z_NEGATIVE = 6;
    public static final int LED_NONE = 0;
    public static final int LED_SINGLE = 1;
    public static final int LED_DOUBLE = 2;
    public static final int LED_TRIPLE = 3;
    public static final int FLAG_DECISION_VALID = 1;
    public static final int FLAG_LED_SCHEDULED = 2;
    public static final int DETECTOR_ADAPTIVE_V2 = 2;

    public final int messageId;
    public final int inReplyToMessageId;
    public final int eventId;
    public final int detectorId;
    public final int eventType;
    public final int triggerSensorId;
    public final int resultFlags;
    public final int triggerSampleSequence;
    public final long triggerEventTimestampNs;
    public final int analysisDurationUs;
    public final int recordsReceived;
    public final int recordsUsed;
    public final int recordsRejected;
    public final int ledAction;
    public final int axisId;
    public final int configId;

    private RobotMotionResultV2(int messageId, int inReplyToMessageId, int eventId,
            int detectorId, int eventType, int triggerSensorId, int resultFlags,
            int triggerSampleSequence, long triggerEventTimestampNs,
            int analysisDurationUs, int recordsReceived, int recordsUsed,
            int recordsRejected, int ledAction, int axisId, int configId) {
        this.messageId = messageId;
        this.inReplyToMessageId = inReplyToMessageId;
        this.eventId = eventId;
        this.detectorId = detectorId;
        this.eventType = eventType;
        this.triggerSensorId = triggerSensorId;
        this.resultFlags = resultFlags;
        this.triggerSampleSequence = triggerSampleSequence;
        this.triggerEventTimestampNs = triggerEventTimestampNs;
        this.analysisDurationUs = analysisDurationUs;
        this.recordsReceived = recordsReceived;
        this.recordsUsed = recordsUsed;
        this.recordsRejected = recordsRejected;
        this.ledAction = ledAction;
        this.axisId = axisId;
        this.configId = configId;
    }

    public static RobotMotionResultV2 decode(byte[] payload) {
        if (payload == null || payload.length != RobotMotionPayloadV1.MESSAGE_HEADER_SIZE + BODY_SIZE) {
            throw new IllegalArgumentException("MOTION_RESULT_V2 length mismatch");
        }
        if ((payload[0] & 0xFF) != RobotMotionPayloadV1.SCHEMA_VERSION
                || (payload[1] & 0xFF) != MESSAGE_TYPE
                || u16(payload, 2) != 0 || u16(payload, 4) != BODY_SIZE
                || u16(payload, 6) != 0) {
            throw new IllegalArgumentException("Invalid MOTION_RESULT_V2 header");
        }
        int messageId = i32(payload, 8);
        int p = RobotMotionPayloadV1.MESSAGE_HEADER_SIZE;
        int inReply = i32(payload, p); p += 4;
        int eventId = i32(payload, p); p += 4;
        int detectorId = u16(payload, p); p += 2;
        int eventType = u16(payload, p); p += 2;
        int sensorId = u16(payload, p); p += 2;
        int flags = u16(payload, p); p += 2;
        int sampleSeq = i32(payload, p); p += 4;
        long timestamp = i64(payload, p); p += 8;
        int analysisUs = i32(payload, p); p += 4;
        int received = u16(payload, p); p += 2;
        int used = u16(payload, p); p += 2;
        int rejected = u16(payload, p); p += 2;
        int led = payload[p++] & 0xFF;
        int axis = payload[p++] & 0xFF;
        int configId = i32(payload, p);

        if (detectorId != DETECTOR_ADAPTIVE_V2 || eventType > EVENT_TILT
                || (flags & ~0x0003) != 0 || (flags & FLAG_DECISION_VALID) == 0
                || received != used + rejected || led > LED_TRIPLE || configId == 0) {
            throw new IllegalArgumentException("Invalid MOTION_RESULT_V2 field");
        }
        if (eventType == EVENT_NONE) {
            if (eventId != 0 || sensorId != 0 || sampleSeq != 0 || timestamp != 0L
                    || axis != AXIS_NONE || led != LED_NONE
                    || (flags & FLAG_LED_SCHEDULED) != 0) {
                throw new IllegalArgumentException("Invalid NONE event");
            }
        } else {
            if (eventId == 0 || sensorId == 0 || timestamp == 0L) {
                throw new IllegalArgumentException("Missing event trigger metadata");
            }
            if (eventType == EVENT_IMPACT && axis > AXIS_Z_NEGATIVE) {
                throw new IllegalArgumentException("Invalid IMPACT AXIS_ID");
            }
            if (eventType == EVENT_AXIS_DEVIATION
                    && (axis < AXIS_X || axis > AXIS_Z_NEGATIVE)) {
                throw new IllegalArgumentException("Axis event requires signed AXIS_ID");
            }
            if (eventType == EVENT_TILT && (axis < AXIS_X || axis > AXIS_Z)) {
                throw new IllegalArgumentException("TILT requires quaternion axis 1..3");
            }
        }
        if ((flags & FLAG_LED_SCHEDULED) != 0) {
            int family = axis > AXIS_Z ? axis - 3 : axis;
            int expected = eventType == EVENT_IMPACT || family == AXIS_X ? LED_SINGLE
                    : family == AXIS_Y ? LED_DOUBLE : family == AXIS_Z ? LED_TRIPLE : LED_NONE;
            if (led != expected || expected == LED_NONE) {
                throw new IllegalArgumentException("LED_ACTION does not match event");
            }
        } else if (led != LED_NONE) {
            throw new IllegalArgumentException("LED_ACTION set without scheduled flag");
        }

        return new RobotMotionResultV2(messageId, inReply, eventId, detectorId,
                eventType, sensorId, flags, sampleSeq, timestamp, analysisUs,
                received, used, rejected, led, axis, configId);
    }

    public String describe() {
        String event = eventType == EVENT_IMPACT ? "IMPACT"
                : eventType == EVENT_AXIS_DEVIATION ? "AXIS_DEVIATION"
                : eventType == EVENT_TILT ? "TILT" : "NONE";
        String axis = axisId == AXIS_X ? "X+" : axisId == AXIS_Y ? "Y+"
                : axisId == AXIS_Z ? "Z+" : axisId == AXIS_X_NEGATIVE ? "X-"
                : axisId == AXIS_Y_NEGATIVE ? "Y-" : axisId == AXIS_Z_NEGATIVE ? "Z-" : "-";
        String led = ledAction == LED_SINGLE ? "1 pulse"
                : ledAction == LED_DOUBLE ? "2 pulses"
                : ledAction == LED_TRIPLE ? "3 pulses" : "none";
        return "STM32 V2 " + event + " axis=" + axis + " LED=" + led
                + " | records used/rejected=" + recordsUsed + "/" + recordsRejected
                + " | analysis=" + analysisDurationUs + " us"
                + " | trigger sample=" + Integer.toUnsignedString(triggerSampleSequence)
                + " | config_id=" + Integer.toUnsignedString(configId);
    }

    private static int u16(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8);
    }
    private static int i32(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8)
                | ((b[p + 2] & 0xFF) << 16) | ((b[p + 3] & 0xFF) << 24);
    }
    private static long i64(byte[] b, int p) {
        return Integer.toUnsignedLong(i32(b, p))
                | (Integer.toUnsignedLong(i32(b, p + 4)) << 32);
    }
}

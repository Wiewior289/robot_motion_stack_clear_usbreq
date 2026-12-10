package io.github.wiewior289.robotmotion.protocol;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * Pure-Java codec for protocol/ROBOT_MOTION_PAYLOAD_V1.md.
 *
 * This class has no Android, USB, CZAR, or STM32 HAL dependency. It encodes and decodes
 * one complete application message at a time.
 */
public final class RobotMotionPayloadV1 {
    public static final int SCHEMA_VERSION = 1;
    public static final int MESSAGE_HEADER_SIZE = 12;
    public static final int MAX_MESSAGE_SIZE = 2048;

    public static final int MESSAGE_IMU_BATCH = 0x01;
    public static final int MESSAGE_MOTION_RESULT = 0x02;

    public static final int SENSOR_ACCELEROMETER_UNCALIBRATED = 0x0001;
    public static final int SENSOR_GYROSCOPE_UNCALIBRATED = 0x0002;
    public static final int SENSOR_GAME_ROTATION_VECTOR = 0x0003;
    public static final int SENSOR_ACCELEROMETER = 0x0004;
    public static final int SENSOR_GYROSCOPE = 0x0005;
    public static final int SENSOR_MAGNETIC_FIELD_UNCALIBRATED = 0x0006;
    public static final int SENSOR_MAGNETIC_FIELD = 0x0007;
    public static final int SENSOR_ROTATION_VECTOR = 0x0008;
    public static final int SENSOR_GRAVITY = 0x0009;
    public static final int SENSOR_LINEAR_ACCELERATION = 0x000A;
    public static final int SENSOR_PRESSURE = 0x000B;

    public static final int VALUE_FORMAT_F32_LE = 0x01;

    public static final int SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT = 1 << 0;
    public static final int SAMPLE_FLAG_NONFINITE_VALUE_PRESENT = 1 << 1;

    public static final int EVENT_NONE = 0x0000;
    public static final int EVENT_IMPACT = 0x0001;
    public static final int EVENT_LIFT_Z = 0x0002;

    public static final int DETECTOR_BENCH_THRESHOLD_V1 = 0x0001;

    public static final int RESULT_FLAG_DECISION_VALID = 1 << 0;
    public static final int RESULT_FLAG_LED_ACTION_SCHEDULED = 1 << 1;

    public static final int LED_NONE = 0x00;
    public static final int LED_SINGLE_PULSE = 0x01;
    public static final int LED_DOUBLE_PULSE = 0x02;

    public static final int NO_TRIGGER_SAMPLE_SEQUENCE = 0;

    private static final int IMU_BATCH_BODY_HEADER_SIZE = 32;
    private static final int RECORD_HEADER_SIZE = 20;
    private static final int MOTION_RESULT_BODY_SIZE = 40;

    private RobotMotionPayloadV1() { }

    public static final class ImuRecord {
        public final int sensorId;
        public final int sampleSequence;
        public final long eventTimestampNs;
        public final int accuracy;
        public final int valueFormat;
        public final int sampleFlags;
        private final float[] values;

        public ImuRecord(int sensorId, int sampleSequence, long eventTimestampNs,
                         int accuracy, int valueFormat, int sampleFlags, float[] values) {
            if (values == null) throw new IllegalArgumentException("values == null");
            this.sensorId = sensorId;
            this.sampleSequence = sampleSequence;
            this.eventTimestampNs = eventTimestampNs;
            // SensorEvent may report -1 (not available); wire representation is 0xFF.
            this.accuracy = accuracy == -1 ? 0xFF : accuracy;
            this.valueFormat = valueFormat;
            this.sampleFlags = sampleFlags;
            this.values = values.clone();
        }

        public float[] getValues() {
            return values.clone();
        }

        public int getValueCount() {
            return values.length;
        }

        public boolean hasNonFiniteValue() {
            for (float value : values) {
                if (Float.isNaN(value) || Float.isInfinite(value)) return true;
            }
            return false;
        }
    }

    public static final class ImuBatch {
        public final int messageId;
        public final int streamId;
        public final long firstEventTimestampNs;
        public final long lastEventTimestampNs;
        public final int ringOverwriteTotal;
        public final int txQueueDropTotal;
        private final List<ImuRecord> records;

        public ImuBatch(int messageId, int streamId,
                        long firstEventTimestampNs, long lastEventTimestampNs,
                        int ringOverwriteTotal, int txQueueDropTotal,
                        List<ImuRecord> records) {
            if (records == null) throw new IllegalArgumentException("records == null");
            this.messageId = messageId;
            this.streamId = streamId;
            this.firstEventTimestampNs = firstEventTimestampNs;
            this.lastEventTimestampNs = lastEventTimestampNs;
            this.ringOverwriteTotal = ringOverwriteTotal;
            this.txQueueDropTotal = txQueueDropTotal;
            this.records = Collections.unmodifiableList(new ArrayList<>(records));
        }

        public List<ImuRecord> getRecords() {
            return records;
        }

        public int getRecordCount() {
            return records.size();
        }
    }

    public static final class MotionResult {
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

        public MotionResult(int messageId, int inReplyToMessageId, int eventId,
                            int detectorId, int eventType, int triggerSensorId,
                            int resultFlags, int triggerSampleSequence,
                            long triggerEventTimestampNs, int analysisDurationUs,
                            int recordsReceived, int recordsUsed, int recordsRejected,
                            int ledAction) {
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
        }
    }

    private static final class Header {
        final int messageType;
        final int messageId;
        final int bodyLength;

        Header(int messageType, int messageId, int bodyLength) {
            this.messageType = messageType;
            this.messageId = messageId;
            this.bodyLength = bodyLength;
        }
    }

    public static byte[] encodeImuBatch(ImuBatch batch) {
        if (batch == null) throw new IllegalArgumentException("batch == null");
        List<ImuRecord> records = batch.getRecords();
        if (records.isEmpty() || records.size() > 32) {
            throw new IllegalArgumentException("RECORD_COUNT must be in range 1..32");
        }

        int recordsLength = 0;
        long previousTimestamp = 0L;
        boolean hasPreviousTimestamp = false;
        for (ImuRecord record : records) {
            validateRecord(record);
            if (hasPreviousTimestamp
                    && Long.compareUnsigned(record.eventTimestampNs, previousTimestamp) < 0) {
                throw new IllegalArgumentException("IMU records are not timestamp-sorted");
            }
            previousTimestamp = record.eventTimestampNs;
            hasPreviousTimestamp = true;
            recordsLength = checkedAdd(recordsLength,
                    RECORD_HEADER_SIZE + record.getValueCount() * 4);
        }

        if (batch.firstEventTimestampNs != records.get(0).eventTimestampNs
                || batch.lastEventTimestampNs != records.get(records.size() - 1).eventTimestampNs) {
            throw new IllegalArgumentException("Batch timestamp bounds do not match records");
        }

        int bodyLength = checkedAdd(IMU_BATCH_BODY_HEADER_SIZE, recordsLength);
        int totalLength = checkedAdd(MESSAGE_HEADER_SIZE, bodyLength);
        ensureMessageLength(totalLength);

        byte[] out = new byte[totalLength];
        writeCommonHeader(out, MESSAGE_IMU_BATCH, bodyLength, batch.messageId);

        int p = MESSAGE_HEADER_SIZE;
        putU32(out, p, batch.streamId); p += 4;
        putU64(out, p, batch.firstEventTimestampNs); p += 8;
        putU64(out, p, batch.lastEventTimestampNs); p += 8;
        putU16(out, p, records.size()); p += 2;
        putU16(out, p, 0); p += 2;
        putU32(out, p, batch.ringOverwriteTotal); p += 4;
        putU32(out, p, batch.txQueueDropTotal); p += 4;

        for (ImuRecord record : records) {
            int recordLength = RECORD_HEADER_SIZE + record.getValueCount() * 4;
            putU16(out, p, recordLength); p += 2;
            putU16(out, p, record.sensorId); p += 2;
            putU32(out, p, record.sampleSequence); p += 4;
            putU64(out, p, record.eventTimestampNs); p += 8;
            putU8(out, p, record.accuracy); p += 1;
            putU8(out, p, record.valueFormat); p += 1;
            putU8(out, p, record.getValueCount()); p += 1;
            putU8(out, p, record.sampleFlags); p += 1;
            for (float value : record.getValues()) {
                putU32(out, p, Float.floatToRawIntBits(value));
                p += 4;
            }
        }
        return out;
    }

    public static ImuBatch decodeImuBatch(byte[] message) {
        Header header = readHeader(message);
        requireType(header, MESSAGE_IMU_BATCH);
        if (header.bodyLength < IMU_BATCH_BODY_HEADER_SIZE) {
            throw new IllegalArgumentException("IMU_BATCH body shorter than 32 bytes");
        }

        int p = MESSAGE_HEADER_SIZE;
        int streamId = readU32(message, p); p += 4;
        long firstTimestamp = readU64(message, p); p += 8;
        long lastTimestamp = readU64(message, p); p += 8;
        int recordCount = readU16(message, p); p += 2;
        int reserved = readU16(message, p); p += 2;
        int ringOverwriteTotal = readU32(message, p); p += 4;
        int txQueueDropTotal = readU32(message, p); p += 4;

        if (reserved != 0) throw new IllegalArgumentException("IMU_BATCH RESERVED != 0");
        if (recordCount < 1 || recordCount > 32) {
            throw new IllegalArgumentException("RECORD_COUNT must be in range 1..32");
        }

        List<ImuRecord> records = new ArrayList<>(recordCount);
        long previousTimestamp = 0L;
        boolean hasPreviousTimestamp = false;
        for (int i = 0; i < recordCount; i++) {
            int remaining = message.length - p;
            if (remaining < RECORD_HEADER_SIZE) {
                throw new IllegalArgumentException("Truncated sensor record header");
            }

            int recordLength = readU16(message, p);
            if (recordLength < RECORD_HEADER_SIZE || recordLength > remaining) {
                throw new IllegalArgumentException("Invalid RECORD_LEN");
            }

            int recordEnd = p + recordLength;
            int sensorId = readU16(message, p + 2);
            int sampleSequence = readU32(message, p + 4);
            long eventTimestamp = readU64(message, p + 8);
            int accuracy = readU8(message, p + 16);
            int valueFormat = readU8(message, p + 17);
            int valueCount = readU8(message, p + 18);
            int sampleFlags = readU8(message, p + 19);

            if (valueFormat != VALUE_FORMAT_F32_LE) {
                throw new IllegalArgumentException("Unsupported VALUE_FORMAT");
            }
            if (valueCount < 1 || valueCount > 16) {
                throw new IllegalArgumentException("VALUE_COUNT must be in range 1..16");
            }
            if (recordLength != RECORD_HEADER_SIZE + valueCount * 4) {
                throw new IllegalArgumentException("RECORD_LEN does not match VALUE_COUNT");
            }
            if (!(accuracy <= 3 || accuracy == 0xFF)) {
                throw new IllegalArgumentException("Invalid ACCURACY");
            }
            if ((sampleFlags & ~0x03) != 0) {
                throw new IllegalArgumentException("Reserved SAMPLE_FLAGS bits are nonzero");
            }
            if (hasPreviousTimestamp
                    && Long.compareUnsigned(eventTimestamp, previousTimestamp) < 0) {
                throw new IllegalArgumentException("IMU records are not timestamp-sorted");
            }

            float[] values = new float[valueCount];
            boolean nonFinite = false;
            for (int v = 0; v < valueCount; v++) {
                values[v] = Float.intBitsToFloat(readU32(message, p + RECORD_HEADER_SIZE + v * 4));
                if (Float.isNaN(values[v]) || Float.isInfinite(values[v])) nonFinite = true;
            }
            validateSensorShapeAndFlags(sensorId, valueCount, sampleFlags, nonFinite);

            records.add(new ImuRecord(sensorId, sampleSequence, eventTimestamp,
                    accuracy, valueFormat, sampleFlags, values));
            previousTimestamp = eventTimestamp;
            hasPreviousTimestamp = true;
            p = recordEnd;
        }

        if (p != message.length) {
            throw new IllegalArgumentException("Trailing bytes after IMU records");
        }
        if (firstTimestamp != records.get(0).eventTimestampNs
                || lastTimestamp != records.get(records.size() - 1).eventTimestampNs) {
            throw new IllegalArgumentException("Batch timestamp bounds do not match records");
        }

        return new ImuBatch(header.messageId, streamId, firstTimestamp, lastTimestamp,
                ringOverwriteTotal, txQueueDropTotal, records);
    }

    public static byte[] encodeMotionResult(MotionResult result) {
        if (result == null) throw new IllegalArgumentException("result == null");
        validateMotionResult(result);

        byte[] out = new byte[MESSAGE_HEADER_SIZE + MOTION_RESULT_BODY_SIZE];
        writeCommonHeader(out, MESSAGE_MOTION_RESULT, MOTION_RESULT_BODY_SIZE,
                result.messageId);

        int p = MESSAGE_HEADER_SIZE;
        putU32(out, p, result.inReplyToMessageId); p += 4;
        putU32(out, p, result.eventId); p += 4;
        putU16(out, p, result.detectorId); p += 2;
        putU16(out, p, result.eventType); p += 2;
        putU16(out, p, result.triggerSensorId); p += 2;
        putU16(out, p, result.resultFlags); p += 2;
        putU32(out, p, result.triggerSampleSequence); p += 4;
        putU64(out, p, result.triggerEventTimestampNs); p += 8;
        putU32(out, p, result.analysisDurationUs); p += 4;
        putU16(out, p, result.recordsReceived); p += 2;
        putU16(out, p, result.recordsUsed); p += 2;
        putU16(out, p, result.recordsRejected); p += 2;
        putU8(out, p, result.ledAction); p += 1;
        putU8(out, p, 0);
        return out;
    }

    public static MotionResult decodeMotionResult(byte[] message) {
        Header header = readHeader(message);
        requireType(header, MESSAGE_MOTION_RESULT);
        if (header.bodyLength != MOTION_RESULT_BODY_SIZE) {
            throw new IllegalArgumentException("MOTION_RESULT body must be exactly 40 bytes");
        }

        int p = MESSAGE_HEADER_SIZE;
        int inReplyTo = readU32(message, p); p += 4;
        int eventId = readU32(message, p); p += 4;
        int detectorId = readU16(message, p); p += 2;
        int eventType = readU16(message, p); p += 2;
        int triggerSensorId = readU16(message, p); p += 2;
        int resultFlags = readU16(message, p); p += 2;
        int triggerSampleSequence = readU32(message, p); p += 4;
        long triggerTimestamp = readU64(message, p); p += 8;
        int analysisDurationUs = readU32(message, p); p += 4;
        int recordsReceived = readU16(message, p); p += 2;
        int recordsUsed = readU16(message, p); p += 2;
        int recordsRejected = readU16(message, p); p += 2;
        int ledAction = readU8(message, p); p += 1;
        int reserved = readU8(message, p);

        if (reserved != 0) throw new IllegalArgumentException("MOTION_RESULT RESERVED != 0");

        MotionResult result = new MotionResult(header.messageId, inReplyTo, eventId,
                detectorId, eventType, triggerSensorId, resultFlags,
                triggerSampleSequence, triggerTimestamp, analysisDurationUs,
                recordsReceived, recordsUsed, recordsRejected, ledAction);
        validateMotionResult(result);
        return result;
    }

    private static void validateMotionResult(MotionResult r) {
        if (r.detectorId < 0 || r.detectorId > 0xFFFF
                || r.triggerSensorId < 0 || r.triggerSensorId > 0xFFFF
                || r.recordsReceived < 0 || r.recordsReceived > 0xFFFF
                || r.recordsUsed < 0 || r.recordsUsed > 0xFFFF
                || r.recordsRejected < 0 || r.recordsRejected > 0xFFFF) {
            throw new IllegalArgumentException("MOTION_RESULT field out of range");
        }
        if (r.detectorId != DETECTOR_BENCH_THRESHOLD_V1) {
            throw new IllegalArgumentException("Unsupported DETECTOR_ID");
        }
        if ((r.resultFlags & ~0x0003) != 0) {
            throw new IllegalArgumentException("Reserved RESULT_FLAGS bits are nonzero");
        }
        if ((r.resultFlags & RESULT_FLAG_DECISION_VALID) == 0) {
            throw new IllegalArgumentException("MOTION_RESULT decision is not marked valid");
        }
        if ((long) r.recordsUsed + (long) r.recordsRejected != r.recordsReceived) {
            throw new IllegalArgumentException("RECORDS_USED + RECORDS_REJECTED != RECORDS_RECEIVED");
        }

        if (r.ledAction < LED_NONE || r.ledAction > LED_DOUBLE_PULSE) {
            throw new IllegalArgumentException("Unsupported LED_ACTION");
        }

        if (r.eventType == EVENT_NONE) {
            if (r.eventId != 0 || r.triggerSensorId != 0
                    || r.triggerSampleSequence != NO_TRIGGER_SAMPLE_SEQUENCE
                    || r.triggerEventTimestampNs != 0L
                    || r.ledAction != LED_NONE
                    || (r.resultFlags & RESULT_FLAG_LED_ACTION_SCHEDULED) != 0) {
                throw new IllegalArgumentException("Invalid NONE event sentinel fields");
            }
        } else if (r.eventType == EVENT_IMPACT || r.eventType == EVENT_LIFT_Z) {
            int expectedLed = r.eventType == EVENT_IMPACT ? LED_SINGLE_PULSE : LED_DOUBLE_PULSE;
            boolean ledScheduled =
                    (r.resultFlags & RESULT_FLAG_LED_ACTION_SCHEDULED) != 0;
            if (r.eventId == 0 || r.triggerSensorId == 0
                    || r.triggerEventTimestampNs == 0L
                    || (ledScheduled && r.ledAction != expectedLed)
                    || (!ledScheduled && r.ledAction != LED_NONE)) {
                throw new IllegalArgumentException("Invalid event trigger or LED fields");
            }
        } else {
            throw new IllegalArgumentException("Unsupported EVENT_TYPE");
        }
    }

    private static void validateRecord(ImuRecord r) {
        if (r == null) throw new IllegalArgumentException("Null IMU record");
        if (r.sensorId < 0 || r.sensorId > 0xFFFF) {
            throw new IllegalArgumentException("SENSOR_ID out of range");
        }
        if (r.valueFormat != VALUE_FORMAT_F32_LE) {
            throw new IllegalArgumentException("Unsupported VALUE_FORMAT");
        }
        validateSensorShapeAndFlags(r.sensorId, r.getValueCount(), r.sampleFlags,
                r.hasNonFiniteValue());
        if (!(r.accuracy <= 3 || r.accuracy == 0xFF)) {
            throw new IllegalArgumentException("Invalid ACCURACY");
        }
    }

    private static void validateSensorShapeAndFlags(int sensorId, int valueCount,
                                                    int sampleFlags, boolean nonFinite) {
        if (valueCount < 1 || valueCount > 16) {
            throw new IllegalArgumentException("VALUE_COUNT must be in range 1..16");
        }
        if ((sampleFlags & ~0x03) != 0) {
            throw new IllegalArgumentException("Reserved SAMPLE_FLAGS bits are nonzero");
        }

        int expectedCount = expectedValueCount(sensorId);
        boolean knownSensor = expectedCount != 0;
        boolean knownUncalibrated = sensorId == SENSOR_ACCELEROMETER_UNCALIBRATED
                || sensorId == SENSOR_GYROSCOPE_UNCALIBRATED
                || sensorId == SENSOR_MAGNETIC_FIELD_UNCALIBRATED;
        boolean biasPresent = (sampleFlags & SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT) != 0;
        // Unknown IDs are retained for forward compatibility; do not infer their bias layout.
        if (knownSensor && knownUncalibrated != biasPresent) {
            throw new IllegalArgumentException("BIAS_COMPONENTS_PRESENT mismatch");
        }
        boolean nonFiniteFlag = (sampleFlags & SAMPLE_FLAG_NONFINITE_VALUE_PRESENT) != 0;
        if (nonFiniteFlag != nonFinite) {
            throw new IllegalArgumentException("NONFINITE_VALUE_PRESENT mismatch");
        }

        if (expectedCount > 0 && valueCount != expectedCount) {
            throw new IllegalArgumentException("VALUE_COUNT does not match SENSOR_ID");
        }
        if (expectedCount == -1 && (valueCount < 3 || valueCount > 5)) {
            throw new IllegalArgumentException("Rotation-vector VALUE_COUNT must be in range 3..5");
        }
    }

    private static int expectedValueCount(int sensorId) {
        switch (sensorId) {
            case SENSOR_ACCELEROMETER_UNCALIBRATED:
            case SENSOR_GYROSCOPE_UNCALIBRATED:
            case SENSOR_MAGNETIC_FIELD_UNCALIBRATED:
                return 6;
            case SENSOR_ACCELEROMETER:
            case SENSOR_GYROSCOPE:
            case SENSOR_MAGNETIC_FIELD:
            case SENSOR_GRAVITY:
            case SENSOR_LINEAR_ACCELERATION:
                return 3;
            case SENSOR_PRESSURE:
                return 1;
            case SENSOR_GAME_ROTATION_VECTOR:
            case SENSOR_ROTATION_VECTOR:
                return -1;
            default:
                return 0; // Unknown SENSOR_ID: structurally validate, retain, and let the caller skip it.
        }
    }

    private static Header readHeader(byte[] message) {
        if (message == null) throw new IllegalArgumentException("message == null");
        if (message.length < MESSAGE_HEADER_SIZE || message.length > MAX_MESSAGE_SIZE) {
            throw new IllegalArgumentException("Invalid application message length");
        }
        int schema = readU8(message, 0);
        if (schema != SCHEMA_VERSION) throw new IllegalArgumentException("Unsupported SCHEMA_VERSION");
        int messageType = readU8(message, 1);
        int flags = readU16(message, 2);
        int bodyLength = readU16(message, 4);
        int reserved = readU16(message, 6);
        int messageId = readU32(message, 8);
        if (flags != 0 || reserved != 0) {
            throw new IllegalArgumentException("Common FLAGS/RESERVED must be zero");
        }
        if (bodyLength != message.length - MESSAGE_HEADER_SIZE) {
            throw new IllegalArgumentException("MESSAGE_BODY_LEN mismatch");
        }
        return new Header(messageType, messageId, bodyLength);
    }

    private static void requireType(Header h, int expectedType) {
        if (h.messageType != expectedType) {
            throw new IllegalArgumentException("Unexpected MESSAGE_TYPE=" + h.messageType);
        }
    }

    private static int checkedAdd(int a, int b) {
        if (b < 0 || a > Integer.MAX_VALUE - b) {
            throw new IllegalArgumentException("Length overflow");
        }
        return a + b;
    }

    private static void ensureMessageLength(int length) {
        if (length < MESSAGE_HEADER_SIZE || length > MAX_MESSAGE_SIZE) {
            throw new IllegalArgumentException("Application message exceeds 2,048 bytes");
        }
    }

    private static int readU8(byte[] b, int p) {
        return b[p] & 0xFF;
    }

    private static int readU16(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8);
    }

    private static int readU32(byte[] b, int p) {
        return (b[p] & 0xFF)
                | ((b[p + 1] & 0xFF) << 8)
                | ((b[p + 2] & 0xFF) << 16)
                | ((b[p + 3] & 0xFF) << 24);
    }

    private static long readU64(byte[] b, int p) {
        return Integer.toUnsignedLong(readU32(b, p))
                | (Integer.toUnsignedLong(readU32(b, p + 4)) << 32);
    }

    private static void writeCommonHeader(byte[] out, int messageType,
                                          int bodyLength, int messageId) {
        out[0] = (byte) SCHEMA_VERSION;
        out[1] = (byte) messageType;
        putU16(out, 2, 0);
        putU16(out, 4, bodyLength);
        putU16(out, 6, 0);
        putU32(out, 8, messageId);
    }

    private static void putU8(byte[] b, int p, int value) {
        if (value < 0 || value > 0xFF) throw new IllegalArgumentException("u8 out of range");
        b[p] = (byte) value;
    }

    private static void putU16(byte[] b, int p, int value) {
        if (value < 0 || value > 0xFFFF) throw new IllegalArgumentException("u16 out of range");
        b[p] = (byte) value;
        b[p + 1] = (byte) (value >>> 8);
    }

    private static void putU32(byte[] b, int p, int value) {
        b[p] = (byte) value;
        b[p + 1] = (byte) (value >>> 8);
        b[p + 2] = (byte) (value >>> 16);
        b[p + 3] = (byte) (value >>> 24);
    }

    private static void putU64(byte[] b, int p, long value) {
        putU32(b, p, (int) value);
        putU32(b, p + 4, (int) (value >>> 32));
    }
}

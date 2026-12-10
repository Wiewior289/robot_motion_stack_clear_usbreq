package io.github.wiewior289.robotmotion.protocol;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.util.Arrays;
import org.junit.Test;

public class RobotMotionPayloadV1Test {
    private static byte[] hex(String value) {
        String compact = value.replaceAll("\\s+", "");
        if ((compact.length() & 1) != 0) throw new IllegalArgumentException("Odd hex length");
        byte[] out = new byte[compact.length() / 2];
        for (int i = 0; i < out.length; i++) {
            out[i] = (byte) Integer.parseInt(compact.substring(i * 2, i * 2 + 2), 16);
        }
        return out;
    }

    private static void expectInvalid(Runnable action) {
        try {
            action.run();
            fail("Expected IllegalArgumentException");
        } catch (IllegalArgumentException expected) {
            // Expected.
        }
    }

    private static byte[] imuGoldenVector() {
        return hex(
                "01 01 00 00 4C 00 00 00 04 03 02 01 88 77 66 55 " +
                "08 07 06 05 04 03 02 01 08 07 06 05 04 03 02 01 " +
                "01 00 00 00 00 00 00 00 00 00 00 00 " +
                "2C 00 01 00 44 33 22 11 08 07 06 05 04 03 02 01 " +
                "03 01 06 01 " +
                "00 00 80 3F 00 00 00 C0 00 00 00 3F " +
                "CD CC CC 3D CD CC 4C BE 9A 99 99 3E");
    }

    private static byte[] motionGoldenVector() {
        return hex(
                "01 02 00 00 28 00 00 00 D4 C3 B2 A1 " +
                "04 03 02 01 07 00 00 00 01 00 01 00 " +
                "01 00 03 00 44 33 22 11 08 07 06 05 04 03 02 01 " +
                "7D 00 00 00 01 00 01 00 00 00 01 00");
    }

    @Test
    public void imuBatchGoldenVectorDecodesAndReencodesByteExactly() {
        byte[] golden = imuGoldenVector();
        RobotMotionPayloadV1.ImuBatch batch =
                RobotMotionPayloadV1.decodeImuBatch(golden);

        assertEquals(0x01020304, batch.messageId);
        assertEquals(0x55667788, batch.streamId);
        assertEquals(0x0102030405060708L, batch.firstEventTimestampNs);
        assertEquals(batch.firstEventTimestampNs, batch.lastEventTimestampNs);
        assertEquals(1, batch.getRecordCount());

        RobotMotionPayloadV1.ImuRecord record = batch.getRecords().get(0);
        assertEquals(RobotMotionPayloadV1.SENSOR_ACCELEROMETER_UNCALIBRATED,
                record.sensorId);
        assertEquals(0x11223344, record.sampleSequence);
        assertEquals(3, record.accuracy);
        assertEquals(6, record.getValueCount());
        assertTrue((record.sampleFlags
                & RobotMotionPayloadV1.SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT) != 0);
        assertArrayEquals(new float[]{1.0f, -2.0f, 0.5f, 0.1f, -0.2f, 0.3f},
                record.getValues(), 0.000001f);

        assertArrayEquals(golden, RobotMotionPayloadV1.encodeImuBatch(batch));
    }

    @Test
    public void motionResultGoldenVectorDecodesAndReencodesByteExactly() {
        byte[] golden = motionGoldenVector();
        RobotMotionPayloadV1.MotionResult result =
                RobotMotionPayloadV1.decodeMotionResult(golden);

        assertEquals(0xA1B2C3D4, result.messageId);
        assertEquals(0x01020304, result.inReplyToMessageId);
        assertEquals(7, result.eventId);
        assertEquals(RobotMotionPayloadV1.EVENT_IMPACT, result.eventType);
        assertEquals(0x11223344, result.triggerSampleSequence);
        assertEquals(125, result.analysisDurationUs);
        assertEquals(RobotMotionPayloadV1.LED_SINGLE_PULSE, result.ledAction);

        assertArrayEquals(golden, RobotMotionPayloadV1.encodeMotionResult(result));
    }

    @Test
    public void unknownSensorIdIsKeptAsStructurallyValidRecord() {
        byte[] bytes = imuGoldenVector();
        bytes[46] = 0x77;
        bytes[47] = 0x77;
        RobotMotionPayloadV1.ImuBatch batch = RobotMotionPayloadV1.decodeImuBatch(bytes);
        assertEquals(0x7777, batch.getRecords().get(0).sensorId);
    }

    @Test
    public void nonFiniteValueRequiresFlagAndIsPreserved() {
        byte[] bytes = imuGoldenVector();
        // First float is replaced with quiet NaN. Set SAMPLE_FLAGS bit 1.
        bytes[64] = 0x00;
        bytes[65] = 0x00;
        bytes[66] = (byte) 0xC0;
        bytes[67] = 0x7F;
        bytes[63] = 0x03;
        RobotMotionPayloadV1.ImuBatch batch = RobotMotionPayloadV1.decodeImuBatch(bytes);
        assertTrue(Float.isNaN(batch.getRecords().get(0).getValues()[0]));
    }

    @Test
    public void rejectsHeaderAndRecordLengthMismatches() {
        byte[] badBodyLength = imuGoldenVector();
        badBodyLength[4] = 0x4B;
        expectInvalid(() -> RobotMotionPayloadV1.decodeImuBatch(badBodyLength));

        byte[] badRecordLength = imuGoldenVector();
        badRecordLength[44] = 0x2B;
        expectInvalid(() -> RobotMotionPayloadV1.decodeImuBatch(badRecordLength));

        byte[] badReserved = imuGoldenVector();
        badReserved[34] = 0x01;
        expectInvalid(() -> RobotMotionPayloadV1.decodeImuBatch(badReserved));
    }

    @Test
    public void rejectsInvalidMotionResultSentinels() {
        byte[] bytes = motionGoldenVector();
        bytes[8] = 0x00; // MESSAGE_ID is allowed to be zero; corrupt EVENT_ID instead.
        bytes[16] = 0x00;
        bytes[17] = 0x00;
        bytes[18] = 0x00;
        bytes[19] = 0x00;
        expectInvalid(() -> RobotMotionPayloadV1.decodeMotionResult(bytes));
    }

    @Test
    public void rejectsUnsortedRecordsWhenEncoding() {
        RobotMotionPayloadV1.ImuRecord later = new RobotMotionPayloadV1.ImuRecord(
                RobotMotionPayloadV1.SENSOR_ACCELEROMETER_UNCALIBRATED,
                1, 200L, 3, RobotMotionPayloadV1.VALUE_FORMAT_F32_LE,
                RobotMotionPayloadV1.SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT,
                new float[]{1, 2, 3, 0, 0, 0});
        RobotMotionPayloadV1.ImuRecord earlier = new RobotMotionPayloadV1.ImuRecord(
                RobotMotionPayloadV1.SENSOR_ACCELEROMETER_UNCALIBRATED,
                0, 100L, 3, RobotMotionPayloadV1.VALUE_FORMAT_F32_LE,
                RobotMotionPayloadV1.SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT,
                new float[]{1, 2, 3, 0, 0, 0});
        RobotMotionPayloadV1.ImuBatch batch = new RobotMotionPayloadV1.ImuBatch(
                1, 1, 200L, 100L, 0, 0, Arrays.asList(later, earlier));
        expectInvalid(() -> RobotMotionPayloadV1.encodeImuBatch(batch));
    }

    @Test
    public void unknownSensorIdPreservesBiasFlagWithoutAssumingItsLayout() {
        byte[] bytes = imuGoldenVector();
        bytes[46] = 0x77;
        bytes[47] = 0x77;
        RobotMotionPayloadV1.ImuBatch batch = RobotMotionPayloadV1.decodeImuBatch(bytes);
        assertEquals(0x7777, batch.getRecords().get(0).sensorId);
        assertEquals(RobotMotionPayloadV1.SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT,
                batch.getRecords().get(0).sampleFlags);
    }

    @Test
    public void sensorAccuracyMinusOneIsSerializedAsNotAvailable() {
        RobotMotionPayloadV1.ImuRecord record = new RobotMotionPayloadV1.ImuRecord(
                RobotMotionPayloadV1.SENSOR_ACCELEROMETER_UNCALIBRATED,
                0, 100L, -1, RobotMotionPayloadV1.VALUE_FORMAT_F32_LE,
                RobotMotionPayloadV1.SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT,
                new float[]{0, 0, 9.8f, 0, 0, 0});
        RobotMotionPayloadV1.ImuBatch batch = new RobotMotionPayloadV1.ImuBatch(
                1, 1, 100L, 100L, 0, 0, Arrays.asList(record));
        byte[] bytes = RobotMotionPayloadV1.encodeImuBatch(batch);
        assertEquals(0xFF, bytes[60] & 0xFF);
        assertEquals(0xFF, RobotMotionPayloadV1.decodeImuBatch(bytes)
                .getRecords().get(0).accuracy);
    }

    @Test
    public void eventCanBeReportedWhenLedPatternWasNotScheduled() {
        RobotMotionPayloadV1.MotionResult result =
                new RobotMotionPayloadV1.MotionResult(
                        9, 7, 8, RobotMotionPayloadV1.DETECTOR_BENCH_THRESHOLD_V1,
                        RobotMotionPayloadV1.EVENT_IMPACT,
                        RobotMotionPayloadV1.SENSOR_ACCELEROMETER_UNCALIBRATED,
                        RobotMotionPayloadV1.RESULT_FLAG_DECISION_VALID,
                        -1, 100L, 20, 1, 1, 0, RobotMotionPayloadV1.LED_NONE);
        byte[] bytes = RobotMotionPayloadV1.encodeMotionResult(result);
        RobotMotionPayloadV1.MotionResult decoded =
                RobotMotionPayloadV1.decodeMotionResult(bytes);
        assertEquals(RobotMotionPayloadV1.EVENT_IMPACT, decoded.eventType);
        assertEquals(-1, decoded.triggerSampleSequence); // 0xFFFFFFFF remains a valid u32 sample sequence.
    }

    @Test
    public void noneResultHasDefinedSentinelFields() {
        RobotMotionPayloadV1.MotionResult none = new RobotMotionPayloadV1.MotionResult(
                8, 7, 0, RobotMotionPayloadV1.DETECTOR_BENCH_THRESHOLD_V1,
                RobotMotionPayloadV1.EVENT_NONE, 0,
                RobotMotionPayloadV1.RESULT_FLAG_DECISION_VALID,
                RobotMotionPayloadV1.NO_TRIGGER_SAMPLE_SEQUENCE, 0L,
                15, 5, 3, 2, RobotMotionPayloadV1.LED_NONE);
        byte[] encoded = RobotMotionPayloadV1.encodeMotionResult(none);
        RobotMotionPayloadV1.MotionResult decoded =
                RobotMotionPayloadV1.decodeMotionResult(encoded);
        assertEquals(RobotMotionPayloadV1.EVENT_NONE, decoded.eventType);
        assertEquals(RobotMotionPayloadV1.NO_TRIGGER_SAMPLE_SEQUENCE,
                decoded.triggerSampleSequence);
    }
}

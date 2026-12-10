package io.github.wiewior289.robotmotion.protocol;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.fail;

import org.junit.Test;

public class RobotMotionResultV2Test {
    private static byte[] event(int eventType, int axisId, int led) {
        byte[] p = new byte[RobotMotionPayloadV1.MESSAGE_HEADER_SIZE
                + RobotMotionResultV2.BODY_SIZE];
        p[0] = 1;
        p[1] = (byte) RobotMotionResultV2.MESSAGE_TYPE;
        p[4] = RobotMotionResultV2.BODY_SIZE;
        put32(p, 8, 77);
        int b = 12;
        put32(p, b, 12); b += 4;
        put32(p, b, 9); b += 4;
        put16(p, b, RobotMotionResultV2.DETECTOR_ADAPTIVE_V2); b += 2;
        put16(p, b, eventType); b += 2;
        put16(p, b, eventType == RobotMotionResultV2.EVENT_TILT
                ? RobotMotionPayloadV1.SENSOR_GAME_ROTATION_VECTOR
                : RobotMotionPayloadV1.SENSOR_ACCELEROMETER_UNCALIBRATED); b += 2;
        put16(p, b, RobotMotionResultV2.FLAG_DECISION_VALID
                | (led != 0 ? RobotMotionResultV2.FLAG_LED_SCHEDULED : 0)); b += 2;
        put32(p, b, 123); b += 4;
        put64(p, b, 100000L); b += 8;
        put32(p, b, 8); b += 4;
        put16(p, b, 8); b += 2;
        put16(p, b, 2); b += 2;
        put16(p, b, 6); b += 2;
        p[b++] = (byte) led;
        p[b++] = (byte) axisId;
        put32(p, b, 321);
        return p;
    }

    private static void put16(byte[] p, int o, int v) {
        p[o] = (byte) v; p[o + 1] = (byte) (v >>> 8);
    }
    private static void put32(byte[] p, int o, int v) {
        for (int i = 0; i < 4; i++) p[o + i] = (byte) (v >>> (8 * i));
    }
    private static void put64(byte[] p, int o, long v) {
        for (int i = 0; i < 8; i++) p[o + i] = (byte) (v >>> (8 * i));
    }

    @Test
    public void decodesAxisXAndSingleLedPulse() {
        RobotMotionResultV2 r = RobotMotionResultV2.decode(event(
                RobotMotionResultV2.EVENT_AXIS_DEVIATION,
                RobotMotionResultV2.AXIS_X,
                RobotMotionResultV2.LED_SINGLE));
        assertEquals(RobotMotionResultV2.EVENT_AXIS_DEVIATION, r.eventType);
        assertEquals(RobotMotionResultV2.AXIS_X, r.axisId);
        assertEquals(RobotMotionResultV2.LED_SINGLE, r.ledAction);
        assertEquals(8, r.analysisDurationUs);
        assertEquals(321, r.configId);
    }

    @Test
    public void decodesTiltZAndTripleLedPulse() {
        RobotMotionResultV2 r = RobotMotionResultV2.decode(event(
                RobotMotionResultV2.EVENT_TILT,
                RobotMotionResultV2.AXIS_Z,
                RobotMotionResultV2.LED_TRIPLE));
        assertEquals(RobotMotionResultV2.AXIS_Z, r.axisId);
        assertEquals(RobotMotionResultV2.LED_TRIPLE, r.ledAction);
    }

    @Test
    public void rejectsAxisEventWithoutAxis() {
        expectInvalid(() -> RobotMotionResultV2.decode(event(
                RobotMotionResultV2.EVENT_AXIS_DEVIATION,
                RobotMotionResultV2.AXIS_NONE,
                RobotMotionResultV2.LED_NONE)));
    }


    @Test
    public void decodesNegativeAxisAndKeepsAxisLedFamily() {
        RobotMotionResultV2 r = RobotMotionResultV2.decode(event(
                RobotMotionResultV2.EVENT_AXIS_DEVIATION,
                RobotMotionResultV2.AXIS_Y_NEGATIVE,
                RobotMotionResultV2.LED_DOUBLE));
        assertEquals(RobotMotionResultV2.AXIS_Y_NEGATIVE, r.axisId);
        assertEquals(RobotMotionResultV2.LED_DOUBLE, r.ledAction);
        org.junit.Assert.assertTrue(r.describe().contains("axis=Y-"));
    }

    @Test
    public void impactMayCarrySignedDominantAxis() {
        RobotMotionResultV2 r = RobotMotionResultV2.decode(event(
                RobotMotionResultV2.EVENT_IMPACT,
                RobotMotionResultV2.AXIS_Z_NEGATIVE,
                RobotMotionResultV2.LED_SINGLE));
        assertEquals(RobotMotionResultV2.AXIS_Z_NEGATIVE, r.axisId);
    }

    private static void expectInvalid(Runnable action) {
        try {
            action.run();
            fail("Expected invalid V2 result");
        } catch (IllegalArgumentException expected) {
            // Expected.
        }
    }
}

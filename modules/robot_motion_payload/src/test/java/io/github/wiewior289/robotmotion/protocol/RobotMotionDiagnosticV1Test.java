package io.github.wiewior289.robotmotion.protocol;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import org.junit.Test;

public class RobotMotionDiagnosticV1Test {
    private static byte[] payload() {
        byte[] p = new byte[RobotMotionPayloadV1.MESSAGE_HEADER_SIZE
                + RobotMotionDiagnosticV1.BODY_SIZE];
        p[0] = 1;
        p[1] = (byte) RobotMotionDiagnosticV1.MESSAGE_TYPE;
        put16(p, 4, RobotMotionDiagnosticV1.BODY_SIZE);

        int b = 12;
        put32(p, b, 0x12345678); b += 4;
        put32(p, b, 0); b += 4;
        put16(p, b, RobotMotionResultV2.DETECTOR_ADAPTIVE_V2); b += 2;
        put16(p, b, RobotMotionResultV2.EVENT_NONE); b += 2;
        put16(p, b, 0); b += 2;
        put16(p, b, RobotMotionResultV2.FLAG_DECISION_VALID); b += 2;
        put32(p, b, 0); b += 4;
        put64(p, b, 0); b += 8;
        put32(p, b, 9); b += 4;
        put16(p, b, 12); b += 2;
        put16(p, b, 12); b += 2;
        put16(p, b, 0); b += 2;
        p[b++] = 0;
        p[b++] = 0;
        put32(p, b, 42);

        int d = 12 + RobotMotionResultV2.BODY_SIZE;
        put32(p, d, 77); d += 4;
        put32(p, d, 88); d += 4;
        put32(p, d, Float.floatToIntBits(1.0f)); d += 4;
        put32(p, d, Float.floatToIntBits(2.0f)); d += 4;
        put32(p, d, Float.floatToIntBits(9.8f)); d += 4;
        put32(p, d, Float.floatToIntBits(0.1f)); d += 4;
        put32(p, d, Float.floatToIntBits(-0.2f)); d += 4;
        put32(p, d, Float.floatToIntBits(0.3f)); d += 4;
        put32(p, d, Float.floatToIntBits(0.8660254f)); d += 4;
        put16(p, d, 3); d += 2;
        put16(p, d, 0); d += 2;
        p[d++] = 1; p[d++] = 2; p[d++] = 3;
        p[d++] = 4;
        p[d++] = (byte) (RobotMotionDiagnosticV1.STATE_LATCHED
                | RobotMotionDiagnosticV1.STATE_TILT_ACTIVE
                | RobotMotionDiagnosticV1.STATE_REFERENCE_VALID
                | RobotMotionDiagnosticV1.STATE_BASELINE_READY
                | RobotMotionDiagnosticV1.STATE_ROTATION_VALID
                | RobotMotionDiagnosticV1.STATE_GRAVITY_REFERENCE_VALID);
        p[d++] = (byte) (RobotMotionDiagnosticV1.BLOCK_TILT
                | RobotMotionDiagnosticV1.BLOCK_AXIS_Y
                | RobotMotionDiagnosticV1.BLOCK_RELEASE_DIRECTION);
        p[d++] = (byte) RobotMotionDiagnosticV1.CANDIDATE_AXIS_Y;
        p[d] = 10;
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
    public void decodesV2PrefixAndDetectorSnapshot() {
        RobotMotionDiagnosticV1 d = RobotMotionDiagnosticV1.decode(payload());
        assertEquals(0x12345678, d.motionResult.inReplyToMessageId);
        assertEquals(42, d.motionResult.configId);
        assertEquals(77, d.lastAccelSampleSequence);
        assertEquals(88, d.lastRotationSampleSequence);
        assertEquals(9.8f, d.baseline[2], 0.0001f);
        assertEquals(-0.2f, d.residual[1], 0.0001f);
        assertEquals(3, d.rearmCount);
        assertEquals(2, d.axisTriggerCount[1]);
        assertEquals(RobotMotionDiagnosticV1.BLOCK_TILT
                | RobotMotionDiagnosticV1.BLOCK_AXIS_Y
                | RobotMotionDiagnosticV1.BLOCK_RELEASE_DIRECTION, d.rearmBlockMask);
        assertTrue(d.describe().contains("tilt="));
        assertTrue(d.describe().contains("gravity_ref=true"));
        assertTrue(d.describe().contains("WAIT_RELEASE_DIR"));
        assertTrue((d.stateFlags & RobotMotionDiagnosticV1.STATE_GRAVITY_REFERENCE_VALID) != 0);
        assertTrue(d.toCsvDetail().contains("rearm_block_mask=0x"));
    }

    @Test
    public void marksTiltUnavailableWhenLastQuaternionIsInvalid() {
        byte[] p = payload();
        p[100] = (byte) (p[100] & ~RobotMotionDiagnosticV1.STATE_ROTATION_VALID);
        RobotMotionDiagnosticV1 d = RobotMotionDiagnosticV1.decode(p);
        assertTrue(d.describe().contains("tilt=n/a"));
    }

    @Test
    public void rejectsWrongLengthAndInvalidMask() {
        byte[] badLength = new byte[12];
        expectInvalid(() -> RobotMotionDiagnosticV1.decode(badLength));
        byte[] badMask = payload();
        badMask[101] = (byte) 0x80;
        expectInvalid(() -> RobotMotionDiagnosticV1.decode(badMask));
    }

    private static void expectInvalid(Runnable action) {
        try {
            action.run();
            fail("Expected invalid diagnostic payload");
        } catch (IllegalArgumentException expected) {
            // Expected.
        }
    }
}

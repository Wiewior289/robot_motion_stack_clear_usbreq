package io.github.wiewior289.robotmotion.protocol;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import org.junit.Test;

public class RobotMotionConfigV1Test {
    @Test
    public void defaultsSetEncodeAndDecodeResponseRoundTrip() {
        RobotMotionConfigV1.Config defaults = RobotMotionConfigV1.Config.defaults();
        byte[] set = RobotMotionConfigV1.encodeSet(0x10203040, defaults);
        assertEquals(RobotMotionConfigV1.WIRE_SIZE, set.length);
        assertEquals(RobotMotionConfigV1.TYPE_CONFIG_COMMAND, set[1] & 0xFF);
        assertEquals(RobotMotionConfigV1.CMD_SET, set[12] & 0xFF);
        assertEquals(RobotMotionConfigV1.BODY_SIZE, (set[4] & 0xFF) | ((set[5] & 0xFF) << 8));

        byte[] response = set.clone();
        response[1] = (byte) RobotMotionConfigV1.TYPE_CONFIG_RESPONSE;
        response[13] = (byte) RobotMotionConfigV1.STATUS_OK;
        RobotMotionConfigV1.Response decoded = RobotMotionConfigV1.decodeResponse(response);
        assertTrue(decoded.isOk());
        assertEquals(RobotMotionConfigV1.CMD_SET, decoded.command);
        assertEquals(1, decoded.config.configId);
        assertEquals(3.0f, decoded.config.axisThresholdMps2[0], 0.0001f);
        assertEquals(4.0f, decoded.config.axisThresholdMps2[2], 0.0001f);
        assertEquals(10, decoded.config.baselineWindowSamples);
        assertEquals(250, decoded.config.cooldownMs);
    }

    @Test
    public void getCommandHasZeroedBodyExceptCommand() {
        byte[] get = RobotMotionConfigV1.encodeGet(7);
        assertEquals(RobotMotionConfigV1.CMD_GET, get[12] & 0xFF);
        for (int i = 13; i < get.length; i++) assertEquals(0, get[i] & 0xFF);
    }

    @Test
    public void invalidAxisRearmIsRejected() {
        expectInvalid(() -> new RobotMotionConfigV1.Config(1,
                new float[] {2, 2, 2}, new float[] {2, 1, 1},
                10, 5, 25, 10, 2, 10, 250));
    }

    private static void expectInvalid(Runnable action) {
        try {
            action.run();
            fail("Expected invalid configuration");
        } catch (IllegalArgumentException expected) {
            // Expected.
        }
    }
}

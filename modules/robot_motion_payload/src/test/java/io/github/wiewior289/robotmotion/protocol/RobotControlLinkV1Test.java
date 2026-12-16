package io.github.wiewior289.robotmotion.protocol;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.fail;

import org.junit.Test;

public class RobotControlLinkV1Test {
    private static byte[] hex(String value) {
        String compact = value.replaceAll("\\s+", "");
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

    @Test
    public void motionCommandSetGoldenVectorIsByteExact() {
        byte[] golden = hex(
                "01 11 00 00 10 00 00 00 44 33 22 11 " +
                "88 77 66 55 01 A5 E8 03 FA 00 00 00 0C FE FF FF");
        RobotControlLinkV1.MotionCommand command =
                new RobotControlLinkV1.MotionCommand(
                        0x11223344, 0x55667788,
                        RobotControlLinkV1.COMMAND_SET_MOTION, 0xA5,
                        1000, 250, -500);

        assertArrayEquals(golden, RobotControlLinkV1.encodeMotionCommand(command));
        RobotControlLinkV1.MotionCommand decoded =
                RobotControlLinkV1.decodeMotionCommand(golden);
        assertEquals(0x11223344, decoded.messageId);
        assertEquals(0x55667788, decoded.commandId);
        assertEquals(0xA5, decoded.commandFlags);
        assertEquals(1000, decoded.validForMs);
        assertEquals(250, decoded.linearVelocityMmS);
        assertEquals(-500, decoded.angularVelocityMradS);
    }

    @Test
    public void motionCommandStopGoldenVectorIsByteExact() {
        byte[] golden = hex(
                "01 11 00 00 10 00 00 00 22 00 00 00 " +
                "04 03 02 01 02 00 00 00 00 00 00 00 00 00 00 00");
        RobotControlLinkV1.MotionCommand stop =
                new RobotControlLinkV1.MotionCommand(
                        0x22, 0x01020304, RobotControlLinkV1.COMMAND_STOP,
                        0, 0, 0, 0);
        assertArrayEquals(golden, RobotControlLinkV1.encodeMotionCommand(stop));
        assertEquals(RobotControlLinkV1.COMMAND_STOP,
                RobotControlLinkV1.decodeMotionCommand(golden).commandCode);
    }

    @Test
    public void drivePresetGoldenVectorIsByteExact() {
        byte[] golden = hex(
                "01 14 00 00 08 00 00 00 44 33 22 11 " +
                "88 77 66 55 01 00 F4 01");
        RobotControlLinkV1.DrivePreset preset =
                new RobotControlLinkV1.DrivePreset(
                        0x11223344, 0x55667788,
                        RobotControlLinkV1.DRIVE_PRESET_FORWARD, 500);

        assertArrayEquals(golden, RobotControlLinkV1.encodeDrivePreset(preset));
        RobotControlLinkV1.DrivePreset decoded =
                RobotControlLinkV1.decodeDrivePreset(golden);
        assertEquals(0x11223344, decoded.messageId);
        assertEquals(0x55667788, decoded.commandId);
        assertEquals(RobotControlLinkV1.DRIVE_PRESET_FORWARD, decoded.presetId);
        assertEquals(500, decoded.validForMs);
    }

    @Test
    public void drivePresetRejectsInvalidIdLeaseAndReservedField() {
        expectInvalid(() -> RobotControlLinkV1.encodeDrivePreset(
                new RobotControlLinkV1.DrivePreset(1, 0, 1, 100)));
        expectInvalid(() -> RobotControlLinkV1.encodeDrivePreset(
                new RobotControlLinkV1.DrivePreset(1, 1, 0, 100)));
        expectInvalid(() -> RobotControlLinkV1.encodeDrivePreset(
                new RobotControlLinkV1.DrivePreset(1, 1, 1, 0)));
        byte[] malformed = hex(
                "01 14 00 00 08 00 00 00 44 33 22 11 " +
                "88 77 66 55 01 01 F4 01");
        expectInvalid(() -> RobotControlLinkV1.decodeDrivePreset(malformed));
    }

    @Test
    public void peripheralCommandAndStatusGoldenVectorsAreByteExact() {
        byte[] commandGolden = hex(
                "01 12 00 00 08 00 00 00 44 33 22 11 " +
                "88 77 66 55 03 01 E8 03");
        RobotControlLinkV1.PeripheralCommand command =
                new RobotControlLinkV1.PeripheralCommand(
                        0x11223344, 0x55667788,
                        RobotControlLinkV1.ACTUATOR_VACUUM,
                        RobotControlLinkV1.ACTUATOR_ON, 1000);
        assertArrayEquals(commandGolden,
                RobotControlLinkV1.encodePeripheralCommand(command));
        assertEquals(1000,
                RobotControlLinkV1.decodePeripheralCommand(commandGolden).validForMs);

        byte[] statusGolden = hex(
                "01 13 00 00 10 00 00 00 88 77 66 55 " +
                "44 33 22 11 88 77 66 55 03 01 FF 02 00 00 00 00");
        RobotControlLinkV1.PeripheralStatus status =
                new RobotControlLinkV1.PeripheralStatus(
                        0x55667788, 0x11223344, 0x55667788,
                        RobotControlLinkV1.ACTUATOR_VACUUM,
                        RobotControlLinkV1.ACTUATOR_ON,
                        RobotControlLinkV1.ACTUATOR_UNKNOWN,
                        RobotControlLinkV1.PERIPHERAL_RESULT_REJECTED_BAD_STATE,
                        0);
        assertArrayEquals(statusGolden,
                RobotControlLinkV1.encodePeripheralStatus(status));
        assertEquals(RobotControlLinkV1.ACTUATOR_UNKNOWN,
                RobotControlLinkV1.decodePeripheralStatus(statusGolden).outputState);
    }

    @Test
    public void sharedSideBrushPairUsesSingleActuatorId() {
        byte[] golden = hex(
                "01 12 00 00 08 00 00 00 44 33 22 11 " +
                "88 77 66 55 02 01 E8 03");
        RobotControlLinkV1.PeripheralCommand command =
                new RobotControlLinkV1.PeripheralCommand(
                        0x11223344, 0x55667788,
                        RobotControlLinkV1.ACTUATOR_SIDE_BRUSH_PAIR,
                        RobotControlLinkV1.ACTUATOR_ON, 1000);
        assertArrayEquals(golden, RobotControlLinkV1.encodePeripheralCommand(command));
        assertEquals(RobotControlLinkV1.ACTUATOR_SIDE_BRUSH_PAIR,
                RobotControlLinkV1.decodePeripheralCommand(golden).actuatorId);
        expectInvalid(() -> RobotControlLinkV1.encodePeripheralCommand(
                new RobotControlLinkV1.PeripheralCommand(
                        1, 1, 0x04, RobotControlLinkV1.ACTUATOR_ON, 1000)));
    }

    @Test
    public void peripheralCommandRejectsBadLease() {
        expectInvalid(() -> RobotControlLinkV1.encodePeripheralCommand(
                new RobotControlLinkV1.PeripheralCommand(
                        1, 1, RobotControlLinkV1.ACTUATOR_VACUUM,
                        RobotControlLinkV1.ACTUATOR_ON, 0)));
        expectInvalid(() -> RobotControlLinkV1.encodePeripheralCommand(
                new RobotControlLinkV1.PeripheralCommand(
                        1, 1, RobotControlLinkV1.ACTUATOR_VACUUM,
                        RobotControlLinkV1.ACTUATOR_OFF, 100)));
    }

    @Test
    public void motionStatusGoldenVectorIsByteExact() {
        byte[] golden = hex(
                "01 03 00 00 14 00 00 00 DD CC BB AA " +
                "44 33 22 11 88 77 66 55 01 02 03 00 " +
                "88 77 66 55 10 00 00 00");
        RobotControlLinkV1.MotionStatus status =
                new RobotControlLinkV1.MotionStatus(
                        0xAABBCCDD, 0x11223344, 0x55667788,
                        RobotControlLinkV1.COMMAND_RESULT_ACCEPTED,
                        RobotControlLinkV1.STATE_MOVING, 3,
                        0x55667788, 0x10);
        assertArrayEquals(golden, RobotControlLinkV1.encodeMotionStatus(status));
        RobotControlLinkV1.MotionStatus decoded =
                RobotControlLinkV1.decodeMotionStatus(golden);
        assertEquals(0xAABBCCDD, decoded.messageId);
        assertEquals(0x11223344, decoded.inReplyToMessageId);
        assertEquals(RobotControlLinkV1.STATE_MOVING, decoded.motionState);
        assertEquals(0x10, decoded.faultFlags);
    }

    @Test
    public void motionStatusDecoderValidatesRequestAndCommandCorrelation() {
        byte[] response = hex(
                "01 03 00 00 14 00 00 00 DD CC BB AA " +
                "44 33 22 11 88 77 66 55 01 02 03 00 " +
                "88 77 66 55 10 00 00 00");
        RobotControlLinkV1.MotionStatus decoded =
                RobotControlLinkV1.decodeMotionStatus(response, 0x11223344, 0x55667788);
        assertEquals(0x11223344, decoded.inReplyToMessageId);
        assertEquals(0x55667788, decoded.commandId);

        expectInvalid(() ->
                RobotControlLinkV1.decodeMotionStatus(response, 0x11223345, 0x55667788));
        expectInvalid(() ->
                RobotControlLinkV1.decodeMotionStatus(response, 0x11223344, 0x55667789));
    }

    @Test
    public void heartbeatMotionStatusUsesZeroCommandIdCorrelation() {
        byte[] response = hex(
                "01 03 00 00 14 00 00 00 02 00 00 00 " +
                "44 33 22 11 00 00 00 00 00 00 00 00 " +
                "00 00 00 00 00 00 00 00");
        RobotControlLinkV1.MotionStatus decoded =
                RobotControlLinkV1.decodeMotionStatus(response, 0x11223344, 0);
        assertEquals(RobotControlLinkV1.COMMAND_RESULT_NONE, decoded.commandResult);
        assertEquals(0, decoded.commandId);
        expectInvalid(() ->
                RobotControlLinkV1.decodeMotionStatus(response, 0x11223344, 1));
    }

    @Test
    public void heartbeatGoldenVectorIsByteExact() {
        byte[] golden = hex(
                "01 10 00 00 08 00 00 00 04 03 02 01 " +
                "44 33 22 11 02 A5 00 00");
        RobotControlLinkV1.Heartbeat heartbeat =
                new RobotControlLinkV1.Heartbeat(0x01020304, 0x11223344, 2, 0xA5);
        assertArrayEquals(golden, RobotControlLinkV1.encodeHeartbeat(heartbeat));
        RobotControlLinkV1.Heartbeat decoded =
                RobotControlLinkV1.decodeHeartbeat(golden);
        assertEquals(0x11223344, decoded.heartbeatCounter);
        assertEquals(2, decoded.androidState);
        assertEquals(0xA5, decoded.flags);
    }

    @Test
    public void rejectsInvalidStopAndCommandStatusSentinels() {
        expectInvalid(() -> RobotControlLinkV1.encodeMotionCommand(
                new RobotControlLinkV1.MotionCommand(
                        1, 1, RobotControlLinkV1.COMMAND_STOP, 0, 0, 1, 0)));
        expectInvalid(() -> RobotControlLinkV1.encodeMotionStatus(
                new RobotControlLinkV1.MotionStatus(
                        1, 2, 3, RobotControlLinkV1.COMMAND_RESULT_NONE,
                        RobotControlLinkV1.STATE_READY, 0, 0, 0)));
    }

    @Test
    public void rejectsNonzeroHeartbeatReservedField() {
        byte[] malformed = hex(
                "01 10 00 00 08 00 00 00 04 03 02 01 " +
                "44 33 22 11 02 A5 01 00");
        expectInvalid(() -> RobotControlLinkV1.decodeHeartbeat(malformed));
    }
}

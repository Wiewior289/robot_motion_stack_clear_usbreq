package io.github.wiewior289.robotmotion.protocol;

/**
 * Pure-Java codecs for the control-plane messages defined by ROBOT_CONTROL_LINK_V1.
 *
 * This class only serializes application payloads. It does not schedule USB traffic,
 * execute motion commands, or assign safety semantics to currently undefined flag bits.
 */
public final class RobotControlLinkV1 {
    public static final int TYPE_MOTION_STATUS = 0x03;
    public static final int TYPE_HEARTBEAT = 0x10;
    public static final int TYPE_MOTION_COMMAND = 0x11;
    public static final int TYPE_DRIVE_PRESET = 0x14;
    public static final int TYPE_PERIPHERAL_COMMAND = 0x12;
    public static final int TYPE_PERIPHERAL_STATUS = 0x13;

    public static final int COMMAND_SET_MOTION = 0x01;
    public static final int COMMAND_STOP = 0x02;

    public static final int COMMAND_RESULT_NONE = 0x00;
    public static final int COMMAND_RESULT_ACCEPTED = 0x01;
    public static final int COMMAND_RESULT_REJECTED_BAD_STATE = 0x02;
    public static final int COMMAND_RESULT_REJECTED_RANGE = 0x03;
    public static final int COMMAND_RESULT_REJECTED_EXPIRED = 0x04;
    public static final int COMMAND_RESULT_REJECTED_INTERLOCK = 0x05;

    public static final int STATE_SAFE_STANDBY = 0x00;
    public static final int STATE_READY = 0x01;
    public static final int STATE_MOVING = 0x02;
    public static final int STATE_STOPPING = 0x03;
    public static final int STATE_STOPPED = 0x04;
    public static final int STATE_FAULT = 0x05;

    private static final int HEADER_SIZE = RobotMotionPayloadV1.MESSAGE_HEADER_SIZE;
    private static final int MAX_MESSAGE_SIZE = RobotMotionPayloadV1.MAX_MESSAGE_SIZE;
    private static final int MOTION_COMMAND_BODY_SIZE = 16;
    private static final int MOTION_STATUS_BODY_SIZE = 20;
    private static final int HEARTBEAT_BODY_SIZE = 8;
    private static final int DRIVE_PRESET_BODY_SIZE = 8;
    private static final int PERIPHERAL_COMMAND_BODY_SIZE = 8;
    private static final int PERIPHERAL_STATUS_BODY_SIZE = 16;

    public static final int DRIVE_PRESET_FORWARD = 0x01;
    public static final int DRIVE_PRESET_BACKWARD = 0x02;
    public static final int DRIVE_PRESET_TURN_LEFT = 0x03;
    public static final int DRIVE_PRESET_TURN_RIGHT = 0x04;

    public static final int ACTUATOR_MAIN_BRUSH = 0x01;
    public static final int ACTUATOR_SIDE_BRUSH_LEFT = 0x02;
    public static final int ACTUATOR_SIDE_BRUSH_RIGHT = 0x03;
    public static final int ACTUATOR_VACUUM = 0x04;
    public static final int ACTUATOR_OFF = 0x00;
    public static final int ACTUATOR_ON = 0x01;
    public static final int ACTUATOR_UNKNOWN = 0xFF;

    public static final int PERIPHERAL_RESULT_ACCEPTED = 0x01;
    public static final int PERIPHERAL_RESULT_REJECTED_BAD_STATE = 0x02;
    public static final int PERIPHERAL_RESULT_REJECTED_RANGE = 0x03;
    public static final int PERIPHERAL_RESULT_REJECTED_EXPIRED = 0x04;
    public static final int PERIPHERAL_RESULT_REJECTED_INTERLOCK = 0x05;
    public static final int PERIPHERAL_RESULT_FAILED = 0x06;

    private RobotControlLinkV1() { }

    public static final class MotionCommand {
        public final int messageId;
        public final int commandId;
        public final int commandCode;
        public final int commandFlags;
        public final int validForMs;
        public final int linearVelocityMmS;
        public final int angularVelocityMradS;

        public MotionCommand(int messageId, int commandId, int commandCode,
                             int commandFlags, int validForMs,
                             int linearVelocityMmS, int angularVelocityMradS) {
            this.messageId = messageId;
            this.commandId = commandId;
            this.commandCode = commandCode;
            this.commandFlags = commandFlags;
            this.validForMs = validForMs;
            this.linearVelocityMmS = linearVelocityMmS;
            this.angularVelocityMradS = angularVelocityMradS;
        }
    }

    public static final class MotionStatus {
        public final int messageId;
        public final int inReplyToMessageId;
        public final int commandId;
        public final int commandResult;
        public final int motionState;
        public final int statusFlags;
        public final int activeCommandId;
        public final int faultFlags;

        public MotionStatus(int messageId, int inReplyToMessageId, int commandId,
                            int commandResult, int motionState, int statusFlags,
                            int activeCommandId, int faultFlags) {
            this.messageId = messageId;
            this.inReplyToMessageId = inReplyToMessageId;
            this.commandId = commandId;
            this.commandResult = commandResult;
            this.motionState = motionState;
            this.statusFlags = statusFlags;
            this.activeCommandId = activeCommandId;
            this.faultFlags = faultFlags;
        }
    }

    public static final class Heartbeat {
        public final int messageId;
        public final int heartbeatCounter;
        public final int androidState;
        public final int flags;

        public Heartbeat(int messageId, int heartbeatCounter,
                         int androidState, int flags) {
            this.messageId = messageId;
            this.heartbeatCounter = heartbeatCounter;
            this.androidState = androidState;
            this.flags = flags;
        }
    }

    public static final class DrivePreset {
        public final int messageId;
        public final int commandId;
        public final int presetId;
        public final int validForMs;

        public DrivePreset(int messageId, int commandId, int presetId, int validForMs) {
            this.messageId = messageId;
            this.commandId = commandId;
            this.presetId = presetId;
            this.validForMs = validForMs;
        }
    }

    public static byte[] encodeDrivePreset(DrivePreset preset) {
        if (preset == null) throw new IllegalArgumentException("preset == null");
        validateDrivePreset(preset);
        byte[] out = new byte[HEADER_SIZE + DRIVE_PRESET_BODY_SIZE];
        writeHeader(out, TYPE_DRIVE_PRESET, DRIVE_PRESET_BODY_SIZE, preset.messageId);
        int p = HEADER_SIZE;
        putU32(out, p, preset.commandId); p += 4;
        putU8(out, p, preset.presetId); p += 1;
        putU8(out, p, 0); p += 1;
        putU16(out, p, preset.validForMs);
        return out;
    }

    public static DrivePreset decodeDrivePreset(byte[] payload) {
        requireHeader(payload, TYPE_DRIVE_PRESET, DRIVE_PRESET_BODY_SIZE);
        int p = HEADER_SIZE;
        if (readU8(payload, p + 5) != 0) {
            throw new IllegalArgumentException("DRIVE_PRESET RESERVED must be zero");
        }
        DrivePreset preset = new DrivePreset(
                readU32(payload, 8), readU32(payload, p),
                readU8(payload, p + 4), readU16(payload, p + 6));
        validateDrivePreset(preset);
        return preset;
    }

    private static void validateDrivePreset(DrivePreset preset) {
        checkU8(preset.presetId, "PRESET_ID");
        checkU16(preset.validForMs, "VALID_FOR_MS");
        if (preset.commandId == 0) {
            throw new IllegalArgumentException("COMMAND_ID must be nonzero");
        }
        if (preset.presetId < DRIVE_PRESET_FORWARD ||
                preset.presetId > DRIVE_PRESET_TURN_RIGHT) {
            throw new IllegalArgumentException("Unsupported PRESET_ID");
        }
        if (preset.validForMs == 0) {
            throw new IllegalArgumentException("DRIVE_PRESET requires nonzero VALID_FOR_MS");
        }
    }

    public static final class PeripheralCommand {
        public final int messageId;
        public final int commandId;
        public final int actuatorId;
        public final int requestedState;
        public final int validForMs;

        public PeripheralCommand(int messageId, int commandId, int actuatorId,
                                 int requestedState, int validForMs) {
            this.messageId = messageId;
            this.commandId = commandId;
            this.actuatorId = actuatorId;
            this.requestedState = requestedState;
            this.validForMs = validForMs;
        }
    }

    public static final class PeripheralStatus {
        public final int messageId;
        public final int inReplyToMessageId;
        public final int commandId;
        public final int actuatorId;
        public final int requestedState;
        public final int outputState;
        public final int result;
        public final int faultFlags;

        public PeripheralStatus(int messageId, int inReplyToMessageId,
                                int commandId, int actuatorId,
                                int requestedState, int outputState,
                                int result, int faultFlags) {
            this.messageId = messageId;
            this.inReplyToMessageId = inReplyToMessageId;
            this.commandId = commandId;
            this.actuatorId = actuatorId;
            this.requestedState = requestedState;
            this.outputState = outputState;
            this.result = result;
            this.faultFlags = faultFlags;
        }
    }

    public static byte[] encodePeripheralCommand(PeripheralCommand command) {
        if (command == null) throw new IllegalArgumentException("command == null");
        validatePeripheralCommand(command);
        byte[] out = new byte[HEADER_SIZE + PERIPHERAL_COMMAND_BODY_SIZE];
        writeHeader(out, TYPE_PERIPHERAL_COMMAND,
                PERIPHERAL_COMMAND_BODY_SIZE, command.messageId);
        int p = HEADER_SIZE;
        putU32(out, p, command.commandId); p += 4;
        putU8(out, p, command.actuatorId); p += 1;
        putU8(out, p, command.requestedState); p += 1;
        putU16(out, p, command.validForMs);
        return out;
    }

    public static PeripheralCommand decodePeripheralCommand(byte[] payload) {
        requireHeader(payload, TYPE_PERIPHERAL_COMMAND, PERIPHERAL_COMMAND_BODY_SIZE);
        int p = HEADER_SIZE;
        PeripheralCommand command = new PeripheralCommand(
                readU32(payload, 8), readU32(payload, p),
                readU8(payload, p + 4), readU8(payload, p + 5),
                readU16(payload, p + 6));
        validatePeripheralCommand(command);
        return command;
    }

    public static byte[] encodePeripheralStatus(PeripheralStatus status) {
        if (status == null) throw new IllegalArgumentException("status == null");
        validatePeripheralStatus(status);
        byte[] out = new byte[HEADER_SIZE + PERIPHERAL_STATUS_BODY_SIZE];
        writeHeader(out, TYPE_PERIPHERAL_STATUS,
                PERIPHERAL_STATUS_BODY_SIZE, status.messageId);
        int p = HEADER_SIZE;
        putU32(out, p, status.inReplyToMessageId); p += 4;
        putU32(out, p, status.commandId); p += 4;
        putU8(out, p, status.actuatorId); p += 1;
        putU8(out, p, status.requestedState); p += 1;
        putU8(out, p, status.outputState); p += 1;
        putU8(out, p, status.result); p += 1;
        putU32(out, p, status.faultFlags);
        return out;
    }

    public static PeripheralStatus decodePeripheralStatus(byte[] payload) {
        requireHeader(payload, TYPE_PERIPHERAL_STATUS, PERIPHERAL_STATUS_BODY_SIZE);
        int p = HEADER_SIZE;
        PeripheralStatus status = new PeripheralStatus(
                readU32(payload, 8), readU32(payload, p), readU32(payload, p + 4),
                readU8(payload, p + 8), readU8(payload, p + 9),
                readU8(payload, p + 10), readU8(payload, p + 11),
                readU32(payload, p + 12));
        validatePeripheralStatus(status);
        return status;
    }

    private static void validatePeripheralCommand(PeripheralCommand command) {
        checkU8(command.actuatorId, "ACTUATOR_ID");
        checkU8(command.requestedState, "REQUESTED_STATE");
        checkU16(command.validForMs, "VALID_FOR_MS");
        if (command.commandId == 0 ||
                command.actuatorId < ACTUATOR_MAIN_BRUSH ||
                command.actuatorId > ACTUATOR_VACUUM ||
                command.requestedState > ACTUATOR_ON) {
            throw new IllegalArgumentException("Invalid PERIPHERAL_COMMAND fields");
        }
        if (command.requestedState == ACTUATOR_OFF && command.validForMs != 0) {
            throw new IllegalArgumentException("OFF requires VALID_FOR_MS=0");
        }
        if (command.requestedState == ACTUATOR_ON && command.validForMs == 0) {
            throw new IllegalArgumentException("ON requires nonzero VALID_FOR_MS");
        }
    }

    private static void validatePeripheralStatus(PeripheralStatus status) {
        checkU8(status.actuatorId, "ACTUATOR_ID");
        checkU8(status.requestedState, "REQUESTED_STATE");
        checkU8(status.outputState, "OUTPUT_STATE");
        checkU8(status.result, "RESULT");
        if (status.commandId == 0 ||
                status.actuatorId < ACTUATOR_MAIN_BRUSH ||
                status.actuatorId > ACTUATOR_VACUUM ||
                status.requestedState > ACTUATOR_ON ||
                (status.outputState != ACTUATOR_OFF &&
                 status.outputState != ACTUATOR_ON &&
                 status.outputState != ACTUATOR_UNKNOWN) ||
                status.result < PERIPHERAL_RESULT_ACCEPTED ||
                status.result > PERIPHERAL_RESULT_FAILED) {
            throw new IllegalArgumentException("Invalid PERIPHERAL_STATUS fields");
        }
    }

    public static byte[] encodeMotionCommand(MotionCommand command) {
        if (command == null) throw new IllegalArgumentException("command == null");
        validateMotionCommand(command);
        byte[] out = new byte[HEADER_SIZE + MOTION_COMMAND_BODY_SIZE];
        writeHeader(out, TYPE_MOTION_COMMAND, MOTION_COMMAND_BODY_SIZE, command.messageId);
        int p = HEADER_SIZE;
        putU32(out, p, command.commandId); p += 4;
        putU8(out, p, command.commandCode); p += 1;
        putU8(out, p, command.commandFlags); p += 1;
        putU16(out, p, command.validForMs); p += 2;
        putU32(out, p, command.linearVelocityMmS); p += 4;
        putU32(out, p, command.angularVelocityMradS);
        return out;
    }

    public static MotionCommand decodeMotionCommand(byte[] payload) {
        requireHeader(payload, TYPE_MOTION_COMMAND, MOTION_COMMAND_BODY_SIZE);
        int p = HEADER_SIZE;
        MotionCommand command = new MotionCommand(
                readU32(payload, 8), readU32(payload, p), readU8(payload, p + 4),
                readU8(payload, p + 5), readU16(payload, p + 6),
                readU32(payload, p + 8), readU32(payload, p + 12));
        validateMotionCommand(command);
        return command;
    }

    public static byte[] encodeMotionStatus(MotionStatus status) {
        if (status == null) throw new IllegalArgumentException("status == null");
        validateMotionStatus(status);
        byte[] out = new byte[HEADER_SIZE + MOTION_STATUS_BODY_SIZE];
        writeHeader(out, TYPE_MOTION_STATUS, MOTION_STATUS_BODY_SIZE, status.messageId);
        int p = HEADER_SIZE;
        putU32(out, p, status.inReplyToMessageId); p += 4;
        putU32(out, p, status.commandId); p += 4;
        putU8(out, p, status.commandResult); p += 1;
        putU8(out, p, status.motionState); p += 1;
        putU16(out, p, status.statusFlags); p += 2;
        putU32(out, p, status.activeCommandId); p += 4;
        putU32(out, p, status.faultFlags);
        return out;
    }

    public static MotionStatus decodeMotionStatus(byte[] payload) {
        requireHeader(payload, TYPE_MOTION_STATUS, MOTION_STATUS_BODY_SIZE);
        int p = HEADER_SIZE;
        MotionStatus status = new MotionStatus(
                readU32(payload, 8), readU32(payload, p), readU32(payload, p + 4),
                readU8(payload, p + 8), readU8(payload, p + 9),
                readU16(payload, p + 10), readU32(payload, p + 12),
                readU32(payload, p + 16));
        validateMotionStatus(status);
        return status;
    }

    /**
     * Decodes a MOTION_STATUS response and verifies that it belongs to the
     * application request currently being completed. IDs are compared as
     * their raw u32 bit patterns; Java signed-int representation is irrelevant.
     */
    public static MotionStatus decodeMotionStatus(byte[] payload,
                                                  int expectedInReplyToMessageId,
                                                  int expectedCommandId) {
        MotionStatus status = decodeMotionStatus(payload);
        if (status.inReplyToMessageId != expectedInReplyToMessageId) {
            throw new IllegalArgumentException("MOTION_STATUS IN_REPLY_TO_MESSAGE_ID mismatch");
        }
        if (status.commandId != expectedCommandId) {
            throw new IllegalArgumentException("MOTION_STATUS COMMAND_ID mismatch");
        }
        return status;
    }

    public static byte[] encodeHeartbeat(Heartbeat heartbeat) {
        if (heartbeat == null) throw new IllegalArgumentException("heartbeat == null");
        checkU8(heartbeat.androidState, "ANDROID_STATE");
        checkU8(heartbeat.flags, "FLAGS");
        byte[] out = new byte[HEADER_SIZE + HEARTBEAT_BODY_SIZE];
        writeHeader(out, TYPE_HEARTBEAT, HEARTBEAT_BODY_SIZE, heartbeat.messageId);
        int p = HEADER_SIZE;
        putU32(out, p, heartbeat.heartbeatCounter); p += 4;
        putU8(out, p, heartbeat.androidState); p += 1;
        putU8(out, p, heartbeat.flags); p += 1;
        putU16(out, p, 0);
        return out;
    }

    public static Heartbeat decodeHeartbeat(byte[] payload) {
        requireHeader(payload, TYPE_HEARTBEAT, HEARTBEAT_BODY_SIZE);
        int p = HEADER_SIZE;
        if (readU16(payload, p + 6) != 0) {
            throw new IllegalArgumentException("HEARTBEAT RESERVED must be zero");
        }
        return new Heartbeat(readU32(payload, 8), readU32(payload, p),
                readU8(payload, p + 4), readU8(payload, p + 5));
    }

    private static void validateMotionCommand(MotionCommand c) {
        checkU8(c.commandCode, "COMMAND_CODE");
        checkU8(c.commandFlags, "COMMAND_FLAGS");
        checkU16(c.validForMs, "VALID_FOR_MS");
        if (c.commandCode == COMMAND_SET_MOTION) {
            if (c.validForMs == 0) {
                throw new IllegalArgumentException("SET_MOTION requires nonzero VALID_FOR_MS");
            }
            return;
        }
        if (c.commandCode == COMMAND_STOP) {
            if (c.validForMs != 0 || c.linearVelocityMmS != 0
                    || c.angularVelocityMradS != 0) {
                throw new IllegalArgumentException(
                        "STOP requires VALID_FOR_MS and both velocities to be zero");
            }
            return;
        }
        throw new IllegalArgumentException("Unsupported COMMAND_CODE");
    }

    private static void validateMotionStatus(MotionStatus s) {
        checkU8(s.commandResult, "COMMAND_RESULT");
        checkU8(s.motionState, "MOTION_STATE");
        checkU16(s.statusFlags, "STATUS_FLAGS");
        if (s.commandResult > COMMAND_RESULT_REJECTED_INTERLOCK) {
            throw new IllegalArgumentException("Unsupported COMMAND_RESULT");
        }
        if (s.motionState > STATE_FAULT) {
            throw new IllegalArgumentException("Unsupported MOTION_STATE");
        }
        if (s.commandResult == COMMAND_RESULT_NONE && s.commandId != 0) {
            throw new IllegalArgumentException("COMMAND_ID must be zero when COMMAND_RESULT is NONE");
        }
        if (s.commandResult != COMMAND_RESULT_NONE && s.commandId == 0) {
            throw new IllegalArgumentException("COMMAND_ID must be nonzero for a command result");
        }
    }

    private static void requireHeader(byte[] payload, int expectedType, int bodySize) {
        if (payload == null) throw new IllegalArgumentException("payload == null");
        if (payload.length != HEADER_SIZE + bodySize) {
            throw new IllegalArgumentException("Unexpected application message length");
        }
        if ((payload[0] & 0xFF) != RobotMotionPayloadV1.SCHEMA_VERSION) {
            throw new IllegalArgumentException("Unsupported application schema version");
        }
        if ((payload[1] & 0xFF) != expectedType) {
            throw new IllegalArgumentException("Unexpected application message type");
        }
        if (readU16(payload, 2) != 0 || readU16(payload, 6) != 0) {
            throw new IllegalArgumentException("Application header reserved fields must be zero");
        }
        if (readU16(payload, 4) != bodySize || payload.length > MAX_MESSAGE_SIZE) {
            throw new IllegalArgumentException("Invalid application body length");
        }
    }

    private static void writeHeader(byte[] out, int type, int bodySize, int messageId) {
        out[0] = (byte) RobotMotionPayloadV1.SCHEMA_VERSION;
        out[1] = (byte) type;
        putU16(out, 2, 0);
        putU16(out, 4, bodySize);
        putU16(out, 6, 0);
        putU32(out, 8, messageId);
    }

    private static void checkU8(int value, String field) {
        if (value < 0 || value > 0xFF) {
            throw new IllegalArgumentException(field + " out of u8 range");
        }
    }

    private static void checkU16(int value, String field) {
        if (value < 0 || value > 0xFFFF) {
            throw new IllegalArgumentException(field + " out of u16 range");
        }
    }

    private static int readU8(byte[] b, int p) { return b[p] & 0xFF; }
    private static int readU16(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8);
    }
    private static int readU32(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8)
                | ((b[p + 2] & 0xFF) << 16) | ((b[p + 3] & 0xFF) << 24);
    }
    private static void putU8(byte[] b, int p, int value) {
        checkU8(value, "u8");
        b[p] = (byte) value;
    }
    private static void putU16(byte[] b, int p, int value) {
        checkU16(value, "u16");
        b[p] = (byte) value;
        b[p + 1] = (byte) (value >>> 8);
    }
    private static void putU32(byte[] b, int p, int value) {
        b[p] = (byte) value;
        b[p + 1] = (byte) (value >>> 8);
        b[p + 2] = (byte) (value >>> 16);
        b[p + 3] = (byte) (value >>> 24);
    }
}

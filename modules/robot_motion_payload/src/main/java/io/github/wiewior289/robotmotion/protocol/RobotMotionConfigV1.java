package io.github.wiewior289.robotmotion.protocol;

/** Additive temporary detector configuration payload carried inside CZAR V1. */
public final class RobotMotionConfigV1 {
    public static final int TYPE_CONFIG_COMMAND = 0x30;
    public static final int TYPE_CONFIG_RESPONSE = 0x31;
    public static final int CMD_SET = 0x01;
    public static final int CMD_GET = 0x02;
    public static final int STATUS_OK = 0x00;
    public static final int STATUS_BAD_COMMAND = 0x01;
    public static final int STATUS_BAD_VALUE = 0x02;
    public static final int STATUS_BAD_LENGTH = 0x03;
    public static final int BODY_SIZE = 50;
    public static final int WIRE_SIZE = RobotMotionPayloadV1.MESSAGE_HEADER_SIZE + BODY_SIZE;

    private RobotMotionConfigV1() { }

    public static final class Config {
        public final int configId;
        public final float[] axisThresholdMps2;
        public final float[] axisRearmMps2;
        public final float impactThresholdMps2;
        public final float impactRearmMps2;
        public final float tiltThresholdDeg;
        public final int baselineWindowSamples;
        public final int triggerSamples;
        public final int rearmSamples;
        public final int cooldownMs;

        public Config(int configId, float[] thresholds, float[] rearm,
                      float impactThreshold, float impactRearm, float tiltDeg,
                      int baselineWindow, int triggerSamples,
                      int rearmSamples, int cooldownMs) {
            if (thresholds == null || thresholds.length != 3
                    || rearm == null || rearm.length != 3) {
                throw new IllegalArgumentException("Expected 3 axis thresholds and rearm values");
            }
            this.configId = configId;
            this.axisThresholdMps2 = thresholds.clone();
            this.axisRearmMps2 = rearm.clone();
            this.impactThresholdMps2 = impactThreshold;
            this.impactRearmMps2 = impactRearm;
            this.tiltThresholdDeg = tiltDeg;
            this.baselineWindowSamples = baselineWindow;
            this.triggerSamples = triggerSamples;
            this.rearmSamples = rearmSamples;
            this.cooldownMs = cooldownMs;
            validate(this);
        }

        public static Config defaults() {
            return new Config(1, new float[] {3.0f, 3.0f, 4.0f},
                    new float[] {1.5f, 1.5f, 2.0f},
                    12.0f, 6.0f, 25.0f, 10, 2, 10, 250);
        }

        public Config withId(int newId) {
            return new Config(newId, axisThresholdMps2, axisRearmMps2,
                    impactThresholdMps2, impactRearmMps2, tiltThresholdDeg,
                    baselineWindowSamples, triggerSamples, rearmSamples, cooldownMs);
        }
    }

    public static final class Response {
        public final int messageId;
        public final int command;
        public final int status;
        public final Config config;

        private Response(int messageId, int command, int status, Config config) {
            this.messageId = messageId;
            this.command = command;
            this.status = status;
            this.config = config;
        }

        public boolean isOk() {
            return status == STATUS_OK && config != null;
        }
    }

    public static byte[] encodeGet(int messageId) {
        byte[] out = new byte[WIRE_SIZE];
        writeHeader(out, TYPE_CONFIG_COMMAND, messageId);
        out[12] = (byte) CMD_GET;
        return out;
    }

    public static byte[] encodeSet(int messageId, Config config) {
        if (config == null) throw new IllegalArgumentException("config == null");
        validate(config);
        byte[] out = new byte[WIRE_SIZE];
        writeHeader(out, TYPE_CONFIG_COMMAND, messageId);
        out[12] = (byte) CMD_SET;
        out[13] = 0;
        putU32(out, 14, config.configId);
        int p = 18;
        for (float value : config.axisThresholdMps2) {
            putF32(out, p, value); p += 4;
        }
        for (float value : config.axisRearmMps2) {
            putF32(out, p, value); p += 4;
        }
        putF32(out, p, config.impactThresholdMps2); p += 4;
        putF32(out, p, config.impactRearmMps2); p += 4;
        putF32(out, p, config.tiltThresholdDeg); p += 4;
        putU16(out, p, config.baselineWindowSamples); p += 2;
        putU16(out, p, config.triggerSamples); p += 2;
        putU16(out, p, config.rearmSamples); p += 2;
        putU16(out, p, config.cooldownMs);
        return out;
    }

    public static Response decodeResponse(byte[] payload) {
        if (payload == null || payload.length != WIRE_SIZE) {
            throw new IllegalArgumentException("CONFIG_RESPONSE must be exactly " + WIRE_SIZE + " bytes");
        }
        if ((payload[0] & 0xFF) != RobotMotionPayloadV1.SCHEMA_VERSION
                || (payload[1] & 0xFF) != TYPE_CONFIG_RESPONSE) {
            throw new IllegalArgumentException("Unexpected CONFIG_RESPONSE schema/type");
        }
        if (getU16(payload, 2) != 0 || getU16(payload, 6) != 0
                || getU16(payload, 4) != BODY_SIZE) {
            throw new IllegalArgumentException("Invalid CONFIG_RESPONSE header");
        }
        int messageId = getI32(payload, 8);
        int command = payload[12] & 0xFF;
        int status = payload[13] & 0xFF;
        if (command != CMD_SET && command != CMD_GET) {
            throw new IllegalArgumentException("Unknown CONFIG_RESPONSE command=" + command);
        }
        if (status != STATUS_OK) {
            if (status > STATUS_BAD_LENGTH) {
                throw new IllegalArgumentException("Unknown CONFIG_RESPONSE status=" + status);
            }
            return new Response(messageId, command, status, null);
        }

        int p = 14;
        int configId = getI32(payload, p); p += 4;
        float[] thresholds = new float[3];
        float[] rearm = new float[3];
        for (int i = 0; i < 3; i++, p += 4) thresholds[i] = getF32(payload, p);
        for (int i = 0; i < 3; i++, p += 4) rearm[i] = getF32(payload, p);
        float impact = getF32(payload, p); p += 4;
        float impactRearm = getF32(payload, p); p += 4;
        float tilt = getF32(payload, p); p += 4;
        int baseline = getU16(payload, p); p += 2;
        int trigger = getU16(payload, p); p += 2;
        int rearmSamples = getU16(payload, p); p += 2;
        int cooldown = getU16(payload, p);

        Config config = new Config(configId, thresholds, rearm, impact,
                impactRearm, tilt, baseline, trigger, rearmSamples, cooldown);
        return new Response(messageId, command, status, config);
    }

    public static void validate(Config c) {
        if (c == null) throw new IllegalArgumentException("config == null");
        for (int i = 0; i < 3; i++) {
            float t = c.axisThresholdMps2[i];
            float r = c.axisRearmMps2[i];
            if (!Float.isFinite(t) || t <= 0.0f || t > 100.0f
                    || !Float.isFinite(r) || r < 0.0f || r >= t) {
                throw new IllegalArgumentException("Invalid axis threshold/rearm at index " + i);
            }
        }
        if (!Float.isFinite(c.impactThresholdMps2) || c.impactThresholdMps2 <= 0.0f
                || c.impactThresholdMps2 > 150.0f
                || !Float.isFinite(c.impactRearmMps2) || c.impactRearmMps2 < 0.0f
                || c.impactRearmMps2 >= c.impactThresholdMps2
                || !Float.isFinite(c.tiltThresholdDeg) || c.tiltThresholdDeg < 1.0f
                || c.tiltThresholdDeg > 180.0f
                || c.baselineWindowSamples < 3 || c.baselineWindowSamples > 64
                || c.triggerSamples < 1 || c.triggerSamples > 20
                || c.rearmSamples < 1 || c.rearmSamples > 100
                || c.cooldownMs < 0 || c.cooldownMs > 10000) {
            throw new IllegalArgumentException("Invalid motion configuration field");
        }
    }

    private static void writeHeader(byte[] out, int type, int messageId) {
        out[0] = (byte) RobotMotionPayloadV1.SCHEMA_VERSION;
        out[1] = (byte) type;
        putU16(out, 2, 0);
        putU16(out, 4, BODY_SIZE);
        putU16(out, 6, 0);
        putU32(out, 8, messageId);
    }
    private static void putF32(byte[] out, int p, float v) {
        putU32(out, p, Float.floatToRawIntBits(v));
    }
    private static void putU16(byte[] out, int p, int v) {
        out[p] = (byte) v; out[p + 1] = (byte) (v >>> 8);
    }
    private static void putU32(byte[] out, int p, int v) {
        out[p] = (byte) v; out[p + 1] = (byte) (v >>> 8);
        out[p + 2] = (byte) (v >>> 16); out[p + 3] = (byte) (v >>> 24);
    }
    private static int getU16(byte[] in, int p) {
        return (in[p] & 0xFF) | ((in[p + 1] & 0xFF) << 8);
    }
    private static int getI32(byte[] in, int p) {
        return (in[p] & 0xFF) | ((in[p + 1] & 0xFF) << 8)
                | ((in[p + 2] & 0xFF) << 16) | ((in[p + 3] & 0xFF) << 24);
    }
    private static float getF32(byte[] in, int p) {
        return Float.intBitsToFloat(getI32(in, p));
    }
}

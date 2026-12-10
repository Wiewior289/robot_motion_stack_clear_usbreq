package io.github.wiewior289.robotmotion.protocol;

import java.util.Locale;

/**
 * Periodic diagnostic envelope for adaptive detector V2.
 * Its first 44 body bytes are byte-for-byte the MOTION_RESULT_V2 body, so the
 * event decision and trigger metadata remain present in every diagnostic response.
 */
public final class RobotMotionDiagnosticV1 {
    public static final int MESSAGE_TYPE = 0x33;
    public static final int BODY_SIZE = 92;

    public static final int STATE_LATCHED = 0x01;
    public static final int STATE_TILT_ACTIVE = 0x02;
    public static final int STATE_REFERENCE_VALID = 0x04;
    public static final int STATE_BASELINE_READY = 0x08;
    public static final int STATE_ROTATION_VALID = 0x10;
    public static final int STATE_COOLDOWN_ACTIVE = 0x20;
    public static final int STATE_ACCEL_VALID = 0x40;
    public static final int STATE_GRAVITY_REFERENCE_VALID = 0x80;

    public static final int BLOCK_AXIS_X = 0x01;
    public static final int BLOCK_AXIS_Y = 0x02;
    public static final int BLOCK_AXIS_Z = 0x04;
    public static final int BLOCK_IMPACT = 0x08;
    public static final int BLOCK_TILT = 0x10;
    public static final int BLOCK_COOLDOWN = 0x20;
    public static final int BLOCK_RELEASE_DIRECTION = 0x40;

    public static final int CANDIDATE_AXIS_X = 0x01;
    public static final int CANDIDATE_AXIS_Y = 0x02;
    public static final int CANDIDATE_AXIS_Z = 0x04;
    public static final int CANDIDATE_IMPACT = 0x08;

    public final RobotMotionResultV2 motionResult;
    public final int lastAccelSampleSequence;
    public final int lastRotationSampleSequence;
    public final float[] baseline;
    public final float[] residual;
    public final float tiltReferenceDotAbs;
    public final int rearmCount;
    public final int cooldownRemainingMs;
    public final int[] axisTriggerCount;
    public final int impactTriggerCount;
    public final int stateFlags;
    public final int rearmBlockMask;
    public final int candidateMask;
    public final int historyCount;

    private RobotMotionDiagnosticV1(RobotMotionResultV2 motionResult,
            int lastAccelSampleSequence, int lastRotationSampleSequence,
            float[] baseline, float[] residual, float tiltReferenceDotAbs,
            int rearmCount, int cooldownRemainingMs, int[] axisTriggerCount,
            int impactTriggerCount, int stateFlags, int rearmBlockMask,
            int candidateMask, int historyCount) {
        this.motionResult = motionResult;
        this.lastAccelSampleSequence = lastAccelSampleSequence;
        this.lastRotationSampleSequence = lastRotationSampleSequence;
        this.baseline = baseline.clone();
        this.residual = residual.clone();
        this.tiltReferenceDotAbs = tiltReferenceDotAbs;
        this.rearmCount = rearmCount;
        this.cooldownRemainingMs = cooldownRemainingMs;
        this.axisTriggerCount = axisTriggerCount.clone();
        this.impactTriggerCount = impactTriggerCount;
        this.stateFlags = stateFlags;
        this.rearmBlockMask = rearmBlockMask;
        this.candidateMask = candidateMask;
        this.historyCount = historyCount;
    }

    public static RobotMotionDiagnosticV1 decode(byte[] payload) {
        int header = RobotMotionPayloadV1.MESSAGE_HEADER_SIZE;
        if (payload == null || payload.length != header + BODY_SIZE) {
            throw new IllegalArgumentException("MOTION_RESULT_V2_DIAGNOSTIC length mismatch");
        }
        if ((payload[0] & 0xFF) != RobotMotionPayloadV1.SCHEMA_VERSION
                || (payload[1] & 0xFF) != MESSAGE_TYPE
                || u16(payload, 2) != 0 || u16(payload, 4) != BODY_SIZE
                || u16(payload, 6) != 0) {
            throw new IllegalArgumentException("Invalid MOTION_RESULT_V2_DIAGNOSTIC header");
        }

        // Re-label and decode the unmodified V2 result prefix with its canonical validator.
        byte[] base = new byte[header + RobotMotionResultV2.BODY_SIZE];
        System.arraycopy(payload, 0, base, 0, base.length);
        base[1] = (byte) RobotMotionResultV2.MESSAGE_TYPE;
        put16(base, 4, RobotMotionResultV2.BODY_SIZE);
        RobotMotionResultV2 result = RobotMotionResultV2.decode(base);

        int p = header + RobotMotionResultV2.BODY_SIZE;
        int accelSequence = i32(payload, p); p += 4;
        int rotationSequence = i32(payload, p); p += 4;
        float[] baseline = new float[3];
        float[] residual = new float[3];
        for (int i = 0; i < 3; i++, p += 4) baseline[i] = f32(payload, p);
        for (int i = 0; i < 3; i++, p += 4) residual[i] = f32(payload, p);
        float dot = f32(payload, p); p += 4;
        int rearm = u16(payload, p); p += 2;
        int cooldown = u16(payload, p); p += 2;
        int[] axisCount = new int[] {
                payload[p++] & 0xFF, payload[p++] & 0xFF, payload[p++] & 0xFF
        };
        int impactCount = payload[p++] & 0xFF;
        int flags = payload[p++] & 0xFF;
        int blockMask = payload[p++] & 0xFF;
        int candidateMask = payload[p++] & 0xFF;
        int historyCount = payload[p] & 0xFF;

        if (!Float.isFinite(dot) || dot < 0.0f
                || (flags & ~0xFF) != 0
                || (blockMask & ~0x7F) != 0
                || (candidateMask & ~0x0F) != 0
                || historyCount > 64
                || (((flags & STATE_COOLDOWN_ACTIVE) != 0)
                    != ((blockMask & BLOCK_COOLDOWN) != 0))
                || (((flags & STATE_COOLDOWN_ACTIVE) != 0) != (cooldown > 0))) {
            throw new IllegalArgumentException("Invalid detector diagnostic state");
        }
        for (int i = 0; i < 3; i++) {
            if (!Float.isFinite(baseline[i]) || !Float.isFinite(residual[i])) {
                throw new IllegalArgumentException("Non-finite detector diagnostic vector");
            }
        }

        return new RobotMotionDiagnosticV1(result, accelSequence, rotationSequence,
                baseline, residual, dot, rearm, cooldown, axisCount, impactCount,
                flags, blockMask, candidateMask, historyCount);
    }

    public String describe() {
        String tilt = "n/a";
        if (hasState(STATE_REFERENCE_VALID) && hasState(STATE_ROTATION_VALID)) {
            double dot = Math.min(1.0, Math.max(0.0, tiltReferenceDotAbs));
            double angle = Math.toDegrees(2.0 * Math.acos(dot));
            tilt = String.format(Locale.US, "%.1f°", angle);
        }
        return "DIAG A/R seq=" + Integer.toUnsignedString(lastAccelSampleSequence)
                + "/" + Integer.toUnsignedString(lastRotationSampleSequence)
                + " base=" + vector(baseline) + " residual=" + vector(residual)
                + " tilt=" + tilt
                + " rearm=" + rearmCount + " block=" + maskNames(rearmBlockMask, true)
                + " candidate=" + maskNames(candidateMask, false)
                + " latch=" + hasState(STATE_LATCHED)
                + " gravity_ref=" + hasState(STATE_GRAVITY_REFERENCE_VALID)
                + " history=" + historyCount
                + (cooldownRemainingMs > 0 ? " cooldown_ms=" + cooldownRemainingMs : "");
    }

    public String toCsvDetail() {
        return "diag=1;accel_seq=" + Integer.toUnsignedString(lastAccelSampleSequence)
                + ";rotation_seq=" + Integer.toUnsignedString(lastRotationSampleSequence)
                + ";baseline=" + vector(baseline)
                + ";residual=" + vector(residual)
                + ";tilt_dot_abs=" + Float.toString(tiltReferenceDotAbs)
                + ";state=0x" + Integer.toHexString(stateFlags)
                + ";rearm_count=" + rearmCount
                + ";cooldown_remaining_ms=" + cooldownRemainingMs
                + ";rearm_block_mask=0x" + Integer.toHexString(rearmBlockMask)
                + ";candidate_mask=0x" + Integer.toHexString(candidateMask)
                + ";axis_trigger_count=" + axisTriggerCount[0] + "/"
                + axisTriggerCount[1] + "/" + axisTriggerCount[2]
                + ";impact_trigger_count=" + impactTriggerCount
                + ";history_count=" + historyCount;
    }

    private boolean hasState(int mask) {
        return (stateFlags & mask) != 0;
    }

    private static String vector(float[] v) {
        return String.format(Locale.US, "[%.3f %.3f %.3f]", v[0], v[1], v[2]);
    }

    private static String maskNames(int mask, boolean includeTiltCooldown) {
        StringBuilder out = new StringBuilder();
        if ((mask & BLOCK_AXIS_X) != 0) out.append("X|");
        if ((mask & BLOCK_AXIS_Y) != 0) out.append("Y|");
        if ((mask & BLOCK_AXIS_Z) != 0) out.append("Z|");
        if ((mask & BLOCK_IMPACT) != 0) out.append("IMPACT|");
        if (includeTiltCooldown && (mask & BLOCK_TILT) != 0) out.append("TILT|");
        if (includeTiltCooldown && (mask & BLOCK_COOLDOWN) != 0) out.append("COOLDOWN|");
        if ((mask & BLOCK_RELEASE_DIRECTION) != 0) out.append("WAIT_RELEASE_DIR|");
        if (out.length() == 0) return "-";
        return out.substring(0, out.length() - 1);
    }

    private static int u16(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8);
    }

    private static int i32(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8)
                | ((b[p + 2] & 0xFF) << 16) | ((b[p + 3] & 0xFF) << 24);
    }

    private static float f32(byte[] b, int p) {
        return Float.intBitsToFloat(i32(b, p));
    }

    private static void put16(byte[] b, int p, int value) {
        b[p] = (byte) value;
        b[p + 1] = (byte) (value >>> 8);
    }
}

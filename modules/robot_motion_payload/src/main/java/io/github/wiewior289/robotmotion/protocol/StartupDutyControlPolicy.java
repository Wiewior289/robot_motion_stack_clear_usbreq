package io.github.wiewior289.robotmotion.protocol;

/** Pure decision policy for exposing temporary startup-duty controls in the Android UI. */
public final class StartupDutyControlPolicy {
    private StartupDutyControlPolicy() { }

    public static boolean canEdit(boolean connected, boolean controllerStateKnown,
            int benchControllerState, int latestMotionState, int armed,
            int faultFlags, boolean requestPending) {
        return connected && controllerStateKnown && !requestPending
                && benchControllerState == TractionStartupDutyV1.STATE_SAFE_STANDBY
                && latestMotionState == TractionStartupDutyV1.STATE_SAFE_STANDBY
                && armed == 0 && faultFlags == 0;
    }
}

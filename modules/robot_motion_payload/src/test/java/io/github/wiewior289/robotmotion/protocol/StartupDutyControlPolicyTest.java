package io.github.wiewior289.robotmotion.protocol;

import static org.junit.Assert.*;
import org.junit.Test;

public class StartupDutyControlPolicyTest {
    @Test public void allowsOnlyConfirmedDisarmedSafeStandby() {
        assertTrue(StartupDutyControlPolicy.canEdit(true,true,0,0,0,0,false));
    }
    @Test public void blocksUnknownDisconnectedArmedMovingFaultedOrPending() {
        assertFalse(StartupDutyControlPolicy.canEdit(false,true,0,0,0,0,false));
        assertFalse(StartupDutyControlPolicy.canEdit(true,false,0,0,0,0,false));
        assertFalse(StartupDutyControlPolicy.canEdit(true,true,0,0,1,0,false));
        assertFalse(StartupDutyControlPolicy.canEdit(true,true,0,2,0,0,false));
        assertFalse(StartupDutyControlPolicy.canEdit(true,true,0,0,0,1,false));
        assertFalse(StartupDutyControlPolicy.canEdit(true,true,0,0,0,0,true));
        assertFalse(StartupDutyControlPolicy.canEdit(true,true,4,4,0,0,false));
    }
}

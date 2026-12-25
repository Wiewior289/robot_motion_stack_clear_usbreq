package io.github.wiewior289.robotmotion.protocol;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public class RobotControlPrioritySchedulerTest {
    @Test
    public void stopPreemptsQueuedControlAndTelemetryButNotAlreadyPolledWork() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(4, 2);

        scheduler.offerTelemetry(RobotControlPriorityScheduler.Kind.IMU_BATCH, "imu-1", 1L);
        scheduler.offerControl(RobotControlPriorityScheduler.Kind.SET_MOTION, "move-old", 2L);
        scheduler.offerControl(RobotControlPriorityScheduler.Kind.HEARTBEAT, "hb", 3L);

        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.STOP, "stop", 4L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.BLOCKED_BY_PENDING_STOP,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.SET_MOTION,
                        "move-after-stop-queued", 5L));

        RobotControlPriorityScheduler.Entry<String> first = scheduler.pollNext();
        assertNotNull(first);
        assertEquals(RobotControlPriorityScheduler.Kind.STOP, first.kind);
        assertEquals("stop", first.payload);

        RobotControlPriorityScheduler.Entry<String> second = scheduler.pollNext();
        assertNotNull(second);
        assertEquals(RobotControlPriorityScheduler.Kind.HEARTBEAT, second.kind);
        assertEquals("hb", second.payload);

        RobotControlPriorityScheduler.Entry<String> third = scheduler.pollNext();
        assertNotNull(third);
        assertEquals(RobotControlPriorityScheduler.Kind.IMU_BATCH, third.kind);
        assertEquals("imu-1", third.payload);
        assertNull(scheduler.pollNext());
    }

    @Test
    public void latestSetMotionAndHeartbeatReplaceOlderPendingItems() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(4, 1);

        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.SET_MOTION,
                        "move-1", 1L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.REPLACED_PENDING,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.SET_MOTION,
                        "move-2", 2L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.HEARTBEAT,
                        "hb-1", 3L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.REPLACED_PENDING,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.HEARTBEAT,
                        "hb-2", 4L));

        assertEquals("move-2", scheduler.pollNext().payload);
        assertEquals("hb-2", scheduler.pollNext().payload);
    }

    @Test
    public void telemetryDropsOldestWhenBoundedQueueIsFull() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(2, 1);

        assertNull(scheduler.offerTelemetry(
                RobotControlPriorityScheduler.Kind.IMU_BATCH, "batch-1", 10L));
        RobotControlPriorityScheduler.Entry<String> dropped = scheduler.offerTelemetry(
                RobotControlPriorityScheduler.Kind.IMU_BATCH, "batch-2", 20L);

        assertNotNull(dropped);
        assertEquals("batch-1", dropped.payload);
        assertEquals(1L, scheduler.telemetryDropCount());
        assertEquals("batch-2", scheduler.pollNext().payload);
    }

    @Test
    public void stopHasDedicatedSlotEvenWhenControlQueueIsFull() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(1, 1);

        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.HEARTBEAT,
                        "hb", 1L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.CONTROL_QUEUE_FULL,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.SET_MOTION,
                        "move", 2L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.STOP,
                        "stop", 3L));

        assertEquals("stop", scheduler.pollNext().payload);
        assertEquals("hb", scheduler.pollNext().payload);
    }

    @Test
    public void controlOnlyPollDoesNotConsumeTelemetry() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(2, 1);
        scheduler.offerTelemetry(RobotControlPriorityScheduler.Kind.IMU_BATCH, "imu", 1L);

        assertNull(scheduler.pollNextControl());
        assertEquals(1, scheduler.telemetryQueueSize());

        scheduler.offerControl(RobotControlPriorityScheduler.Kind.HEARTBEAT, "hb", 2L);
        assertEquals("hb", scheduler.pollNextControl().payload);
        assertEquals("imu", scheduler.pollNext().payload);
    }

    @Test
    public void stopCannotPreemptAnItemAlreadyTakenByTxOwner() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(2, 1);
        scheduler.offerTelemetry(RobotControlPriorityScheduler.Kind.IMU_BATCH, "in-flight", 1L);

        RobotControlPriorityScheduler.Entry<String> inFlight = scheduler.pollNext();
        scheduler.offerControl(RobotControlPriorityScheduler.Kind.STOP, "stop", 2L);

        assertEquals("in-flight", inFlight.payload);
        assertEquals("stop", scheduler.pollNext().payload);
    }


    @Test
    public void benchControlIsOrderedAndBlockedBehindPendingStop() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(4, 1);
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.BENCH_CONTROL,
                        "arm", 1L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.BENCH_CONTROL,
                        "disarm", 2L));
        assertEquals("arm", scheduler.pollNext().payload);
        assertEquals("disarm", scheduler.pollNext().payload);
        scheduler.offerControl(RobotControlPriorityScheduler.Kind.STOP, "stop", 3L);
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.BLOCKED_BY_PENDING_STOP,
                scheduler.offerControl(RobotControlPriorityScheduler.Kind.BENCH_CONTROL,
                        "arm-after-stop", 4L));
        assertEquals("stop", scheduler.pollNext().payload);
    }

    @Test
    public void startupDutyIsCoalescedAndBlockedByPendingStop() {
        RobotControlPriorityScheduler<String> s=new RobotControlPriorityScheduler<>(2,1);
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED,s.offerControl(RobotControlPriorityScheduler.Kind.TRACTION_STARTUP_DUTY,"200/200",1L));
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.REPLACED_PENDING,s.offerControl(RobotControlPriorityScheduler.Kind.TRACTION_STARTUP_DUTY,"250/875",2L));
        assertEquals("250/875",s.pollNextControl().payload);
        s.offerControl(RobotControlPriorityScheduler.Kind.TRACTION_STARTUP_DUTY,"300/700",3L);
        s.offerControl(RobotControlPriorityScheduler.Kind.STOP,"stop",4L);
        assertEquals(RobotControlPriorityScheduler.ControlOfferStatus.BLOCKED_BY_PENDING_STOP,s.offerControl(RobotControlPriorityScheduler.Kind.TRACTION_STARTUP_DUTY,"400/600",5L));
        assertEquals("stop",s.pollNext().payload);assertNull(s.pollNext());
    }

    @Test
    public void diagnosticIsCoalescedAndRunsAfterControlAndImuTelemetry() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(4, 2);
        scheduler.offerTelemetry(RobotControlPriorityScheduler.Kind.IMU_BATCH, "imu", 1L);
        assertNull(scheduler.offerDiagnostic("snapshot-1", 2L));
        assertNotNull(scheduler.offerDiagnostic("snapshot-2", 3L));
        scheduler.offerControl(RobotControlPriorityScheduler.Kind.HEARTBEAT, "hb", 4L);

        assertEquals("hb", scheduler.pollNext().payload);
        RobotControlPriorityScheduler.Entry<String> diagnostic = scheduler.pollNext();
        assertEquals(RobotControlPriorityScheduler.Kind.IMU_BATCH, diagnostic.kind);
        assertEquals("imu", diagnostic.payload);
        RobotControlPriorityScheduler.Entry<String> diagnosticAfterImu = scheduler.pollNext();
        assertEquals(RobotControlPriorityScheduler.Kind.MOTION_DIAGNOSTIC, diagnosticAfterImu.kind);
        assertEquals("snapshot-2", diagnosticAfterImu.payload);
        assertTrue(scheduler.isEmpty());
    }

    @Test
    public void serviceTimingAndMotionDiagnosticHaveIndependentCoalescedSlotsBelowImu() {
        RobotControlPriorityScheduler<String> scheduler =
                new RobotControlPriorityScheduler<>(4, 2);
        scheduler.offerTelemetry(RobotControlPriorityScheduler.Kind.IMU_BATCH, "imu", 1L);
        scheduler.offerServiceTiming("timing", 2L);
        scheduler.offerDiagnostic("motion-diag", 3L);
        assertEquals("imu", scheduler.pollNext().payload);
        RobotControlPriorityScheduler.Entry<String> timing = scheduler.pollNext();
        assertEquals(RobotControlPriorityScheduler.Kind.SERVICE_TIMING, timing.kind);
        assertEquals("timing", timing.payload);
        RobotControlPriorityScheduler.Entry<String> diagnostic = scheduler.pollNext();
        assertEquals(RobotControlPriorityScheduler.Kind.MOTION_DIAGNOSTIC, diagnostic.kind);
        assertEquals("motion-diag", diagnostic.payload);
        assertTrue(scheduler.isEmpty());
    }

}

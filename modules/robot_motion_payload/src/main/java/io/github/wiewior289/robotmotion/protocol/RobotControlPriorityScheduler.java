package io.github.wiewior289.robotmotion.protocol;

import java.util.ArrayDeque;
import java.util.Iterator;

/**
 * Bounded application-message scheduler for one USB TX owner.
 *
 * It prioritizes queued control work over telemetry. It never interrupts an item
 * already removed by the TX owner or a USB transfer already in flight.
 */
public final class RobotControlPriorityScheduler<T> {
    public enum Kind {
        STOP,
        SET_MOTION,
        HEARTBEAT,
        IMU_BATCH,
        VISION_EVENT,
        SERVICE_TIMING,
        MOTION_DIAGNOSTIC,
        BENCH_CONTROL,
        TRACTION_STARTUP_DUTY
    }

    public enum ControlOfferStatus {
        ACCEPTED,
        REPLACED_PENDING,
        BLOCKED_BY_PENDING_STOP,
        CONTROL_QUEUE_FULL
    }

    public static final class Entry<T> {
        public final Kind kind;
        public final T payload;
        public final long enqueuedAtNs;

        private Entry(Kind kind, T payload, long enqueuedAtNs) {
            this.kind = kind;
            this.payload = payload;
            this.enqueuedAtNs = enqueuedAtNs;
        }
    }

    private final int controlCapacity;
    private final int telemetryCapacity;
    private final ArrayDeque<Entry<T>> controlQueue = new ArrayDeque<>();
    private final ArrayDeque<Entry<T>> telemetryQueue = new ArrayDeque<>();
    private Entry<T> diagnosticRequest;
    private Entry<T> serviceTimingRequest;
    private Entry<T> pendingStop;
    private long telemetryDropCount;

    public RobotControlPriorityScheduler(int controlCapacity, int telemetryCapacity) {
        if (controlCapacity < 1 || telemetryCapacity < 1) {
            throw new IllegalArgumentException("Queue capacities must be positive");
        }
        this.controlCapacity = controlCapacity;
        this.telemetryCapacity = telemetryCapacity;
    }

    /**
     * Offers P0/P1 control work. STOP has a dedicated slot and always preempts
     * queued SET_MOTION work. A SET_MOTION cannot pass a STOP that is still pending.
     */
    public synchronized ControlOfferStatus offerControl(
            Kind kind, T payload, long enqueuedAtNs) {
        if (payload == null) throw new IllegalArgumentException("payload == null");
        if (kind == Kind.STOP) {
            removeQueuedKind(Kind.SET_MOTION);
            removeQueuedKind(Kind.TRACTION_STARTUP_DUTY);
            boolean replaced = pendingStop != null;
            pendingStop = new Entry<>(kind, payload, enqueuedAtNs);
            notifyAll();
            return replaced ? ControlOfferStatus.REPLACED_PENDING
                    : ControlOfferStatus.ACCEPTED;
        }
        if (kind == Kind.BENCH_CONTROL || kind == Kind.TRACTION_STARTUP_DUTY) {
            if (pendingStop != null) return ControlOfferStatus.BLOCKED_BY_PENDING_STOP;
            boolean replaced = kind == Kind.TRACTION_STARTUP_DUTY
                    && removeQueuedKind(Kind.TRACTION_STARTUP_DUTY);
            if (!replaced && controlQueue.size() >= controlCapacity) return ControlOfferStatus.CONTROL_QUEUE_FULL;
            controlQueue.addLast(new Entry<>(kind, payload, enqueuedAtNs));
            notifyAll();
            return replaced ? ControlOfferStatus.REPLACED_PENDING : ControlOfferStatus.ACCEPTED;
        }
        if (kind != Kind.SET_MOTION && kind != Kind.HEARTBEAT) {
            throw new IllegalArgumentException("Not a control message kind: " + kind);
        }
        if (kind == Kind.SET_MOTION && pendingStop != null) {
            return ControlOfferStatus.BLOCKED_BY_PENDING_STOP;
        }

        boolean replaced = removeQueuedKind(kind);
        if (!replaced && controlQueue.size() >= controlCapacity) {
            return ControlOfferStatus.CONTROL_QUEUE_FULL;
        }
        controlQueue.addLast(new Entry<>(kind, payload, enqueuedAtNs));
        notifyAll();
        return replaced ? ControlOfferStatus.REPLACED_PENDING
                : ControlOfferStatus.ACCEPTED;
    }

    /**
     * Offers P2 telemetry. If full, the oldest queued telemetry item is dropped
     * so the newest observation remains available to the TX owner.
     *
     * @return the dropped entry, or null when no item had to be dropped.
     */
    public synchronized Entry<T> offerTelemetry(
            Kind kind, T payload, long enqueuedAtNs) {
        if (payload == null) throw new IllegalArgumentException("payload == null");
        if (kind != Kind.IMU_BATCH && kind != Kind.VISION_EVENT) {
            throw new IllegalArgumentException("Not a telemetry message kind: " + kind);
        }
        Entry<T> dropped = null;
        if (telemetryQueue.size() >= telemetryCapacity) {
            dropped = telemetryQueue.removeFirst();
            telemetryDropCount++;
        }
        telemetryQueue.addLast(new Entry<>(kind, payload, enqueuedAtNs));
        notifyAll();
        return dropped;
    }

    /** Returns queued P0/P1 control work without consuming lower-priority telemetry. */
    public synchronized Entry<T> pollNextControl() {
        if (pendingStop != null) {
            Entry<T> result = pendingStop;
            pendingStop = null;
            return result;
        }
        return controlQueue.pollFirst();
    }

    /** Offers one coalesced diagnostic request below control and IMU telemetry. */
    public synchronized Entry<T> offerDiagnostic(T payload, long enqueuedAtNs) {
        if (payload == null) throw new IllegalArgumentException("payload == null");
        Entry<T> replaced = diagnosticRequest;
        diagnosticRequest = new Entry<>(Kind.MOTION_DIAGNOSTIC, payload, enqueuedAtNs);
        notifyAll();
        return replaced;
    }

    /** Offers one coalesced SERVICE_TIMING request in the low-priority diagnostic lane. */
    public synchronized Entry<T> offerServiceTiming(T payload, long enqueuedAtNs) {
        if (payload == null) throw new IllegalArgumentException("payload == null");
        Entry<T> replaced = serviceTimingRequest;
        serviceTimingRequest = new Entry<>(Kind.SERVICE_TIMING, payload, enqueuedAtNs);
        notifyAll();
        return replaced;
    }

    /** Returns the next item immediately, or null when all queues are empty. */
    public synchronized Entry<T> pollNext() {
        if (pendingStop != null) {
            Entry<T> result = pendingStop;
            pendingStop = null;
            return result;
        }
        Entry<T> control = controlQueue.pollFirst();
        if (control != null) return control;
        Entry<T> telemetry = telemetryQueue.pollFirst();
        if (telemetry != null) return telemetry;
        if (serviceTimingRequest != null) {
            Entry<T> result = serviceTimingRequest;
            serviceTimingRequest = null;
            return result;
        }
        if (diagnosticRequest != null) {
            Entry<T> result = diagnosticRequest;
            diagnosticRequest = null;
            return result;
        }
        return null;
    }

    /**
     * Waits for the next item. The caller remains the sole TX owner; this method
     * only arbitrates already queued application messages.
     */
    public synchronized Entry<T> takeNext(long timeoutMs) throws InterruptedException {
        if (timeoutMs < 0L) throw new IllegalArgumentException("timeoutMs < 0");
        long deadlineNs = System.nanoTime() + timeoutMs * 1_000_000L;
        while (isEmptyLocked()) {
            if (timeoutMs == 0L) return null;
            long remainingNs = deadlineNs - System.nanoTime();
            if (remainingNs <= 0L) return null;
            long waitMs = Math.max(1L, (remainingNs + 999_999L) / 1_000_000L);
            wait(waitMs);
        }
        return pollNext();
    }

    public synchronized boolean isEmpty() {
        return isEmptyLocked();
    }

    public synchronized int controlQueueSize() {
        return controlQueue.size() + (pendingStop != null ? 1 : 0);
    }

    public synchronized int telemetryQueueSize() {
        return telemetryQueue.size();
    }

    public synchronized long telemetryDropCount() {
        return telemetryDropCount;
    }

    public synchronized void clear() {
        pendingStop = null;
        diagnosticRequest = null;
        serviceTimingRequest = null;
        controlQueue.clear();
        telemetryQueue.clear();
        notifyAll();
    }

    public synchronized void resetTelemetryDropCount() {
        telemetryDropCount = 0L;
    }

    private boolean isEmptyLocked() {
        return pendingStop == null && controlQueue.isEmpty()
                && serviceTimingRequest == null && diagnosticRequest == null && telemetryQueue.isEmpty();
    }

    private boolean removeQueuedKind(Kind kind) {
        boolean removed = false;
        Iterator<Entry<T>> iterator = controlQueue.iterator();
        while (iterator.hasNext()) {
            if (iterator.next().kind == kind) {
                iterator.remove();
                removed = true;
            }
        }
        return removed;
    }
}

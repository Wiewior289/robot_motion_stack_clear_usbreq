package com.example.stm32usbprobe;

import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbManager;
import android.hardware.usb.UsbRequest;
import android.os.SystemClock;

import java.nio.ByteBuffer;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Owns one fully-bound CDC ACM USB function.
 *
 * Exactly one completion thread calls UsbDeviceConnection.requestWait() and
 * dispatches both IN and OUT completions. RX and TX remain independently
 * callable by their existing service workers. There is one queued bulk-IN
 * request and at most one queued bulk-OUT request.
 */
final class UsbCdcAcmTransport implements AutoCloseable {
    interface Logger {
        void log(String message);
    }

    private static final int RX_BUFFER_SIZE = 4096;
    private static final int RX_QUEUE_CAPACITY = 1024;

    private final UsbDeviceConnection connection;
    private final UsbCdcAcmDescriptorScanner.Profile profile;
    private final Logger logger;
    private final ArrayBlockingQueue<OutTransfer> txQueue = new ArrayBlockingQueue<>(64);
    private final Object rxLock = new Object();
    private final ArrayBlockingQueue<RxChunk> rxChunks =
            new ArrayBlockingQueue<>(RX_QUEUE_CAPACITY);

    private volatile boolean closed;
    private volatile boolean rxOverflow;
    private volatile OutTransfer activeOut;
    private volatile Thread completionThread;
    private volatile Thread txOwnerThread;

    private UsbRequest inRequest;
    private ByteBuffer inBuffer;
    private boolean controlClaimed;
    private boolean dataClaimed;

    private RxChunk pendingRxChunk;
    private int pendingRxOffset;
    private volatile long inRequestQueuedTimestampNs;
    private volatile long lastRxRequestQueuedTimestampNs;
    private volatile long lastRxCompletionTimestampNs;
    private volatile long lastRxQueueEnqueueTimestampNs;
    private volatile long lastRxQueueDequeueTimestampNs;
    private volatile long lastRxQueueResidenceNs;

    private UsbCdcAcmTransport(UsbDeviceConnection connection,
                               UsbCdcAcmDescriptorScanner.Profile profile,
                               Logger logger) {
        this.connection = connection;
        this.profile = profile;
        this.logger = logger;
    }

    static UsbCdcAcmTransport open(UsbManager manager, UsbDevice device, Logger logger) {
        if (manager == null || device == null) {
            throw new IllegalArgumentException("USB manager/device is null");
        }
        if (!manager.hasPermission(device)) {
            throw new IllegalStateException("USB permission is not granted for " + device.getDeviceName());
        }

        UsbDeviceConnection connection = manager.openDevice(device);
        if (connection == null) {
            throw new IllegalStateException("UsbManager.openDevice returned null");
        }

        UsbCdcAcmTransport transport = null;
        try {
            Logger sink = logger != null ? logger : message -> { };
            UsbCdcAcmDescriptorScanner.Profile profile =
                    new UsbCdcAcmDescriptorScanner(sink::log).scan(connection, device);
            transport = new UsbCdcAcmTransport(connection, profile, sink);
            transport.bindFunction();
            transport.startRequests();
            return transport;
        } catch (RuntimeException error) {
            if (transport != null) {
                try { transport.close(); } catch (Exception ignored) { }
            } else {
                try { connection.close(); } catch (Exception ignored) { }
            }
            throw error;
        } catch (Exception error) {
            if (transport != null) {
                try { transport.close(); } catch (Exception ignored) { }
            } else {
                try { connection.close(); } catch (Exception ignored) { }
            }
            throw new IllegalStateException("CDC ACM USB open failed", error);
        }
    }

    static boolean hasAcmControlSignature(UsbDevice device) {
        return UsbCdcAcmDescriptorScanner.hasAcmControlSignature(device);
    }

    private void bindFunction() {
        controlClaimed = connection.claimInterface(profile.controlInterface, true);
        logger.log("CDC ACM CLAIM control force=true -> " + controlClaimed);
        if (!controlClaimed) throw new IllegalStateException("CDC ACM control interface claim failed");

        if (profile.dataInterface.getId() == profile.controlInterface.getId()) {
            throw new IllegalStateException("CDC ACM control and data interfaces unexpectedly share one interface number");
        }

        dataClaimed = connection.claimInterface(profile.dataInterface, true);
        logger.log("CDC ACM CLAIM data force=true -> " + dataClaimed);
        if (!dataClaimed) throw new IllegalStateException("CDC ACM data interface claim failed");

        boolean altSet = connection.setInterface(profile.dataInterface);
        logger.log("CDC ACM SET_INTERFACE data alt="
                + profile.dataInterface.getAlternateSetting() + " -> " + altSet);
        if (!altSet) throw new IllegalStateException("CDC ACM data alternate-setting selection failed");

        // CDC ACM SET_CONTROL_LINE_STATE: DTR | RTS.
        int dtrRts = connection.controlTransfer(0x21, 0x22, 0x0003,
                profile.controlInterface.getId(), null, 0, 1000);
        logger.log("CDC ACM SET_CONTROL_LINE_STATE DTR|RTS result=" + dtrRts);
        if (dtrRts < 0) throw new IllegalStateException("CDC ACM DTR/RTS request failed");

        logger.log("CDC ACM transport ready configIndex=" + profile.configurationIndex
                + " controlIF=" + profile.controlInterface.getId()
                + " dataIF=" + profile.dataInterface.getId()
                + " bulkIN=0x" + hex(profile.bulkIn.getAddress())
                + " bulkOUT=0x" + hex(profile.bulkOut.getAddress()));
    }

    private void startRequests() {
        inRequest = new UsbRequest();
        if (!inRequest.initialize(connection, profile.bulkIn)) {
            throw new IllegalStateException("UsbRequest IN initialize failed");
        }
        inBuffer = ByteBuffer.allocateDirect(RX_BUFFER_SIZE);
        inRequestQueuedTimestampNs = SystemClock.elapsedRealtimeNanos();
        if (!inRequest.queue(inBuffer, inBuffer.capacity())) {
            throw new IllegalStateException("UsbRequest IN initial queue failed");
        }

        Thread worker = new Thread(this::completionLoop, "usb-request-completion");
        worker.setDaemon(true);
        completionThread = worker;
        worker.start();

        Thread txWorker = new Thread(this::txOwnerLoop, "usb-request-tx-owner");
        txWorker.setDaemon(true);
        txOwnerThread = txWorker;
        txWorker.start();
        logger.log("UsbRequest transport started: one IN request, one TX owner, one completion dispatcher");
    }

    /**
     * Copies and enqueues one OUT message. Only txOwnerLoop() creates and queues
     * UsbRequest OUT objects. The caller waits on its own worker, never on requestWait().
     */
    int send(byte[] data, int timeoutMs) {
        if (data == null || data.length == 0 || closed || rxOverflow) return -1;

        OutTransfer transfer = new OutTransfer(data.clone(), SystemClock.elapsedRealtimeNanos());
        if (!txQueue.offer(transfer)) {
            logger.log("CDC ACM TX queue full; message rejected");
            return -1;
        }
        logger.log("USB_OUT_QUEUE_ENQUEUE;timestamp_ns=" + transfer.queuedTimestampNs
                + ";bytes=" + transfer.data.length + ";queue_size=" + txQueue.size());

        try {
            long waitMs = Math.max(1, timeoutMs);
            if (!transfer.completed.await(waitMs, TimeUnit.MILLISECONDS)) {
                boolean cancelledBeforeStart = false;
                synchronized (transfer) {
                    if (!transfer.started) {
                        transfer.cancelled = true;
                        txQueue.remove(transfer);
                        cancelledBeforeStart = true;
                    }
                }
                if (cancelledBeforeStart) {
                    transfer.result = -1;
                    transfer.completed.countDown();
                    logger.log("CDC ACM TX queue wait timeout; unsent message removed");
                } else {
                    logger.log("CDC ACM TX completion timeout; active request retains buffer ownership");
                }
                return -1;
            }
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            boolean cancelledBeforeStart = false;
            synchronized (transfer) {
                if (!transfer.started) {
                    transfer.cancelled = true;
                    txQueue.remove(transfer);
                    cancelledBeforeStart = true;
                }
            }
            if (cancelledBeforeStart) {
                transfer.result = -1;
                transfer.completed.countDown();
            }
            logger.log("CDC ACM TX wait interrupted");
            return -1;
        }

        return transfer.result;
    }

    /**
     * Returns bytes from completed IN requests. This method no longer performs
     * USB I/O; it drains the bounded completion queue populated by completionLoop().
     */
    int receive(byte[] target, int timeoutMs) {
        if (target == null || target.length == 0 || closed || rxOverflow) return -1;

        synchronized (rxLock) {
            if (pendingRxChunk == null) {
                try {
                    pendingRxChunk = rxChunks.poll(Math.max(1, timeoutMs), TimeUnit.MILLISECONDS);
                } catch (InterruptedException interrupted) {
                    Thread.currentThread().interrupt();
                    return -1;
                }
                pendingRxOffset = 0;
                if (pendingRxChunk != null) {
                    long dequeueNs = SystemClock.elapsedRealtimeNanos();
                    lastRxRequestQueuedTimestampNs = pendingRxChunk.requestQueuedTimestampNs;
                    lastRxCompletionTimestampNs = pendingRxChunk.completionTimestampNs;
                    lastRxQueueEnqueueTimestampNs = pendingRxChunk.enqueueTimestampNs;
                    lastRxQueueDequeueTimestampNs = dequeueNs;
                    lastRxQueueResidenceNs = Math.max(0L,
                            dequeueNs - pendingRxChunk.enqueueTimestampNs);
                }
            }

            if (pendingRxChunk == null) return 0;
            int count = Math.min(target.length, pendingRxChunk.data.length - pendingRxOffset);
            System.arraycopy(pendingRxChunk.data, pendingRxOffset, target, 0, count);
            pendingRxOffset += count;
            if (pendingRxOffset >= pendingRxChunk.data.length) {
                pendingRxChunk = null;
                pendingRxOffset = 0;
            }
            return count;
        }
    }

    private void txOwnerLoop() {
        logger.log("UsbRequest TX owner started");
        while (!closed && !rxOverflow) {
            OutTransfer transfer;
            try {
                transfer = txQueue.poll(100, TimeUnit.MILLISECONDS);
            } catch (InterruptedException interrupted) {
                if (closed) break;
                continue;
            }
            if (transfer == null) continue;
            synchronized (transfer) {
                if (transfer.cancelled) continue;
                transfer.started = true;
                transfer.startedTimestampNs = SystemClock.elapsedRealtimeNanos();
            }
            logger.log("USB_OUT_REQUEST_START;timestamp_ns=" + transfer.startedTimestampNs
                    + ";queue_wait_ns=" + Math.max(0L,
                    transfer.startedTimestampNs - transfer.queuedTimestampNs)
                    + ";bytes=" + transfer.data.length);
            if (closed || rxOverflow) {
                transfer.result = -1;
                transfer.completed.countDown();
                break;
            }

            UsbRequest request = new UsbRequest();
            boolean initialized;
            try {
                initialized = request.initialize(connection, profile.bulkOut);
            } catch (RuntimeException error) {
                initialized = false;
                logger.log("CDC ACM TX UsbRequest initialize exception: " + error);
            }
            if (!initialized) {
                request.close();
                transfer.result = -1;
                transfer.completed.countDown();
                logger.log("CDC ACM TX UsbRequest initialize failed");
                continue;
            }

            ByteBuffer buffer = ByteBuffer.allocateDirect(transfer.data.length);
            buffer.put(transfer.data);
            buffer.flip();
            transfer.buffer = buffer;
            transfer.request = request;
            request.setClientData(transfer);
            activeOut = transfer;

            boolean queued;
            transfer.requestQueuedTimestampNs = SystemClock.elapsedRealtimeNanos();
            try {
                queued = request.queue(buffer, transfer.data.length);
            } catch (RuntimeException error) {
                queued = false;
                logger.log("CDC ACM TX UsbRequest queue exception: " + error);
            }
            if (!queued) {
                activeOut = null;
                transfer.closeRequest();
                transfer.result = -1;
                transfer.completed.countDown();
                logger.log("CDC ACM TX UsbRequest queue failed");
                continue;
            }
            logger.log("USB_OUT_REQUEST_QUEUED;timestamp_ns="
                    + transfer.requestQueuedTimestampNs + ";bytes=" + transfer.data.length);

            try {
                // The completion dispatcher signals this latch after requestWait().
                transfer.completed.await();
            } catch (InterruptedException interrupted) {
                if (!closed) Thread.currentThread().interrupt();
                break;
            }
        }

        failPendingOut();
        logger.log("UsbRequest TX owner exited");
    }

    private void completionLoop() {
        logger.log("UsbRequest completion dispatcher started");
        while (!closed) {
            UsbRequest completed;
            try {
                completed = connection.requestWait();
            } catch (RuntimeException error) {
                if (!closed) {
                    rxOverflow = true;
                    logger.log("FATAL: UsbRequest requestWait failed: " + error);
                    failPendingOut();
                    close();
                }
                break;
            }

            if (completed == null) {
                if (!closed) {
                    rxOverflow = true;
                    logger.log("FATAL: UsbRequest requestWait returned null");
                    failPendingOut();
                    close();
                }
                break;
            }

            if (completed == inRequest) {
                handleInCompletion();
            } else {
                Object clientData = completed.getClientData();
                if (clientData instanceof OutTransfer) {
                    handleOutCompletion(completed, (OutTransfer) clientData);
                } else {
                    logger.log("UsbRequest completion for unknown request");
                    completed.close();
                }
            }
        }
        logger.log("UsbRequest completion dispatcher exited");
    }

    private void handleInCompletion() {
        if (closed) return;

        long completionNs = SystemClock.elapsedRealtimeNanos();
        long requestQueuedNs = inRequestQueuedTimestampNs;
        int count = inBuffer.position();
        if (count > 0) {
            byte[] chunk = new byte[count];
            inBuffer.flip();
            inBuffer.get(chunk);
            long enqueueNs = SystemClock.elapsedRealtimeNanos();
            RxChunk completedChunk = new RxChunk(chunk, completionNs, enqueueNs, requestQueuedNs);
            if (!rxChunks.offer(completedChunk)) {
                rxOverflow = true;
                logger.log("FATAL: UsbRequest RX completion queue overflow; closing transport");
                close();
                return;
            }
        }

        inBuffer.clear();
        if (!closed) {
            inRequestQueuedTimestampNs = SystemClock.elapsedRealtimeNanos();
            boolean queued;
            try {
                queued = inRequest.queue(inBuffer, inBuffer.capacity());
            } catch (RuntimeException error) {
                queued = false;
                logger.log("UsbRequest IN requeue exception: " + error);
            }
            if (!queued) {
                rxOverflow = true;
                logger.log("FATAL: UsbRequest IN requeue failed; closing transport");
                close();
            }
        }
    }

    private void handleOutCompletion(UsbRequest request, OutTransfer transfer) {
        long completionNs = SystemClock.elapsedRealtimeNanos();
        transfer.completionTimestampNs = completionNs;
        transfer.result = transfer.buffer.position();
        logger.log("USB_OUT_COMPLETE;completion_ns=" + completionNs
                + ";bytes=" + transfer.result
                + ";queued_to_complete_ns=" + Math.max(0L, completionNs - transfer.queuedTimestampNs)
                + ";request_to_complete_ns=" + Math.max(0L,
                completionNs - transfer.requestQueuedTimestampNs));
        transfer.completed.countDown();
        transfer.closeRequest();
        if (activeOut == transfer) {
            activeOut = null;
        }
    }

    private void failPendingOut() {
        OutTransfer pending = activeOut;
        if (pending != null) {
            pending.result = -1;
            pending.completed.countDown();
            pending.cancelAndCloseRequest();
            activeOut = null;
        }
        OutTransfer queued;
        while ((queued = txQueue.poll()) != null) {
            queued.result = -1;
            queued.completed.countDown();
        }
    }

    long getLastRxRequestQueuedTimestampNs() { return lastRxRequestQueuedTimestampNs; }
    long getLastRxCompletionTimestampNs() { return lastRxCompletionTimestampNs; }
    long getLastRxQueueEnqueueTimestampNs() { return lastRxQueueEnqueueTimestampNs; }
    long getLastRxQueueDequeueTimestampNs() { return lastRxQueueDequeueTimestampNs; }
    long getLastRxQueueResidenceNs() { return lastRxQueueResidenceNs; }

    boolean isOpen() {
        return !closed && !rxOverflow;
    }

    int getBulkInAddress() { return profile.bulkIn.getAddress(); }
    int getBulkOutAddress() { return profile.bulkOut.getAddress(); }
    int getControlInterfaceNumber() { return profile.controlInterface.getId(); }
    int getDataInterfaceNumber() { return profile.dataInterface.getId(); }
    int getDataAlternateSetting() { return profile.dataInterface.getAlternateSetting(); }
    int getBulkInMaxPacketSize() { return profile.bulkIn.getMaxPacketSize(); }
    int getBulkOutMaxPacketSize() { return profile.bulkOut.getMaxPacketSize(); }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;

        OutTransfer pending = activeOut;
        if (pending != null) {
            pending.result = -1;
            pending.completed.countDown();
        }

        try {
            if (inRequest != null) inRequest.cancel();
        } catch (Exception error) {
            logger.log("UsbRequest IN cancel exception: " + error);
        }

        // Closing the connection releases the claimed interfaces and unblocks
        // requestWait() on Android host implementations that wake on close.
        try {
            connection.close();
        } catch (Exception error) {
            logger.log("CDC ACM connection close exception: " + error);
        }
        if (pending != null) pending.closeRequest();

        Thread txWorker = txOwnerThread;
        if (txWorker != null) txWorker.interrupt();

        Thread worker = completionThread;
        if (worker != null && worker != Thread.currentThread()) {
            try {
                worker.join(500);
            } catch (InterruptedException interrupted) {
                Thread.currentThread().interrupt();
            }
        }
        if (txWorker != null && txWorker != Thread.currentThread()) {
            try {
                txWorker.join(500);
            } catch (InterruptedException interrupted) {
                Thread.currentThread().interrupt();
            }
        }

        try {
            if (inRequest != null) inRequest.close();
        } catch (Exception error) {
            logger.log("UsbRequest IN close exception: " + error);
        }
        logger.log("CDC ACM UsbRequest transport closed");
    }

    private static final class RxChunk {
        final byte[] data;
        final long completionTimestampNs;
        final long enqueueTimestampNs;
        final long requestQueuedTimestampNs;

        RxChunk(byte[] data, long completionTimestampNs, long enqueueTimestampNs,
                long requestQueuedTimestampNs) {
            this.data = data;
            this.completionTimestampNs = completionTimestampNs;
            this.enqueueTimestampNs = enqueueTimestampNs;
            this.requestQueuedTimestampNs = requestQueuedTimestampNs;
        }
    }

    private static final class OutTransfer {
        final byte[] data;
        final long queuedTimestampNs;
        final CountDownLatch completed = new CountDownLatch(1);
        final AtomicBoolean requestClosed = new AtomicBoolean(false);
        volatile ByteBuffer buffer;
        volatile UsbRequest request;
        volatile int result = -1;
        volatile boolean started;
        volatile boolean cancelled;
        volatile long startedTimestampNs;
        volatile long requestQueuedTimestampNs;
        volatile long completionTimestampNs;

        OutTransfer(byte[] data, long queuedTimestampNs) {
            this.data = data;
            this.queuedTimestampNs = queuedTimestampNs;
        }

        void closeRequest() {
            UsbRequest current = request;
            if (current != null && requestClosed.compareAndSet(false, true)) {
                current.close();
            }
        }

        void cancelAndCloseRequest() {
            UsbRequest current = request;
            if (current != null) {
                try { current.cancel(); } catch (Exception ignored) { }
                closeRequest();
            }
        }
    }

    private static String hex(int value) {
        return String.format(java.util.Locale.US, "%02X", value & 0xFF);
    }
}

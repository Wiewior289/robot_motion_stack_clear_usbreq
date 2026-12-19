package com.example.stm32usbprobe;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;
import android.os.Binder;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.os.SystemClock;
import android.util.Log;

import java.util.ArrayList;
import java.util.List;
import java.util.Arrays;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Owns the Android USB Host session independently of MainActivity.
 *
 * The service owns permission handling, device discovery, CDC ACM binding,
 * endpoint lifetime, and the connection. Activity may submit protocol TX through
 * the binder; the service owns the UsbRequest completion dispatcher and RX delivery worker.
 */
public final class ImuUsbService extends Service {
    public static final String ACTION_START =
            "io.github.wiewior289.robotmotion.USB_SESSION_START";
    public static final String ACTION_STOP =
            "io.github.wiewior289.robotmotion.USB_SESSION_STOP";
    private static final String ACTION_USB_PERMISSION =
            "io.github.wiewior289.robotmotion.USB_SESSION_PERMISSION";
    private static final String CHANNEL_ID = "imu_usb_session";
    private static final int NOTIFICATION_ID = 2101;
    private static final String TAG = "ImuUsbService";

    public interface Listener {
        void onUsbStateChanged(boolean connected, String status, long transportGeneration);
        void onUsbLog(String message);
        /** Runs on the service RX worker. The byte array is owned by the listener. */
        void onUsbData(byte[] data, long rxRequestQueuedNs, long rxTimestampNs,
                       long rxQueueEnqueueNs, long rxQueueDequeueNs, long rxQueueResidenceNs, long transportGeneration);
        void onUsbRxReturn(int byteCount, long durationNs);
    }

    public final class LocalBinder extends Binder {
        public ImuUsbService getService() {
            return ImuUsbService.this;
        }
    }

    private final IBinder binder = new LocalBinder();
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final ExecutorService usbControlExecutor = Executors.newSingleThreadExecutor();
    private final ExecutorService usbRxExecutor = Executors.newSingleThreadExecutor();
    private final AtomicBoolean scanRunning = new AtomicBoolean(false);
    private final AtomicBoolean rxRunning = new AtomicBoolean(false);
    private final AtomicInteger rxGeneration = new AtomicInteger(0);
    private final UsbTransportGeneration transportGeneration = new UsbTransportGeneration();
    private final Object transportLock = new Object();

    private UsbManager usbManager;
    private volatile UsbCdcAcmTransport transport;
    private volatile UsbDevice activeDevice;
    private volatile Listener listener;
    private volatile String status = "USB service starting";
    private volatile boolean receiverRegistered;
    private volatile boolean foregroundStarted;
    private volatile String pendingPermissionDeviceName;
    private PowerManager.WakeLock wakeLock;

    private final BroadcastReceiver usbReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (intent == null || intent.getAction() == null) return;
            String action = intent.getAction();

            if (ACTION_USB_PERMISSION.equals(action)) {
                UsbDevice grantedDevice = getUsbDeviceExtra(intent);
                boolean granted = intent.getBooleanExtra(
                        UsbManager.EXTRA_PERMISSION_GRANTED, false);
                pendingPermissionDeviceName = null;
                log("USB permission result granted=" + granted
                        + " device=" + deviceLabel(grantedDevice));
                if (granted && grantedDevice != null) {
                    openDeviceAsync(grantedDevice);
                } else {
                    publish(false, "USB permission denied");
                }
                return;
            }

            if (UsbManager.ACTION_USB_DEVICE_DETACHED.equals(action)) {
                UsbDevice detached = getUsbDeviceExtra(intent);
                log("USB detached: " + deviceLabel(detached));
                if (detached != null && detached.getDeviceName().equals(
                        pendingPermissionDeviceName)) {
                    pendingPermissionDeviceName = null;
                }
                if (detached != null && activeDevice != null
                        && detached.getDeviceName().equals(activeDevice.getDeviceName())) {
                    usbControlExecutor.execute(() -> {
                        disconnectTransport();
                        publish(false, "USB device detached");
                    });
                }
                return;
            }

            if (UsbManager.ACTION_USB_DEVICE_ATTACHED.equals(action)) {
                UsbDevice attached = getUsbDeviceExtra(intent);
                log("USB attached: " + deviceLabel(attached));
                scanAndConnect();
            }
        }
    };

    @Override
    public void onCreate() {
        super.onCreate();
        usbManager = (UsbManager) getSystemService(Context.USB_SERVICE);
        createNotificationChannel();
        registerUsbReceiver();
        log("USB Host session service created");
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        String action = intent == null ? ACTION_START : intent.getAction();
        if (ACTION_STOP.equals(action)) {
            disconnectTransport();
            if (foregroundStarted) {
                stopForeground(STOP_FOREGROUND_REMOVE);
                foregroundStarted = false;
            }
            stopSelf();
            return START_NOT_STICKY;
        }

        // Connected-device FGS promotion is delayed until USB access exists.
        if (action == null || ACTION_START.equals(action)) {
            scanAndConnect();
        }
        return START_STICKY;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return binder;
    }

    public void setListener(Listener value) {
        listener = value;
        if (value != null) {
            final boolean connected = isConnected();
            final String snapshot = status;
            final long generation = transportGeneration.current();
            mainHandler.post(() -> {
                Listener current = listener;
                if (current == value) current.onUsbStateChanged(connected, snapshot, generation);
            });
        }
    }

    public boolean isConnected() {
        UsbCdcAcmTransport current = transport;
        return current != null && current.isOpen();
    }

    public String getStatus() {
        return status;
    }

    public int getBulkInAddress() {
        UsbCdcAcmTransport current = transport;
        return current != null && current.isOpen() ? current.getBulkInAddress() : -1;
    }

    public int getBulkOutAddress() {
        UsbCdcAcmTransport current = transport;
        return current != null && current.isOpen() ? current.getBulkOutAddress() : -1;
    }

    /** Called from Activity; discovery and permission UI are handled by this service. */
    public void scanAndConnect() {
        if (isConnected()) {
            publish(true, status);
            return;
        }
        if (!scanRunning.compareAndSet(false, true)) return;

        usbControlExecutor.execute(() -> {
            try {
                List<UsbDevice> compatible = new ArrayList<>();
                for (UsbDevice candidate : usbManager.getDeviceList().values()) {
                    logDeviceDescriptors(candidate);
                    if (UsbCdcAcmTransport.hasAcmControlSignature(candidate)) {
                        compatible.add(candidate);
                    }
                }

                if (compatible.isEmpty()) {
                    publish(false, "No CDC ACM USB device");
                    return;
                }

                UsbDevice permissionCandidate = null;
                for (UsbDevice candidate : compatible) {
                    if (usbManager.hasPermission(candidate)) {
                        if (openDevice(candidate)) return;
                    } else if (permissionCandidate == null) {
                        permissionCandidate = candidate;
                    }
                }

                if (permissionCandidate != null) {
                    requestPermission(permissionCandidate);
                    publish(false, "USB permission requested: " + deviceLabel(permissionCandidate));
                } else {
                    publish(false, "CDC ACM candidates found, but none could be opened");
                }
            } finally {
                scanRunning.set(false);
            }
        });
    }

    private void requestPermission(UsbDevice device) {
        String requestedName = device.getDeviceName();
        if (requestedName.equals(pendingPermissionDeviceName)) {
            log("USB permission already pending for " + deviceLabel(device));
            return;
        }
        pendingPermissionDeviceName = requestedName;
        int requestCode = device.getDeviceId();
        int flags = PendingIntent.FLAG_UPDATE_CURRENT;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            // UsbManager adds device and permission-result extras to this Intent.
            flags |= PendingIntent.FLAG_MUTABLE;
        }
        Intent permissionIntent = new Intent(ACTION_USB_PERMISSION)
                .setPackage(getPackageName());
        PendingIntent pendingIntent = PendingIntent.getBroadcast(
                this, requestCode, permissionIntent, flags);
        try {
            usbManager.requestPermission(device, pendingIntent);
            log("USB permission dialog requested for " + deviceLabel(device));
        } catch (RuntimeException error) {
            pendingPermissionDeviceName = null;
            publish(false, "USB permission request failed: " + error.getMessage());
            log("USB permission request exception: " + error);
        }
    }

    private void openDeviceAsync(UsbDevice device) {
        usbControlExecutor.execute(() -> openDevice(device));
    }

    private boolean openDevice(UsbDevice device) {
        synchronized (transportLock) {
            if (isConnected() && activeDevice != null
                    && activeDevice.getDeviceName().equals(device.getDeviceName())) {
                publish(true, status);
                return true;
            }

            disconnectTransportLocked();
            if (!usbManager.hasPermission(device)) {
                publish(false, "USB permission missing");
                return false;
            }

            try {
                UsbCdcAcmTransport opened = UsbCdcAcmTransport.open(
                        usbManager, device, this::log);
                transport = opened;
                activeDevice = device;
                long generation = transportGeneration.begin();
                startForegroundCompat();
                acquireWakeLock();
                startRxLoop(opened);
                publish(true, "Connected CDC ACM controlIF="
                        + opened.getControlInterfaceNumber()
                        + " dataIF=" + opened.getDataInterfaceNumber()
                        + " alt=" + opened.getDataAlternateSetting()
                        + " IN=0x" + String.format(java.util.Locale.US, "%02X",
                        opened.getBulkInAddress())
                        + " OUT=0x" + String.format(java.util.Locale.US, "%02X",
                        opened.getBulkOutAddress()));
                log("USB session opened for " + deviceLabel(device)
                        + " maxPacketIN=" + opened.getBulkInMaxPacketSize()
                        + " maxPacketOUT=" + opened.getBulkOutMaxPacketSize());
                return true;
            } catch (Exception error) {
                // startForeground can fail on platform policy checks too. Roll back
                // any connection/interface claims acquired before that failure.
                disconnectTransportLocked();
                log("CDC ACM open failed for " + deviceLabel(device) + ": " + error);
                publish(false, "CDC ACM open failed: " + error.getMessage());
                return false;
            }
        }
    }

    public long getTransportGeneration() {
        return transportGeneration.current();
    }

    public int sendUsbRequestOut(byte[] data, int timeoutMs, long expectedGeneration) {
        UsbCdcAcmTransport current = transport;
        if (!transportGeneration.isCurrent(expectedGeneration) || current == null) return -1;
        return current.send(data, timeoutMs);
    }

    private void disconnectTransport() {
        synchronized (transportLock) {
            disconnectTransportLocked();
        }
    }

    private void disconnectTransportLocked() {
        transportGeneration.invalidate();
        rxRunning.set(false);
        rxGeneration.incrementAndGet();
        UsbCdcAcmTransport current = transport;
        transport = null;
        UsbDevice previous = activeDevice;
        activeDevice = null;
        if (current != null) {
            current.close();
            log("USB transport released: " + deviceLabel(previous));
        }
        releaseWakeLock();
        // The connectedDevice FGS type is no longer justified after physical
        // detach. Keep the started service/receiver alive for a future attach.
        if (foregroundStarted) {
            stopForeground(STOP_FOREGROUND_REMOVE);
            foregroundStarted = false;
        }
    }

    private void startRxLoop(UsbCdcAcmTransport session) {
        if (!rxRunning.compareAndSet(false, true)) return;
        final int generation = rxGeneration.incrementAndGet();
        final long transportEpoch = transportGeneration.current();
        usbRxExecutor.execute(() -> {
            byte[] buffer = new byte[512];
            while (rxRunning.get() && generation == rxGeneration.get()
                    && session == transport && session.isOpen()) {
                long startNs = SystemClock.elapsedRealtimeNanos();
                int count = session.receive(buffer, 100);
                long durationNs = SystemClock.elapsedRealtimeNanos() - startNs;

                if (generation != rxGeneration.get()
                        || !transportGeneration.isCurrent(transportEpoch)
                        || session != transport || !session.isOpen()) {
                    break;
                }

                Listener current = listener;
                if (count > 0) {
                    if (current != null) current.onUsbRxReturn(count, durationNs);
                }
                if (count > 0 && current != null) {
                    byte[] chunk = Arrays.copyOf(buffer, count);
                    current.onUsbData(chunk,
                            session.getLastRxRequestQueuedTimestampNs(),
                            session.getLastRxCompletionTimestampNs(),
                            session.getLastRxQueueEnqueueTimestampNs(),
                            session.getLastRxQueueDequeueTimestampNs(),
                            session.getLastRxQueueResidenceNs(), transportEpoch);
                }
            }

            if (generation == rxGeneration.get() && transportGeneration.isCurrent(transportEpoch)) rxRunning.set(false);
            log("USB RX worker exited generation=" + generation);
        });
    }

    private void registerUsbReceiver() {
        IntentFilter filter = new IntentFilter();
        filter.addAction(ACTION_USB_PERMISSION);
        filter.addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED);
        filter.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
        if (Build.VERSION.SDK_INT >= 33) {
            registerReceiver(usbReceiver, filter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            registerReceiver(usbReceiver, filter);
        }
        receiverRegistered = true;
    }

    private UsbDevice getUsbDeviceExtra(Intent intent) {
        if (Build.VERSION.SDK_INT >= 33) {
            return intent.getParcelableExtra(UsbManager.EXTRA_DEVICE, UsbDevice.class);
        }
        //noinspection deprecation
        return intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);
    }

    private void logDeviceDescriptors(UsbDevice device) {
        log(String.format(java.util.Locale.US,
                "USB DEVICE %04X:%04X name=%s class=%02X/%02X/%02X configs=%d",
                device.getVendorId(), device.getProductId(), device.getDeviceName(),
                device.getDeviceClass(), device.getDeviceSubclass(), device.getDeviceProtocol(),
                device.getConfigurationCount()));
        for (int c = 0; c < device.getConfigurationCount(); c++) {
            android.hardware.usb.UsbConfiguration config = device.getConfiguration(c);
            for (int i = 0; i < config.getInterfaceCount(); i++) {
                android.hardware.usb.UsbInterface iface = config.getInterface(i);
                log(String.format(java.util.Locale.US,
                        "  CONFIG=%d IF=%d alt=%d class=%02X sub=%02X proto=%02X eps=%d",
                        c, iface.getId(), iface.getAlternateSetting(),
                        iface.getInterfaceClass(), iface.getInterfaceSubclass(),
                        iface.getInterfaceProtocol(), iface.getEndpointCount()));
            }
        }
    }

    private void acquireWakeLock() {
        if (wakeLock != null && wakeLock.isHeld()) return;
        PowerManager manager = (PowerManager) getSystemService(Context.POWER_SERVICE);
        if (manager == null) return;
        wakeLock = manager.newWakeLock(
                PowerManager.PARTIAL_WAKE_LOCK, "RobotMotion:UsbSession");
        wakeLock.setReferenceCounted(false);
        wakeLock.acquire();
        log("PARTIAL_WAKE_LOCK acquired for active USB session");
    }

    private void releaseWakeLock() {
        if (wakeLock == null) return;
        if (wakeLock.isHeld()) wakeLock.release();
        wakeLock = null;
        log("PARTIAL_WAKE_LOCK released");
    }

    private void createNotificationChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return;
        NotificationManager manager = getSystemService(NotificationManager.class);
        if (manager == null) return;
        NotificationChannel channel = new NotificationChannel(
                CHANNEL_ID, "IMU USB session", NotificationManager.IMPORTANCE_HIGH);
        channel.setDescription("Active USB CDC session for IMU to STM32");
        channel.setShowBadge(true);
        channel.enableVibration(false);
        manager.createNotificationChannel(channel);
    }

    private void startForegroundCompat() {
        Intent openIntent = new Intent(this, MainActivity.class);
        int immutable = Build.VERSION.SDK_INT >= Build.VERSION_CODES.M
                ? PendingIntent.FLAG_IMMUTABLE : 0;
        PendingIntent contentIntent = PendingIntent.getActivity(
                this, 0, openIntent,
                PendingIntent.FLAG_UPDATE_CURRENT | immutable);

        Intent stopIntent = new Intent(this, ImuUsbService.class).setAction(ACTION_STOP);
        PendingIntent stopPendingIntent = PendingIntent.getService(
                this, 1, stopIntent,
                PendingIntent.FLAG_UPDATE_CURRENT | immutable);

        Notification.Builder builder = Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                ? new Notification.Builder(this, CHANNEL_ID)
                : new Notification.Builder(this);
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
            builder.setPriority(Notification.PRIORITY_MAX);
        }
        Notification notification = builder
                .setContentTitle("Robot Motion USB session")
                .setContentText(status)
                .setSmallIcon(android.R.drawable.stat_notify_sync)
                .setContentIntent(contentIntent)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .addAction(android.R.drawable.ic_media_pause, "STOP", stopPendingIntent)
                .build();

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(NOTIFICATION_ID, notification,
                    android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
        } else {
            startForeground(NOTIFICATION_ID, notification);
        }
        foregroundStarted = true;
    }

    private void updateNotification() {
        if (!foregroundStarted) return;
        NotificationManager manager =
                (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        if (manager == null) return;

        Intent openIntent = new Intent(this, MainActivity.class);
        int immutable = Build.VERSION.SDK_INT >= Build.VERSION_CODES.M
                ? PendingIntent.FLAG_IMMUTABLE : 0;
        PendingIntent contentIntent = PendingIntent.getActivity(
                this, 0, openIntent, PendingIntent.FLAG_UPDATE_CURRENT | immutable);

        Intent stopIntent = new Intent(this, ImuUsbService.class).setAction(ACTION_STOP);
        PendingIntent stopPendingIntent = PendingIntent.getService(
                this, 1, stopIntent, PendingIntent.FLAG_UPDATE_CURRENT | immutable);

        Notification.Builder builder = Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                ? new Notification.Builder(this, CHANNEL_ID)
                : new Notification.Builder(this);
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
            builder.setPriority(Notification.PRIORITY_MAX);
        }
        Notification notification = builder
                .setContentTitle("Robot Motion USB session")
                .setContentText(status)
                .setSmallIcon(android.R.drawable.stat_notify_sync)
                .setContentIntent(contentIntent)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .addAction(android.R.drawable.ic_media_pause, "STOP", stopPendingIntent)
                .build();
        manager.notify(NOTIFICATION_ID, notification);
    }

    private void publish(boolean connected, String message) {
        final long eventGeneration = transportGeneration.current();
        status = message == null ? "USB status unavailable" : message;
        Log.i(TAG, status);
        updateNotification();
        Listener current = listener;
        if (current != null) {
            mainHandler.post(() -> {
                Listener target = listener;
                if (target == current) target.onUsbStateChanged(connected, status, eventGeneration);
            });
        }
    }

    private void log(String message) {
        Log.i(TAG, message);
        Listener current = listener;
        if (current != null) {
            mainHandler.post(() -> {
                Listener target = listener;
                if (target == current) target.onUsbLog(message);
            });
        }
    }

    private static String deviceLabel(UsbDevice device) {
        if (device == null) return "(none)";
        return String.format(java.util.Locale.US, "%04X:%04X %s",
                device.getVendorId(), device.getProductId(), device.getDeviceName());
    }

    @Override
    public void onDestroy() {
        disconnectTransport();
        if (foregroundStarted) {
            stopForeground(STOP_FOREGROUND_REMOVE);
            foregroundStarted = false;
        }
        if (receiverRegistered) {
            try { unregisterReceiver(usbReceiver); } catch (Exception ignored) { }
            receiverRegistered = false;
        }
        rxRunning.set(false);
        rxGeneration.incrementAndGet();
        usbRxExecutor.shutdownNow();
        usbControlExecutor.shutdownNow();
        listener = null;
        super.onDestroy();
    }
}

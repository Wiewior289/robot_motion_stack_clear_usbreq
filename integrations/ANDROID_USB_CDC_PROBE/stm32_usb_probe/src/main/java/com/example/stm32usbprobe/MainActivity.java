package com.example.stm32usbprobe;

import android.app.Activity;
import android.Manifest;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.hardware.Sensor;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.View;
import android.view.MotionEvent;
import android.widget.FrameLayout;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

import io.github.wiewior289.robotmotion.imu.AndroidImuReader;
import io.github.wiewior289.robotmotion.imu.ImuSample;
import io.github.wiewior289.robotmotion.imu.SensorRequest;
import io.github.wiewior289.robotmotion.protocol.RobotMotionPayloadV1;
import io.github.wiewior289.robotmotion.protocol.RobotMotionPayloadV1.ImuBatch;
import io.github.wiewior289.robotmotion.protocol.RobotMotionPayloadV1.ImuRecord;
import io.github.wiewior289.robotmotion.protocol.RobotMotionPayloadV1.MotionResult;
import io.github.wiewior289.robotmotion.protocol.RobotMotionConfigV1;
import io.github.wiewior289.robotmotion.protocol.RobotMotionConfigV1.Config;
import io.github.wiewior289.robotmotion.protocol.RobotMotionResultV2;
import io.github.wiewior289.robotmotion.protocol.RobotMotionDiagnosticV1;
import io.github.wiewior289.robotmotion.protocol.RobotControlPriorityScheduler;
import io.github.wiewior289.robotmotion.protocol.RobotControlLinkV1;
import io.github.wiewior289.robotmotion.protocol.BenchControlV1;
import io.github.wiewior289.robotmotion.protocol.TractionStartupDutyV1;
import io.github.wiewior289.robotmotion.protocol.StartupDutyControlPolicy;
import io.github.wiewior289.robotmotion.protocol.RobotControlLinkV1.MotionStatus;

import java.io.BufferedWriter;
import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.ArrayDeque;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.Date;
import java.util.List;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.ScheduledFuture;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

/**
 * End-to-end Android IMU -> CZAR V1 USB -> ROBOT MOTION payload V1 -> STM32 probe.
 * Sensor callbacks only enqueue immutable records. USB IO and CSV work run on workers.
 */
public final class MainActivity extends Activity implements AndroidImuReader.Listener {
    private static final int RING_CAPACITY = 2048;
    private static final int FILTER_WINDOW = 8;
    private static final int IMU_QUEUE_CAPACITY = 512;
    // One telemetry batch may wait while the TX owner handles the active transaction.
    private static final int TX_CONTROL_QUEUE_CAPACITY = 8;
    private static final int TX_TELEMETRY_QUEUE_CAPACITY = 1;
    private static final int SAMPLE_TRACE_CAPACITY = 4096;
    private static final int BATCH_TARGET_RECORDS = 12;
    private static final long BATCH_WINDOW_NS = 25_000_000L;
    private static final int USB_TX_COMPLETION_TIMEOUT_MS = 2500;
    private static final int CZAR_RESPONSE_TIMEOUT_MS = 2500;
    private static final int RESPONSE_ACK_TX_TIMEOUT_MS = 250;
    // Provisional bench cadence. This is not an STM32 watchdog timeout.
    private static final long DEFAULT_HEARTBEAT_PERIOD_MS = 500L;
    // ANDROID_STATE has no assigned enum in the current protocol contract.
    private static final int ANDROID_STATE_UNSPECIFIED = 0x00;

    private ImuUsbService usbService;
    private boolean serviceBound;
    private volatile long activeTransportGeneration;

    private final ServiceConnection usbServiceConnection = new ServiceConnection() {
        @Override public void onServiceConnected(ComponentName name, IBinder binder) {
            ImuUsbService.LocalBinder local = (ImuUsbService.LocalBinder) binder;
            usbService = local.getService();
            usbService.setListener(new ImuUsbService.Listener() {
                @Override public void onUsbStateChanged(boolean connected, String status, long transportGeneration) {
                    if (transportGeneration < activeTransportGeneration) return;
                    boolean generationChanged = transportGeneration != activeTransportGeneration;
                    activeTransportGeneration = transportGeneration;
                    if (generationChanged || !connected) resetStartupDutyStateForTransport();
                    MotionDiagnosticCsvWriter diagWriter = diagnosticCsvWriter;
                    if (diagWriter != null) diagWriter.metadata(connected ? "USB_ATTACH" : "USB_STATE",
                            SystemClock.elapsedRealtimeNanos(), transportGeneration,
                            Integer.toUnsignedLong(sessionId));
                    lastTransport = status;
                    decoder.reset();
                    if (!connected) {
                        synchronized (pendingLock) {
                            pendingAborted = true;
                            pendingLock.notifyAll();
                        }
                        cancelHeartbeatProducer();
                        syntheticGeneratorRunning.set(false);
                        sampleQueue.clear();
                        txScheduler.clear();
                        diagnosticPollPending.set(false);
                        MotionDiagnosticCsvWriter disconnectWriter = diagnosticCsvWriter;
                        if (disconnectWriter != null) disconnectWriter.metadata("USB_DISCONNECT", SystemClock.elapsedRealtimeNanos(),
                                transportGeneration, Integer.toUnsignedLong(sessionId));
                        abortPendingTransaction();
                        if (captureRunning.get()) stopCapture();
                        synchronized (pendingLock) {
                            lastAckValid = false;
                            ackRetryPending = false;
                        }
                    }
                    refreshStatus();
                }

                @Override public void onUsbLog(String message) {
                    appendLog(message);
                }

                @Override public void onUsbData(byte[] data, long rxRequestQueuedNs,
                                                long rxTimestampNs, long rxQueueEnqueueNs,
                                                long rxQueueDequeueNs, long rxQueueResidenceNs,
                                                long transportGeneration) {
                    if (transportGeneration != activeTransportGeneration) return;
                    if (rxQueueDequeueNs != lastLoggedRxQueueDequeueNs) {
                        lastLoggedRxQueueDequeueNs = rxQueueDequeueNs;
                        trace("USB_IN_REQUEST_QUEUED", "request_queued_ns=" + rxRequestQueuedNs);
                        trace("USB_IN_COMPLETE", "completion_ns=" + rxTimestampNs
                                + ";request_to_completion_ns="
                                + Math.max(0L, rxTimestampNs - rxRequestQueuedNs));
                        trace("USB_RX_QUEUE_ENQUEUE", "completion_ns=" + rxTimestampNs
                                + ";enqueue_ns=" + rxQueueEnqueueNs
                                + ";completion_to_enqueue_ns="
                                + Math.max(0L, rxQueueEnqueueNs - rxTimestampNs));
                        trace("USB_RX_QUEUE_DEQUEUE", "enqueue_ns=" + rxQueueEnqueueNs
                                + ";dequeue_ns=" + rxQueueDequeueNs
                                + ";queue_residence_ns=" + rxQueueResidenceNs);
                    }
                    long parserEntryNs = SystemClock.elapsedRealtimeNanos();
                    trace("USB_RX_PARSER_DELIVERY", "bytes=" + data.length
                            + ";rx_completion_ns=" + rxTimestampNs
                            + ";parser_entry_ns=" + parserEntryNs
                            + ";completion_to_parser_ns=" + Math.max(0L, parserEntryNs - rxTimestampNs));
                    List<CzarProtocol.Response> responses =
                            decoder.feed(data, 0, data.length);
                    czarRxFrames.addAndGet(responses.size());
                    for (CzarProtocol.Response response : responses) {
                        onCzarResponse(response, rxTimestampNs);
                    }
                }

                @Override public void onUsbRxReturn(int byteCount, long durationNs) {
                    trace("USB_RX_DELIVERY_WORKER_WAIT", "bytes=" + byteCount
                            + ";worker_wait_ns=" + durationNs);
                }
            });
            usbService.scanAndConnect();
            refreshStatus();
        }

        @Override public void onServiceDisconnected(ComponentName name) {
            usbService = null;
            lastTransport = "USB service disconnected";
            synchronized (pendingLock) {
                pendingAborted = true;
                pendingLock.notifyAll();
            }
            refreshStatus();
        }
    };

    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private final AtomicBoolean statusRefreshScheduled = new AtomicBoolean(false);
    private volatile String pendingStatusText = "";

    private TextView statusView;
    private TextView eventView;
    private TextView countersView;
    private Button connectButton;
    private Button startButton;
    private Button stopButton;
    private Button motionStopButton;
    private Button diagnosticStartButton;
    private Button diagnosticStopButton;
    private TextView diagnosticStatusView;
    private Button applyConfigButton;
    private Button defaultsConfigButton;
    private TextView configStatusView;
    private final SeekBar[] axisThresholdBars = new SeekBar[3];
    private final TextView[] axisThresholdLabels = new TextView[3];
    private SeekBar impactThresholdBar;
    private TextView impactThresholdLabel;
    private SeekBar tiltThresholdBar;
    private TextView tiltThresholdLabel;
    private SeekBar baselineWindowBar;
    private TextView baselineWindowLabel;
    private SeekBar triggerSamplesBar;
    private TextView triggerSamplesLabel;
    private SeekBar rearmSamplesBar;
    private TextView rearmSamplesLabel;
    private SeekBar cooldownBar;
    private TextView cooldownLabel;
    private final Object configLock = new Object();
    private volatile Config selectedConfig = Config.defaults();
    private Config pendingConfig;
    private volatile int activeConfigId;
    private volatile boolean adaptiveV2Active;
    private volatile String configState = "DEFAULT / not applied";

    private AndroidImuReader reader;
    private final ArrayBlockingQueue<QueuedImuSample> sampleQueue =
            new ArrayBlockingQueue<>(IMU_QUEUE_CAPACITY);
    private final RobotControlPriorityScheduler<ScheduledTxMessage> txScheduler =
            new RobotControlPriorityScheduler<>(TX_CONTROL_QUEUE_CAPACITY,
                    TX_TELEMETRY_QUEUE_CAPACITY);
    private final ExecutorService batchCollectorExecutor = Executors.newSingleThreadExecutor();
    private final ExecutorService txExecutor = Executors.newSingleThreadExecutor();
    private final AtomicBoolean txOwnerActive = new AtomicBoolean(false);
    private volatile boolean captureInitPending;
    private volatile String captureSyntheticProfile;
    private volatile boolean manualControlSessionActive;
    private final AtomicInteger benchRequestId = new AtomicInteger();
    private volatile int manualLinearVelocityMmS = 120;
    private volatile int manualAngularVelocityMradS = 400;
    private volatile int manualLeaseMs = 500;
    private TextView manualControlStatusView;
    private SeekBar startupDutyLeftBar;
    private SeekBar startupDutyRightBar;
    private TextView startupDutyLeftLabel;
    private TextView startupDutyRightLabel;
    private TextView startupDutyStatusView;
    private volatile int lastBenchControlState = -1;
    private volatile int lastBenchControlArmed = -1;
    private volatile int lastBenchControlFaultFlags;
    private volatile boolean benchControlStateKnown;
    private volatile boolean startupDutyPending;
    private volatile boolean startupDutyConfirmed;
    private volatile int confirmedStartupDutyLeft = TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE;
    private volatile int confirmedStartupDutyRight = TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE;
    private final ScheduledExecutorService heartbeatExecutor =
            Executors.newSingleThreadScheduledExecutor();
    private volatile ScheduledFuture<?> heartbeatTask;
    private int heartbeatCounter;
    private volatile long heartbeatPeriodMs = DEFAULT_HEARTBEAT_PERIOD_MS;
    private final AtomicBoolean batchCollectorRunning = new AtomicBoolean(false);
    private final Object sampleTraceLock = new Object();
    private final LinkedHashMap<Long, SampleTrace> sampleTraceByKey = new LinkedHashMap<>();
    private volatile long lastCzarResponseRxNs;
    private volatile long lastHeartbeatResponseNs;
    private volatile long lastMotionStatusNs;
    private volatile long moveLeaseExpiresNs;
    private volatile int lastMotionState = -1;
    private volatile int lastMotionCommandResult = -1;
    private final AtomicLong stopResponsesValidated = new AtomicLong();
    private long lastLoggedRxQueueDequeueNs;
    private final ExecutorService logExecutor = Executors.newSingleThreadExecutor();
    private final ScheduledExecutorService diagnosticExecutor = Executors.newSingleThreadScheduledExecutor();
    private volatile ScheduledFuture<?> diagnosticPollTask;
    private volatile MotionDiagnosticCsvWriter diagnosticCsvWriter;
    private final AtomicBoolean diagnosticRecorderActive = new AtomicBoolean(false);
    private final AtomicBoolean diagnosticPollPending = new AtomicBoolean(false);
    private final MotionDiagnosticSequenceTracker diagnosticSequenceTracker =
            new MotionDiagnosticSequenceTracker();
    private volatile boolean lastAckValid;
    private volatile int lastAckSessionId;
    private volatile int lastAckSequence;
    private volatile boolean ackRetryPending;
    private volatile int ackRetrySessionId;
    private volatile int ackRetrySequence;
    private final AtomicBoolean captureRunning = new AtomicBoolean(false);
    private final AtomicBoolean syntheticGeneratorRunning = new AtomicBoolean(false);
    private final AtomicBoolean syntheticGeneratorActive = new AtomicBoolean(false);
    private final ExecutorService syntheticExecutor = Executors.newSingleThreadExecutor();
    private volatile boolean localOnlyCapture;
    private volatile String activeTestScenario = "LIVE_IMU";
    private volatile String pendingSyntheticUsbProfile;
    private Button localCaptureButton;
    private TextView testStatusView;
    private View linkPageView;
    private View testPageView;
    private volatile List<String> lastRunRamRows = Collections.emptyList();
    private final List<String> autoRunProfiles = Arrays.asList(
            "STATIONARY", "YAW_ONLY", "SMOOTH_TILT", "DIRECTIONAL_SWEEP", "IMPULSE", "MIXED");
    private volatile boolean autoRunActive;
    private boolean autoRunUsb;
    private int autoRunIndex;
    private String autoRunId = "";
    private File autoRunSummaryFile;
    private volatile ServiceTimingV1.Snapshot lastAutoTimingSnapshot;
    private Runnable afterCaptureStopped;
    private Runnable afterCaptureReady;
    private volatile long currentSessionStartNs;
    private final AtomicBoolean transactionRunning = new AtomicBoolean(false);
    private final AtomicLong txQueueDrops = new AtomicLong();
    private final AtomicLong schedulerBatchDrops = new AtomicLong();
    private final AtomicLong heartbeatQueueDrops = new AtomicLong();
    private final AtomicLong heartbeatTxCompleted = new AtomicLong();
    private final AtomicLong heartbeatResponsesValidated = new AtomicLong();
    private final AtomicLong motionCommandQueueDrops = new AtomicLong();
    private final AtomicLong motionCommandTxCompleted = new AtomicLong();
    private final AtomicLong motionCommandResponsesValidated = new AtomicLong();
    private final AtomicLong motionCommandRejected = new AtomicLong();
    private final AtomicLong sensorSamples = new AtomicLong();
    private final AtomicLong batchAttempted = new AtomicLong();
    private final AtomicLong batchTokenCounter = new AtomicLong();
    private final AtomicLong czarRxMatched = new AtomicLong();
    private final AtomicLong motionResultDecoded = new AtomicLong();
    private final AtomicLong configTransactions = new AtomicLong();
    private final AtomicLong motionResultV2Decoded = new AtomicLong();
    private final AtomicLong imuRecordsSent = new AtomicLong();
    private final AtomicLong motionResultsReceived = new AtomicLong();
    private final AtomicLong czarTxFrames = new AtomicLong();
    private final AtomicLong czarRxFrames = new AtomicLong();
    private final AtomicLong unmatchedResponses = new AtomicLong();
    private final AtomicLong timeouts = new AtomicLong();
    private final AtomicInteger sequence = new AtomicInteger();
    private final SecureRandom random = new SecureRandom();
    private volatile int sessionId = random.nextInt();
    private volatile int streamId = random.nextInt();
    private final CzarProtocol.StreamDecoder decoder = new CzarProtocol.StreamDecoder();
    private final Object pendingLock = new Object();
    private boolean pendingActive;
    private boolean pendingAborted;
    private int pendingSequence;
    private CzarProtocol.Response pendingResponse;
    private long pendingRxNs;
    private volatile SessionLogger logger;
    private long appMessageId;
    private long commandId;
    private long sensorSequenceAccel;
    private long sensorSequenceGyro;
    private long sensorSequenceGame;
    private volatile String lastResult = "No response yet";
    private volatile String lastTransport = "USB disconnected";
    private volatile String lastError = "None";

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        reader = new AndroidImuReader(this, this, RING_CAPACITY, FILTER_WINDOW);
        buildUi();
        startAndBindUsbService();
        refreshStatus();
    }

    private boolean usbServiceStartPending;

    private void startAndBindUsbService() {
        if (Build.VERSION.SDK_INT >= 33
                && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                != android.content.pm.PackageManager.PERMISSION_GRANTED) {
            usbServiceStartPending = true;
            requestPermissions(new String[] { Manifest.permission.POST_NOTIFICATIONS }, 2101);
            return;
        }
        startUsbServiceAndBind();
    }

    private void startUsbServiceAndBind() {
        Intent serviceIntent = new Intent(this, ImuUsbService.class)
                .setAction(ImuUsbService.ACTION_START);
        // Start as a regular service while it discovers the device and requests
        // USB permission. ImuUsbService promotes itself after access is granted.
        startService(serviceIntent);
        serviceBound = bindService(new Intent(this, ImuUsbService.class),
                usbServiceConnection, Context.BIND_AUTO_CREATE);
        if (!serviceBound) lastTransport = "USB service bind failed";
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions,
                                           int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == 2101 && usbServiceStartPending) {
            usbServiceStartPending = false;
            startUsbServiceAndBind();
        }
    }

    private boolean isUsbConnected() {
        ImuUsbService current = usbService;
        return current != null && current.isConnected();
    }

    private void buildUi() {
        LinearLayout screen = new LinearLayout(this);
        screen.setOrientation(LinearLayout.VERTICAL);
        screen.setPadding(16, 10, 16, 8);

        // Fixed-height live area: telemetry text must never push tuning controls.
        TextView title = new TextView(this);
        title.setText("ROBOT MOTION LINK / IMU → STM32");
        title.setTextSize(19);
        screen.addView(title);

        statusView = new TextView(this);
        statusView.setTextSize(12);
        statusView.setMinHeight(dp(88));
        statusView.setMaxLines(6);
        statusView.setEllipsize(android.text.TextUtils.TruncateAt.END);
        screen.addView(statusView);

        LinearLayout diagnosticButtons = new LinearLayout(this);
        diagnosticButtons.setOrientation(LinearLayout.HORIZONTAL);
        diagnosticStartButton = new Button(this);
        diagnosticStartButton.setText("START DRIVE DIAGNOSTICS");
        diagnosticStartButton.setOnClickListener(v -> startMotionDiagnosticRecording());
        diagnosticButtons.addView(diagnosticStartButton, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        diagnosticStopButton = new Button(this);
        diagnosticStopButton.setText("STOP & SAVE");
        diagnosticStopButton.setEnabled(false);
        diagnosticStopButton.setOnClickListener(v -> stopMotionDiagnosticRecording());
        diagnosticButtons.addView(diagnosticStopButton, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        screen.addView(diagnosticButtons);
        diagnosticStatusView = new TextView(this);
        diagnosticStatusView.setText("Drive diagnostics: OFF");
        diagnosticStatusView.setTextSize(11);
        screen.addView(diagnosticStatusView);

        LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        connectButton = new Button(this);
        connectButton.setText("CONNECT");
        connectButton.setOnClickListener(v -> scanDevices());
        buttons.addView(connectButton, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        startButton = new Button(this);
        startButton.setText("START");
        startButton.setEnabled(false);
        startButton.setOnClickListener(v -> startCapture());
        buttons.addView(startButton, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        stopButton = new Button(this);
        stopButton.setText("STOP");
        stopButton.setEnabled(false);
        stopButton.setOnClickListener(v -> stopCapture());
        buttons.addView(stopButton, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        motionStopButton = new Button(this);
        motionStopButton.setText("MOTION STOP");
        motionStopButton.setEnabled(false);
        motionStopButton.setOnClickListener(v -> requestMotionStop());
        buttons.addView(motionStopButton, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        screen.addView(buttons);

        eventView = new TextView(this);
        eventView.setTextSize(15);
        eventView.setText("Event: NONE");
        eventView.setMinHeight(dp(64));
        eventView.setMaxLines(3);
        eventView.setEllipsize(android.text.TextUtils.TruncateAt.END);
        screen.addView(eventView);

        countersView = new TextView(this);
        countersView.setTextSize(11);
        countersView.setMinHeight(dp(36));
        countersView.setMaxLines(2);
        countersView.setEllipsize(android.text.TextUtils.TruncateAt.END);
        screen.addView(countersView);

        TextView tuningHeading = new TextView(this);
        tuningHeading.setText("STM32 DETECTOR TUNING");
        tuningHeading.setTextSize(16);
        screen.addView(tuningHeading);

        // Only the tuning panel scrolls. Its position is independent of live telemetry.
        LinearLayout tuningRoot = new LinearLayout(this);
        tuningRoot.setOrientation(LinearLayout.VERTICAL);
        tuningRoot.setPadding(0, 0, 0, dp(12));
        addTuningPanel(tuningRoot);
        ScrollView tuningScroll = new ScrollView(this);
        tuningScroll.setFillViewport(false);
        tuningScroll.addView(tuningRoot);
        screen.addView(tuningScroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        LinearLayout tabs = new LinearLayout(this);
        Button linkTab = new Button(this);
        linkTab.setText("LINK");
        linkTab.setOnClickListener(v -> showBenchPage(false));
        Button testsTab = new Button(this);
        testsTab.setText("TESTS / LOCAL");
        testsTab.setOnClickListener(v -> showBenchPage(true));
        tabs.addView(linkTab, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        tabs.addView(testsTab, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        root.addView(tabs);

        ScrollView testScroll = new ScrollView(this);
        LinearLayout testPage = new LinearLayout(this);
        testPage.setOrientation(LinearLayout.VERTICAL);
        testPage.setPadding(16, 12, 16, 12);
        TextView testTitle = new TextView(this);
        testTitle.setText("BENCH SCENARIOS / ANDROID SIDE");
        testTitle.setTextSize(18);
        testPage.addView(testTitle);
        addManualControlPanel(testPage);
        TextView testInfo = new TextView(this);
        testInfo.setText("LOCAL capture never opens or writes USB. Synthetic profiles enter the same bounded sample queue and batch collector as SensorManager samples. They are test vectors, not physical robot motion.");
        testInfo.setTextSize(12);
        testPage.addView(testInfo);
        testStatusView = new TextView(this);
        testStatusView.setText("Idle");
        testPage.addView(testStatusView);
        localCaptureButton = new Button(this);
        localCaptureButton.setText("CAPTURE REAL IMU / LOCAL CSV");
        localCaptureButton.setOnClickListener(v -> startLocalPhysicalCapture());
        testPage.addView(localCaptureButton);
        String[] profiles = {"STATIONARY", "YAW_ONLY", "SMOOTH_TILT", "DIRECTIONAL_SWEEP", "IMPULSE", "MIXED"};
        for (String profile : profiles) {
            Button run = new Button(this);
            run.setText("RUN LOCAL SYNTHETIC: " + profile);
            run.setOnClickListener(v -> startSyntheticScenario(profile));
            testPage.addView(run);
            Button runUsb = new Button(this);
            runUsb.setText("RUN USB END-TO-END: " + profile);
            runUsb.setOnClickListener(v -> startSyntheticUsbScenario(profile));
            testPage.addView(runUsb);
        }
        Button stopLocal = new Button(this);
        stopLocal.setText("STOP CAPTURE / TEST");
        stopLocal.setOnClickListener(v -> stopCapture());
        testPage.addView(stopLocal);
        Button commandStop = new Button(this);
        commandStop.setText("QUEUE STM32 MOTION STOP");
        commandStop.setOnClickListener(v -> {
            boolean queued = requestMotionStop();
            if (testStatusView != null) testStatusView.setText("MOTION STOP queued=" + queued
                    + "; this tests command transport, not physical stop completion.");
        });
        testPage.addView(commandStop);
        Button commandZero = new Button(this);
        commandZero.setText("QUEUE ZERO-VELOCITY SET_MOTION");
        commandZero.setOnClickListener(v -> {
            boolean queued = requestSetMotion(0, 0, 500, 0);
            if (testStatusView != null) testStatusView.setText("ZERO SET_MOTION queued=" + queued
                    + "; firmware may reject while controller is not ready.");
        });
        testPage.addView(commandZero);
        Button runLocalSuite = new Button(this);
        runLocalSuite.setText("RUN FULL LOCAL SUITE (5 x 8 s)");
        runLocalSuite.setOnClickListener(v -> startAutomaticSuite(false));
        testPage.addView(runLocalSuite);
        Button runUsbSuite = new Button(this);
        runUsbSuite.setText("RUN FULL USB SUITE (5 x 8 s)");
        runUsbSuite.setOnClickListener(v -> startAutomaticSuite(true));
        testPage.addView(runUsbSuite);
        Button cancelSuite = new Button(this);
        cancelSuite.setText("CANCEL AUTOMATIC SUITE");
        cancelSuite.setOnClickListener(v -> cancelAutomaticSuite());
        testPage.addView(cancelSuite);
        Button ramView = new Button(this);
        ramView.setText("VIEW LAST RAM BUFFER");
        ramView.setOnClickListener(v -> showRecentRamRows());
        testPage.addView(ramView);
        Button timingSnapshot = new Button(this);
        timingSnapshot.setText("STM32 SERVICE TIMING / SNAPSHOT");
        timingSnapshot.setOnClickListener(v -> queueServiceTiming(ServiceTimingV1.OP_SNAPSHOT));
        testPage.addView(timingSnapshot);
        Button timingReset = new Button(this);
        timingReset.setText("STM32 SERVICE TIMING / RESET");
        timingReset.setOnClickListener(v -> queueServiceTiming(ServiceTimingV1.OP_RESET));
        testPage.addView(timingReset);
        TextView timingInfo = new TextView(this);
        timingInfo.setText("STM32 timing requests are P2 diagnostics sent by the existing TX owner. Reset returns the pre-reset snapshot; after its ACK, request SNAPSHOT again to verify reset.");
        testPage.addView(timingInfo);
        testScroll.addView(testPage);
        testPageView = testScroll;
        linkPageView = screen;
        root.addView(screen, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        root.addView(testScroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        testPageView.setVisibility(View.GONE);
        setContentView(root);
    }


    private void addManualControlPanel(LinearLayout root) {
        TextView heading = new TextView(this);
        heading.setText("TRACTION MANUAL CONSOLE / BENCH CONTROL V1");
        heading.setTextSize(17);
        root.addView(heading);

        manualControlStatusView = new TextView(this);
        manualControlStatusView.setText("Controller state: UNKNOWN / no confirmed response");
        manualControlStatusView.setMinHeight(dp(44));
        root.addView(manualControlStatusView);

        LinearLayout armRow = new LinearLayout(this);
        Button arm = new Button(this);
        arm.setText("ARM");
        arm.setOnClickListener(v -> requestBenchControl(BenchControlV1.OP_ARM));
        armRow.addView(arm, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        Button disarm = new Button(this);
        disarm.setText("DISARM");
        disarm.setOnClickListener(v -> requestBenchControl(BenchControlV1.OP_DISARM));
        armRow.addView(disarm, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        Button stop = new Button(this);
        stop.setText("P0 STOP");
        stop.setOnClickListener(v -> requestMotionStop());
        armRow.addView(stop, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        root.addView(armRow);

        TextView linearLabel = new TextView(this);
        linearLabel.setText("LINEAR VELOCITY: 120 mm/s");
        root.addView(linearLabel);
        SeekBar linearVelocity = new SeekBar(this);
        linearVelocity.setMax(70);
        linearVelocity.setProgress(70);
        linearVelocity.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                manualLinearVelocityMmS = 50 + value;
                linearLabel.setText("LINEAR VELOCITY: " + manualLinearVelocityMmS + " mm/s");
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { }
        });
        root.addView(linearVelocity);

        TextView angularLabel = new TextView(this);
        angularLabel.setText("ANGULAR VELOCITY: 400 mrad/s");
        root.addView(angularLabel);
        SeekBar angularVelocity = new SeekBar(this);
        angularVelocity.setMax(550);
        angularVelocity.setProgress(350);
        angularVelocity.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                manualAngularVelocityMradS = 50 + value;
                angularLabel.setText("ANGULAR VELOCITY: "
                        + manualAngularVelocityMradS + " mrad/s");
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { }
        });
        root.addView(angularVelocity);

        TextView leaseLabel = new TextView(this);
        leaseLabel.setText("MOVE lease: 500 ms");
        root.addView(leaseLabel);
        SeekBar lease = new SeekBar(this);
        lease.setMax(1900);
        lease.setProgress(400);
        lease.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                manualLeaseMs = 100 + value;
                leaseLabel.setText("MOVE lease: " + manualLeaseMs + " ms");
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { }
        });
        root.addView(lease);

        TextView heartbeatLabel = new TextView(this);
        heartbeatLabel.setText("HEARTBEAT interval: 500 ms (Android producer cadence)");
        root.addView(heartbeatLabel);
        SeekBar heartbeat = new SeekBar(this);
        heartbeat.setMax(1900);
        heartbeat.setProgress(400);
        heartbeat.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                heartbeatPeriodMs = 100L + value;
                heartbeatLabel.setText("HEARTBEAT interval: " + heartbeatPeriodMs
                        + " ms (Android producer cadence)");
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) {
                if (captureRunning.get() || manualControlSessionActive)
                    startHeartbeatProducer();
            }
        });
        root.addView(heartbeat);

        LinearLayout directions = new LinearLayout(this);
        Button forward = directionButton("FORWARD", 1, 0);
        Button reverse = directionButton("REVERSE", -1, 0);
        Button left = directionButton("ROTATE LEFT", 0, 1);
        Button right = directionButton("ROTATE RIGHT", 0, -1);
        directions.addView(forward, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        directions.addView(reverse, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        root.addView(directions);
        LinearLayout turns = new LinearLayout(this);
        turns.addView(left, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        turns.addView(right, new LinearLayout.LayoutParams(0,
                LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        root.addView(turns);
        TextView note = new TextView(this);
        note.setText("Hold a direction to request motion; release sends P0 STOP. "
                + "STM32 acceptance is authoritative. USB TX is not proof of physical movement.");
        root.addView(note);
        TextView safetyNote = new TextView(this);
        safetyNote.setText("STM32 link-watchdog timeout is firmware configuration, not this Android slider. It is not commissioned in the current zeroed controller profile.");
        root.addView(safetyNote);
    }

    private void addStartupDutyControls(LinearLayout root) {
        TextView heading = new TextView(this);
        heading.setText("STM32 STARTUP DUTY / TEMPORARY RAM");
        heading.setTextSize(15);
        root.addView(heading);

        startupDutyStatusView = new TextView(this);
        startupDutyStatusView.setText("STM32 applied value: unconfirmed; expected reset default 200/200‰.");
        root.addView(startupDutyStatusView);

        startupDutyLeftLabel = new TextView(this);
        startupDutyLeftLabel.setText("LEFT startup duty: 200‰");
        root.addView(startupDutyLeftLabel);
        startupDutyLeftBar = new SeekBar(this);
        startupDutyLeftBar.setMax(TractionStartupDutyV1.MAX_DUTY_PERMILLE);
        startupDutyLeftBar.setProgress(TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE);
        startupDutyLeftBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                startupDutyLeftLabel.setText("LEFT startup duty: " + value + "‰");
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { requestStartupDutyUpdate(); }
        });
        root.addView(startupDutyLeftBar);

        startupDutyRightLabel = new TextView(this);
        startupDutyRightLabel.setText("RIGHT startup duty: 200‰");
        root.addView(startupDutyRightLabel);
        startupDutyRightBar = new SeekBar(this);
        startupDutyRightBar.setMax(TractionStartupDutyV1.MAX_DUTY_PERMILLE);
        startupDutyRightBar.setProgress(TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE);
        startupDutyRightBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                startupDutyRightLabel.setText("RIGHT startup duty: " + value + "‰");
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { requestStartupDutyUpdate(); }
        });
        root.addView(startupDutyRightBar);
        refreshStartupDutyUi();
    }

    private boolean isStartupDutySafeToRequest() {
        return StartupDutyControlPolicy.canEdit(
                isUsbConnected(), benchControlStateKnown, lastBenchControlState,
                lastMotionState, lastBenchControlArmed, lastBenchControlFaultFlags,
                startupDutyPending);
    }

    private void resetStartupDutyStateForTransport() {
        startupDutyPending = false;
        startupDutyConfirmed = false;
        confirmedStartupDutyLeft = TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE;
        confirmedStartupDutyRight = TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE;
        benchControlStateKnown = false;
        lastBenchControlState = -1;
        lastBenchControlArmed = -1;
        lastBenchControlFaultFlags = 0;
        lastMotionState = -1;
        runOnUiThread(() -> {
            if (startupDutyLeftBar != null) startupDutyLeftBar.setProgress(
                    TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE);
            if (startupDutyRightBar != null) startupDutyRightBar.setProgress(
                    TractionStartupDutyV1.DEFAULT_DUTY_PERMILLE);
            refreshStartupDutyUi();
        });
    }

    private void refreshStartupDutyUi() {
        runOnUiThread(() -> {
            boolean safe = isStartupDutySafeToRequest();
            if (startupDutyLeftBar != null) startupDutyLeftBar.setEnabled(safe);
            if (startupDutyRightBar != null) startupDutyRightBar.setEnabled(safe);
            if (startupDutyStatusView != null) {
                String value = startupDutyConfirmed
                        ? confirmedStartupDutyLeft + "/" + confirmedStartupDutyRight + "‰ confirmed by STM32"
                        : "STM32 applied value: unconfirmed; expected reset default 200/200‰";
                if (startupDutyPending) value = "STM32 startup duty update pending; " + value;
                else if (!safe) value += " | locked: require USB + DISARMED SAFE_STANDBY + no faults";
                startupDutyStatusView.setText(value);
            }
        });
    }

    private boolean requestStartupDutyUpdate() {
        if (!isStartupDutySafeToRequest()) {
            appendLog("STARTUP_DUTY_LOCAL_REJECTED;reason=UNSAFE_OR_UNKNOWN_STATE");
            refreshStartupDutyUi();
            return false;
        }
        if (startupDutyLeftBar == null || startupDutyRightBar == null) return false;
        int left = startupDutyLeftBar.getProgress();
        int right = startupDutyRightBar.getProgress();
        long now = SystemClock.elapsedRealtimeNanos();
        RobotControlPriorityScheduler.ControlOfferStatus status = txScheduler.offerControl(
                RobotControlPriorityScheduler.Kind.TRACTION_STARTUP_DUTY,
                ScheduledTxMessage.forStartupDuty(left, right), now);
        trace("STARTUP_DUTY_QUEUED", "left_permille=" + left + ";right_permille=" + right
                + ";offer_status=" + status + ";transport_generation=" + activeTransportGeneration);
        if (status != RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED
                && status != RobotControlPriorityScheduler.ControlOfferStatus.REPLACED_PENDING) {
            lastError = "Startup duty queue rejected: " + status;
            appendLog(lastError);
            refreshStartupDutyUi();
            return false;
        }
        startupDutyPending = true;
        refreshStartupDutyUi();
        ensureTxOwnerRunning();
        return true;
    }

    private Button directionButton(String label, int linear, int angular) {
        Button button = new Button(this);
        button.setText(label);
        button.setOnTouchListener((view, event) -> {
            if (event.getAction() == MotionEvent.ACTION_DOWN) {
                int l = linear != 0 ? (linear > 0 ? manualLinearVelocityMmS : -manualLinearVelocityMmS) : 0;
                int a = angular != 0 ? (angular > 0 ? manualAngularVelocityMradS : -manualAngularVelocityMradS) : 0;
                requestSetMotion(l, a, manualLeaseMs, 0);
                return true;
            }
            if (event.getAction() == MotionEvent.ACTION_UP
                    || event.getAction() == MotionEvent.ACTION_CANCEL) {
                requestMotionStop();
                return true;
            }
            return true;
        });
        return button;
    }

    private void ensureTxOwnerRunning() {
        if (txOwnerActive.compareAndSet(false, true)) {
            txExecutor.execute(this::batchWorker);
        }
    }

    private boolean requestBenchControl(int operation) {
        if (!isUsbConnected()) {
            lastError = "Bench control requires USB connection";
            refreshStatus();
            return false;
        }
        manualControlSessionActive = true;
        long now = SystemClock.elapsedRealtimeNanos();
        if (operation == BenchControlV1.OP_ARM) {
            txScheduler.offerControl(RobotControlPriorityScheduler.Kind.HEARTBEAT,
                    ScheduledTxMessage.forHeartbeat(), now);
            startHeartbeatProducer();
        }
        RobotControlPriorityScheduler.ControlOfferStatus status =
                txScheduler.offerControl(RobotControlPriorityScheduler.Kind.BENCH_CONTROL,
                        ScheduledTxMessage.forBenchControl(operation), now);
        trace("BENCH_CONTROL_QUEUED", "operation=" + operation
                + ";offer_status=" + status + ";enqueued_ns=" + now);
        if (status == RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED) {
            ensureTxOwnerRunning();
            refreshStatus();
            return true;
        }
        lastError = "Bench control queue rejected: " + status;
        refreshStatus();
        return false;
    }

    private void sendBenchControl(int operation, long enqueuedAtNs, long dequeuedAtNs) {
        int messageId = nextApplicationMessageId();
        int requestId = benchRequestId.incrementAndGet();
        byte[] payload = BenchControlV1.encodeCommand(
                new BenchControlV1.Command(messageId, requestId, operation));
        trace("BENCH_CONTROL_SEND_BEGIN", "operation=" + operation
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";request_id=" + Integer.toUnsignedString(requestId)
                + ";queue_wait_ns=" + Math.max(0L, dequeuedAtNs - enqueuedAtNs));
        RawTransaction raw = executeCzarRaw(payload);
        if (!raw.ok || raw.response == null) {
            lastError = "BENCH_CONTROL transaction failed: " + raw.error;
            appendLog(lastError);
            refreshStatus();
            return;
        }
        try {
            BenchControlV1.Response response = BenchControlV1.decodeResponse(
                    raw.response.payload, messageId, requestId);
            lastBenchControlState = response.controllerState;
            lastBenchControlArmed = response.armed;
            lastBenchControlFaultFlags = response.faultFlags;
            benchControlStateKnown = true;
            lastMotionState = response.controllerState;
            String state = "BENCH CONTROL " + (response.operation == BenchControlV1.OP_ARM
                    ? "ARM" : "DISARM") + ": "
                    + (response.result == BenchControlV1.RESULT_ACCEPTED ? "ACCEPTED" : "REJECTED")
                    + "\nstate=" + response.controllerState + " armed=" + response.armed
                    + " reason=0x" + Integer.toHexString(response.reasonCode)
                    + " faults=0x" + Integer.toHexString(response.faultFlags);
            runOnUiThread(() -> {
                if (manualControlStatusView != null) manualControlStatusView.setText(state);
            });
            appendLog("BENCH_CONTROL_RESULT;" + state.replace('\n', ';')
                    + ";rtt_ns=" + raw.rttNs);
            if (response.operation == BenchControlV1.OP_DISARM
                    && response.result == BenchControlV1.RESULT_ACCEPTED) {
                if (response.controllerState == TractionStartupDutyV1.STATE_SAFE_STANDBY
                        && response.armed == 0) {
                    manualControlSessionActive = false;
                    cancelHeartbeatProducer();
                } else {
                    manualControlSessionActive = true;
                    startHeartbeatProducer();
                }
            }
            refreshStartupDutyUi();
        } catch (IllegalArgumentException error) {
            lastError = "BENCH_CONTROL response decode: " + error.getMessage();
            appendLog(lastError);
        }
        refreshStatus();
    }

    /** Called only by the single TX owner. */
    private void sendStartupDuty(int leftPermille, int rightPermille,
                                 long enqueuedAtNs, long dequeuedAtNs) {
        int messageId = nextApplicationMessageId();
        int requestId = benchRequestId.incrementAndGet();
        byte[] payload = TractionStartupDutyV1.encodeCommand(
                new TractionStartupDutyV1.Command(messageId, requestId, leftPermille, rightPermille));
        trace("STARTUP_DUTY_SEND_BEGIN", "message_id=" + Integer.toUnsignedString(messageId)
                + ";request_id=" + Integer.toUnsignedString(requestId)
                + ";left_permille=" + leftPermille + ";right_permille=" + rightPermille
                + ";queue_wait_ns=" + Math.max(0L, dequeuedAtNs - enqueuedAtNs));
        RawTransaction raw = executeCzarRaw(payload);
        if (!raw.ok || raw.response == null) {
            startupDutyPending = false;
            startupDutyConfirmed = false;
            lastError = "TRACTION_STARTUP_DUTY transaction failed: " + raw.error
                    + "; application result is unconfirmed";
            appendLog(lastError);
            refreshStartupDutyUi();
            return;
        }
        try {
            TractionStartupDutyV1.Response response = TractionStartupDutyV1.decodeResponse(
                    raw.response.payload, messageId, requestId);
            startupDutyPending = false;
            startupDutyConfirmed = true;
            lastBenchControlState = response.controllerState;
            lastBenchControlArmed = response.armed;
            lastBenchControlFaultFlags = response.faultFlags;
            benchControlStateKnown = true;
            lastMotionState = response.controllerState;
            confirmedStartupDutyLeft = response.appliedLeftPermille;
            confirmedStartupDutyRight = response.appliedRightPermille;
            String result = "STM32 startup duty "
                    + (response.result == TractionStartupDutyV1.RESULT_ACCEPTED ? "ACCEPTED" : "REJECTED")
                    + "; requested=" + response.requestedLeftPermille + "/" + response.requestedRightPermille + "‰"
                    + "; applied=" + response.appliedLeftPermille + "/" + response.appliedRightPermille + "‰"
                    + "; state=" + response.controllerState + "; armed=" + response.armed
                    + "; reason=" + response.reason + "; faults=0x" + Integer.toHexString(response.faultFlags);
            runOnUiThread(() -> {
                if (startupDutyLeftBar != null) startupDutyLeftBar.setProgress(response.appliedLeftPermille);
                if (startupDutyRightBar != null) startupDutyRightBar.setProgress(response.appliedRightPermille);
                if (manualControlStatusView != null) manualControlStatusView.setText(result);
                refreshStartupDutyUi();
            });
            appendLog("STARTUP_DUTY_RESULT;" + result.replace(';', ',') + ";rtt_ns=" + raw.rttNs);
            trace("STARTUP_DUTY_SEND_END", "result=" + response.result + ";reason=" + response.reason
                    + ";applied_left=" + response.appliedLeftPermille
                    + ";applied_right=" + response.appliedRightPermille);
        } catch (IllegalArgumentException error) {
            startupDutyPending = false;
            startupDutyConfirmed = false;
            lastError = "TRACTION_STARTUP_DUTY response decode: " + error.getMessage();
            appendLog(lastError);
            refreshStartupDutyUi();
        }
    }

    private void addTuningPanel(LinearLayout root) {
        TextView heading = new TextView(this);
        heading.setText("\nSTM32 DETECTOR TUNING / TEMPORARY RAM");
        heading.setTextSize(17);
        root.addView(heading);

        configStatusView = new TextView(this);
        configStatusView.setText("Config: DEFAULT selected locally; SET activates adaptive V2.");
        configStatusView.setTextSize(12);
        root.addView(configStatusView);

        String[] axes = {"X", "Y", "Z"};
        float[] defaults = selectedConfig.axisThresholdMps2;
        for (int i = 0; i < 3; i++) {
            final int axis = i;
            axisThresholdLabels[i] = new TextView(this);
            root.addView(axisThresholdLabels[i]);
            axisThresholdBars[i] = addSeekBar(root, 1, 200,
                    Math.round(defaults[i] * 10.0f),
                    value -> {
                        updateAxisLabel(axis, value / 10.0f);
                        selectedConfig = readConfigFromControls();
                    });
            updateAxisLabel(i, defaults[i]);
        }

        impactThresholdLabel = new TextView(this);
        root.addView(impactThresholdLabel);
        impactThresholdBar = addSeekBar(root, 20, 400,
                Math.round(selectedConfig.impactThresholdMps2 * 10.0f),
                value -> {
                    impactThresholdLabel.setText(String.format(Locale.US,
                            "IMPACT threshold: %.1f m/s²", value / 10.0f));
                    selectedConfig = readConfigFromControls();
                });
        impactThresholdLabel.setText(String.format(Locale.US, "IMPACT threshold: %.1f m/s²",
                selectedConfig.impactThresholdMps2));

        tiltThresholdLabel = new TextView(this);
        root.addView(tiltThresholdLabel);
        tiltThresholdBar = addSeekBar(root, 5, 90,
                Math.round(selectedConfig.tiltThresholdDeg),
                value -> {
                    tiltThresholdLabel.setText("TILT angle: " + value + "°");
                    selectedConfig = readConfigFromControls();
                });
        tiltThresholdLabel.setText("TILT angle: " + Math.round(selectedConfig.tiltThresholdDeg) + "°");

        baselineWindowLabel = new TextView(this);
        root.addView(baselineWindowLabel);
        baselineWindowBar = addSeekBar(root, 3, 64,
                selectedConfig.baselineWindowSamples,
                value -> {
                    baselineWindowLabel.setText("Baseline window: " + value + " samples");
                    selectedConfig = readConfigFromControls();
                });
        baselineWindowLabel.setText("Baseline window: " + selectedConfig.baselineWindowSamples + " samples");

        triggerSamplesLabel = new TextView(this);
        root.addView(triggerSamplesLabel);
        triggerSamplesBar = addSeekBar(root, 1, 20,
                selectedConfig.triggerSamples,
                value -> {
                    triggerSamplesLabel.setText("Trigger confirmation: " + value + " samples");
                    selectedConfig = readConfigFromControls();
                });
        triggerSamplesLabel.setText("Trigger confirmation: " + selectedConfig.triggerSamples + " samples");

        rearmSamplesLabel = new TextView(this);
        root.addView(rearmSamplesLabel);
        rearmSamplesBar = addSeekBar(root, 1, 100,
                selectedConfig.rearmSamples,
                value -> {
                    rearmSamplesLabel.setText("Rearm stability: " + value + " samples");
                    selectedConfig = readConfigFromControls();
                });
        rearmSamplesLabel.setText("Rearm stability: " + selectedConfig.rearmSamples + " samples");

        cooldownLabel = new TextView(this);
        root.addView(cooldownLabel);
        cooldownBar = addSeekBar(root, 0, 2000,
                selectedConfig.cooldownMs,
                value -> {
                    cooldownLabel.setText("Cooldown: " + value + " ms");
                    selectedConfig = readConfigFromControls();
                });
        cooldownLabel.setText("Cooldown: " + selectedConfig.cooldownMs + " ms");

        applyConfigButton = new Button(this);
        applyConfigButton.setText("APPLY CONFIG TO STM32");
        applyConfigButton.setEnabled(false);
        applyConfigButton.setOnClickListener(v -> applySelectedConfig());
        root.addView(applyConfigButton);

        defaultsConfigButton = new Button(this);
        defaultsConfigButton.setText("LOAD DEFAULTS");
        defaultsConfigButton.setOnClickListener(v -> setControls(Config.defaults()));
        root.addView(defaultsConfigButton);
    }

    private interface SeekChange {
        void onChanged(int value);
    }

    private SeekBar addSeekBar(LinearLayout root, int min, int max,
                               int initial, SeekChange callback) {
        SeekBar bar = new SeekBar(this);
        bar.setMax(max - min);
        bar.setProgress(Math.max(0, Math.min(max - min, initial - min)));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar seekBar, int progress,
                                                    boolean fromUser) {
                callback.onChanged(progress + min);
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) { }
            @Override public void onStopTrackingTouch(SeekBar seekBar) { }
        });
        root.addView(bar);
        return bar;
    }

    private void setTuningControlsEnabled(boolean enabled) {
        boolean active = enabled && captureRunning.get() && adaptiveV2Active;
        for (SeekBar bar : axisThresholdBars) {
            if (bar != null) bar.setEnabled(active);
        }
        if (impactThresholdBar != null) impactThresholdBar.setEnabled(active);
        if (tiltThresholdBar != null) tiltThresholdBar.setEnabled(active);
        if (baselineWindowBar != null) baselineWindowBar.setEnabled(active);
        if (triggerSamplesBar != null) triggerSamplesBar.setEnabled(active);
        if (rearmSamplesBar != null) rearmSamplesBar.setEnabled(active);
        if (cooldownBar != null) cooldownBar.setEnabled(active);
        if (defaultsConfigButton != null) defaultsConfigButton.setEnabled(active);
        if (applyConfigButton != null) applyConfigButton.setEnabled(active);
    }

    private void updateAxisLabel(int axis, float threshold) {
        axisThresholdLabels[axis].setText(String.format(Locale.US,
                "ACC %s residual threshold: %.1f m/s²",
                new String[] {"X", "Y", "Z"}[axis], threshold));
    }

    private Config readConfigFromControls() {
        float[] thresholds = new float[3];
        float[] rearm = new float[3];
        for (int i = 0; i < 3; i++) {
            thresholds[i] = (axisThresholdBars[i].getProgress() + 1) / 10.0f;
            rearm[i] = thresholds[i] * 0.5f;
        }
        float impact = (impactThresholdBar.getProgress() + 20) / 10.0f;
        return new Config(selectedConfig.configId, thresholds, rearm,
                impact, impact * 0.5f,
                tiltThresholdBar.getProgress() + 5.0f,
                baselineWindowBar.getProgress() + 3,
                triggerSamplesBar.getProgress() + 1,
                rearmSamplesBar.getProgress() + 1,
                cooldownBar.getProgress());
    }

    private void setControls(Config config) {
        for (int i = 0; i < 3; i++) {
            axisThresholdBars[i].setProgress(Math.round(config.axisThresholdMps2[i] * 10.0f) - 1);
            updateAxisLabel(i, config.axisThresholdMps2[i]);
        }
        impactThresholdBar.setProgress(Math.round(config.impactThresholdMps2 * 10.0f) - 20);
        impactThresholdLabel.setText(String.format(Locale.US, "IMPACT threshold: %.1f m/s²",
                config.impactThresholdMps2));
        tiltThresholdBar.setProgress(Math.round(config.tiltThresholdDeg) - 5);
        tiltThresholdLabel.setText("TILT angle: " + Math.round(config.tiltThresholdDeg) + "°");
        baselineWindowBar.setProgress(config.baselineWindowSamples - 3);
        baselineWindowLabel.setText("Baseline window: " + config.baselineWindowSamples + " samples");
        triggerSamplesBar.setProgress(config.triggerSamples - 1);
        triggerSamplesLabel.setText("Trigger confirmation: " + config.triggerSamples + " samples");
        rearmSamplesBar.setProgress(config.rearmSamples - 1);
        rearmSamplesLabel.setText("Rearm stability: " + config.rearmSamples + " samples");
        cooldownBar.setProgress(config.cooldownMs);
        cooldownLabel.setText("Cooldown: " + config.cooldownMs + " ms");
        selectedConfig = config;
    }

    private void applySelectedConfig() {
        if (!captureRunning.get()) {
            configStatusView.setText("Start IMU capture before applying. Config remains local.");
            return;
        }
        Config config = readConfigFromControls();
        synchronized (configLock) {
            pendingConfig = config;
        }
        configStatusView.setText("Config queued. Will apply between IMU batches.");
        refreshStatus();
    }

    private Config takePendingConfig() {
        synchronized (configLock) {
            Config result = pendingConfig;
            pendingConfig = null;
            return result;
        }
    }

    private void updateConfigUi(String text) {
        runOnUiThread(() -> {
            if (configStatusView != null) configStatusView.setText(text);
        });
    }

    private void scanDevices() {
        ImuUsbService current = usbService;
        if (current == null) {
            lastTransport = "USB service is not bound";
            refreshStatus();
            return;
        }
        lastTransport = "Scanning CDC ACM devices";
        refreshStatus();
        current.scanAndConnect();
    }

    private void onCzarResponse(CzarProtocol.Response response, long rxNs) {
        boolean queueAckRetry = false;
        synchronized (pendingLock) {
            if (pendingActive && response.sessionId == sessionId
                    && response.sequence == pendingSequence && pendingResponse == null) {
                pendingResponse = response;
                pendingRxNs = rxNs;
                pendingLock.notifyAll();
            } else {
                unmatchedResponses.incrementAndGet();
                if (lastAckValid && response.sessionId == lastAckSessionId
                        && response.sequence == lastAckSequence) {
                    ackRetrySessionId = response.sessionId;
                    ackRetrySequence = response.sequence;
                    ackRetryPending = true;
                    queueAckRetry = true;
                }
            }
        }
        if (queueAckRetry) {
            trace("RESPONSE_DUPLICATE_REACK_QUEUED",
                    "session=" + Integer.toUnsignedString(response.sessionId)
                            + ";seq=" + Integer.toUnsignedString(response.sequence));
        }
    }

    /** Drain duplicate-response ACKs on the single application TX worker. */
    private void drainPendingResponseAck() {
        int ackSession;
        int ackSequence;
        synchronized (pendingLock) {
            if (!ackRetryPending) return;
            ackSession = ackRetrySessionId;
            ackSequence = ackRetrySequence;
            ackRetryPending = false;
        }
        sendResponseAck(ackSession, ackSequence, "duplicate_response");
    }

    private void sendResponseAck(int ackSessionId, int ackSequence, String reason) {
        ImuUsbService current = usbService;
        if (current == null || !current.isConnected()) {
            trace("ACK_TX_SKIPPED", "seq=" + Integer.toUnsignedString(ackSequence)
                    + ";reason=" + reason + ";usb_disconnected=true");
            return;
        }

        final long txGeneration = activeTransportGeneration;
        byte[] ackFrame = CzarProtocol.encodeResponseAck(
                ackSessionId, ackSequence, SystemClock.elapsedRealtimeNanos());
        long startNs = SystemClock.elapsedRealtimeNanos();
        trace("ACK_TX_BEGIN", "session=" + Integer.toUnsignedString(ackSessionId)
                + ";seq=" + Integer.toUnsignedString(ackSequence)
                + ";reason=" + reason + ";frame_bytes=" + ackFrame.length);
        int sent;
        try {
            sent = current.sendUsbRequestOut(ackFrame, RESPONSE_ACK_TX_TIMEOUT_MS, txGeneration);
        } catch (RuntimeException error) {
            trace("ACK_TX_ERROR", "seq=" + Integer.toUnsignedString(ackSequence)
                    + ";reason=" + reason + ";error=" + error);
            return;
        }
        long durationNs = SystemClock.elapsedRealtimeNanos() - startNs;
        trace("ACK_TX_END", "session=" + Integer.toUnsignedString(ackSessionId)
                + ";seq=" + Integer.toUnsignedString(ackSequence)
                + ";reason=" + reason + ";sent=" + sent
                + ";frame_bytes=" + ackFrame.length + ";duration_ns=" + durationNs);
        if (sent != ackFrame.length) {
            trace("ACK_TX_ERROR", "seq=" + Integer.toUnsignedString(ackSequence)
                    + ";reason=" + reason + ";sent=" + sent
                    + ";expected=" + ackFrame.length);
        }
    }

    private void startCapture() {
        if (captureRunning.get() || !isUsbConnected()) return;
        localOnlyCapture = false;
        String syntheticUsbProfile = pendingSyntheticUsbProfile;
        pendingSyntheticUsbProfile = null;
        activeTestScenario = syntheticUsbProfile == null
                ? "LIVE_IMU_USB" : "SYNTHETIC_USB_" + syntheticUsbProfile;
        currentSessionStartNs = SystemClock.elapsedRealtimeNanos();
        File dir = getExternalFilesDir("imu");
        if (dir == null) dir = new File(getFilesDir(), "imu");
        String stamp = new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(new Date());
        try {
            logger = new SessionLogger(new File(dir, "motion_link_" + stamp + ".csv"));
        } catch (Exception e) {
            lastError = "Log open failed: " + e;
            refreshStatus();
            return;
        }

        sampleQueue.clear();
        txScheduler.clear();
        txScheduler.resetTelemetryDropCount();
        schedulerBatchDrops.set(0L);
        heartbeatQueueDrops.set(0L);
        heartbeatTxCompleted.set(0L);
        heartbeatResponsesValidated.set(0L);
        motionCommandQueueDrops.set(0L);
        motionCommandTxCompleted.set(0L);
        motionCommandResponsesValidated.set(0L);
        motionCommandRejected.set(0L);
        heartbeatCounter = 0;
        commandId = 0L;
        cancelHeartbeatProducer();
        batchCollectorRunning.set(false);
        synchronized (sampleTraceLock) { sampleTraceByKey.clear(); }
        lastCzarResponseRxNs = 0L;
        txQueueDrops.set(0L);
        synchronized (configLock) {
            pendingConfig = null;
        }
        captureRunning.set(true);
        sensorSamples.set(0L);
        batchAttempted.set(0L);
        batchTokenCounter.set(0L);
        motionResultsReceived.set(0L);
        czarTxFrames.set(0L);
        czarRxMatched.set(0L);
        motionResultDecoded.set(0L);
        motionResultV2Decoded.set(0L);
        configTransactions.set(0L);
        imuRecordsSent.set(0L);
        czarRxFrames.set(0L);
        unmatchedResponses.set(0L);
        timeouts.set(0L);
        sessionId = nextRandomId(sessionId);
        streamId = nextRandomId(streamId);
        sequence.set(0);
        synchronized (pendingLock) {
            lastAckValid = false;
            ackRetryPending = false;
        }
        appMessageId = 0L;
        sensorSequenceAccel = sensorSequenceGyro = sensorSequenceGame = 0L;
        activeConfigId = 0;
        adaptiveV2Active = false;

        int registered = 1;
        if (syntheticUsbProfile == null) {
            try {
                registered = reader.start(Arrays.asList(
                        new SensorRequest(Sensor.TYPE_ACCELEROMETER_UNCALIBRATED, 10_000, 0),
                        new SensorRequest(Sensor.TYPE_GYROSCOPE_UNCALIBRATED, 10_000, 0),
                        new SensorRequest(Sensor.TYPE_GAME_ROTATION_VECTOR, 20_000, 0)));
            } catch (RuntimeException error) {
                registered = 0;
                lastError = "Sensor start failed: " + error;
            }
        }
        if (registered == 0) {
            captureRunning.set(false);
            SessionLogger failed = logger;
            logger = null;
            if (failed != null) failed.close();
            refreshStatus();
            return;
        }
        stopButton.setEnabled(true);
        startButton.setEnabled(false);
        setTuningControlsEnabled(false);
        captureSyntheticProfile = syntheticUsbProfile;
        captureInitPending = true;
        ensureTxOwnerRunning();
        lastError = "None";
        refreshStatus();
    }

    private void startLocalPhysicalCapture() {
        startLocalCapture("LOCAL_PHYSICAL_IMU", false);
    }

    private void startSyntheticScenario(String scenario) {
        startLocalCapture("SYNTHETIC_" + scenario, true);
    }

    private void startSyntheticUsbScenario(String scenario) {
        if (captureRunning.get() || !isUsbConnected()) {
            lastError = "Synthetic USB scenario requires an idle app and connected STM32";
            if (autoRunActive) {
                autoRunActive = false;
                afterCaptureReady = null;
                if (testStatusView != null) testStatusView.setText(
                        "AUTOMATIC SUITE ABORTED: " + lastError);
            }
            refreshStatus();
            return;
        }
        pendingSyntheticUsbProfile = scenario;
        startCapture();
    }

    private void startLocalCapture(String scenario, boolean synthetic) {
        if (captureRunning.get()) return;
        File dir = getExternalFilesDir("imu");
        if (dir == null) dir = new File(getFilesDir(), "imu");
        String stamp = new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(new Date());
        try {
            logger = new SessionLogger(new File(dir, "bench_" + stamp + ".csv"));
        } catch (Exception error) {
            lastError = "Local recorder open failed: " + error;
            refreshStatus();
            return;
        }
        activeTestScenario = scenario;
        currentSessionStartNs = SystemClock.elapsedRealtimeNanos();
        localOnlyCapture = true;
        syntheticGeneratorRunning.set(false);
        sampleQueue.clear();
        txScheduler.clear();
        batchCollectorRunning.set(false);
        synchronized (sampleTraceLock) { sampleTraceByKey.clear(); }
        sensorSamples.set(0L);
        batchAttempted.set(0L);
        batchTokenCounter.set(0L);
        txQueueDrops.set(0L);
        sensorSequenceAccel = sensorSequenceGyro = sensorSequenceGame = 0L;
        captureRunning.set(true);

        int registered = 1;
        if (!synthetic) {
            try {
                registered = reader.start(Arrays.asList(
                        new SensorRequest(Sensor.TYPE_ACCELEROMETER_UNCALIBRATED, 10_000, 0),
                        new SensorRequest(Sensor.TYPE_GYROSCOPE_UNCALIBRATED, 10_000, 0),
                        new SensorRequest(Sensor.TYPE_GAME_ROTATION_VECTOR, 20_000, 0)));
            } catch (RuntimeException error) {
                registered = 0;
                lastError = "Local sensor start failed: " + error;
            }
        }
        if (registered == 0) {
            captureRunning.set(false);
            SessionLogger failed = logger;
            logger = null;
            if (failed != null) failed.close();
            refreshStatus();
            return;
        }
        batchCollectorRunning.set(true);
        batchCollectorExecutor.execute(this::batchCollectorWorker);
        stopButton.setEnabled(true);
        startButton.setEnabled(false);
        if (localCaptureButton != null) localCaptureButton.setEnabled(false);
        if (synthetic) startSyntheticGenerator(scenario);
        Runnable ready = afterCaptureReady;
        afterCaptureReady = null;
        if (ready != null) ready.run();
        if (testStatusView != null) testStatusView.setText("RUNNING: " + scenario
                + "\nLOCAL ONLY: no USB CDC TX; no STM32 response expected.");
        SessionLogger current = logger;
        if (current != null) current.logText("RUN_START;scenario=" + scenario
                + ";source=" + (synthetic ? "SYNTHETIC" : "ANDROID_SENSOR"));
        lastError = "None";
        refreshStatus();
    }

    private void startSyntheticGenerator(String scenario) {
        syntheticGeneratorRunning.set(true);
        syntheticGeneratorActive.set(true);
        syntheticExecutor.execute(() -> {
            final long startNs = SystemClock.elapsedRealtimeNanos();
            final double gravity = 9.80665;
            final double diagonal = Math.sqrt(0.5);
            final float[] previousQuaternion = new float[4];
            boolean previousRotationValid = false;
            long previousRotationTimestampNs = 0L;
            long tick = 0L;

            while (captureRunning.get() && syntheticGeneratorRunning.get()) {
                long now = SystemClock.elapsedRealtimeNanos();
                double t = (now - startNs) / 1_000_000_000.0;
                double phase = 2.0 * Math.PI * 0.7 * t;

                /*
                 * Each profile defines one device-to-world orientation. The
                 * accelerometer is its gravity projection. Gyro is derived
                 * from q(previous)^-1 * q(current), so it is expressed in
                 * the phone/body frame and stays coherent for compound motion.
                 */
                double roll = 0.0;
                double pitch = 0.0;
                double yaw = 0.0;
                boolean impulse = false;

                if ("YAW_ONLY".equals(scenario)) {
                    yaw = (Math.PI * 0.5) * Math.sin(phase);
                } else if ("SMOOTH_TILT".equals(scenario)) {
                    pitch = (30.0 * Math.PI / 180.0) * Math.sin(phase);
                } else if ("DIRECTIONAL_SWEEP".equals(scenario)) {
                    roll = (30.0 * Math.PI / 180.0) * Math.sin(phase);
                    pitch = (30.0 * Math.PI / 180.0) * Math.cos(phase);
                } else if ("IMPULSE".equals(scenario)) {
                    impulse = (tick % 200L) < 4L;
                } else if ("MIXED".equals(scenario)) {
                    roll = (24.0 * Math.PI / 180.0) * Math.sin(phase);
                    pitch = (18.0 * Math.PI / 180.0) * Math.cos(phase * 0.6);
                    yaw = (12.0 * Math.PI / 180.0) * Math.sin(phase * 0.4);
                    impulse = (tick % 250L) < 3L;
                }

                double sx = Math.sin(roll * 0.5);
                double cx = Math.cos(roll * 0.5);
                double sy = Math.sin(pitch * 0.5);
                double cy = Math.cos(pitch * 0.5);
                double sz = Math.sin(yaw * 0.5);
                double cz = Math.cos(yaw * 0.5);

                /* q = qZ * qY * qX, represented as Android [x,y,z,w]. */
                double qyxX = cy * sx;
                double qyxY = sy * cx;
                double qyxZ = -sy * sx;
                double qyxW = cy * cx;
                float qx = (float) ((cz * qyxX) - (sz * qyxY));
                float qy = (float) ((cz * qyxY) + (sz * qyxX));
                float qz = (float) ((cz * qyxZ) + (sz * qyxW));
                float qw = (float) ((cz * qyxW) - (sz * qyxZ));

                float ax = (float) (2.0 * ((qx * qz) - (qw * qy)) * gravity);
                float ay = (float) (2.0 * ((qy * qz) + (qw * qx)) * gravity);
                float az = (float) ((1.0 - 2.0 * ((qx * qx) + (qy * qy))) * gravity);

                float gx = 0.0f;
                float gy = 0.0f;
                float gz = 0.0f;
                if (previousRotationValid) {
                    /*
                     * delta = conjugate(q_previous) * q_current. Its vector
                     * part is the relative rotation in the previous body frame.
                     */
                    double dx = (previousQuaternion[3] * qx)
                            - (previousQuaternion[0] * qw)
                            - (previousQuaternion[1] * qz)
                            + (previousQuaternion[2] * qy);
                    double dy = (previousQuaternion[3] * qy)
                            + (previousQuaternion[0] * qz)
                            - (previousQuaternion[1] * qw)
                            - (previousQuaternion[2] * qx);
                    double dz = (previousQuaternion[3] * qz)
                            - (previousQuaternion[0] * qy)
                            + (previousQuaternion[1] * qx)
                            - (previousQuaternion[2] * qw);
                    double dw = (previousQuaternion[3] * qw)
                            + (previousQuaternion[0] * qx)
                            + (previousQuaternion[1] * qy)
                            + (previousQuaternion[2] * qz);
                    double vectorNorm = Math.sqrt((dx * dx) + (dy * dy) + (dz * dz));
                    double dt = (now - previousRotationTimestampNs) * 1.0e-9;
                    if (dw < 0.0) {
                        dx = -dx;
                        dy = -dy;
                        dz = -dz;
                        dw = -dw;
                        vectorNorm = Math.sqrt((dx * dx) + (dy * dy) + (dz * dz));
                    }
                    if (dt > 0.0 && dt <= 0.05 && vectorNorm > 1.0e-9) {
                        double deltaAngle = 2.0 * Math.atan2(vectorNorm, dw);
                        double rateScale = deltaAngle / (vectorNorm * dt);
                        gx = (float) (dx * rateScale);
                        gy = (float) (dy * rateScale);
                        gz = (float) (dz * rateScale);
                    }
                }

                if (impulse) {
                    ax += 12.0f;
                    ay -= 7.0f;
                }

                enqueueSyntheticSample(Sensor.TYPE_ACCELEROMETER_UNCALIBRATED,
                        new float[] {ax, ay, az, 0f, 0f, 0f}, now);
                enqueueSyntheticSample(Sensor.TYPE_GYROSCOPE_UNCALIBRATED,
                        new float[] {gx, gy, gz, 0f, 0f, 0f}, now);
                if ((tick & 1L) == 0L) {
                    enqueueSyntheticSample(Sensor.TYPE_GAME_ROTATION_VECTOR,
                            new float[] {qx, qy, qz, qw}, now);
                }

                previousQuaternion[0] = qx;
                previousQuaternion[1] = qy;
                previousQuaternion[2] = qz;
                previousQuaternion[3] = qw;
                previousRotationTimestampNs = now;
                previousRotationValid = true;
                tick++;
                try { Thread.sleep(10L); }
                catch (InterruptedException interrupted) {
                    Thread.currentThread().interrupt();
                    break;
                }
            }
            SessionLogger current = logger;
            if (current != null) current.logText("SYNTHETIC_GENERATOR_STOP;scenario="
                    + scenario + ";ticks=" + tick);
            syntheticGeneratorActive.set(false);
        });
    }
    private void enqueueSyntheticSample(int sensorType, float[] values, long timestampNs) {
        ImuSample sample = new ImuSample(sensorType, "synthetic", "bench-generator",
                3, timestampNs, timestampNs, values);
        sensorSamples.incrementAndGet();
        if (!sampleQueue.offer(new QueuedImuSample(sample, timestampNs))) {
            txQueueDrops.incrementAndGet();
        }
    }

    private void startAutomaticSuite(boolean usb) {
        if (autoRunActive || captureRunning.get()) {
            lastError = "Automatic suite requires an idle capture session";
            refreshStatus();
            return;
        }
        if (usb && !isUsbConnected()) {
            lastError = "USB suite requires connected STM32";
            if (testStatusView != null) testStatusView.setText(lastError);
            refreshStatus();
            return;
        }
        autoRunUsb = usb;
        autoRunIndex = 0;
        autoRunId = new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(new Date())
                + (usb ? "_USB" : "_LOCAL");
        File summaryDir = getExternalFilesDir("imu");
        if (summaryDir == null) summaryDir = new File(getFilesDir(), "imu");
        autoRunSummaryFile = new File(summaryDir, "bench_suite_" + autoRunId + ".csv");
        try {
            File parent = autoRunSummaryFile.getParentFile();
            if (parent != null && !parent.exists() && !parent.mkdirs()) {
                throw new IllegalStateException("Cannot create suite summary directory");
            }
            try (java.io.FileOutputStream out = new java.io.FileOutputStream(autoRunSummaryFile, false)) {
                out.write(("run_id,profile,mode,duration_ns,samples,batches,imu_records_sent,"
                        + "czar_tx_frames,czar_rx_matched,motion_results_v1,motion_results_v2,"
                        + "heartbeat_tx,heartbeat_rx,queue_drops,scheduler_drops,timeouts,"
                        + "stm32_sample_count,stm32_max_execution_us,stm32_max_entry_interval_us,"
                        + "stm32_invalid_calls\n").getBytes(StandardCharsets.UTF_8));
            }
        } catch (Exception error) {
            autoRunSummaryFile = null;
            lastError = "Cannot create suite summary CSV: " + error;
            if (testStatusView != null) testStatusView.setText(lastError);
            return;
        }
        autoRunActive = true;
        if (testStatusView != null) testStatusView.setText("AUTOMATIC SUITE " + autoRunId
                + "\nPreparing profile 1/" + autoRunProfiles.size());
        runNextAutomaticProfile();
    }

    private void runNextAutomaticProfile() {
        if (!autoRunActive) return;
        if (autoRunIndex >= autoRunProfiles.size()) {
            autoRunActive = false;
            if (testStatusView != null) testStatusView.setText("AUTOMATIC SUITE COMPLETE: "
                    + autoRunId + "\nProfiles completed: " + autoRunProfiles.size()
                    + "\nProfile CSVs are bounded; suite summary: "
                    + (autoRunSummaryFile != null ? autoRunSummaryFile.getAbsolutePath() : "unavailable"));
            appendLog("AUTO_SUITE_COMPLETE;run_id=" + autoRunId
                    + ";profiles=" + autoRunProfiles.size() + ";usb=" + autoRunUsb);
            return;
        }
        final String profile = autoRunProfiles.get(autoRunIndex);
        final int ordinal = autoRunIndex + 1;
        lastAutoTimingSnapshot = null;
        if (testStatusView != null) testStatusView.setText("AUTOMATIC SUITE " + autoRunId
                + "\nProfile " + ordinal + "/" + autoRunProfiles.size() + ": " + profile
                + "\nMode: " + (autoRunUsb ? "USB END-TO-END" : "LOCAL ONLY")
                + "\nWindow: 8 seconds");
        afterCaptureReady = () -> beginAutomaticProfileWindow(profile, ordinal);
        if (autoRunUsb) startSyntheticUsbScenario(profile);
        else startLocalCapture("AUTO_" + autoRunId + "_" + profile, true);
        if (!captureRunning.get() && !autoRunUsb) {
            afterCaptureReady = null;
            autoRunActive = false;
            lastError = "Automatic suite aborted: local profile failed to start: " + profile;
            if (testStatusView != null) testStatusView.setText(lastError);
        }
    }

    private void beginAutomaticProfileWindow(String profile, int ordinal) {
        if (!autoRunActive || !captureRunning.get()) return;
        SessionLogger current = logger;
        if (current != null) current.logText("AUTO_SUITE_PHASE;run_id=" + autoRunId
                + ";profile=" + profile + ";ordinal=" + ordinal
                + ";mode=" + (autoRunUsb ? "USB" : "LOCAL")
                + ";window_start_ns=" + SystemClock.elapsedRealtimeNanos());
        uiHandler.postDelayed(() -> {
            if (!autoRunActive || !captureRunning.get()) return;
            if (autoRunUsb) {
                queueServiceTiming(ServiceTimingV1.OP_SNAPSHOT);
                uiHandler.postDelayed(this::stopAutomaticProfile, 3500L);
            } else {
                stopAutomaticProfile();
            }
        }, 8000L);
    }

    private void stopAutomaticProfile() {
        if (!autoRunActive) return;
        final String profile = autoRunProfiles.get(autoRunIndex);
        long durationNs = Math.max(0L, SystemClock.elapsedRealtimeNanos() - currentSessionStartNs);
        SessionLogger current = logger;
        if (current != null) current.logText("AUTO_SUITE_PHASE_END;run_id=" + autoRunId
                + ";profile=" + profile + ";duration_ns=" + durationNs
                + ";samples=" + sensorSamples.get()
                + ";batches=" + batchAttempted.get()
                + ";imu_records_sent=" + imuRecordsSent.get()
                + ";tx_frames=" + czarTxFrames.get()
                + ";rx_matched=" + czarRxMatched.get()
                + ";queue_drops=" + txQueueDrops.get()
                + ";scheduler_drops=" + schedulerBatchDrops.get()
                + ";timeouts=" + timeouts.get());
        afterCaptureStopped = () -> {
            appendAutomaticSuiteSummary(profile, durationNs);
            if (!autoRunActive) return;
            autoRunIndex++;
            uiHandler.postDelayed(this::runNextAutomaticProfile, 500L);
        };
        stopCapture();
    }

    private void appendAutomaticSuiteSummary(String profile, long durationNs) {
        File target = autoRunSummaryFile;
        if (target == null) return;
        ServiceTimingV1.Snapshot timing = lastAutoTimingSnapshot;
        String row = autoRunId + "," + profile + "," + (autoRunUsb ? "USB" : "LOCAL")
                + "," + durationNs
                + "," + sensorSamples.get()
                + "," + batchAttempted.get()
                + "," + imuRecordsSent.get()
                + "," + czarTxFrames.get()
                + "," + czarRxMatched.get()
                + "," + motionResultDecoded.get()
                + "," + motionResultV2Decoded.get()
                + "," + heartbeatTxCompleted.get()
                + "," + heartbeatResponsesValidated.get()
                + "," + txQueueDrops.get()
                + "," + schedulerBatchDrops.get()
                + "," + timeouts.get()
                + "," + (timing != null ? timing.sampleCount : "")
                + "," + (timing != null ? timing.maxExecutionUs : "")
                + "," + (timing != null ? timing.maxEntryIntervalUs : "")
                + "," + (timing != null ? timing.invalidCallCount : "") + "\n";
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(target, true)) {
            out.write(row.getBytes(StandardCharsets.UTF_8));
            out.flush();
        } catch (Exception error) {
            lastError = "Suite summary CSV write failed: " + error;
        }
    }

    private void cancelAutomaticSuite() {
        if (!autoRunActive) return;
        autoRunActive = false;
        afterCaptureStopped = null;
        if (captureRunning.get()) stopCapture();
        if (testStatusView != null) testStatusView.setText("AUTOMATIC SUITE CANCELLED: " + autoRunId);
    }

    private void queueServiceTiming(int operation) {
        if (!captureRunning.get() || localOnlyCapture || !isUsbConnected()) {
            lastError = "STM32 timing requires an active USB capture session";
            if (testStatusView != null) testStatusView.setText(lastError);
            refreshStatus();
            return;
        }
        long now = SystemClock.elapsedRealtimeNanos();
        RobotControlPriorityScheduler.Entry<ScheduledTxMessage> replaced =
                txScheduler.offerServiceTiming(ScheduledTxMessage.forServiceTiming(operation), now);
        SessionLogger current = logger;
        if (current != null) current.logText("SERVICE_TIMING_QUEUED;operation="
                + operation + ";enqueued_ns=" + now + ";replaced_pending="
                + (replaced != null));
        if (testStatusView != null) testStatusView.setText("STM32 SERVICE TIMING queued: "
                + (operation == ServiceTimingV1.OP_SNAPSHOT ? "SNAPSHOT" : "RESET")
                + "\nP2 diagnostic; transmitted by the existing TX owner.");
        refreshStatus();
    }

    private void showRecentRamRows() {
        SessionLogger current = logger;
        List<String> rows = current != null ? current.snapshotRecentRows() : lastRunRamRows;
        StringBuilder text = new StringBuilder();
        int start = Math.max(0, rows.size() - 80);
        for (int i = start; i < rows.size(); i++) text.append(rows.get(i)).append('\n');
        if (rows.isEmpty()) text.append("No rows captured yet.");
        new android.app.AlertDialog.Builder(this)
                .setTitle("RAM BUFFER / last " + Math.min(80, rows.size()) + " rows")
                .setMessage(text.toString())
                .setPositiveButton("CLOSE", null)
                .show();
    }

    private void showBenchPage(boolean tests) {
        if (linkPageView != null) linkPageView.setVisibility(tests ? View.GONE : View.VISIBLE);
        if (testPageView != null) testPageView.setVisibility(tests ? View.VISIBLE : View.GONE);
    }

    @Override public void onSample(ImuSample sample,
                                   io.github.wiewior289.robotmotion.imu.MovingAverageFilter.Result filtered) {
        sensorSamples.incrementAndGet();
        if (captureRunning.get()) {
            // App ingress timestamp: distinct from SensorEvent time and reader callback time.
            long sampleReadyNs = SystemClock.elapsedRealtimeNanos();
            if (!sampleQueue.offer(new QueuedImuSample(sample, sampleReadyNs))) {
                txQueueDrops.incrementAndGet();
            }
        }
    }

    @Override public void onSensorUnavailable(int type) {
        lastError = "Sensor unavailable type=" + type;
        refreshStatus();
    }

    @Override public void onRegistrationFailed(int type) {
        lastError = "Sensor registration failed type=" + type;
        refreshStatus();
    }

    private boolean initializeConfigSession() {
        TransactionOutcome get = executeConfigCommand(
                RobotMotionConfigV1.encodeGet(nextApplicationMessageId()),
                RobotMotionConfigV1.CMD_GET);
        logConfigResponse("GET", get);
        if (!get.ok || get.configResponse == null || !get.configResponse.isOk()) {
            String reason = get.configResponse != null
                    ? "status=" + get.configResponse.status : get.error;
            configState = "GET failed: " + reason;
            updateConfigUi("STM32 config GET failed: " + reason);
            return false;
        }

        RobotMotionConfigV1.Config defaults = get.configResponse.config;
        activeConfigId = defaults.configId;
        selectedConfig = defaults;
        runOnUiThread(() -> setControls(defaults));
        Config desired = defaults;
        TransactionOutcome set = executeConfigCommand(
                RobotMotionConfigV1.encodeSet(nextApplicationMessageId(), desired),
                RobotMotionConfigV1.CMD_SET);
        logConfigResponse("SET_INITIAL", set);
        if (!set.ok || set.configResponse == null || !set.configResponse.isOk()) {
            String reason = set.configResponse != null
                    ? "status=" + set.configResponse.status : set.error;
            configState = "SET failed: " + reason;
            updateConfigUi("STM32 DEFAULT loaded; SET failed: " + reason);
            return false;
        }

        activeConfigId = set.configResponse.config.configId;
        adaptiveV2Active = true;
        configState = "V2 active / config_id=" + activeConfigId;
        selectedConfig = set.configResponse.config;
        updateConfigUi(configState + " (temporary RAM)");
        runOnUiThread(() -> {
            setControls(set.configResponse.config);
            setTuningControlsEnabled(true);
        });
        SessionLogger current = logger;
        if (current != null) current.logText("CONFIG_SET_ACK;config_id="
                + Integer.toUnsignedString(activeConfigId));
        return true;
    }

    private boolean drainPendingConfig() {
        long configDrainStartNs = SystemClock.elapsedRealtimeNanos();
        Config config = takePendingConfig();
        if (config == null) return true;
        trace("CONFIG_DRAIN_BEGIN", "config_id=" + config.configId);
        byte[] payload = RobotMotionConfigV1.encodeSet(
                nextApplicationMessageId(), config);
        TransactionOutcome outcome = executeConfigCommand(payload, RobotMotionConfigV1.CMD_SET);
        trace("CONFIG_DRAIN_END", "duration_ns="
                + (SystemClock.elapsedRealtimeNanos() - configDrainStartNs)
                + ";ok=" + outcome.ok + ";error=" + outcome.error);
        logConfigResponse("SET", outcome);
        if (!outcome.ok || outcome.configResponse == null || !outcome.configResponse.isOk()) {
            String reason = outcome.configResponse != null
                    ? "status=" + outcome.configResponse.status : outcome.error;
            configState = "CONFIG SET rejected: " + reason;
            updateConfigUi(configState);
            SessionLogger current = logger;
            if (current != null) current.logText(configState);
            return false;
        }

        activeConfigId = outcome.configResponse.config.configId;
        selectedConfig = outcome.configResponse.config;
        adaptiveV2Active = true;
        configState = "V2 active / config_id=" + activeConfigId;
        updateConfigUi(configState);
        SessionLogger current = logger;
        if (current != null) current.logText("CONFIG_SET_ACK;config_id="
                + Integer.toUnsignedString(activeConfigId));
        return true;
    }

    /**
     * Collector side of the N/N+1 pipeline. It owns sampleQueue and prepares
     * the next immutable batch while the TX worker is waiting for STM32 feedback
     * for the previous batch. The one-element ready queue is the second buffer.
     */
    private void batchCollectorWorker() {
        trace("BATCH_COLLECTOR_START", "thread=" + Thread.currentThread().getName());
        try {
            while (captureRunning.get() || !sampleQueue.isEmpty()
                    || syntheticGeneratorActive.get()) {
                long loopStartNs = SystemClock.elapsedRealtimeNanos();
                int queueSizeBefore = sampleQueue.size();
                long samplePollStartNs = SystemClock.elapsedRealtimeNanos();
                QueuedImuSample first = sampleQueue.poll(100, TimeUnit.MILLISECONDS);
                long samplePollDurationNs = SystemClock.elapsedRealtimeNanos() - samplePollStartNs;
                if (samplePollDurationNs >= 50_000_000L) {
                    trace("BATCH_SAMPLE_POLL_RETURN", "duration_ns=" + samplePollDurationNs
                            + ";sample=" + (first != null) + ";queue=" + sampleQueue.size());
                }
                if (first == null) continue;

                long batchCollectStartNs = SystemClock.elapsedRealtimeNanos();
                long deadlineNs = batchCollectStartNs + BATCH_WINDOW_NS;
                List<QueuedImuSample> samples = new ArrayList<>();
                samples.add(first);
                while (samples.size() < BATCH_TARGET_RECORDS) {
                    long remainingNs = deadlineNs - SystemClock.elapsedRealtimeNanos();
                    if (remainingNs <= 0L) break;
                    long waitMs = Math.max(1L, Math.min(
                            (remainingNs + 999_999L) / 1_000_000L, 10L));
                    QueuedImuSample next = sampleQueue.poll(waitMs, TimeUnit.MILLISECONDS);
                    if (next != null) samples.add(next);
                }

                long batchCollectEndNs = SystemClock.elapsedRealtimeNanos();
                int queueSizeAfter = sampleQueue.size();
                samples.sort(Comparator.comparingLong(
                        item -> item.sample.getEventTimestampNs()));
                ImuBatchWork work = buildImuBatchWork(samples, queueSizeBefore,
                        queueSizeAfter, batchCollectStartNs, batchCollectEndNs);
                if (work == null) continue;

                long oldestReadyNs = work.oldestSampleReadyNs;
                trace("BATCH_COLLECT_END", "batch_token=" + work.batchToken
                        + ";duration_ns="
                        + (batchCollectEndNs - batchCollectStartNs)
                        + ";records=" + work.records.size()
                        + ";queue_before=" + queueSizeBefore
                        + ";queue_after=" + queueSizeAfter
                        + ";loop_elapsed_ns=" + (batchCollectEndNs - loopStartNs)
                        + ";oldest_sample_ready_age_ns="
                        + Math.max(0L, batchCollectEndNs - oldestReadyNs));
                if (localOnlyCapture) {
                    SessionLogger local = logger;
                    if (local != null) local.logText("LOCAL_BATCH_READY;scenario="
                            + activeTestScenario + ";batch_token=" + work.batchToken
                            + ";records=" + work.records.size()
                            + ";queue_before=" + queueSizeBefore
                            + ";queue_after=" + queueSizeAfter
                            + ";collect_duration_ns="
                            + (batchCollectEndNs - batchCollectStartNs));
                    refreshStatus();
                    continue;
                }

                // Scheduler enqueue is non-blocking. The active TX batch is outside
                // this bounded queue; one newer telemetry batch may wait behind it.
                // The entry owns its enqueue timestamp, so trace ordering cannot
                // create a negative READY -> SEND interval if TX wins the race.
                long enqueuedAtNs = SystemClock.elapsedRealtimeNanos();
                RobotControlPriorityScheduler.Entry<ScheduledTxMessage> dropped =
                        txScheduler.offerTelemetry(
                                RobotControlPriorityScheduler.Kind.IMU_BATCH,
                                ScheduledTxMessage.forImuBatch(work), enqueuedAtNs);
                if (dropped != null) {
                    schedulerBatchDrops.incrementAndGet();
                    trace("TX_SCHEDULER_TELEMETRY_DROP", "dropped_batch_token="
                            + dropped.payload.imuBatch.batchToken
                            + ";replacement_batch_token=" + work.batchToken
                            + ";drop_total=" + schedulerBatchDrops.get());
                }
                trace("IMU_BATCH_READY", "batch_token=" + work.batchToken
                        + ";records=" + work.records.size()
                        + ";oldest_sample_ready_ns=" + oldestReadyNs
                        + ";scheduler_enqueued_ns=" + enqueuedAtNs
                        + ";telemetry_queue_size=" + txScheduler.telemetryQueueSize());
            }
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            trace("BATCH_COLLECTOR_INTERRUPTED", "queue=" + sampleQueue.size());
        } catch (Exception error) {
            lastError = "Batch collector: " + error;
            appendLog(lastError);
            captureRunning.set(false);
            reader.stop();
        } finally {
            batchCollectorRunning.set(false);
            trace("BATCH_COLLECTOR_EXIT", "sample_queue=" + sampleQueue.size()
                    + ";telemetry_queue=" + txScheduler.telemetryQueueSize());
        }
    }

    private ImuBatchWork buildImuBatchWork(List<QueuedImuSample> samples,
                                           int queueSizeBefore, int queueSizeAfter,
                                           long batchCollectStartNs,
                                           long batchCollectEndNs) {
        if (samples.isEmpty()) return null;

        long batchToken = batchTokenCounter.incrementAndGet();
        List<ImuRecord> records = new ArrayList<>(samples.size());
        long oldestSampleReadyNs = Long.MAX_VALUE;
        for (QueuedImuSample queued : samples) {
            ImuSample sample = queued.sample;
            int sensorId = sensorIdForType(sample.getSensorType());
            if (sensorId == 0) continue;
            float[] values = sample.getValues();
            int flags = 0;
            if (sample.getSensorType() == Sensor.TYPE_ACCELEROMETER_UNCALIBRATED
                    || sample.getSensorType() == Sensor.TYPE_GYROSCOPE_UNCALIBRATED) {
                flags |= RobotMotionPayloadV1.SAMPLE_FLAG_BIAS_COMPONENTS_PRESENT;
            }
            boolean nonFinite = false;
            for (float value : values) {
                if (Float.isNaN(value) || Float.isInfinite(value)) {
                    nonFinite = true;
                    break;
                }
            }
            if (nonFinite) flags |= RobotMotionPayloadV1.SAMPLE_FLAG_NONFINITE_VALUE_PRESENT;

            int sampleSequence = nextSensorSequence(sample.getSensorType());
            records.add(new ImuRecord(sensorId, sampleSequence,
                    sample.getEventTimestampNs(), sample.getAccuracy(),
                    RobotMotionPayloadV1.VALUE_FORMAT_F32_LE, flags, values));

            SampleTrace sampleTrace = new SampleTrace(batchToken, sensorId, sampleSequence,
                    sample.getEventTimestampNs(), sample.getCallbackTimestampNs(),
                    queued.sampleReadyNs);
            rememberSampleTrace(sampleTrace);
            oldestSampleReadyNs = Math.min(oldestSampleReadyNs, queued.sampleReadyNs);

            SessionLogger current = logger;
            if (current != null) {
                current.logImu(sample, sampleSequence);
                current.logText("IMU_SAMPLE_READY;batch_token=" + batchToken
                        + ";sensor_id=" + sensorId
                        + ";sample_sequence=" + Integer.toUnsignedString(sampleSequence)
                        + ";sensor_event_ns=" + sample.getEventTimestampNs()
                        + ";reader_callback_ns=" + sample.getCallbackTimestampNs()
                        + ";app_ready_ns=" + queued.sampleReadyNs
                        + ";event_to_app_ready_ns="
                        + (queued.sampleReadyNs - sample.getEventTimestampNs()));
            }
        }
        if (records.isEmpty()) return null;
        records.sort(Comparator.comparingLong(record -> record.eventTimestampNs));

        long firstEventNs = records.get(0).eventTimestampNs;
        long lastEventNs = records.get(records.size() - 1).eventTimestampNs;
        int overwriteTotal = activeTestScenario.startsWith("SYNTHETIC_") ? 0
                : (int) (reader.getOverwrittenCount(Sensor.TYPE_ACCELEROMETER_UNCALIBRATED)
                + reader.getOverwrittenCount(Sensor.TYPE_GYROSCOPE_UNCALIBRATED)
                + reader.getOverwrittenCount(Sensor.TYPE_GAME_ROTATION_VECTOR));
        return new ImuBatchWork(batchToken, records,
                firstEventNs, lastEventNs, overwriteTotal, queueSizeBefore, queueSizeAfter,
                batchCollectStartNs, batchCollectEndNs, oldestSampleReadyNs);
    }

    private void rememberSampleTrace(SampleTrace sampleTrace) {
        long key = sampleTraceKey(sampleTrace.sensorId, sampleTrace.sampleSequence);
        synchronized (sampleTraceLock) {
            sampleTraceByKey.put(key, sampleTrace);
            while (sampleTraceByKey.size() > SAMPLE_TRACE_CAPACITY) {
                Long oldestKey = sampleTraceByKey.keySet().iterator().next();
                sampleTraceByKey.remove(oldestKey);
            }
        }
    }

    private SampleTrace findSampleTrace(int sensorId, int sampleSequence) {
        synchronized (sampleTraceLock) {
            return sampleTraceByKey.get(sampleTraceKey(sensorId, sampleSequence));
        }
    }

    private long sampleTraceKey(int sensorId, int sampleSequence) {
        return (((long) sensorId) << 32) | (sampleSequence & 0xFFFFFFFFL);
    }

    /** The sole application TX owner arbitrates scheduled work before starting a CZAR transaction. */
    private void batchWorker() {
        trace("BATCH_TX_WORKER_START", "thread=" + Thread.currentThread().getName());
        while (captureRunning.get() || batchCollectorRunning.get() || !txScheduler.isEmpty()) {
            try {
                if (captureInitPending) {
                    captureInitPending = false;
                    if (initializeConfigSession()) {
                        startHeartbeatProducer();
                        batchCollectorRunning.set(true);
                        batchCollectorExecutor.execute(this::batchCollectorWorker);
                        if (captureSyntheticProfile != null)
                            startSyntheticGenerator(captureSyntheticProfile);
                        Runnable ready = afterCaptureReady;
                        afterCaptureReady = null;
                        if (ready != null) runOnUiThread(ready);
                    } else {
                        captureRunning.set(false);
                        reader.stop();
                        sampleQueue.clear();
                        afterCaptureReady = null;
                        SessionLogger failed = logger;
                        logger = null;
                        if (failed != null) failed.close();
                        runOnUiThread(() -> {
                            startButton.setEnabled(isUsbConnected());
                            stopButton.setEnabled(false);
                            setTuningControlsEnabled(false);
                        });
                        refreshStatus();
                    }
                }
                // ACK/re-ACK remains serialized on this owner. Check P0/P1 first,
                // then preserve the existing config-before-telemetry behavior.
                // A control entry already queued cannot be bypassed by CONFIG.
                drainPendingResponseAck();
                RobotControlPriorityScheduler.Entry<ScheduledTxMessage> entry =
                        txScheduler.pollNextControl();
                if (entry == null) {
                    drainPendingConfig();
                    entry = txScheduler.takeNext(100L);
                }
                if (entry == null) continue;
                long dequeuedAtNs = SystemClock.elapsedRealtimeNanos();
                trace("TX_SCHEDULER_DEQUEUE", "kind=" + entry.kind
                        + ";enqueued_ns=" + entry.enqueuedAtNs
                        + ";dequeued_ns=" + dequeuedAtNs
                        + ";queue_wait_ns=" + Math.max(0L, dequeuedAtNs - entry.enqueuedAtNs)
                        + ";control_queue=" + txScheduler.controlQueueSize()
                        + ";telemetry_queue=" + txScheduler.telemetryQueueSize()
                        + ";telemetry_drop_total=" + schedulerBatchDrops.get());
                if (entry.kind == RobotControlPriorityScheduler.Kind.IMU_BATCH
                        && entry.payload.imuBatch != null) {
                    sendImuBatch(entry.payload.imuBatch, entry.enqueuedAtNs, dequeuedAtNs);
                } else if (entry.kind == RobotControlPriorityScheduler.Kind.HEARTBEAT
                        && entry.payload.heartbeat) {
                    sendHeartbeat(entry.enqueuedAtNs, dequeuedAtNs);
                } else if ((entry.kind == RobotControlPriorityScheduler.Kind.STOP
                        || entry.kind == RobotControlPriorityScheduler.Kind.SET_MOTION)
                        && entry.payload.motionCommand != null) {
                    sendMotionCommand(entry.kind, entry.payload.motionCommand,
                            entry.enqueuedAtNs, dequeuedAtNs);
                } else if (entry.kind == RobotControlPriorityScheduler.Kind.BENCH_CONTROL
                        && entry.payload.benchControlOperation != 0) {
                    sendBenchControl(entry.payload.benchControlOperation,
                            entry.enqueuedAtNs, dequeuedAtNs);
                } else if (entry.kind == RobotControlPriorityScheduler.Kind.TRACTION_STARTUP_DUTY
                        && entry.payload.startupDutyUpdate) {
                    sendStartupDuty(entry.payload.startupDutyLeft, entry.payload.startupDutyRight,
                            entry.enqueuedAtNs, dequeuedAtNs);
                } else if (entry.kind == RobotControlPriorityScheduler.Kind.SERVICE_TIMING
                        && entry.payload.serviceTimingOperation != 0) {
                    sendServiceTiming(entry.payload.serviceTimingOperation,
                            entry.enqueuedAtNs, dequeuedAtNs);
                } else if (entry.kind == RobotControlPriorityScheduler.Kind.MOTION_DIAGNOSTIC
                        && entry.payload.diagnosticMaxRecords != 0) {
                    sendMotionDiagnostic(entry.payload.diagnosticMaxRecords,
                            entry.payload.diagnosticTransportGeneration,
                            entry.enqueuedAtNs, dequeuedAtNs);
                } else {
                    trace("TX_SCHEDULER_UNHANDLED_KIND", "kind=" + entry.kind);
                    lastError = "TX scheduler kind not wired to runtime: " + entry.kind;
                }
            } catch (InterruptedException interrupted) {
                Thread.currentThread().interrupt();
                break;
            } catch (Exception error) {
                lastError = "Batch TX worker: " + error;
                appendLog(lastError);
            }
        }
        trace("BATCH_TX_WORKER_EXIT", "control_queue=" + txScheduler.controlQueueSize()
                + ";telemetry_queue=" + txScheduler.telemetryQueueSize());
        txOwnerActive.set(false);
        if (!txScheduler.isEmpty() || captureRunning.get() || batchCollectorRunning.get()) {
            ensureTxOwnerRunning();
        }
    }

    private void startHeartbeatProducer() {
        cancelHeartbeatProducer();
        heartbeatTask = heartbeatExecutor.scheduleAtFixedRate(() -> {
            if ((!captureRunning.get() && !manualControlSessionActive) || !isUsbConnected()) return;
            long enqueuedAtNs = SystemClock.elapsedRealtimeNanos();
            RobotControlPriorityScheduler.ControlOfferStatus status =
                    txScheduler.offerControl(
                            RobotControlPriorityScheduler.Kind.HEARTBEAT,
                            ScheduledTxMessage.forHeartbeat(), enqueuedAtNs);
            if (status == RobotControlPriorityScheduler.ControlOfferStatus.CONTROL_QUEUE_FULL) {
                long drops = heartbeatQueueDrops.incrementAndGet();
                trace("HEARTBEAT_QUEUE_REJECTED", "drop_total=" + drops
                        + ";control_queue=" + txScheduler.controlQueueSize());
            } else {
                trace("HEARTBEAT_QUEUED", "offer_status=" + status
                        + ";enqueued_ns=" + enqueuedAtNs
                        + ";control_queue=" + txScheduler.controlQueueSize());
            }
            ensureTxOwnerRunning();
        }, heartbeatPeriodMs, heartbeatPeriodMs, TimeUnit.MILLISECONDS);
        trace("HEARTBEAT_PRODUCER_START", "period_ms=" + heartbeatPeriodMs
                + ";android_state=" + ANDROID_STATE_UNSPECIFIED);
    }

    private void cancelHeartbeatProducer() {
        ScheduledFuture<?> task = heartbeatTask;
        heartbeatTask = null;
        if (task != null) task.cancel(false);
    }

    /**
     * Queues a P0 STOP request. This is an application command request only:
     * it does not claim that the STM32 has accepted or physically completed a stop.
     * The request is available only while the current USB/capture TX owner is active.
     */
    public boolean requestMotionStop() {
        if (!isUsbConnected()) {
            trace("MOTION_STOP_QUEUE_REJECTED",
                    "reason=usb_disconnected");
            return false;
        }
        long enqueuedAtNs = SystemClock.elapsedRealtimeNanos();
        RobotControlPriorityScheduler.ControlOfferStatus status =
                txScheduler.offerControl(RobotControlPriorityScheduler.Kind.STOP,
                        ScheduledTxMessage.forMotionCommand(
                                MotionCommandRequest.stop()), enqueuedAtNs);
        trace("MOTION_STOP_QUEUED", "offer_status=" + status
                + ";enqueued_ns=" + enqueuedAtNs
                + ";control_queue=" + txScheduler.controlQueueSize());
        ensureTxOwnerRunning();
        refreshStatus();
        return status == RobotControlPriorityScheduler.ControlOfferStatus.ACCEPTED
                || status == RobotControlPriorityScheduler.ControlOfferStatus.REPLACED_PENDING;
    }

    /**
     * Queues a P1 SET_MOTION request. The caller supplies motion intent in protocol
     * units; the TX owner assigns MESSAGE_ID and COMMAND_ID immediately before send.
     * This method never performs USB I/O.
     */
    public boolean requestSetMotion(int linearVelocityMmS, int angularVelocityMradS,
                                    int validForMs, int commandFlags) {
        if ((!captureRunning.get() && !manualControlSessionActive) || !isUsbConnected()) {
            trace("SET_MOTION_QUEUE_REJECTED",
                    "reason=inactive_control_session_or_usb_disconnected");
            return false;
        }
        if (validForMs < 0 || validForMs > 0xFFFF
                || commandFlags < 0 || commandFlags > 0xFF) {
            trace("SET_MOTION_QUEUE_REJECTED", "reason=argument_out_of_range"
                    + ";valid_for_ms=" + validForMs
                    + ";command_flags=" + commandFlags);
            return false;
        }
        long enqueuedAtNs = SystemClock.elapsedRealtimeNanos();
        RobotControlPriorityScheduler.ControlOfferStatus status =
                txScheduler.offerControl(RobotControlPriorityScheduler.Kind.SET_MOTION,
                        ScheduledTxMessage.forMotionCommand(
                                MotionCommandRequest.setMotion(linearVelocityMmS,
                                        angularVelocityMradS, validForMs, commandFlags)),
                        enqueuedAtNs);
        if (status == RobotControlPriorityScheduler.ControlOfferStatus.CONTROL_QUEUE_FULL
                || status == RobotControlPriorityScheduler.ControlOfferStatus.BLOCKED_BY_PENDING_STOP) {
            long drops = motionCommandQueueDrops.incrementAndGet();
            trace("SET_MOTION_QUEUE_REJECTED", "offer_status=" + status
                    + ";drop_total=" + drops
                    + ";control_queue=" + txScheduler.controlQueueSize());
            refreshStatus();
            return false;
        }
        trace("SET_MOTION_QUEUED", "offer_status=" + status
                + ";linear_mm_s=" + linearVelocityMmS
                + ";angular_mrad_s=" + angularVelocityMradS
                + ";valid_for_ms=" + validForMs
                + ";command_flags=" + commandFlags
                + ";enqueued_ns=" + enqueuedAtNs
                + ";control_queue=" + txScheduler.controlQueueSize());
        ensureTxOwnerRunning();
        refreshStatus();
        return true;
    }

    /** Called only by the single TX owner. Message IDs and heartbeat counters are assigned at TX time. */
    private void sendHeartbeat(long schedulerEnqueuedAtNs, long schedulerDequeuedAtNs) {
        int messageId = nextApplicationMessageId();
        int czarSequence = sequence.get();
        int nextCounter = ++heartbeatCounter;
        byte[] appPayload = RobotControlLinkV1.encodeHeartbeat(
                new RobotControlLinkV1.Heartbeat(messageId, nextCounter,
                        ANDROID_STATE_UNSPECIFIED, 0));
        long sendStartNs = SystemClock.elapsedRealtimeNanos();
        trace("HEARTBEAT_SEND_BEGIN", "heartbeat_counter="
                + Integer.toUnsignedString(nextCounter)
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";scheduler_queue_wait_ns="
                + Math.max(0L, schedulerDequeuedAtNs - schedulerEnqueuedAtNs));
        TransactionOutcome outcome = executeCzar(appPayload);
        long sendEndNs = SystemClock.elapsedRealtimeNanos();
        if (outcome.txCompleted) heartbeatTxCompleted.incrementAndGet();
        if (outcome.ok && outcome.motionStatus != null) {
            heartbeatResponsesValidated.incrementAndGet();
            lastHeartbeatResponseNs = SystemClock.elapsedRealtimeNanos();
            lastMotionStatusNs = lastHeartbeatResponseNs;
            lastMotionState = outcome.motionStatus.motionState;
            lastMotionCommandResult = outcome.motionStatus.commandResult;
            lastBenchControlFaultFlags = outcome.motionStatus.faultFlags;
            if (benchControlStateKnown && lastBenchControlArmed == 0) {
                lastBenchControlState = outcome.motionStatus.motionState;
            }
            if (benchControlStateKnown && lastBenchControlArmed == 0
                    && lastMotionState == TractionStartupDutyV1.STATE_SAFE_STANDBY) {
                manualControlSessionActive = false;
                cancelHeartbeatProducer();
            }
            refreshStartupDutyUi();
        }
        SessionLogger current = logger;
        if (current != null) current.logTransaction(messageId, czarSequence, outcome);
        trace("HEARTBEAT_SEND_END", "heartbeat_counter="
                + Integer.toUnsignedString(nextCounter)
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";duration_ns=" + (sendEndNs - sendStartNs)
                + ";tx_completed=" + outcome.txCompleted
                + ";response_validated=" + (outcome.ok && outcome.motionStatus != null)
                + ";error=" + outcome.error);
        if (!outcome.ok) {
            lastError = "HEARTBEAT: " + outcome.error;
            appendLog("HEARTBEAT ERROR: " + outcome.error);
        }
        refreshStatus();
    }

    /** Called only by the single TX owner. IDs are allocated at actual wire-send time. */
    private void sendMotionCommand(RobotControlPriorityScheduler.Kind kind,
                                   MotionCommandRequest request,
                                   long schedulerEnqueuedAtNs,
                                   long schedulerDequeuedAtNs) {
        if (request == null) return;
        int messageId = nextApplicationMessageId();
        int czarSequence = sequence.get();
        int allocatedCommandId = nextCommandId();
        RobotControlLinkV1.MotionCommand command = new RobotControlLinkV1.MotionCommand(
                messageId, allocatedCommandId, request.commandCode, request.commandFlags,
                request.validForMs, request.linearVelocityMmS,
                request.angularVelocityMradS);
        byte[] appPayload = RobotControlLinkV1.encodeMotionCommand(command);
        long sendStartNs = SystemClock.elapsedRealtimeNanos();
        trace("MOTION_COMMAND_SEND_BEGIN", "kind=" + kind
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";command_id=" + Integer.toUnsignedString(allocatedCommandId)
                + ";command_code=" + request.commandCode
                + ";linear_mm_s=" + request.linearVelocityMmS
                + ";angular_mrad_s=" + request.angularVelocityMradS
                + ";valid_for_ms=" + request.validForMs
                + ";scheduler_queue_wait_ns="
                + Math.max(0L, schedulerDequeuedAtNs - schedulerEnqueuedAtNs));
        TransactionOutcome outcome = executeCzar(appPayload);
        long sendEndNs = SystemClock.elapsedRealtimeNanos();
        if (outcome.txCompleted) motionCommandTxCompleted.incrementAndGet();
        if (outcome.ok && outcome.motionStatus != null) {
            motionCommandResponsesValidated.incrementAndGet();
            lastMotionStatusNs = SystemClock.elapsedRealtimeNanos();
            lastMotionState = outcome.motionStatus.motionState;
            lastMotionCommandResult = outcome.motionStatus.commandResult;
            if (request.commandCode == RobotControlLinkV1.COMMAND_STOP) {
                stopResponsesValidated.incrementAndGet();
                moveLeaseExpiresNs = 0L;
            } else if (outcome.motionStatus.commandResult == RobotControlLinkV1.COMMAND_RESULT_ACCEPTED) {
                moveLeaseExpiresNs = lastMotionStatusNs
                        + TimeUnit.MILLISECONDS.toNanos(request.validForMs);
            }
            if (outcome.motionStatus.commandResult != RobotControlLinkV1.COMMAND_RESULT_ACCEPTED) {
                motionCommandRejected.incrementAndGet();
            }
        }
        SessionLogger current = logger;
        if (current != null) current.logTransaction(messageId, czarSequence, outcome);
        trace("MOTION_COMMAND_SEND_END", "kind=" + kind
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";command_id=" + Integer.toUnsignedString(allocatedCommandId)
                + ";duration_ns=" + (sendEndNs - sendStartNs)
                + ";tx_completed=" + outcome.txCompleted
                + ";response_validated=" + (outcome.ok && outcome.motionStatus != null)
                + ";command_result=" + (outcome.motionStatus != null
                        ? outcome.motionStatus.commandResult : -1)
                + ";motion_state=" + (outcome.motionStatus != null
                        ? outcome.motionStatus.motionState : -1)
                + ";error=" + outcome.error);
        if (!outcome.ok) {
            lastError = "MOTION_COMMAND: " + outcome.error;
            appendLog("MOTION_COMMAND ERROR: " + outcome.error);
        }
        refreshStatus();
    }

    private synchronized int nextCommandId() {
        commandId = (commandId + 1L) & 0xFFFFFFFFL;
        if (commandId == 0L) commandId = 1L;
        return (int) commandId;
    }

    private void sendImuBatch(ImuBatchWork work, long schedulerEnqueuedAtNs,
                              long schedulerDequeuedAtNs) {
        if (work == null) return;

        // MESSAGE_ID and CZAR SEQUENCE are allocated here, on the single TX owner,
        // so their order matches the actual wire order even if config work is pending.
        int messageId = nextApplicationMessageId();
        int czarSequence = sequence.get();
        ImuBatch batch = new ImuBatch(messageId, streamId,
                work.firstEventTimestampNs, work.lastEventTimestampNs,
                work.overwriteTotal, (int) txQueueDrops.get(), work.records);
        byte[] appPayload = RobotMotionPayloadV1.encodeImuBatch(batch);

        batchAttempted.incrementAndGet();
        long batchSendStartNs = SystemClock.elapsedRealtimeNanos();
        long oldestSampleAgeAtTxNs = Math.max(0L,
                batchSendStartNs - work.oldestSampleReadyNs);
        trace("BATCH_SEND_BEGIN", "batch_token=" + work.batchToken
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";records=" + work.records.size()
                + ";scheduler_enqueued_ns=" + schedulerEnqueuedAtNs
                + ";scheduler_dequeued_ns=" + schedulerDequeuedAtNs
                + ";scheduler_queue_wait_ns="
                + Math.max(0L, schedulerDequeuedAtNs - schedulerEnqueuedAtNs)
                + ";queue_before=" + work.queueSizeBefore
                + ";queue_after=" + work.queueSizeAfter
                + ";oldest_sample_ready_age_ns=" + oldestSampleAgeAtTxNs
                + ";oldest_sensor_event_age_ns="
                + Math.max(0L, batchSendStartNs - work.firstEventTimestampNs));
        TransactionOutcome outcome = executeCzar(appPayload);
        long batchSendEndNs = SystemClock.elapsedRealtimeNanos();
        trace("BATCH_SEND_END", "batch_token=" + work.batchToken
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";duration_ns=" + (batchSendEndNs - batchSendStartNs)
                + ";tx_completed=" + outcome.txCompleted + ";ok=" + outcome.ok
                + ";error=" + outcome.error);
        if (outcome.txCompleted) imuRecordsSent.addAndGet(work.records.size());

        SessionLogger current = logger;
        if (current != null) {
            current.logTransaction(messageId, czarSequence, outcome);
            long oldestEventAgeMs = Math.max(0L,
                    batchSendStartNs - work.firstEventTimestampNs) / 1_000_000L;
            current.logBatchDiagnostics(work.queueSizeBefore, work.queueSizeAfter,
                    work.records.size(), oldestEventAgeMs,
                    work.batchCollectEndNs - work.batchCollectStartNs,
                    batchSendStartNs, batchSendEndNs, batchAttempted.get(),
                    czarTxFrames.get(), czarRxMatched.get(),
                    motionResultDecoded.get() + motionResultV2Decoded.get(),
                    imuRecordsSent.get(), txQueueDrops.get());
        }

        if (outcome.result != null || outcome.resultV2 != null) {
            motionResultsReceived.incrementAndGet();
            int triggerSensorId = outcome.resultV2 != null
                    ? outcome.resultV2.triggerSensorId : outcome.result.triggerSensorId;
            int triggerSampleSequence = outcome.resultV2 != null
                    ? outcome.resultV2.triggerSampleSequence : outcome.result.triggerSampleSequence;
            long stm32TriggerEventNs = outcome.resultV2 != null
                    ? outcome.resultV2.triggerEventTimestampNs
                    : outcome.result.triggerEventTimestampNs;
            SampleTrace triggerTrace = triggerSensorId != 0
                    ? findSampleTrace(triggerSensorId, triggerSampleSequence) : null;
            long feedbackRxNs = lastCzarResponseRxNs;
            if (triggerSensorId == 0) {
                trace("STM32_FB_NO_TRIGGER_SAMPLE", "message_id="
                        + Integer.toUnsignedString(messageId)
                        + ";czar_sequence=" + Integer.toUnsignedString(czarSequence));
            } else if (triggerTrace != null && feedbackRxNs >= triggerTrace.sampleReadyNs) {
                long appAgeNs = feedbackRxNs - triggerTrace.sampleReadyNs;
                long sensorAgeNs = feedbackRxNs - triggerTrace.sensorEventNs;
                trace("STM32_FB_SAMPLE_LIFECYCLE", "message_id="
                        + Integer.toUnsignedString(messageId)
                        + ";czar_sequence=" + Integer.toUnsignedString(czarSequence)
                        + ";sensor_id=" + triggerSensorId
                        + ";sample_sequence=" + Integer.toUnsignedString(triggerSampleSequence)
                        + ";sensor_event_ns=" + triggerTrace.sensorEventNs
                        + ";stm32_trigger_event_ns=" + stm32TriggerEventNs
                        + ";trigger_event_timestamp_match="
                        + (triggerTrace.sensorEventNs == stm32TriggerEventNs)
                        + ";reader_callback_ns=" + triggerTrace.readerCallbackNs
                        + ";app_ready_ns=" + triggerTrace.sampleReadyNs
                        + ";trigger_batch_token=" + triggerTrace.batchToken
                        + ";feedback_rx_completion_ns=" + feedbackRxNs
                        + ";app_ready_to_feedback_ns=" + appAgeNs
                        + ";sensor_event_to_feedback_ns=" + sensorAgeNs);
            } else {
                trace("STM32_FB_SAMPLE_TRACE_MISS", "message_id="
                        + Integer.toUnsignedString(messageId)
                        + ";sensor_id=" + triggerSensorId
                        + ";sample_sequence=" + Integer.toUnsignedString(triggerSampleSequence)
                        + ";trace_found=" + (triggerTrace != null)
                        + ";feedback_rx_ns=" + feedbackRxNs);
            }

            lastResult = outcome.resultV2 != null
                    ? outcome.resultV2.describe() + " | config_id=" + activeConfigId
                        + (outcome.diagnostic != null
                            ? "\n" + outcome.diagnostic.describe() : "")
                    : describeResult(outcome.result);
            String resultText = lastResult;
            runOnUiThread(() -> eventView.setText(resultText));
        }
        if (!outcome.ok) {
            lastError = outcome.error;
            appendLog("TRANSACTION ERROR: " + outcome.error);
        }
        refreshStatus();
    }

    private void sendServiceTiming(int operation, long enqueuedAtNs, long dequeuedAtNs) {
        int messageId = nextApplicationMessageId();
        byte[] payload = ServiceTimingV1.encodeRequest(
                Integer.toUnsignedLong(messageId), operation);
        trace("SERVICE_TIMING_SEND_BEGIN", "operation=" + operation
                + ";message_id=" + Integer.toUnsignedString(messageId)
                + ";queue_wait_ns=" + Math.max(0L, dequeuedAtNs - enqueuedAtNs));
        RawTransaction raw = executeCzarRaw(payload);
        if (!raw.ok || raw.response == null) {
            lastError = "SERVICE_TIMING transaction failed: " + raw.error;
            appendLog(lastError);
            refreshStatus();
            return;
        }
        try {
            ServiceTimingV1.Snapshot snapshot = ServiceTimingV1.decodeResponse(
                    raw.response.payload, Integer.toUnsignedLong(messageId), operation);
            if (autoRunActive && operation == ServiceTimingV1.OP_SNAPSHOT) {
                lastAutoTimingSnapshot = snapshot;
            }
            String detail = snapshot.toCsv() + ";czar_rtt_ns=" + raw.rttNs
                    + ";stm32_transport_processing_us=" + raw.stm32ProcessingUs;
            appendLog("SERVICE_TIMING_RESULT;" + detail);
            if (testStatusView != null) {
                String shown = "SERVICE TIMING " + (operation == ServiceTimingV1.OP_RESET
                        ? "RESET_SCHEDULED" : "SNAPSHOT") + "\n"
                        + "samples=" + snapshot.sampleCount
                        + " | last/max execution=" + snapshot.lastExecutionUs + "/"
                        + snapshot.maxExecutionUs + " us\n"
                        + "last/max entry interval=" + snapshot.lastEntryIntervalUs + "/"
                        + snapshot.maxEntryIntervalUs + " us\n"
                        + "invalid calls=" + snapshot.invalidCallCount;
                runOnUiThread(() -> testStatusView.setText(shown));
            }
        } catch (IllegalArgumentException error) {
            lastError = "SERVICE_TIMING decode: " + error.getMessage();
            appendLog(lastError);
        }
        refreshStatus();
    }

    private void startMotionDiagnosticRecording() {
        if (!isUsbConnected()) {
            lastError = "Drive diagnostics require an active USB connection";
            refreshStatus();
            return;
        }
        if (diagnosticRecorderActive.get()) return;
        try {
            File directory = new File(getFilesDir(), "motion_diagnostics");
            MotionDiagnosticCsvWriter writer = new MotionDiagnosticCsvWriter(directory);
            diagnosticCsvWriter = writer;
            diagnosticSequenceTracker.reset();
            diagnosticPollPending.set(false);
            diagnosticRecorderActive.set(true);
            writer.metadata("RECORDER_START", SystemClock.elapsedRealtimeNanos(),
                    activeTransportGeneration, Integer.toUnsignedLong(sessionId));
            diagnosticPollTask = diagnosticExecutor.scheduleAtFixedRate(
                    this::queueMotionDiagnosticPoll, 0L, 100L, TimeUnit.MILLISECONDS);
            diagnosticStartButton.setEnabled(false);
            diagnosticStopButton.setEnabled(true);
            diagnosticStatusView.setText("Drive diagnostics: RECORDING / " + writer.getFile().getName());
            refreshStatus();
        } catch (Exception error) {
            lastError = "Cannot start drive diagnostics: " + error;
            refreshStatus();
        }
    }

    private void stopMotionDiagnosticRecording() {
        if (!diagnosticRecorderActive.getAndSet(false)) return;
        ScheduledFuture<?> task = diagnosticPollTask;
        if (task != null) task.cancel(false);
        diagnosticPollTask = null;
        diagnosticPollPending.set(false);
        MotionDiagnosticCsvWriter writer = diagnosticCsvWriter;
        diagnosticCsvWriter = null;
        if (writer != null) {
            writer.metadata("RECORDER_STOP", SystemClock.elapsedRealtimeNanos(),
                    activeTransportGeneration, Integer.toUnsignedLong(sessionId));
            diagnosticExecutor.execute(() -> {
                writer.stopAndSave();
                runOnUiThread(() -> {
                    diagnosticStartButton.setEnabled(isUsbConnected());
                    diagnosticStopButton.setEnabled(false);
                    diagnosticStatusView.setText("Drive diagnostics saved: " + writer.getFile().getAbsolutePath()
                            + "\nrows=" + writer.getRowsWritten() + "; writer_drops=" + writer.getQueueDrops()
                            + (writer.getError().isEmpty() ? "" : "; error=" + writer.getError()));
                });
            });
        }
    }

    private void queueMotionDiagnosticPoll() {
        if (!diagnosticRecorderActive.get() || !isUsbConnected()) return;
        if (!diagnosticPollPending.compareAndSet(false, true)) return;
        long now = SystemClock.elapsedRealtimeNanos();
        RobotControlPriorityScheduler.Entry<ScheduledTxMessage> replaced =
                txScheduler.offerDiagnostic(ScheduledTxMessage.forMotionDiagnostic(
                        MotionDiagnosticEventV1.MAX_RECORDS, activeTransportGeneration), now);
        if (replaced != null) {
            diagnosticPollPending.set(false);
            return;
        }
        MotionDiagnosticCsvWriter writer = diagnosticCsvWriter;
        if (writer != null) writer.metadata("POLL_QUEUED", now,
                activeTransportGeneration, Integer.toUnsignedLong(sessionId));
        ensureTxOwnerRunning();
    }

    private void sendMotionDiagnostic(int maxRecords, long queuedGeneration,
                                      long enqueuedAtNs, long dequeuedAtNs) {
        try {
            if (!diagnosticRecorderActive.get() || queuedGeneration != activeTransportGeneration
                    || !isUsbConnected()) return;
            int messageId = nextApplicationMessageId();
            byte[] payload = MotionDiagnosticEventV1.encodeRequest(
                    Integer.toUnsignedLong(messageId), maxRecords);
            long sendNs = SystemClock.elapsedRealtimeNanos();
            MotionDiagnosticCsvWriter queuedWriter = diagnosticCsvWriter;
            if (queuedWriter != null) queuedWriter.metadata("POLL_DEQUEUED;queue_wait_ns="
                    + Math.max(0L, dequeuedAtNs - enqueuedAtNs), sendNs,
                    queuedGeneration, Integer.toUnsignedLong(sessionId));
            RawTransaction raw = executeCzarRaw(payload);
            if (!raw.ok || raw.response == null) {
                MotionDiagnosticCsvWriter writer = diagnosticCsvWriter;
                if (writer != null) writer.metadata("POLL_ERROR;" + raw.error, sendNs,
                        queuedGeneration, Integer.toUnsignedLong(sessionId));
                return;
            }
            MotionDiagnosticEventV1.Response response =
                    MotionDiagnosticEventV1.decodeResponse(raw.response.payload,
                            Integer.toUnsignedLong(messageId), maxRecords);
            MotionDiagnosticCsvWriter writer = diagnosticCsvWriter;
            if (writer != null) writer.metadata("POLL_COMPLETED;records=" + response.records.size()
                    + ";rtt_ns=" + raw.rttNs, SystemClock.elapsedRealtimeNanos(),
                    queuedGeneration, Integer.toUnsignedLong(raw.response.sessionId));
            if (writer == null || !diagnosticRecorderActive.get()) return;
            long elapsed = SystemClock.elapsedRealtimeNanos();
            long wall = System.currentTimeMillis();
            for (MotionDiagnosticEventV1.Record record : response.records) {
                long gap = diagnosticSequenceTracker.accept(record.sequence);
                String detail = "source=" + diagnosticSourceName(record.sourceId)
                        + ";event=" + diagnosticEventName(record.eventCode);
                writer.offer(MotionDiagnosticCsvWriter.row("EVENT",
                        elapsed, wall, queuedGeneration,
                        Integer.toUnsignedString(raw.response.sessionId),
                        Integer.toUnsignedString(raw.response.sequence),
                        Integer.toUnsignedString(messageId),
                        Long.toUnsignedString(response.responseMessageId),
                        Long.toUnsignedString(record.sequence), Long.toUnsignedString(record.timestampUs),
                        record.sourceId, diagnosticSourceName(record.sourceId),
                        record.eventCode, diagnosticEventName(record.eventCode), record.eventFlags,
                        Long.toUnsignedString(record.commandId), record.arg0, record.arg1,
                        Long.toUnsignedString(record.arg2), Long.toUnsignedString(record.arg3),
                        Long.toUnsignedString(response.ringDrops), gap, raw.rttNs,
                        raw.stm32ProcessingUs, detail));
            }
            if (response.records.isEmpty()) {
                writer.metadata("POLL_EMPTY;ring_drops=" + response.ringDrops,
                        elapsed, queuedGeneration, Integer.toUnsignedLong(raw.response.sessionId));
            }
        } catch (IllegalArgumentException error) {
            MotionDiagnosticCsvWriter writer = diagnosticCsvWriter;
            if (writer != null) writer.metadata("RESPONSE_INVALID;" + error.getMessage(),
                    SystemClock.elapsedRealtimeNanos(), queuedGeneration,
                    Integer.toUnsignedLong(sessionId));
            lastError = "Motion diagnostic decode: " + error.getMessage();
        } finally {
            diagnosticPollPending.set(false);
        }
    }

    private static String diagnosticSourceName(int id) {
        switch (id) {
            case 1: return "FIRMWARE_APP"; case 2: return "CONTROL_DISPATCHER";
            case 3: return "MOTION_CONTROLLER"; case 4: return "RELAY_PERMIT_POLICY";
            case 5: return "ESTOP_RELAY_GPIO"; case 6: return "VACUUM_PLATFORM_ADAPTER";
            case 7: return "WHEEL_ENCODER"; case 8: return "WHEEL_ESTIMATOR_PI";
            case 9: return "L298N_OUTPUT"; case 10: return "STM32_TIMER_GPIO";
            default: return "UNKNOWN";
        }
    }

    private static String diagnosticEventName(int id) {
        switch (id) {
            case 1: return "ARM_REQUEST"; case 2: return "ARM_RESULT";
            case 3: return "DISARM_REQUEST"; case 4: return "DISARM_RESULT";
            case 5: return "RELAY_PERMIT_ACTION"; case 6: return "HEARTBEAT_STATE";
            case 7: return "MOTION_COMMAND_RESULT"; case 8: return "CONTROLLER_STATE";
            case 9: return "FEEDBACK_READ"; case 10: return "WHEEL_FEEDBACK";
            case 11: return "WHEEL_CONTROL_MODE"; case 12: return "WHEEL_TARGET";
            case 13: return "PI_OUTPUT"; case 14: return "DIRECTION_PREPARE";
            case 15: return "SET_WHEEL_RESULT"; case 16: return "OUTPUT_FAULT";
            case 17: return "PWM_REGISTER_SNAPSHOT"; case 18: return "GPIO_REGISTER_SNAPSHOT";
            case 19: return "SESSION_CHANGE"; case 20: return "WATCHDOG_EXPIRED";
            case 21: return "COMMAND_LEASE_EXPIRED";
            case 22: return "COMMAND_DEQUEUED";
            case 23: return "APPLY_BODY_VELOCITY_RESULT";
            case 24: return "STARTUP_OUTPUT_APPLIED";
            case 25: return "DISPATCH_QUEUE_STATE";
            case 26: return "SCHEDULER_OVERRUN";
            case 27: return "CONTROLLER_STEP_ENTER";
            case 28: return "CONTROLLER_STEP_EXIT";
            case 29: return "SCHEDULER_REARM_ATTEMPT";
            case 30: return "SERVICE_STAGE_TIMING";
            case 31: return "TRACTION_FAULT_SNAPSHOT";
            default: return "UNKNOWN";
        }
    }

    private RawTransaction executeCzarRaw(byte[] appPayload) {
        if (!transactionRunning.compareAndSet(false, true)) {
            return RawTransaction.failure("Concurrent CZAR transaction rejected");
        }
        final int seq = sequence.getAndIncrement();
        final long androidTxNs = SystemClock.elapsedRealtimeNanos();
        final byte[] frame = CzarProtocol.encodeRequest(sessionId, seq, androidTxNs, appPayload);
        boolean txCompleted = false;
        try {
            lastCzarResponseRxNs = 0L;
            synchronized (pendingLock) {
                pendingActive = true;
                pendingAborted = false;
                pendingSequence = seq;
                pendingResponse = null;
                pendingRxNs = 0L;
            }
            ImuUsbService current = usbService;
            if (current == null || !current.isConnected()) {
                return RawTransaction.failure("USB not connected");
            }
            final long txGeneration = activeTransportGeneration;
            if (txGeneration != current.getTransportGeneration()) {
                return RawTransaction.failure("USB transport generation changed before TX");
            }
            long usbTxStartNs = SystemClock.elapsedRealtimeNanos();
            trace("USB_TX_BEGIN", "seq=" + Integer.toUnsignedString(seq)
                    + ";frame_bytes=" + frame.length);
            int sent = current.sendUsbRequestOut(frame, USB_TX_COMPLETION_TIMEOUT_MS, txGeneration);
            long usbTxDurationNs = SystemClock.elapsedRealtimeNanos() - usbTxStartNs;
            trace("USB_TX_END", "seq=" + Integer.toUnsignedString(seq)
                    + ";sent=" + sent + ";duration_ns=" + usbTxDurationNs);
            if (sent != frame.length) {
                return RawTransaction.failure("USB TX incomplete " + sent + "/" + frame.length);
            }
            txCompleted = true;
            czarTxFrames.incrementAndGet();

            CzarProtocol.Response response;
            long rxNs;
            long responseWaitStartNs = SystemClock.elapsedRealtimeNanos();
            long deadline = responseWaitStartNs + CZAR_RESPONSE_TIMEOUT_MS * 1_000_000L;
            trace("WAIT_RESPONSE_BEGIN", "seq=" + Integer.toUnsignedString(seq));
            synchronized (pendingLock) {
                while (pendingResponse == null && !pendingAborted) {
                    long remaining = deadline - SystemClock.elapsedRealtimeNanos();
                    if (remaining <= 0L) break;
                    pendingLock.wait(Math.max(1L, remaining / 1_000_000L));
                }
                if (pendingAborted) {
                    trace("WAIT_RESPONSE_ABORTED", "seq=" + Integer.toUnsignedString(seq)
                            + ";duration_ns=" + (SystemClock.elapsedRealtimeNanos() - responseWaitStartNs));
                    return RawTransaction.failure("USB closed while waiting", true);
                }
                if (pendingResponse == null) {
                    timeouts.incrementAndGet();
                    trace("WAIT_RESPONSE_TIMEOUT", "seq=" + Integer.toUnsignedString(seq)
                            + ";duration_ns=" + (SystemClock.elapsedRealtimeNanos() - responseWaitStartNs));
                    return RawTransaction.failure("No matching CZAR response", true);
                }
                response = pendingResponse;
                rxNs = pendingRxNs;
                lastCzarResponseRxNs = rxNs;
                czarRxMatched.incrementAndGet();
            }
            trace("WAIT_RESPONSE_END", "seq=" + Integer.toUnsignedString(seq)
                    + ";duration_ns=" + (SystemClock.elapsedRealtimeNanos() - responseWaitStartNs)
                    + ";rx_to_wait_end_ns=" + (SystemClock.elapsedRealtimeNanos() - rxNs));

            long rttNs = rxNs - androidTxNs;
            long stm32Us = CzarProtocol.stm32ProcessingTimeUs(response);
            String transportError = CzarProtocol.validateResponse(response, sessionId, seq);
            if (transportError != null) {
                return RawTransaction.failure(transportError, response, rttNs, stm32Us);
            }

            /* ACK every CRC/session/sequence-valid response, including error STATUS values. */
            trace("RESPONSE_VALIDATED", "session=" + Integer.toUnsignedString(sessionId)
                    + ";seq=" + Integer.toUnsignedString(seq)
                    + ";status=" + response.status
                    + ";payload_len=" + response.payloadLength());
            lastAckSessionId = sessionId;
            lastAckSequence = seq;
            lastAckValid = true;
            sendResponseAck(sessionId, seq, "response_validated");

            if (response.status != CzarProtocol.STATUS_OK) {
                return RawTransaction.failure("STM32 STATUS=" + CzarProtocol.statusName(response.status)
                        + " payloadLen=" + response.payloadLength(), response, rttNs, stm32Us);
            }
            return RawTransaction.success(response, rttNs, stm32Us);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return RawTransaction.failure("Interrupted while waiting for CZAR response", txCompleted);
        } catch (Exception e) {
            return RawTransaction.failure("CZAR exception: " + e, txCompleted);
        } finally {
            synchronized (pendingLock) {
                pendingActive = false;
                pendingResponse = null;
                pendingLock.notifyAll();
            }
            transactionRunning.set(false);
        }
    }

    private TransactionOutcome executeCzar(byte[] appPayload) {
        RawTransaction raw = executeCzarRaw(appPayload);
        if (!raw.ok || raw.response == null) {
            return TransactionOutcome.failure(raw.error, raw.txCompleted);
        }

        int type = appPayload.length > 1 ? appPayload[1] & 0xFF : -1;
        try {
            if (type == RobotControlLinkV1.TYPE_HEARTBEAT
                    || type == RobotControlLinkV1.TYPE_MOTION_COMMAND) {
                if (raw.response.payloadLength() != RobotMotionPayloadV1.MESSAGE_HEADER_SIZE + 20) {
                    return TransactionOutcome.failure("MOTION_STATUS response length mismatch",
                            raw.response, raw.rttNs, raw.stm32ProcessingUs);
                }
                int responseType = raw.response.payload[1] & 0xFF;
                if (responseType != RobotControlLinkV1.TYPE_MOTION_STATUS) {
                    return TransactionOutcome.failure("Expected MOTION_STATUS response type=0x"
                            + Integer.toHexString(responseType), raw.response,
                            raw.rttNs, raw.stm32ProcessingUs);
                }
                int expectedCommandId = 0;
                if (type == RobotControlLinkV1.TYPE_MOTION_COMMAND) {
                    expectedCommandId =
                            RobotControlLinkV1.decodeMotionCommand(appPayload).commandId;
                } else {
                    RobotControlLinkV1.decodeHeartbeat(appPayload);
                }
                MotionStatus status = RobotControlLinkV1.decodeMotionStatus(
                        raw.response.payload, appMessageIdForPayload(appPayload), expectedCommandId);
                trace("MOTION_STATUS_VALIDATED", "request_type=" + type
                        + ";reply_to=" + Integer.toUnsignedString(status.inReplyToMessageId)
                        + ";command_id=" + Integer.toUnsignedString(status.commandId)
                        + ";command_result=" + status.commandResult
                        + ";motion_state=" + status.motionState);
                return TransactionOutcome.successStatus(raw.response, status,
                        raw.rttNs, raw.stm32ProcessingUs);
            }
            if (type == RobotMotionPayloadV1.MESSAGE_IMU_BATCH) {
                if (raw.response.payloadLength() < RobotMotionPayloadV1.MESSAGE_HEADER_SIZE) {
                    return TransactionOutcome.failure("Short application response",
                            raw.response, raw.rttNs, raw.stm32ProcessingUs);
                }
                int responseType = raw.response.payload[1] & 0xFF;
                if (responseType == RobotMotionPayloadV1.MESSAGE_MOTION_RESULT) {
                    MotionResult result = RobotMotionPayloadV1.decodeMotionResult(raw.response.payload);
                    motionResultDecoded.incrementAndGet();
                    if (result.inReplyToMessageId != appMessageIdForPayload(appPayload)) {
                        return TransactionOutcome.failure("MOTION_RESULT IN_REPLY_TO_MESSAGE_ID mismatch",
                                raw.response, raw.rttNs, raw.stm32ProcessingUs);
                    }
                    return TransactionOutcome.success(raw.response, result, raw.rttNs, raw.stm32ProcessingUs);
                }
                if (responseType == RobotMotionDiagnosticV1.MESSAGE_TYPE) {
                    RobotMotionDiagnosticV1 diagnostic =
                            RobotMotionDiagnosticV1.decode(raw.response.payload);
                    RobotMotionResultV2 result = diagnostic.motionResult;
                    motionResultV2Decoded.incrementAndGet();
                    if (result.inReplyToMessageId != appMessageIdForPayload(appPayload)) {
                        return TransactionOutcome.failure(
                                "MOTION_RESULT_V2_DIAGNOSTIC IN_REPLY_TO_MESSAGE_ID mismatch",
                                raw.response, raw.rttNs, raw.stm32ProcessingUs);
                    }
                    return TransactionOutcome.successV2(raw.response, result, diagnostic,
                            raw.rttNs, raw.stm32ProcessingUs);
                }
                if (responseType == RobotMotionResultV2.MESSAGE_TYPE) {
                    RobotMotionResultV2 result = RobotMotionResultV2.decode(raw.response.payload);
                    motionResultV2Decoded.incrementAndGet();
                    if (result.inReplyToMessageId != appMessageIdForPayload(appPayload)) {
                        return TransactionOutcome.failure("MOTION_RESULT_V2 IN_REPLY_TO_MESSAGE_ID mismatch",
                                raw.response, raw.rttNs, raw.stm32ProcessingUs);
                    }
                    return TransactionOutcome.successV2(raw.response, result, null,
                            raw.rttNs, raw.stm32ProcessingUs);
                }
                return TransactionOutcome.failure("Unexpected application response type=0x"
                        + Integer.toHexString(responseType), raw.response, raw.rttNs, raw.stm32ProcessingUs);
            }
            return TransactionOutcome.failure("Unexpected response for application command",
                    raw.response, raw.rttNs, raw.stm32ProcessingUs);
        } catch (Exception e) {
            return TransactionOutcome.failure("Application decode: " + e,
                    raw.response, raw.rttNs, raw.stm32ProcessingUs);
        }
    }

    private TransactionOutcome executeConfigCommand(byte[] payload, int expectedCommand) {
        long configCommandStartNs = SystemClock.elapsedRealtimeNanos();
        int configMessageId = appMessageIdForPayload(payload);
        trace("CONFIG_COMMAND_BEGIN", "command=" + expectedCommand
                + ";message_id=" + Integer.toUnsignedString(configMessageId));
        RawTransaction raw = executeCzarRaw(payload);
        trace("CONFIG_COMMAND_RAW_END", "command=" + expectedCommand
                + ";message_id=" + Integer.toUnsignedString(configMessageId)
                + ";duration_ns=" + (SystemClock.elapsedRealtimeNanos() - configCommandStartNs)
                + ";raw_ok=" + raw.ok + ";error=" + raw.error);
        if (!raw.ok || raw.response == null) {
            return TransactionOutcome.failure(raw.error, raw.txCompleted);
        }
        try {
            RobotMotionConfigV1.Response response =
                    RobotMotionConfigV1.decodeResponse(raw.response.payload);
            if (response.command != expectedCommand) {
                return TransactionOutcome.failure("CONFIG command mismatch",
                        raw.response, raw.rttNs, raw.stm32ProcessingUs);
            }
            configTransactions.incrementAndGet();
            return TransactionOutcome.successConfig(raw.response, response,
                    raw.rttNs, raw.stm32ProcessingUs);
        } catch (Exception error) {
            return TransactionOutcome.failure("CONFIG decode: " + error,
                    raw.response, raw.rttNs, raw.stm32ProcessingUs);
        }
    }

    private int appMessageIdForPayload(byte[] payload) {
        // MESSAGE_ID is the common application header's u32 at offset 8.
        if (payload == null || payload.length < RobotMotionPayloadV1.MESSAGE_HEADER_SIZE) return 0;
        return (payload[8] & 0xFF) | ((payload[9] & 0xFF) << 8)
                | ((payload[10] & 0xFF) << 16) | ((payload[11] & 0xFF) << 24);
    }

    private int sensorIdForType(int type) {
        switch (type) {
            case Sensor.TYPE_ACCELEROMETER_UNCALIBRATED: return RobotMotionPayloadV1.SENSOR_ACCELEROMETER_UNCALIBRATED;
            case Sensor.TYPE_GYROSCOPE_UNCALIBRATED: return RobotMotionPayloadV1.SENSOR_GYROSCOPE_UNCALIBRATED;
            case Sensor.TYPE_GAME_ROTATION_VECTOR: return RobotMotionPayloadV1.SENSOR_GAME_ROTATION_VECTOR;
            default: return 0;
        }
    }

    private int nextSensorSequence(int type) {
        if (type == Sensor.TYPE_ACCELEROMETER_UNCALIBRATED) return (int) sensorSequenceAccel++;
        if (type == Sensor.TYPE_GYROSCOPE_UNCALIBRATED) return (int) sensorSequenceGyro++;
        return (int) sensorSequenceGame++;
    }

    private int nextRandomId(int previous) {
        int next;
        do {
            next = random.nextInt();
        } while (next == previous);
        return next;
    }

    private synchronized int nextApplicationMessageId() {
        appMessageId = (appMessageId + 1L) & 0xFFFFFFFFL;
        if (appMessageId == 0L) appMessageId = 1L;
        return (int) appMessageId;
    }

    private String describeResult(MotionResult r) {
        String event = r.eventType == RobotMotionPayloadV1.EVENT_IMPACT ? "IMPACT"
                : r.eventType == RobotMotionPayloadV1.EVENT_LIFT_Z ? "LIFT_Z" : "NONE";
        String led = r.ledAction == RobotMotionPayloadV1.LED_SINGLE_PULSE ? "SINGLE_PULSE"
                : r.ledAction == RobotMotionPayloadV1.LED_DOUBLE_PULSE ? "DOUBLE_PULSE" : "NONE";
        return "STM32 EVENT: " + event + " | LED: " + led
                + " | valid=" + ((r.resultFlags & RobotMotionPayloadV1.RESULT_FLAG_DECISION_VALID) != 0)
                + " | LED scheduled=" + ((r.resultFlags & RobotMotionPayloadV1.RESULT_FLAG_LED_ACTION_SCHEDULED) != 0)
                + " | records used/rejected=" + r.recordsUsed + "/" + r.recordsRejected
                + " | analysis=" + r.analysisDurationUs + " us"
                + " | trigger sensor=0x" + Integer.toHexString(r.triggerSensorId)
                + " sample=" + Integer.toUnsignedString(r.triggerSampleSequence);
    }

    private void stopCapture() {
        syntheticGeneratorRunning.set(false);
        if (!captureRunning.getAndSet(false)) return;
        captureInitPending = false;
        if (!manualControlSessionActive) cancelHeartbeatProducer();
        reader.stop();
        txExecutor.execute(() -> {
            try {
                while (!sampleQueue.isEmpty() || !txScheduler.isEmpty()
                    || batchCollectorRunning.get() || transactionRunning.get()) {
                    Thread.sleep(10L);
                }
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
            localOnlyCapture = false;
            SessionLogger current = logger;
            if (current != null) {
                current.logText("RUN_STOP;scenario=" + activeTestScenario
                        + ";duration_ns=" + Math.max(0L,
                        SystemClock.elapsedRealtimeNanos() - currentSessionStartNs));
                lastRunRamRows = current.snapshotRecentRows();
            }
            logger = null;
            String savedCsvPath = "";
            if (current != null) {
                current.close();
                savedCsvPath = current.getFile().getAbsolutePath();
            }
            final String resultPath = savedCsvPath;
            runOnUiThread(() -> {
                startButton.setEnabled(isUsbConnected());
                stopButton.setEnabled(false);
                setTuningControlsEnabled(false);
                if (localCaptureButton != null) localCaptureButton.setEnabled(true);
                if (testStatusView != null) testStatusView.setText("STOPPED: " + activeTestScenario
                        + "\nRAM rows retained: " + lastRunRamRows.size()
                        + "\nCSV segment: " + resultPath);
                Runnable callback = afterCaptureStopped;
                afterCaptureStopped = null;
                if (callback != null) callback.run();
            });
            refreshStatus();
        });
    }

    private int dp(int value) { return Math.round(value * getResources().getDisplayMetrics().density); }

    private void refreshStatus() {
        String text = "USB: " + lastTransport
                + "\nIMU: " + (captureRunning.get() ? "CAPTURING" : "STOPPED")
                + "\nSession: " + String.format(Locale.US, "%08X", sessionId)
                + "\nBatches attempted: " + batchAttempted.get()
                + " | CZAR TX completed: " + czarTxFrames.get()
                + " | RX matched: " + czarRxMatched.get()
                + "\nMOTION_RESULT V1/V2: " + motionResultDecoded.get() + "/" + motionResultV2Decoded.get()
                + " | Config responses: " + configTransactions.get()
                + " | Adaptive V2: " + adaptiveV2Active + " config_id=" + activeConfigId
                + " | IMU records sent: " + imuRecordsSent.get()
                + " | CZAR RX frames: " + czarRxFrames.get()
                + "\nSamples: " + sensorSamples.get()
                + " | Queue drops: " + txQueueDrops.get()
                + " | Scheduler batch drops: " + schedulerBatchDrops.get()
                + " | HB TX/RX: " + heartbeatTxCompleted.get() + "/"
                + heartbeatResponsesValidated.get()
                + " | HB queue drops: " + heartbeatQueueDrops.get()
                + " | Results: " + motionResultsReceived.get()
                + " | Timeouts: " + timeouts.get()
                + " | Unmatched RX: " + unmatchedResponses.get()
                + "\nLast valid frame age: " + (lastCzarResponseRxNs == 0L ? "n/a"
                        : TimeUnit.NANOSECONDS.toMillis(Math.max(0L,
                        SystemClock.elapsedRealtimeNanos() - lastCzarResponseRxNs)) + " ms")
                + " | heartbeat age: " + (lastHeartbeatResponseNs == 0L ? "n/a"
                        : TimeUnit.NANOSECONDS.toMillis(Math.max(0L,
                        SystemClock.elapsedRealtimeNanos() - lastHeartbeatResponseNs)) + " ms")
                + "\nMOVE lease remaining: " + (moveLeaseExpiresNs == 0L ? "n/a"
                        : TimeUnit.NANOSECONDS.toMillis(Math.max(0L,
                        moveLeaseExpiresNs - SystemClock.elapsedRealtimeNanos())) + " ms")
                + " | STM32 watchdog: NOT COMMISSIONED"
                + "\nMotion state/result: " + lastMotionState + "/" + lastMotionCommandResult
                + " | STOP responses: " + stopResponsesValidated.get()
                + "\nRTT / STM32: see session CSV"
                + "\nLast error: " + lastError;
        // Coalesce high-rate status requests. Only the newest snapshot is rendered,
        // at most 5 times per second; CSV and transport remain unthrottled.
        pendingStatusText = text;
        if (statusRefreshScheduled.compareAndSet(false, true)) {
            uiHandler.postDelayed(() -> {
                try {
                    if (statusView != null) statusView.setText(pendingStatusText);
                    if (startButton != null) startButton.setEnabled(!captureRunning.get()
                            && isUsbConnected());
                    if (stopButton != null) stopButton.setEnabled(captureRunning.get());
                    if (motionStopButton != null) motionStopButton.setEnabled(isUsbConnected());
                    if (applyConfigButton != null) applyConfigButton.setEnabled(
                            captureRunning.get() && adaptiveV2Active);
                } finally {
                    statusRefreshScheduled.set(false);
                }
            }, 200L);
        }
    }

    private void appendLog(String line) {
        SessionLogger current = logger;
        if (current != null) current.logText(line);
    }

    /**
     * Sparse monotonic trace markers for correlating worker, USB and response-wait stalls.
     * Written through the existing session logger; no per-sample tracing.
     */
    private void trace(String event, String detail) {
        SessionLogger current = logger;
        if (current == null) return;
        current.logText("TRACE;elapsed_ns=" + SystemClock.elapsedRealtimeNanos()
                + ";thread=" + Thread.currentThread().getName()
                + ";event=" + event + ";" + detail);
    }

    private void logConfigResponse(String action, TransactionOutcome outcome) {
        SessionLogger current = logger;
        if (current == null) return;
        if (outcome.configResponse == null) {
            current.logText("CONFIG_" + action + "_ERROR;" + outcome.error);
            return;
        }
        RobotMotionConfigV1.Response response = outcome.configResponse;
        if (!response.isOk()) {
            current.logText("CONFIG_" + action + "_REJECTED;status=" + response.status);
            return;
        }
        Config config = response.config;
        current.logText("CONFIG_" + action + "_ACK;config_id=" + config.configId
                + ";axis=" + Arrays.toString(config.axisThresholdMps2)
                + ";impact=" + config.impactThresholdMps2
                + ";tilt=" + config.tiltThresholdDeg
                + ";baseline_n=" + config.baselineWindowSamples
                + ";trigger_n=" + config.triggerSamples
                + ";rearm_n=" + config.rearmSamples
                + ";cooldown_ms=" + config.cooldownMs
                + ";rtt_ns=" + outcome.rttNs
                + ";stm32_us=" + outcome.stm32ProcessingUs);
    }

    private void abortPendingTransaction() {
        synchronized (pendingLock) {
            pendingAborted = true;
            pendingLock.notifyAll();
        }
    }

    private static final class QueuedImuSample {
        final ImuSample sample;
        final long sampleReadyNs;

        QueuedImuSample(ImuSample sample, long sampleReadyNs) {
            this.sample = sample;
            this.sampleReadyNs = sampleReadyNs;
        }
    }

    private static final class SampleTrace {
        final long batchToken;
        final int sensorId;
        final int sampleSequence;
        final long sensorEventNs;
        final long readerCallbackNs;
        final long sampleReadyNs;

        SampleTrace(long batchToken, int sensorId, int sampleSequence, long sensorEventNs,
                    long readerCallbackNs, long sampleReadyNs) {
            this.batchToken = batchToken;
            this.sensorId = sensorId;
            this.sampleSequence = sampleSequence;
            this.sensorEventNs = sensorEventNs;
            this.readerCallbackNs = readerCallbackNs;
            this.sampleReadyNs = sampleReadyNs;
        }
    }

    private static final class ScheduledTxMessage {
        final ImuBatchWork imuBatch;
        final boolean heartbeat;
        final MotionCommandRequest motionCommand;
        final int serviceTimingOperation;
        final int benchControlOperation;
        final int diagnosticMaxRecords;
        final long diagnosticTransportGeneration;
        final boolean startupDutyUpdate;
        final int startupDutyLeft;
        final int startupDutyRight;

        private ScheduledTxMessage(ImuBatchWork imuBatch, boolean heartbeat,
                                   MotionCommandRequest motionCommand, int serviceTimingOperation,
                                   int benchControlOperation, int diagnosticMaxRecords,
                                   long diagnosticTransportGeneration) {
            this(imuBatch, heartbeat, motionCommand, serviceTimingOperation,
                    benchControlOperation, diagnosticMaxRecords, diagnosticTransportGeneration,
                    false, 0, 0);
        }

        private ScheduledTxMessage(ImuBatchWork imuBatch, boolean heartbeat,
                                   MotionCommandRequest motionCommand, int serviceTimingOperation,
                                   int benchControlOperation, int diagnosticMaxRecords,
                                   long diagnosticTransportGeneration,
                                   boolean startupDutyUpdate, int startupDutyLeft,
                                   int startupDutyRight) {
            this.imuBatch = imuBatch;
            this.heartbeat = heartbeat;
            this.motionCommand = motionCommand;
            this.serviceTimingOperation = serviceTimingOperation;
            this.benchControlOperation = benchControlOperation;
            this.diagnosticMaxRecords = diagnosticMaxRecords;
            this.diagnosticTransportGeneration = diagnosticTransportGeneration;
            this.startupDutyUpdate = startupDutyUpdate;
            this.startupDutyLeft = startupDutyLeft;
            this.startupDutyRight = startupDutyRight;
        }

        static ScheduledTxMessage forImuBatch(ImuBatchWork work) {
            if (work == null) throw new IllegalArgumentException("work == null");
            return new ScheduledTxMessage(work, false, null, 0, 0, 0, 0L);
        }

        static ScheduledTxMessage forHeartbeat() {
            return new ScheduledTxMessage(null, true, null, 0, 0, 0, 0L);
        }

        static ScheduledTxMessage forMotionCommand(MotionCommandRequest request) {
            if (request == null) throw new IllegalArgumentException("request == null");
            return new ScheduledTxMessage(null, false, request, 0, 0, 0, 0L);
        }

        static ScheduledTxMessage forBenchControl(int operation) {
            if (operation != BenchControlV1.OP_ARM && operation != BenchControlV1.OP_DISARM)
                throw new IllegalArgumentException("invalid bench control operation");
            return new ScheduledTxMessage(null, false, null, 0, operation, 0, 0L);
        }

        static ScheduledTxMessage forMotionDiagnostic(int maxRecords, long generation) {
            if (maxRecords < 1 || maxRecords > MotionDiagnosticEventV1.MAX_RECORDS)
                throw new IllegalArgumentException("invalid diagnostic record limit");
            return new ScheduledTxMessage(null, false, null, 0, 0, maxRecords, generation);
        }

        static ScheduledTxMessage forStartupDuty(int leftPermille, int rightPermille) {
            if (leftPermille < 0 || leftPermille > TractionStartupDutyV1.MAX_DUTY_PERMILLE
                    || rightPermille < 0 || rightPermille > TractionStartupDutyV1.MAX_DUTY_PERMILLE) {
                throw new IllegalArgumentException("startup duty outside 0..1000 permille");
            }
            return new ScheduledTxMessage(null, false, null, 0, 0, 0, 0L,
                    true, leftPermille, rightPermille);
        }

        static ScheduledTxMessage forServiceTiming(int operation) {
            if (operation != ServiceTimingV1.OP_SNAPSHOT && operation != ServiceTimingV1.OP_RESET) {
                throw new IllegalArgumentException("invalid service timing operation");
            }
            return new ScheduledTxMessage(null, false, null, operation, 0, 0, 0L);
        }
    }

    private static final class MotionCommandRequest {
        final int commandCode;
        final int commandFlags;
        final int validForMs;
        final int linearVelocityMmS;
        final int angularVelocityMradS;

        private MotionCommandRequest(int commandCode, int commandFlags, int validForMs,
                                      int linearVelocityMmS, int angularVelocityMradS) {
            this.commandCode = commandCode;
            this.commandFlags = commandFlags;
            this.validForMs = validForMs;
            this.linearVelocityMmS = linearVelocityMmS;
            this.angularVelocityMradS = angularVelocityMradS;
        }

        static MotionCommandRequest stop() {
            return new MotionCommandRequest(RobotControlLinkV1.COMMAND_STOP, 0,
                    0, 0, 0);
        }

        static MotionCommandRequest setMotion(int linearVelocityMmS,
                                              int angularVelocityMradS,
                                              int validForMs, int commandFlags) {
            return new MotionCommandRequest(RobotControlLinkV1.COMMAND_SET_MOTION,
                    commandFlags, validForMs, linearVelocityMmS, angularVelocityMradS);
        }
    }

    private static final class ImuBatchWork {
        final long batchToken;
        final List<ImuRecord> records;
        final long firstEventTimestampNs;
        final long lastEventTimestampNs;
        final int overwriteTotal;
        final int queueSizeBefore;
        final int queueSizeAfter;
        final long batchCollectStartNs;
        final long batchCollectEndNs;
        final long oldestSampleReadyNs;

        ImuBatchWork(long batchToken, List<ImuRecord> records,
                     long firstEventTimestampNs, long lastEventTimestampNs, int overwriteTotal,
                     int queueSizeBefore, int queueSizeAfter,
                     long batchCollectStartNs, long batchCollectEndNs,
                     long oldestSampleReadyNs) {
            this.batchToken = batchToken;
            this.records = Collections.unmodifiableList(new ArrayList<>(records));
            this.firstEventTimestampNs = firstEventTimestampNs;
            this.lastEventTimestampNs = lastEventTimestampNs;
            this.overwriteTotal = overwriteTotal;
            this.queueSizeBefore = queueSizeBefore;
            this.queueSizeAfter = queueSizeAfter;
            this.batchCollectStartNs = batchCollectStartNs;
            this.batchCollectEndNs = batchCollectEndNs;
            this.oldestSampleReadyNs = oldestSampleReadyNs;
        }
    }

    private static final class RawTransaction {
        final boolean ok;
        final String error;
        final CzarProtocol.Response response;
        final long rttNs;
        final long stm32ProcessingUs;
        final boolean txCompleted;

        private RawTransaction(boolean ok, String error, CzarProtocol.Response response,
                               long rttNs, long stm32Us, boolean txCompleted) {
            this.ok = ok; this.error = error; this.response = response;
            this.rttNs = rttNs; this.stm32ProcessingUs = stm32Us;
            this.txCompleted = txCompleted;
        }
        static RawTransaction success(CzarProtocol.Response r, long rtt, long stm32Us) {
            return new RawTransaction(true, null, r, rtt, stm32Us, true);
        }
        static RawTransaction failure(String error) {
            return new RawTransaction(false, error, null, 0L, 0L, false);
        }
        static RawTransaction failure(String error, boolean txCompleted) {
            return new RawTransaction(false, error, null, 0L, 0L, txCompleted);
        }
        static RawTransaction failure(String error, CzarProtocol.Response r, long rtt, long stm32Us) {
            return new RawTransaction(false, error, r, rtt, stm32Us, true);
        }
    }

    private static final class TransactionOutcome {
        final boolean ok;
        final String error;
        final CzarProtocol.Response response;
        final MotionResult result;
        final RobotMotionResultV2 resultV2;
        final RobotMotionDiagnosticV1 diagnostic;
        final RobotMotionConfigV1.Response configResponse;
        final MotionStatus motionStatus;
        final long rttNs;
        final long stm32ProcessingUs;
        final boolean txCompleted;

        private TransactionOutcome(boolean ok, String error, CzarProtocol.Response response,
                                   MotionResult result, RobotMotionResultV2 resultV2,
                                   RobotMotionDiagnosticV1 diagnostic,
                                   RobotMotionConfigV1.Response configResponse,
                                   MotionStatus motionStatus,
                                   long rttNs, long stm32ProcessingUs, boolean txCompleted) {
            this.ok = ok; this.error = error; this.response = response;
            this.result = result; this.resultV2 = resultV2; this.diagnostic = diagnostic;
            this.configResponse = configResponse;
            this.motionStatus = motionStatus;
            this.rttNs = rttNs; this.stm32ProcessingUs = stm32ProcessingUs;
            this.txCompleted = txCompleted;
        }
        static TransactionOutcome success(CzarProtocol.Response r, MotionResult result,
                                          long rttNs, long stm32Us) {
            return new TransactionOutcome(true, null, r, result, null, null, null, null,
                    rttNs, stm32Us, true);
        }
        static TransactionOutcome successV2(CzarProtocol.Response r, RobotMotionResultV2 result,
                                            RobotMotionDiagnosticV1 diagnostic,
                                            long rttNs, long stm32Us) {
            return new TransactionOutcome(true, null, r, null, result, diagnostic, null, null,
                    rttNs, stm32Us, true);
        }
        static TransactionOutcome successConfig(CzarProtocol.Response r,
                                                RobotMotionConfigV1.Response result,
                                                long rttNs, long stm32Us) {
            return new TransactionOutcome(true, null, r, null, null, null, result, null,
                    rttNs, stm32Us, true);
        }
        static TransactionOutcome successStatus(CzarProtocol.Response r, MotionStatus status,
                                                long rttNs, long stm32Us) {
            return new TransactionOutcome(true, null, r, null, null, null, null, status,
                    rttNs, stm32Us, true);
        }
        static TransactionOutcome failure(String error) {
            return new TransactionOutcome(false, error, null, null, null, null, null, null,
                    0L, 0L, false);
        }
        static TransactionOutcome failure(String error, boolean txCompleted) {
            return new TransactionOutcome(false, error, null, null, null, null, null, null,
                    0L, 0L, txCompleted);
        }
        static TransactionOutcome failure(String error, CzarProtocol.Response r, long rttNs, long stm32Us) {
            return new TransactionOutcome(false, error, r, null, null, null, null, null,
                    rttNs, stm32Us, true);
        }
    }

    private final class SessionLogger {
        private static final long SEGMENT_LIMIT_BYTES = 16L * 1024L * 1024L;
        private static final int MAX_SEGMENTS = 8;
        private static final int RAM_ROW_CAPACITY = 8192;
        private final File baseFile;
        private File file;
        private BufferedWriter writer;
        private final ArrayDeque<String> recentRows = new ArrayDeque<>();
        private int segmentIndex;
        private long bytesWritten;

        SessionLogger(File file) throws Exception {
            this.baseFile = file;
            File parent = file.getParentFile();
            if (parent != null && !parent.exists() && !parent.mkdirs()) {
                throw new IllegalStateException("mkdir failed");
            }
            openSegment(1);
            String header = "kind,callback_ns,event_timestamp_ns,sensor_type,sample_sequence,raw_values,"
                    + "app_message_id,czar_sequence,czar_status,payload_len,rtt_ns,stm32_processing_us,"
                    + "event_type,event_id,trigger_sensor_id,trigger_sample_sequence,"
                    + "trigger_event_timestamp_ns,analysis_duration_us,records_received,records_used,"
                    + "records_rejected,led_action,result_flags,detail,"
                    + "queue_size_before,queue_size_after,batch_record_count,oldest_event_age_ms,"
                    + "batch_collect_duration_ns,batch_send_start_ns,batch_send_end_ns,"
                    + "batch_attempted_total,czar_tx_completed_total,czar_rx_matched_total,"
                    + "motion_result_decoded_total,imu_records_sent_total,queue_drops_total";
            writeHeader(header);
        }

        private void openSegment(int index) throws Exception {
            if (writer != null) { writer.flush(); writer.close(); }
            segmentIndex = index;
            String name = baseFile.getName();
            String stem = name.endsWith(".csv") ? name.substring(0, name.length() - 4) : name;
            file = new File(baseFile.getParentFile(), stem + "_" + String.format(Locale.US, "%02d", index) + ".csv");
            writer = new BufferedWriter(new OutputStreamWriter(
                    new FileOutputStream(file, false), StandardCharsets.UTF_8));
            bytesWritten = 0L;
        }

        private void writeHeader(String header) {
            try {
                writer.write(header);
                writer.newLine();
                bytesWritten = (header + "\n").getBytes(StandardCharsets.UTF_8).length;
            } catch (Exception error) {
                lastError = "CSV header: " + error;
            }
        }

        synchronized void logImu(ImuSample sample, int sampleSequence) {
            write("IMU," + sample.getCallbackTimestampNs() + ","
                    + sample.getEventTimestampNs() + "," + sample.getSensorType() + ","
                    + Integer.toUnsignedString(sampleSequence) + ",\""
                    + csv(Arrays.toString(sample.getValues())) + "\",,,,,,,,,,,,,,,,,,");
        }

        synchronized void logTransaction(int messageId, int czarSequence, TransactionOutcome outcome) {
            if (outcome.response == null) {
                write("TX_ERROR,,,,,," + Integer.toUnsignedString(messageId) + ","
                        + Integer.toUnsignedString(czarSequence) + ",,,,,,,,,,,,,,,\""
                        + csv(outcome.error) + "\"");
                return;
            }
            if (outcome.motionStatus != null) {
                MotionStatus status = outcome.motionStatus;
                String detail = "MOTION_STATUS;reply_to="
                        + Integer.toUnsignedString(status.inReplyToMessageId)
                        + ";command_id=" + Integer.toUnsignedString(status.commandId)
                        + ";command_result=" + status.commandResult
                        + ";motion_state=" + status.motionState
                        + ";status_flags=" + status.statusFlags
                        + ";active_command_id=" + Integer.toUnsignedString(status.activeCommandId)
                        + ";fault_flags=" + Integer.toUnsignedString(status.faultFlags);
                write("MOTION_STATUS,,,,,," + Integer.toUnsignedString(messageId) + ","
                        + Integer.toUnsignedString(czarSequence) + "," + outcome.response.status + ","
                        + outcome.response.payloadLength() + "," + outcome.rttNs + ","
                        + outcome.stm32ProcessingUs + ",,,,,,,,,,,,\"" + csv(detail) + "\"");
                return;
            }
            if (outcome.result == null && outcome.resultV2 == null) {
                write("STM32_STATUS,,,,,," + Integer.toUnsignedString(messageId) + ","
                        + Integer.toUnsignedString(czarSequence) + "," + outcome.response.status + ","
                        + outcome.response.payloadLength() + "," + outcome.rttNs + ","
                        + outcome.stm32ProcessingUs + ",,,,,,,,,,,,\""
                        + csv(outcome.error) + "\"");
                return;
            }
            if (outcome.resultV2 != null) {
                RobotMotionResultV2 result = outcome.resultV2;
                String detail = "V2;axis_id=" + result.axisId + ";detector_id="
                        + result.detectorId + ";config_id=" + result.configId;
                if (outcome.diagnostic != null) {
                    detail += ";" + outcome.diagnostic.toCsvDetail();
                }
                write("MOTION_RESULT_V2,,,,,," + Integer.toUnsignedString(messageId) + ","
                        + Integer.toUnsignedString(czarSequence) + "," + CzarProtocol.STATUS_OK + ","
                        + outcome.response.payloadLength() + "," + outcome.rttNs + ","
                        + outcome.stm32ProcessingUs + "," + result.eventType + ","
                        + Integer.toUnsignedString(result.eventId) + "," + result.triggerSensorId + ","
                        + Integer.toUnsignedString(result.triggerSampleSequence) + ","
                        + Long.toUnsignedString(result.triggerEventTimestampNs) + ","
                        + Integer.toUnsignedString(result.analysisDurationUs) + ","
                        + result.recordsReceived + "," + result.recordsUsed + ","
                        + result.recordsRejected + "," + result.ledAction + ","
                        + result.resultFlags + ",\"" + csv(detail) + "\"");
            } else {
                MotionResult result = outcome.result;
                write("MOTION_RESULT,,,,,," + Integer.toUnsignedString(messageId) + ","
                        + Integer.toUnsignedString(czarSequence) + "," + CzarProtocol.STATUS_OK + ","
                        + outcome.response.payloadLength() + "," + outcome.rttNs + ","
                        + outcome.stm32ProcessingUs + "," + result.eventType + ","
                        + Integer.toUnsignedString(result.eventId) + "," + result.triggerSensorId + ","
                        + Integer.toUnsignedString(result.triggerSampleSequence) + ","
                        + Long.toUnsignedString(result.triggerEventTimestampNs) + ","
                        + Integer.toUnsignedString(result.analysisDurationUs) + ","
                        + result.recordsReceived + "," + result.recordsUsed + ","
                        + result.recordsRejected + "," + result.ledAction + ","
                        + result.resultFlags + ",\"V1;config_id=" + activeConfigId + "\"");
            }
        }

        synchronized void logText(String detail) {
            write("LOG,,,,,,,,,,,,,,,,,,,,,,,\"" + csv(detail) + "\"");
        }

        synchronized void logBatchDiagnostics(int queueSizeBefore, int queueSizeAfter,
                                               int recordCount, long oldestEventAgeMs,
                                               long collectDurationNs, long sendStartNs,
                                               long sendEndNs, long batchAttemptedTotal,
                                               long txCompletedTotal, long rxMatchedTotal,
                                               long decodedTotal, long recordsSentTotal,
                                               long queueDropsTotal) {
            StringBuilder row = new StringBuilder("BATCH_DIAG");
            for (int i = 0; i < 24; i++) row.append(',');
            row.append(queueSizeBefore).append(',').append(queueSizeAfter).append(',')
                    .append(recordCount).append(',').append(oldestEventAgeMs).append(',')
                    .append(collectDurationNs).append(',').append(sendStartNs).append(',')
                    .append(sendEndNs).append(',').append(batchAttemptedTotal).append(',')
                    .append(txCompletedTotal).append(',').append(rxMatchedTotal).append(',')
                    .append(decodedTotal).append(',').append(recordsSentTotal).append(',')
                    .append(queueDropsTotal);
            write(row.toString());
        }

        private void write(String line) {
            try {
                if (!line.startsWith("BATCH_DIAG,")) line += ",,,,,,,,,,,,,";
                recentRows.addLast(line);
                while (recentRows.size() > RAM_ROW_CAPACITY) recentRows.removeFirst();
                byte[] encoded = (line + "\n").getBytes(StandardCharsets.UTF_8);
                if (bytesWritten + encoded.length > SEGMENT_LIMIT_BYTES) {
                    int next = segmentIndex >= MAX_SEGMENTS ? 1 : segmentIndex + 1;
                    openSegment(next);
                    String header = "kind,callback_ns,event_timestamp_ns,sensor_type,sample_sequence,raw_values,"
                            + "app_message_id,czar_sequence,czar_status,payload_len,rtt_ns,stm32_processing_us,"
                            + "event_type,event_id,trigger_sensor_id,trigger_sample_sequence,"
                            + "trigger_event_timestamp_ns,analysis_duration_us,records_received,records_used,"
                            + "records_rejected,led_action,result_flags,detail,"
                            + "queue_size_before,queue_size_after,batch_record_count,oldest_event_age_ms,"
                            + "batch_collect_duration_ns,batch_send_start_ns,batch_send_end_ns,"
                            + "batch_attempted_total,czar_tx_completed_total,czar_rx_matched_total,"
                            + "motion_result_decoded_total,imu_records_sent_total,queue_drops_total";
                    writeHeader(header);
                }
                if (bytesWritten + encoded.length > SEGMENT_LIMIT_BYTES) {
                    lastError = "CSV row exceeds segment size; row retained in RAM only";
                    return;
                }
                writer.write(line);
                writer.newLine();
                bytesWritten += encoded.length;
            } catch (Exception error) {
                lastError = "CSV write: " + error;
            }
        }

        synchronized List<String> snapshotRecentRows() {
            return new ArrayList<>(recentRows);
        }

        synchronized void close() {
            try {
                writer.flush();
                writer.close();
            } catch (Exception error) {
                lastError = "CSV close: " + error;
            }
        }

        File getFile() { return file; }

        private String csv(String value) {
            if (value == null) return "";
            return value.replace("\"", "\"\"");
        }
    }

    @Override protected void onDestroy() {
        stopCapture();
        abortPendingTransaction();
        reader.close();
        cancelHeartbeatProducer();
        syntheticGeneratorRunning.set(false);
        syntheticExecutor.shutdownNow();
        heartbeatExecutor.shutdownNow();
        batchCollectorExecutor.shutdownNow();
        txExecutor.shutdownNow();
        MotionDiagnosticCsvWriter diagWriter = diagnosticCsvWriter;
        diagnosticCsvWriter = null;
        diagnosticRecorderActive.set(false);
        if (diagWriter != null) diagWriter.stopAndSave();
        diagnosticExecutor.shutdownNow();
        logExecutor.shutdownNow();
        if (serviceBound) {
            if (usbService != null) usbService.setListener(null);
            try { unbindService(usbServiceConnection); } catch (Exception ignored) { }
            serviceBound = false;
        }
        usbService = null;
        super.onDestroy();
    }
}

package io.github.wiewior289.robotmotion.motionprobe;

import android.app.Activity;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import io.github.wiewior289.robotmotion.imu.AndroidImuReader;
import io.github.wiewior289.robotmotion.imu.ImuSample;
import io.github.wiewior289.robotmotion.imu.MovingAverageFilter;
import io.github.wiewior289.robotmotion.imu.SensorRequest;

import java.io.File;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ConcurrentMap;

/** Standalone sensor inventory and control-oriented IMU capture APK. */
public final class MainActivity extends Activity implements AndroidImuReader.Listener {
    private static final int RING_CAPACITY = 2048;
    private static final int FILTER_WINDOW = 8;

    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final ConcurrentMap<Integer, Long> sampleCounts = new ConcurrentHashMap<>();

    private AndroidImuReader reader;
    private volatile CsvImuLogger logger;
    private TextView inventoryView;
    private TextView statusView;
    private Button startButton;
    private Button stopButton;
    private volatile long lastUiUpdateNs;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        reader = new AndroidImuReader(this, this, RING_CAPACITY, FILTER_WINDOW);
        buildUi();
        showSensorInventory();
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(18, 18, 18, 18);

        TextView title = new TextView(this);
        title.setText("ROBOT MOTION PROBE / IMU CAPTURE");
        title.setTextSize(18);
        root.addView(title);

        startButton = new Button(this);
        startButton.setText("START CAPTURE");
        startButton.setOnClickListener(v -> startCapture());
        root.addView(startButton);

        stopButton = new Button(this);
        stopButton.setText("STOP / FLUSH CSV");
        stopButton.setEnabled(false);
        stopButton.setOnClickListener(v -> stopCapture());
        root.addView(stopButton);

        statusView = new TextView(this);
        statusView.setTextSize(13);
        statusView.setText("Not capturing.");
        root.addView(statusView);

        inventoryView = new TextView(this);
        inventoryView.setTextSize(12);
        inventoryView.setTextIsSelectable(true);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(inventoryView);
        root.addView(scroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));

        setContentView(root);
    }

    private void showSensorInventory() {
        StringBuilder out = new StringBuilder();
        out.append("ANDROID SENSOR INVENTORY\n");
        List<Sensor> sensors = reader.getAvailableSensors();
        out.append("Sensors reported by SensorManager: ").append(sensors.size()).append("\n\n");
        for (Sensor sensor : sensors) {
            out.append(sensor.getName())
                    .append("\n  type=").append(sensor.getType())
                    .append(" vendor=").append(sensor.getVendor())
                    .append("\n  minDelayUs=").append(sensor.getMinDelay())
                    .append(" maxDelayUs=").append(sensor.getMaxDelay())
                    .append(" resolution=").append(sensor.getResolution())
                    .append(" maxRange=").append(sensor.getMaximumRange())
                    .append("\n\n");
        }
        inventoryView.setText(out.toString());
    }

    private void startCapture() {
        if (logger != null) {
            return;
        }

        File directory = getExternalFilesDir("imu");
        if (directory == null) {
            directory = new File(getFilesDir(), "imu");
        }
        String timestamp = new SimpleDateFormat(
                "yyyyMMdd_HHmmss", Locale.US).format(new Date());
        File file = new File(directory, "imu_" + timestamp + ".csv");

        try {
            logger = new CsvImuLogger(file);
        } catch (Exception e) {
            statusView.setText("Cannot create CSV: " + e);
            logger = null;
            return;
        }

        sampleCounts.clear();
        lastUiUpdateNs = 0L;

        List<SensorRequest> requests = new ArrayList<>();
        // Capture raw measurements for diagnostics and the Android gravity-compensated
        // linear-acceleration stream used by the event classifier. GAME_ROTATION_VECTOR
        // remains an independent orientation channel.
        requests.add(new SensorRequest(Sensor.TYPE_ACCELEROMETER_UNCALIBRATED, 10_000, 0));
        requests.add(new SensorRequest(Sensor.TYPE_LINEAR_ACCELERATION, 10_000, 0));
        requests.add(new SensorRequest(Sensor.TYPE_GRAVITY, 10_000, 0));
        requests.add(new SensorRequest(Sensor.TYPE_GYROSCOPE_UNCALIBRATED, 10_000, 0));
        requests.add(new SensorRequest(Sensor.TYPE_GAME_ROTATION_VECTOR, 20_000, 0));

        int registered = reader.start(requests);
        if (registered == 0) {
            CsvImuLogger failedLogger = logger;
            logger = null;
            failedLogger.close();
            statusView.setText("No requested sensors registered. See inventory above.");
            return;
        }

        startButton.setEnabled(false);
        stopButton.setEnabled(true);
        statusView.setText("Capturing " + registered + " sensors. CSV: " + file.getAbsolutePath()
                + "\nRequested: uncalibrated accel/gyro 10 ms; game rotation vector 20 ms."
                + "\nRequested rates are not guaranteed. Use event timestamps for timing analysis.");
    }

    private void stopCapture() {
        reader.stop();
        CsvImuLogger current = logger;
        logger = null;
        if (current != null) {
            current.close();
            statusView.setText("Capture stopped. CSV: " + current.getFile().getAbsolutePath()
                    + "\nRows written=" + current.getWrittenCount()
                    + " queue drops=" + current.getDroppedCount()
                    + (current.getErrorMessage() == null ? "" :
                    "\nLogger error: " + current.getErrorMessage()));
        }
        startButton.setEnabled(true);
        stopButton.setEnabled(false);
    }

    @Override
    public void onSample(ImuSample sample, MovingAverageFilter.Result filtered) {
        sampleCounts.merge(sample.getSensorType(), 1L, Long::sum);
        CsvImuLogger current = logger;
        if (current != null) {
            current.record(sample, filtered);
        }

        long now = SystemClock.elapsedRealtimeNanos();
        if (now - lastUiUpdateNs >= 250_000_000L) {
            lastUiUpdateNs = now;
            StringBuilder status = new StringBuilder("Capturing. Samples by sensor type:");
            for (Integer type : sampleCounts.keySet()) {
                status.append("\n  type ").append(type).append(": ")
                        .append(sampleCounts.get(type));
            }
            status.append("\nLatest: ").append(sample.getSensorName())
                    .append(" values=");
            float[] values = sample.getValues();
            for (int i = 0; i < Math.min(values.length, 6); i++) {
                if (i > 0) status.append(", ");
                status.append(String.format(Locale.US, "%.5f", values[i]));
            }
            status.append("\nCallback delay: ")
                    .append(sample.getDeliveryDelayNs() / 1_000_000.0)
                    .append(" ms");
            if (filtered != null) {
                status.append("\nMoving average N=").append(filtered.getSampleCount())
                        .append(" span=")
                        .append(filtered.getWindowSpanNs() / 1_000_000.0)
                        .append(" ms [")
                        .append(filtered.getX()).append(", ")
                        .append(filtered.getY()).append(", ")
                        .append(filtered.getZ()).append("]");
            }
            String snapshot = status.toString();
            mainHandler.post(() -> statusView.setText(snapshot));
        }
    }

    @Override
    public void onSensorUnavailable(int sensorType) {
        mainHandler.post(() -> statusView.append("\nSensor unavailable: type " + sensorType));
    }

    @Override
    public void onRegistrationFailed(int sensorType) {
        mainHandler.post(() -> statusView.append("\nRegistration failed: type " + sensorType));
    }

    @Override
    protected void onDestroy() {
        stopCapture();
        reader.close();
        super.onDestroy();
    }
}

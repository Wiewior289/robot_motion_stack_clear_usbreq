package io.github.wiewior289.robotmotion.motionprobe;

import android.util.Log;

import io.github.wiewior289.robotmotion.imu.ImuSample;
import io.github.wiewior289.robotmotion.imu.MovingAverageFilter;

import java.io.BufferedWriter;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;

/** Bounded asynchronous CSV writer; sensor callbacks never wait for disk I/O. */
final class CsvImuLogger implements AutoCloseable {
    private static final String TAG = "RobotMotionCsv";
    private static final int QUEUE_CAPACITY = 4096;

    private static final class Row {
        final ImuSample sample;
        final MovingAverageFilter.Result filtered;

        Row(ImuSample sample, MovingAverageFilter.Result filtered) {
            this.sample = sample;
            this.filtered = filtered;
        }
    }

    private final File file;
    private final ArrayBlockingQueue<Row> queue =
            new ArrayBlockingQueue<>(QUEUE_CAPACITY);
    private final AtomicBoolean running = new AtomicBoolean(true);
    private final AtomicLong writtenCount = new AtomicLong();
    private final AtomicLong droppedCount = new AtomicLong();
    private final Thread writerThread;
    private volatile String errorMessage;

    CsvImuLogger(File file) throws IOException {
        this.file = file;
        File parent = file.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs()) {
            throw new IOException("Cannot create log directory: " + parent);
        }
        writerThread = new Thread(this::writeLoop, "RobotMotion-CSV");
        writerThread.start();
    }

    File getFile() {
        return file;
    }

    void record(ImuSample sample, MovingAverageFilter.Result filtered) {
        if (sample == null || !running.get()) {
            return;
        }
        if (!queue.offer(new Row(sample, filtered))) {
            droppedCount.incrementAndGet();
        }
    }

    long getWrittenCount() {
        return writtenCount.get();
    }

    long getDroppedCount() {
        return droppedCount.get();
    }

    String getErrorMessage() {
        return errorMessage;
    }

    private void writeLoop() {
        try (BufferedWriter writer = new BufferedWriter(new OutputStreamWriter(
                new FileOutputStream(file, false), StandardCharsets.UTF_8))) {
            writer.write("event_timestamp_ns,callback_timestamp_ns,delivery_delay_ns," +
                    "sensor_type,sensor_name,vendor,accuracy," +
                    "raw_0,raw_1,raw_2,raw_3,raw_4,raw_5," +
                    "filtered_x,filtered_y,filtered_z,filter_count,filter_span_ns");
            writer.newLine();

            while (running.get() || !queue.isEmpty()) {
                Row row = queue.poll(100, TimeUnit.MILLISECONDS);
                if (row == null) {
                    continue;
                }
                writer.write(toCsv(row));
                writer.newLine();
                writtenCount.incrementAndGet();
            }
            writer.flush();
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            errorMessage = "CSV writer interrupted";
        } catch (IOException e) {
            errorMessage = e.toString();
            running.set(false);
            queue.clear();
            Log.e(TAG, "CSV write failed", e);
        }
    }

    private static String toCsv(Row row) {
        ImuSample sample = row.sample;
        float[] values = sample.getValues();
        StringBuilder out = new StringBuilder(192);
        out.append(sample.getEventTimestampNs()).append(',')
                .append(sample.getCallbackTimestampNs()).append(',')
                .append(sample.getDeliveryDelayNs()).append(',')
                .append(sample.getSensorType()).append(',')
                .append(csv(sample.getSensorName())).append(',')
                .append(csv(sample.getVendor())).append(',')
                .append(sample.getAccuracy());

        for (int i = 0; i < 6; i++) {
            out.append(',');
            if (i < values.length) {
                out.append(Float.toString(values[i]));
            }
        }

        MovingAverageFilter.Result filtered = row.filtered;
        out.append(',');
        if (filtered != null) {
            out.append(Float.toString(filtered.getX())).append(',')
                    .append(Float.toString(filtered.getY())).append(',')
                    .append(Float.toString(filtered.getZ())).append(',')
                    .append(filtered.getSampleCount()).append(',')
                    .append(filtered.getWindowSpanNs());
        } else {
            out.append(",,,,");
        }
        return out.toString();
    }

    private static String csv(String value) {
        if (value == null) {
            return "\"\"";
        }
        return "\"" + value.replace("\"", "\"\"") + "\"";
    }

    @Override
    public void close() {
        running.set(false);
        try {
            writerThread.join(5000L);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }
}

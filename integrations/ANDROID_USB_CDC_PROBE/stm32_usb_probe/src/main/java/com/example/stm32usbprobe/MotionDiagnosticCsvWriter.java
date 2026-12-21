package com.example.stm32usbprobe;

import java.io.BufferedWriter;
import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Arrays;
import java.util.Locale;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;

/** Bounded asynchronous CSV writer dedicated to motion diagnostic events. */
final class MotionDiagnosticCsvWriter {
    private static final String HEADER = "kind,android_elapsed_ns,android_wall_time_ms,transport_generation,"
            + "czar_session_id,czar_sequence,request_message_id,response_message_id,record_sequence,"
            + "stm32_timestamp_us,source_id,source_name,event_code,event_name,event_flags,command_id,arg0,arg1,arg2,arg3,"
            + "ring_drop_total,local_sequence_gap,transport_rtt_ns,stm32_processing_us,detail";
    private final ArrayBlockingQueue<String> queue = new ArrayBlockingQueue<>(1024);
    private final AtomicBoolean accepting = new AtomicBoolean(true);
    private final AtomicLong queueDrops = new AtomicLong();
    private final AtomicLong rowsWritten = new AtomicLong();
    private final File file;
    private final Thread worker;
    private volatile String error = "";

    MotionDiagnosticCsvWriter(File directory) throws Exception {
        if (directory == null) throw new IllegalArgumentException("directory == null");
        if (!directory.exists() && !directory.mkdirs()) throw new IllegalStateException("Cannot create diagnostic directory");
        String stamp = new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(new Date());
        file = new File(directory, "motion_diagnostic_" + stamp + ".csv");
        worker = new Thread(this::runWriter, "motion-diagnostic-csv");
        worker.start();
    }

    boolean offer(String row) {
        if (!accepting.get()) return false;
        if (!queue.offer(row)) { queueDrops.incrementAndGet(); return false; }
        return true;
    }

    void metadata(String detail, long elapsedNs, long generation, long sessionId) {
        String[] fields = new String[24];
        Arrays.fill(fields, "");
        fields[0] = Long.toString(elapsedNs);
        fields[1] = Long.toString(System.currentTimeMillis());
        fields[2] = Long.toString(generation);
        fields[3] = Long.toUnsignedString(sessionId);
        fields[23] = detail == null ? "" : detail;
        offer(row("METADATA", (Object[]) fields));
    }

    private void runWriter() {
        try (BufferedWriter out = new BufferedWriter(new OutputStreamWriter(
                new FileOutputStream(file, false), StandardCharsets.UTF_8))) {
            out.write(HEADER); out.newLine();
            while (accepting.get() || !queue.isEmpty()) {
                String line = queue.poll(250, TimeUnit.MILLISECONDS);
                if (line != null) { out.write(line); out.newLine(); rowsWritten.incrementAndGet(); }
            }
            out.flush();
        } catch (Exception e) {
            error = e.toString();
            accepting.set(false);
        }
    }

    static String row(String kind, Object... fields) {
        StringBuilder b = new StringBuilder(csv(kind));
        for (Object value : fields) b.append(',').append(csv(value == null ? "" : String.valueOf(value)));
        return b.toString();
    }

    private static String csv(String value) {
        String v = value == null ? "" : value;
        if (v.indexOf(',') >= 0 || v.indexOf('"') >= 0 || v.indexOf('\n') >= 0 || v.indexOf('\r') >= 0)
            return "\"" + v.replace("\"", "\"\"") + "\"";
        return v;
    }

    void stopAndSave() {
        accepting.set(false);
        try { worker.join(5000L); }
        catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        if (worker.isAlive()) error = "Writer did not drain before timeout";
    }

    File getFile() { return file; }
    long getRowsWritten() { return rowsWritten.get(); }
    long getQueueDrops() { return queueDrops.get(); }
    String getError() { return error; }
}

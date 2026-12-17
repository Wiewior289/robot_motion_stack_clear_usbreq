package com.example.stm32usbprobe;

import java.io.BufferedWriter;
import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Bounded session recorder. Keeps the newest rows in RAM and rotates a finite
 * set of CSV segments. It never owns USB or performs protocol transactions.
 */
final class BenchRunRecorder implements AutoCloseable {
    static final int DEFAULT_RAM_ROWS = 8192;
    static final long DEFAULT_SEGMENT_BYTES = 16L * 1024L * 1024L;
    static final int DEFAULT_SEGMENTS = 8;
    private static final String HEADER =
            "elapsed_ns,run_id,scenario,source,kind,detail";

    private final File directory;
    private final String prefix;
    private final String runId;
    private final String scenario;
    private final int ramCapacity;
    private final long segmentLimitBytes;
    private final int maxSegments;
    private final ArrayDeque<String> recentRows = new ArrayDeque<>();
    private BufferedWriter writer;
    private File currentFile;
    private int segmentIndex;
    private long currentBytes;
    private long totalRows;
    private boolean closed;
    private boolean ioFailed;

    BenchRunRecorder(File directory, String prefix, String runId, String scenario)
            throws Exception {
        this(directory, prefix, runId, scenario, DEFAULT_RAM_ROWS,
                DEFAULT_SEGMENT_BYTES, DEFAULT_SEGMENTS);
    }

    BenchRunRecorder(File directory, String prefix, String runId, String scenario,
                     int ramCapacity, long segmentLimitBytes, int maxSegments)
            throws Exception {
        if (directory == null || prefix == null || prefix.isEmpty()
                || runId == null || scenario == null
                || ramCapacity < 1 || segmentLimitBytes < 128 || maxSegments < 1) {
            throw new IllegalArgumentException("Invalid recorder configuration");
        }
        this.directory = directory;
        this.prefix = prefix;
        this.runId = runId;
        this.scenario = scenario;
        this.ramCapacity = ramCapacity;
        this.segmentLimitBytes = segmentLimitBytes;
        this.maxSegments = maxSegments;
        if (!directory.exists() && !directory.mkdirs()) {
            throw new IllegalStateException("Cannot create recorder directory");
        }
        openNextSegment();
    }

    synchronized void record(long elapsedNs, String source, String kind, String detail) {
        if (closed) return;
        String row = elapsedNs + "," + csv(runId) + "," + csv(scenario) + ","
                + csv(source) + "," + csv(kind) + "," + csv(detail);
        recentRows.addLast(row);
        while (recentRows.size() > ramCapacity) recentRows.removeFirst();
        totalRows++;
        writeRow(row);
    }

    synchronized List<String> snapshotRecentRows() {
        return new ArrayList<>(recentRows);
    }

    synchronized long getTotalRows() { return totalRows; }
    synchronized int getRamRowCount() { return recentRows.size(); }
    synchronized File getCurrentFile() { return currentFile; }
    synchronized boolean hasIoFailure() { return ioFailed; }

    private void writeRow(String row) {
        try {
            byte[] bytes = (row + "\n").getBytes(StandardCharsets.UTF_8);
            if (currentBytes + bytes.length > segmentLimitBytes) {
                openNextSegment();
            }
            if (currentBytes + bytes.length > segmentLimitBytes) {
                ioFailed = true;
                return;
            }
            writer.write(row);
            writer.newLine();
            currentBytes += bytes.length;
        } catch (Exception error) {
            ioFailed = true;
        }
    }

    private void openNextSegment() throws Exception {
        if (writer != null) {
            writer.flush();
            writer.close();
            writer = null;
        }
        segmentIndex++;
        if (segmentIndex > maxSegments) {
            segmentIndex = 1;
        }
        currentFile = new File(directory, String.format(Locale.US,
                "%s_%s_%02d.csv", prefix, runId, segmentIndex));
        // Reusing a wrapped segment is deliberate: total disk use is bounded.
        writer = new BufferedWriter(new OutputStreamWriter(
                new FileOutputStream(currentFile, false), StandardCharsets.UTF_8));
        writer.write(HEADER);
        writer.newLine();
        currentBytes = (HEADER + "\n").getBytes(StandardCharsets.UTF_8).length;
    }

    private static String csv(String value) {
        String safe = value == null ? "" : value;
        return "\"" + safe.replace("\"", "\"\"").replace("\r", " ").replace("\n", " ") + "\"";
    }

    @Override public synchronized void close() {
        if (closed) return;
        closed = true;
        if (writer != null) {
            try {
                writer.flush();
                writer.close();
            } catch (Exception error) {
                ioFailed = true;
            }
            writer = null;
        }
    }
}

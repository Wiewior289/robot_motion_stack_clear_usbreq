package com.example.stm32usbprobe;

import static org.junit.Assert.*;
import java.io.File;
import java.nio.file.Files;
import java.util.List;
import org.junit.Test;

public class BenchRunRecorderTest {
    @Test public void keepsOnlyNewestRowsInRam() throws Exception {
        File dir = Files.createTempDirectory("bench-ram").toFile();
        BenchRunRecorder recorder = new BenchRunRecorder(
                dir, "run", "abc", "synthetic", 3, 4096, 2);
        recorder.record(1, "SYNTHETIC", "A", "one");
        recorder.record(2, "SYNTHETIC", "B", "two");
        recorder.record(3, "SYNTHETIC", "C", "three");
        recorder.record(4, "SYNTHETIC", "D", "four");
        List<String> rows = recorder.snapshotRecentRows();
        assertEquals(3, rows.size());
        assertTrue(rows.get(0).contains("\"B\""));
        assertTrue(rows.get(2).contains("\"D\""));
        assertEquals(4, recorder.getTotalRows());
        recorder.close();
    }

    @Test public void rotatesWithinConfiguredDiskBudget() throws Exception {
        File dir = Files.createTempDirectory("bench-rotate").toFile();
        BenchRunRecorder recorder = new BenchRunRecorder(
                dir, "run", "xyz", "stress", 8, 160, 2);
        for (int i = 0; i < 30; i++) {
            recorder.record(i, "SYNTHETIC", "SAMPLE", "payload-" + i + "-xxxxxxxx");
        }
        recorder.close();
        File[] files = dir.listFiles((d, name) -> name.endsWith(".csv"));
        assertNotNull(files);
        assertTrue(files.length <= 2);
        long total = 0;
        for (File file : files) total += file.length();
        assertTrue("bounded disk footprint: " + total, total <= 2L * 160L);
    }

    @Test public void csvEscapesQuotesAndNewlines() throws Exception {
        File dir = Files.createTempDirectory("bench-csv").toFile();
        BenchRunRecorder recorder = new BenchRunRecorder(
                dir, "run", "q", "test", 4, 4096, 1);
        recorder.record(1, "USB", "NOTE", "a,\"b\"\nc");
        assertTrue(recorder.snapshotRecentRows().get(0).contains("\"a,\"\"b\"\" c\""));
        recorder.close();
    }
}

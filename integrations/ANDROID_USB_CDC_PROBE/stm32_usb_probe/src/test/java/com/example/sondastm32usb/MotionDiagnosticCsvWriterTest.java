package com.example.stm32usbprobe;

import static org.junit.Assert.*;
import org.junit.Test;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;

public class MotionDiagnosticCsvWriterTest {
    @Test public void csvEscapingFollowsRfc4180() {
        assertEquals("EVENT,\"a,b\",\"quote\"\"value\"",
                MotionDiagnosticCsvWriter.row("EVENT", "a,b", "quote\"value"));
    }

    @Test public void stopAndSaveDrainsQueuedRowsAndClosesFile() throws Exception {
        File directory = Files.createTempDirectory("motion-diagnostic-test").toFile();
        MotionDiagnosticCsvWriter writer = new MotionDiagnosticCsvWriter(directory);
        assertTrue(writer.offer(MotionDiagnosticCsvWriter.row("EVENT", 1, 2, 3)));
        writer.stopAndSave();
        List<String> lines = Files.readAllLines(writer.getFile().toPath(), StandardCharsets.UTF_8);
        assertEquals(2, lines.size());
        assertTrue(lines.get(0).startsWith("kind,android_elapsed_ns"));
        assertEquals("EVENT,1,2,3", lines.get(1));
        assertEquals(1L, writer.getRowsWritten());
        assertTrue(writer.getError().isEmpty());
    }
}

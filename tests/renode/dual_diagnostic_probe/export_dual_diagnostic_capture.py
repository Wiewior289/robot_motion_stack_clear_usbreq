#!/usr/bin/env python3
"""Convert the Renode-only FMC recorder image into a validated CSV timeline."""
import csv
import os
import struct
import sys

HEADER_WORDS = 16
HEADER_BYTES = HEADER_WORDS * 4
RECORD_WORDS = 15
RECORD_BYTES = RECORD_WORDS * 4
MAGIC = 0x44524331
CAPTURE_CAPACITY = 16384

EVENT_NAMES = {
    0x0001: "ARM_REQUEST", 0x0002: "ARM_RESULT",
    0x0003: "DISARM_REQUEST", 0x0004: "DISARM_RESULT",
    0x0005: "RELAY_PERMIT_ACTION", 0x0006: "HEARTBEAT_STATE",
    0x0007: "MOTION_COMMAND_RESULT", 0x0008: "CONTROLLER_STATE",
    0x0009: "FEEDBACK_READ", 0x000A: "WHEEL_FEEDBACK",
    0x000B: "WHEEL_CONTROL_MODE", 0x000C: "WHEEL_TARGET",
    0x000D: "PI_OUTPUT", 0x000E: "DIRECTION_PREPARE",
    0x000F: "SET_WHEEL_RESULT", 0x0010: "OUTPUT_FAULT",
    0x0011: "PWM_REGISTER_SNAPSHOT", 0x0012: "GPIO_REGISTER_SNAPSHOT",
    0x0013: "SESSION_CHANGE", 0x0014: "WATCHDOG_EXPIRED",
    0x0015: "COMMAND_LEASE_EXPIRED", 0x0016: "COMMAND_DEQUEUED",
    0x0017: "APPLY_BODY_VELOCITY_RESULT", 0x0018: "STARTUP_OUTPUT_APPLIED",
    0x001A: "SCHEDULER_OVERRUN", 0x001D: "SCHEDULER_REARM_ATTEMPT",
    0xFF00: "SCHEDULER_INIT", 0xFF01: "SCHEDULER_POLL",
    0xFF02: "SCHEDULER_COMPLETE",
}
KIND_NAMES = {
    1: "DIAGNOSTIC_PUSH", 2: "SCHEDULER_INIT",
    3: "SCHEDULER_POLL", 4: "SCHEDULER_COMPLETE",
}

def signed32(value):
    value &= 0xFFFFFFFF
    return value - 0x100000000 if value & 0x80000000 else value

def main():
    if len(sys.argv) != 4:
        raise SystemExit("usage: export_dual_diagnostic_capture.py INPUT.bin OUTPUT.csv OUTPUT.manifest")
    raw_path, csv_path, manifest_path = sys.argv[1:]
    with open(raw_path, "rb") as stream:
        raw = stream.read()
    if len(raw) < HEADER_BYTES:
        raise RuntimeError("recorder image is shorter than its 64-byte header")

    header = struct.unpack_from("<16I", raw, 0)
    magic, version, capacity, record_size, captured, overflow = header[:6]
    if magic != MAGIC:
        raise RuntimeError("recorder magic mismatch: 0x%08X" % magic)
    if version != 1 or record_size != RECORD_BYTES:
        raise RuntimeError("unsupported recorder version/record size")
    if capacity != CAPTURE_CAPACITY or captured > capacity:
        raise RuntimeError("invalid recorder capacity/count")
    expected_size = HEADER_BYTES + captured * RECORD_BYTES
    if len(raw) != expected_size:
        raise RuntimeError("raw image size %d != expected %d" % (len(raw), expected_size))

    rows = []
    diagnostic = []
    scheduler_rows = []
    for index in range(captured):
        words = struct.unpack_from("<15I", raw, HEADER_BYTES + index * RECORD_BYTES)
        capture_index, kind, sequence, timestamp, event_word = words[:5]
        event_code = event_word & 0xFFFF
        source_id = (event_word >> 16) & 0xFF
        event_flags = (event_word >> 24) & 0xFF
        row = {
            "capture_index": capture_index,
            "record_kind": KIND_NAMES.get(kind, "UNKNOWN_%d" % kind),
            "record_sequence": sequence,
            "timestamp_us": timestamp,
            "event_code": "0x%04X" % event_code,
            "event_name": EVENT_NAMES.get(event_code, "UNKNOWN_0x%04X" % event_code),
            "source_id": source_id,
            "event_flags": event_flags,
            "command_id": words[5],
            "arg0": signed32(words[6]),
            "arg1": signed32(words[7]),
            "arg2": words[8],
            "arg3": words[9],
            "ring_count_before": words[10],
            "ring_drops_before": words[11],
            "operation_result": words[12],
            "ring_count_after": words[13],
            "ring_drops_after": words[14],
        }
        rows.append(row)
        if kind == 1:
            diagnostic.append(row)
        else:
            scheduler_rows.append(row)

    diag_sequences = [r["record_sequence"] for r in diagnostic]
    accepted = [r for r in diagnostic if r["operation_result"] != 0]
    dropped = [r for r in diagnostic if r["operation_result"] == 0]
    if len(diagnostic) != 184:
        raise RuntimeError("expected 184 diagnostic push attempts, got %d" % len(diagnostic))
    if diag_sequences != list(range(1, 185)):
        raise RuntimeError("diagnostic sequence is not contiguous in external recorder")
    if len(accepted) != 129 or len(dropped) != 55:
        raise RuntimeError("production ring outcomes mismatch: accepted=%d dropped=%d" %
                           (len(accepted), len(dropped)))
    dropped_sequences = [r["record_sequence"] for r in dropped]
    if dropped_sequences != list(range(129, 184)):
        raise RuntimeError("the production ring drop range is not exactly 129..183")
    overrun = [r for r in diagnostic if r["event_name"] == "SCHEDULER_OVERRUN"]
    if len(overrun) != 1:
        raise RuntimeError("expected exactly one SCHEDULER_OVERRUN diagnostic event")
    overrun = overrun[0]
    if (overrun["record_sequence"], overrun["arg0"], overrun["arg1"],
        overrun["arg2"], overrun["arg3"]) != (184, 1, 442, 1, 0):
        raise RuntimeError("scheduler overrun event payload does not match expected CSV values")
    names = set(r["event_name"] for r in diagnostic)
    for required in ("SESSION_CHANGE", "HEARTBEAT_STATE", "MOTION_COMMAND_RESULT"):
        if required not in names:
            raise RuntimeError("required production event missing: " + required)
    scheduler_init = [r for r in scheduler_rows if r["event_name"] == "SCHEDULER_INIT"]
    scheduler_poll = [r for r in scheduler_rows if r["event_name"] == "SCHEDULER_POLL"]
    scheduler_done = [r for r in scheduler_rows if r["event_name"] == "SCHEDULER_COMPLETE"]
    if (len(scheduler_init), len(scheduler_poll), len(scheduler_done)) != (1, 2, 1):
        raise RuntimeError("scheduler wrapper call counts mismatch")
    if (scheduler_poll[-1]["arg1"] != 442 or scheduler_poll[-1]["arg2"] != 1 or
        scheduler_poll[-1]["arg3"] != 1):
        raise RuntimeError("scheduler Poll wrapper did not capture 442us/fault-latched state")
    if overflow != 0 or header[6] != 184 or header[7] != 129 or header[8] != 55:
        raise RuntimeError("recorder or production ring counters mismatch")

    os.makedirs(os.path.dirname(os.path.abspath(csv_path)), exist_ok=True)
    os.makedirs(os.path.dirname(os.path.abspath(manifest_path)), exist_ok=True)
    fieldnames = list(rows[0].keys()) if rows else []
    with open(csv_path, "w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)

    manifest = [
        "magic=0x%08X" % magic,
        "version=%d" % version,
        "capacity_records=%d" % capacity,
        "record_bytes=%d" % record_size,
        "captured_records=%d" % captured,
        "recorder_overflow_records=%d" % overflow,
        "diagnostic_push_calls=%d" % header[6],
        "diagnostic_push_accepted=%d" % header[7],
        "diagnostic_push_dropped_by_production_ring=%d" % header[8],
        "scheduler_init_calls=%d" % header[9],
        "scheduler_poll_calls=%d" % header[10],
        "scheduler_complete_calls=%d" % header[13],
        "first_diagnostic_sequence=%d" % header[11],
        "last_diagnostic_sequence=%d" % header[12],
        "csv_rows=%d" % len(rows),
        "csv_path=%s" % csv_path,
        "raw_path=%s" % raw_path,
    ]
    with open(manifest_path, "w", encoding="utf-8", newline="\n") as stream:
        stream.write("\n".join(manifest) + "\n")
    print("DUAL_DIAGNOSTIC_EXPORT PASS rows=%d diag=%d accepted=%d dropped=%d" %
          (len(rows), len(diagnostic), len(accepted), len(dropped)))

if __name__ == "__main__":
    main()

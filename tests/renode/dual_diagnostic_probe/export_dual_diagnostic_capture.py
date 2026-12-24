import csv
import os
import struct

RECORDER_BASE = 0x60000000
HEADER_WORDS = 16
RECORD_WORDS = 15
RECORD_BYTES = RECORD_WORDS * 4
MAGIC = 0x44524331

EVENT_NAMES = {
    0x0001: "ARM_REQUEST",
    0x0002: "ARM_RESULT",
    0x0003: "DISARM_REQUEST",
    0x0004: "DISARM_RESULT",
    0x0005: "RELAY_PERMIT_ACTION",
    0x0006: "HEARTBEAT_STATE",
    0x0007: "MOTION_COMMAND_RESULT",
    0x0008: "CONTROLLER_STATE",
    0x0009: "FEEDBACK_READ",
    0x000A: "WHEEL_FEEDBACK",
    0x000B: "WHEEL_CONTROL_MODE",
    0x000C: "WHEEL_TARGET",
    0x000D: "PI_OUTPUT",
    0x000E: "DIRECTION_PREPARE",
    0x000F: "SET_WHEEL_RESULT",
    0x0010: "OUTPUT_FAULT",
    0x0011: "PWM_REGISTER_SNAPSHOT",
    0x0012: "GPIO_REGISTER_SNAPSHOT",
    0x0013: "SESSION_CHANGE",
    0x0014: "WATCHDOG_EXPIRED",
    0x0015: "COMMAND_LEASE_EXPIRED",
    0x0016: "COMMAND_DEQUEUED",
    0x0017: "APPLY_BODY_VELOCITY_RESULT",
    0x0018: "STARTUP_OUTPUT_APPLIED",
    0x001A: "SCHEDULER_OVERRUN",
    0x001D: "SCHEDULER_REARM_ATTEMPT",
    0xFF00: "SCHEDULER_INIT",
    0xFF01: "SCHEDULER_POLL",
    0xFF02: "SCHEDULER_COMPLETE",
}

KIND_NAMES = {
    1: "DIAGNOSTIC_PUSH",
    2: "SCHEDULER_INIT",
    3: "SCHEDULER_POLL",
    4: "SCHEDULER_COMPLETE",
}

def _raw_bytes(values):
    return ''.join([chr(int(value) & 0xFF) for value in values])

def _signed(value):
    value = int(value) & 0xFFFFFFFF
    return value - 0x100000000 if value & 0x80000000 else value

def mc_export_dual_diagnostic_capture(csv_path, raw_path, manifest_path):
    bus = self.Machine["sysbus"]
    header_raw = _raw_bytes(bus.ReadBytes(RECORDER_BASE, HEADER_WORDS * 4))
    header = struct.unpack("<16I", header_raw)

    if header[0] != MAGIC:
        raise Exception("Dual diagnostic recorder magic mismatch: 0x%08X" % header[0])
    if header[1] != 1:
        raise Exception("Unsupported dual diagnostic recorder version: %d" % header[1])
    if header[3] != RECORD_BYTES:
        raise Exception("Recorder record-size mismatch: %d" % header[3])

    count = int(header[4])
    if count > int(header[2]):
        raise Exception("Recorder count exceeds declared capacity")
    records_raw = _raw_bytes(bus.ReadBytes(
        RECORDER_BASE + HEADER_WORDS * 4, count * RECORD_BYTES))

    folder = os.path.dirname(csv_path)
    if folder and not os.path.isdir(folder):
        os.makedirs(folder)
    folder = os.path.dirname(raw_path)
    if folder and not os.path.isdir(folder):
        os.makedirs(folder)

    with open(csv_path, "wb") as stream:
        writer = csv.writer(stream)
        writer.writerow([
            "capture_index", "record_kind", "record_sequence", "timestamp_us",
            "event_code", "event_name", "source_id", "event_flags",
            "command_id", "arg0", "arg1", "arg2", "arg3",
            "ring_count_before", "ring_drops_before", "operation_result",
            "ring_count_after", "ring_drops_after"
        ])
        for i in range(count):
            values = struct.unpack_from("<15I", records_raw, i * RECORD_BYTES)
            capture_index = values[0]
            kind = values[1]
            sequence = values[2]
            timestamp = values[3]
            event_word = values[4]
            event_code = event_word & 0xFFFF
            source_id = (event_word >> 16) & 0xFF
            event_flags = (event_word >> 24) & 0xFF
            event_name = EVENT_NAMES.get(event_code, "UNKNOWN_0x%04X" % event_code)
            writer.writerow([
                capture_index, KIND_NAMES.get(kind, "UNKNOWN_%d" % kind),
                sequence, timestamp, "0x%04X" % event_code, event_name,
                source_id, event_flags, values[5],
                _signed(values[6]), _signed(values[7]),
                values[8], values[9], values[10], values[11],
                values[12], values[13], values[14]
            ])

    raw_data = _raw_bytes(bus.ReadBytes(
        RECORDER_BASE, HEADER_WORDS * 4 + count * RECORD_BYTES))
    with open(raw_path, "wb") as stream:
        stream.write(raw_data)

    manifest = [
        "magic=0x%08X" % header[0],
        "version=%d" % header[1],
        "capacity_records=%d" % header[2],
        "record_bytes=%d" % header[3],
        "captured_records=%d" % header[4],
        "recorder_overflow_records=%d" % header[5],
        "diagnostic_push_calls=%d" % header[6],
        "diagnostic_push_accepted=%d" % header[7],
        "diagnostic_push_dropped_by_production_ring=%d" % header[8],
        "scheduler_init_calls=%d" % header[9],
        "scheduler_poll_calls=%d" % header[10],
        "scheduler_complete_calls=%d" % header[13],
        "first_diagnostic_sequence=%d" % header[11],
        "last_diagnostic_sequence=%d" % header[12],
        "csv_file=%s" % csv_path,
        "raw_file=%s" % raw_path,
    ]
    with open(manifest_path, "wb") as stream:
        stream.write("\n".join(manifest) + "\n")
    print("DUAL_DIAGNOSTIC_EXPORT rows=%d csv=%s raw=%s" %
          (count, csv_path, raw_path))

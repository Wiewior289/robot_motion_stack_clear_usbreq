#!/usr/bin/env python3
"""Record RDL1 events and RDS1 paired wheel snapshots from the one-way TCP bridge."""
import argparse
import csv
import datetime
from pathlib import Path
import socket
import struct
from typing import NamedTuple
import zlib

MAGIC = b"RDL1"
FRAME_SIZE = 40
SNAPSHOT_MAGIC = b"RDS1"
SNAPSHOT_FRAME_SIZE = 164
FIELDS = ("record_sequence", "stm32_timestamp_us", "event_code", "source_id",
          "event_flags", "command_id", "arg0", "arg1", "arg2", "arg3")
WHEEL_FIELDS = ("target_mm_s", "speed_mm_s", "expected_period_us",
                "measured_period_us", "edge_age_us", "pulse_count",
                "requested_duty_permille", "applied_duty_permille",
                "startup_baseline_permille", "mode", "startup_status",
                "feedback_status", "correction_kind", "correction_delta_permille",
                "correction_timestamp_us", "normal_up_count", "normal_down_count",
                "recovery_count", "pwm_ccr", "pwm_arr")
SNAPSHOT_FIELDS = ("snapshot_sequence", "capture_us", "feedback_us", "command_id",
                   "fault_flags", "status_flags", "event_drops", "snapshot_drops",
                   "event_queue_count", "snapshot_queue_count") + tuple(
                       f"{wheel}_{field}" for wheel in ("left", "right")
                       for field in WHEEL_FIELDS)

class WheelSnapshot(NamedTuple):
    values: tuple

class Decoder:
    def __init__(self):
        self.buffer = bytearray()
        self.bad_crc = 0
        self.discarded = 0

    def feed(self, data):
        self.buffer.extend(data)
        while True:
            positions = [(self.buffer.find(magic), size) for magic, size in
                         ((MAGIC, FRAME_SIZE), (SNAPSHOT_MAGIC, SNAPSHOT_FRAME_SIZE))]
            found = [(pos, size) for pos, size in positions if pos >= 0]
            if not found:
                n = max(0, len(self.buffer) - 3)
                self.discarded += n
                del self.buffer[:n]
                return
            pos, size = min(found)
            self.discarded += pos
            del self.buffer[:pos]
            if len(self.buffer) < size:
                return
            if zlib.crc32(self.buffer[:size-4]) != struct.unpack_from("<I", self.buffer, size-4)[0]:
                self.bad_crc += 1
                self.discarded += 1
                del self.buffer[:1]
                continue
            if size == FRAME_SIZE:
                record = struct.unpack_from("<IIHBBIiiII", self.buffer, 4)
            else:
                record = WheelSnapshot(struct.unpack_from("<8I2H", self.buffer, 4) +
                                       tuple(v for offset in (40, 100) for v in
                                             struct.unpack_from("<iiIIIIhhHBBBBhIIIIII",
                                                                self.buffer, offset)))
            del self.buffer[:size]
            yield record

def sequence_status(previous, seq):
    if previous is None:
        return "first"
    expected = 1 if previous == 0xffffffff else previous + 1
    return "ok" if seq == expected else "gap_or_reset"

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("csv_path", type=Path)
    parser.add_argument("--wheels-csv", type=Path)
    parser.add_argument("--port", type=int, default=2324)
    args = parser.parse_args()
    wheels_path = args.wheels_csv or args.csv_path.with_name(args.csv_path.stem + "_wheels.csv")
    if args.csv_path.resolve() == wheels_path.resolve():
        parser.error("event and wheel CSV paths must differ")
    decoder = Decoder()
    previous = [None, None]
    with socket.create_connection((args.host, args.port)) as sock, open(
            args.csv_path, "x", newline="", encoding="utf-8") as output, open(
            wheels_path, "x", newline="", encoding="utf-8") as wheel_output:
        writers = [csv.writer(output), csv.writer(wheel_output)]
        writers[0].writerow(("captured_utc", *FIELDS, "sequence_status"))
        writers[1].writerow(("captured_utc", *SNAPSHOT_FIELDS, "sequence_status"))
        try:
            while True:
                data = sock.recv(4096)
                if not data:
                    break
                for record in decoder.feed(data):
                    stream = int(isinstance(record, WheelSnapshot))
                    values = record.values if stream else record
                    seq = values[0]
                    writers[stream].writerow((datetime.datetime.now(datetime.timezone.utc).isoformat(),
                                               *values, sequence_status(previous[stream], seq)))
                    previous[stream] = seq
                output.flush()
                wheel_output.flush()
        except KeyboardInterrupt:
            pass
    print(f"bad_crc={decoder.bad_crc} discarded_bytes={decoder.discarded} trailing_bytes={len(decoder.buffer)}")

if __name__ == "__main__":
    main()

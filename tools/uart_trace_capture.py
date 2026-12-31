#!/usr/bin/env python3
"""Read the independent RDL1 TCP diagnostic stream and save existing event fields."""
import argparse
import csv
import datetime
import socket
import struct
import zlib

MAGIC = b"RDL1"
FRAME_SIZE = 40
FIELDS = ("record_sequence", "stm32_timestamp_us", "event_code", "source_id",
          "event_flags", "command_id", "arg0", "arg1", "arg2", "arg3")

class Decoder:
    def __init__(self):
        self.buffer = bytearray()
        self.bad_crc = 0
        self.discarded = 0

    def feed(self, data):
        self.buffer.extend(data)
        while True:
            pos = self.buffer.find(MAGIC)
            if pos < 0:
                n = max(0, len(self.buffer) - 3)
                self.discarded += n
                del self.buffer[:n]
                return
            self.discarded += pos
            del self.buffer[:pos]
            if len(self.buffer) < FRAME_SIZE:
                return
            if zlib.crc32(self.buffer[:36]) != struct.unpack_from("<I", self.buffer, 36)[0]:
                self.bad_crc += 1
                self.discarded += 1
                del self.buffer[:1]
                continue
            record = struct.unpack_from("<IIHBBIiiII", self.buffer, 4)
            del self.buffer[:FRAME_SIZE]
            yield record

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("csv_path")
    parser.add_argument("--port", type=int, default=2324)
    args = parser.parse_args()
    decoder = Decoder()
    previous = None
    with socket.create_connection((args.host, args.port)) as sock, open(
            args.csv_path, "x", newline="", encoding="utf-8") as output:
        writer = csv.writer(output)
        writer.writerow(("captured_utc", *FIELDS, "sequence_status"))
        try:
            while True:
                data = sock.recv(4096)
                if not data:
                    break
                for record in decoder.feed(data):
                    seq = record[0]
                    expected = 1 if previous == 0xffffffff else (previous + 1 if previous is not None else seq)
                    status = "first" if previous is None else ("ok" if seq == expected else "gap_or_reset")
                    writer.writerow((datetime.datetime.now(datetime.timezone.utc).isoformat(),
                                     *record, status))
                    previous = seq
                output.flush()
        except KeyboardInterrupt:
            pass
    print(f"bad_crc={decoder.bad_crc} discarded_bytes={decoder.discarded} trailing_bytes={len(decoder.buffer)}")

if __name__ == "__main__":
    main()

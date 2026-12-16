#!/usr/bin/env python3
"""One-shot CZAR V1 service-timing snapshot/reset client.

Requires: python3 -m pip install pyserial
No periodic polling is performed. RESET is followed by one SNAPSHOT to verify
that the deferred reset has taken effect.
"""
from __future__ import annotations

import argparse
import csv
import struct
import sys
import time
from datetime import datetime, timezone

import serial

MAGIC = b"CZAR"
SCHEMA = 1
CZAR_REQUEST = 1
CZAR_RESPONSE = 2
ACK_PAYLOAD = b"\xffACK"
TYPE_TIMING_REQUEST = 0x17
TYPE_TIMING_RESPONSE = 0x18
OP_SNAPSHOT = 1
OP_RESET = 2
RESULT_OK = 0
RESULT_RESET_SCHEDULED = 1


def crc32(data: bytes) -> int:
    import zlib
    return zlib.crc32(data) & 0xFFFFFFFF


def app_message(message_type: int, message_id: int, body: bytes) -> bytes:
    return struct.pack("<BBHHHI", SCHEMA, message_type, 0, len(body), 0,
                       message_id & 0xFFFFFFFF) + body


def make_request(session_id: int, sequence: int, payload: bytes) -> bytes:
    header = struct.pack("<4sBBIIHQ", MAGIC, 1, CZAR_REQUEST,
                         session_id, sequence, len(payload), time.monotonic_ns())
    content = header[4:] + payload
    return header + payload + struct.pack("<I", crc32(content))


def read_response(port: serial.Serial, timeout_s: float) -> bytes:
    deadline = time.monotonic() + timeout_s
    buf = bytearray()
    while time.monotonic() < deadline:
        chunk = port.read(max(1, min(256, port.in_waiting or 1)))
        if chunk:
            buf.extend(chunk)
        while True:
            start = buf.find(MAGIC)
            if start < 0:
                if len(buf) > 3:
                    del buf[:-3]
                break
            if start:
                del buf[:start]
            if len(buf) < 16:
                break
            if buf[4] != 1 or buf[5] != CZAR_RESPONSE:
                del buf[0]
                continue
            payload_len = struct.unpack_from("<H", buf, 14)[0]
            total = 29 + payload_len
            if len(buf) < total:
                break
            frame = bytes(buf[:total])
            expected = struct.unpack_from("<I", frame, total - 4)[0]
            if crc32(frame[4:-4]) != expected:
                del buf[0]
                continue
            return frame
    raise TimeoutError("Timed out waiting for a valid CZAR RESPONSE")


def send_ack(port: serial.Serial, session_id: int, sequence: int) -> None:
    port.write(make_request(session_id, sequence, ACK_PAYLOAD))
    port.flush()


def exchange(port: serial.Serial, session_id: int, sequence: int,
             message_id: int, operation: int, timeout_s: float) -> dict:
    body = bytes((operation, 0, 0, 0))
    payload = app_message(TYPE_TIMING_REQUEST, message_id, body)
    port.reset_input_buffer()
    port.write(make_request(session_id, sequence, payload))
    port.flush()
    frame = read_response(port, timeout_s)
    response_session, response_sequence = struct.unpack_from("<II", frame, 6)
    if response_session != session_id or response_sequence != sequence:
        raise ValueError("CZAR session/sequence correlation mismatch")
    payload_len = struct.unpack_from("<H", frame, 14)[0]
    stm32_rx_us, stm32_tx_us = struct.unpack_from("<II", frame, 16)
    status = frame[24]
    response_payload = frame[25:25 + payload_len]
    send_ack(port, session_id, sequence)
    if status != 0:
        raise RuntimeError(f"STM32 CZAR status 0x{status:02X}")
    if len(response_payload) != 44:
        raise ValueError(f"Expected 44-byte timing response, got {len(response_payload)}")
    version, msg_type, flags, body_len, reserved, response_message_id = struct.unpack_from(
        "<BBHHHI", response_payload, 0)
    if (version, msg_type, flags, body_len, reserved) != (SCHEMA, TYPE_TIMING_RESPONSE, 0, 32, 0):
        raise ValueError("Invalid SERVICE_TIMING_RESPONSE application header")
    reply_id, op, result, body_reserved = struct.unpack_from("<IBBH", response_payload, 12)
    values = struct.unpack_from("<6I", response_payload, 20)
    if reply_id != message_id:
        raise ValueError("Application IN_REPLY_TO_MESSAGE_ID mismatch")
    if body_reserved != 0 or op != operation:
        raise ValueError("Invalid timing response operation/reserved field")
    expected_result = RESULT_RESET_SCHEDULED if operation == OP_RESET else RESULT_OK
    if result != expected_result:
        raise ValueError(f"Unexpected timing result 0x{result:02X}")
    names = ("sample_count", "last_execution_us", "max_execution_us",
             "last_entry_interval_us", "max_entry_interval_us", "invalid_call_count")
    return {
        "response_message_id": response_message_id,
        "stm32_rx_us": stm32_rx_us,
        "stm32_tx_us": stm32_tx_us,
        "operation": "reset" if operation == OP_RESET else "snapshot",
        **dict(zip(names, values)),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Linux serial device, e.g. /dev/ttyACM0")
    parser.add_argument("--baud", type=int, default=115200,
                        help="CDC line-coding value (default: 115200)")
    parser.add_argument("--timeout", type=float, default=3.0)
    parser.add_argument("--operation", choices=("snapshot", "reset"), default="snapshot")
    parser.add_argument("--csv", default="robot_service_timing.csv")
    args = parser.parse_args()

    session_id = (time.time_ns() ^ (time.monotonic_ns() >> 7)) & 0xFFFFFFFF
    if session_id == 0:
        session_id = 1
    sequence = 1
    message_id = 1
    operation = OP_RESET if args.operation == "reset" else OP_SNAPSHOT

    try:
        with serial.Serial(args.port, args.baud, timeout=0.05,
                           write_timeout=args.timeout) as port:
            port.dtr = True
            time.sleep(0.1)
            result = exchange(port, session_id, sequence, message_id,
                              operation, args.timeout)
            rows = [result]
            if operation == OP_RESET:
                # The RESET response contains pre-reset counters. A new
                # transaction after its ACK verifies the deferred reset.
                sequence += 1
                message_id += 1
                verified = exchange(port, session_id, sequence, message_id,
                                    OP_SNAPSHOT, args.timeout)
                verified["operation"] = "reset_verification"
                rows.append(verified)
                if any(verified[k] != 0 for k in (
                    "sample_count", "last_execution_us", "max_execution_us",
                    "last_entry_interval_us", "max_entry_interval_us",
                    "invalid_call_count"
                )):
                    raise RuntimeError("Deferred reset did not produce a zero snapshot")

        fields = ["captured_utc", "session_id", "sequence", "request_message_id",
                  "response_message_id", "operation", "stm32_rx_us", "stm32_tx_us",
                  "sample_count", "last_execution_us", "max_execution_us",
                  "last_entry_interval_us", "max_entry_interval_us", "invalid_call_count"]
        with open(args.csv, "w", newline="", encoding="utf-8") as handle:
            writer = csv.DictWriter(handle, fieldnames=fields)
            writer.writeheader()
            for index, row in enumerate(rows):
                writer.writerow({
                    "captured_utc": datetime.now(timezone.utc).isoformat(),
                    "session_id": f"0x{session_id:08X}",
                    "sequence": index + 1,
                    "request_message_id": index + 1,
                    **row,
                })
        for row in rows:
            print(row)
        print(f"CSV: {args.csv}")
        return 0
    except (serial.SerialException, TimeoutError, ValueError, RuntimeError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

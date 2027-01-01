import pathlib
import sys
import unittest
import zlib
import struct
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
from uart_trace_capture import Decoder, WheelSnapshot, SNAPSHOT_FIELDS, sequence_status

RECORD = (128, 123, 16, 9, 0, 77, -1, 2, 3, 4)
def frame():
    content = b"RDL1" + struct.pack("<IIHBBIiiII", *RECORD)
    return content + struct.pack("<I", zlib.crc32(content))

SNAPSHOT = (1,1234,1200,77,0x10000000,0x3f8f,1,0,0,0,
            -120,-118,2219,2250,7,123,-425,-400,350,2,3,3,2,-25,900,2,3,4,400,999,
            -120,-122,2219,2180,9,125,-375,-375,350,2,3,3,1,25,1000,5,6,7,375,999)

def snapshot_frame():
    content = b"RDS1" + struct.pack("<8I2H", *SNAPSHOT[:10])
    for offset in (10,30):
        content += struct.pack("<iiIIIIhhHBBBBhIIIIII", *SNAPSHOT[offset:offset+20])
    return content + struct.pack("<I", zlib.crc32(content))

class TestDecoder(unittest.TestCase):
    def test_fragmentation(self):
        d = Decoder()
        result = []
        for byte in frame():
            result.extend(d.feed(bytes([byte])))
        self.assertEqual(result, [RECORD])

    def test_bad_crc_and_resync(self):
        d = Decoder()
        broken = bytearray(frame())
        broken[12] ^= 1
        self.assertEqual(list(d.feed(b"noise" + broken + frame())), [RECORD])
        self.assertEqual(d.bad_crc, 1)

    def test_mixed_fragmentation(self):
        d = Decoder()
        result = []
        for byte in frame() + snapshot_frame() + frame():
            result.extend(d.feed(bytes([byte])))
        self.assertEqual(result, [RECORD, WheelSnapshot(SNAPSHOT), RECORD])
        self.assertEqual(len(SNAPSHOT_FIELDS), len(SNAPSHOT))
        self.assertEqual(len(snapshot_frame()), 164)
        self.assertEqual(d.bad_crc, 0)

    def test_snapshot_crc_and_resync(self):
        d = Decoder()
        broken = bytearray(snapshot_frame())
        broken[100] ^= 1
        self.assertEqual(list(d.feed(b"noise" + broken + frame() + snapshot_frame())),
                         [RECORD, WheelSnapshot(SNAPSHOT)])
        self.assertEqual(d.bad_crc, 1)
        self.assertEqual(sequence_status(0xffffffff, 1), "ok")
        self.assertEqual(sequence_status(1, 3), "gap_or_reset")

    def test_c_golden(self):
        # C fixture from test_robot_uart_trace, compare all bytes.
        expected = "52444c31800000007b000000100009004d000000ffffffff0200000003000000040000006e0df050"
        self.assertEqual(frame().hex(), expected)

if __name__ == "__main__":
    unittest.main()

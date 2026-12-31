import pathlib
import sys
import unittest
import zlib
import struct
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
from uart_trace_capture import Decoder

RECORD = (128, 123, 16, 9, 0, 77, -1, 2, 3, 4)
def frame():
    content = b"RDL1" + struct.pack("<IIHBBIiiII", *RECORD)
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

    def test_c_golden(self):
        # C fixture from test_robot_uart_trace, compare all bytes.
        expected = "52444c31800000007b000000100009004d000000ffffffff0200000003000000040000006e0df050"
        self.assertEqual(frame().hex(), expected)

if __name__ == "__main__":
    unittest.main()

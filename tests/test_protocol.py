import pathlib
import sys
import unittest


sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "scripts"))
from protocol_codec import Telemetry, apply_transform, build_plain_frame, decode, encode


COMMON = dict(
    cpu_fan=0x0102,
    cpu_usage=0x34,
    cpu_clock=0x1234,
    gpu_usage=0x56,
    gpu_clock=0x5678,
    gpu_vram_used=0x01020304,
    gpu_vram_total=0x12345678,
    gpu_fan=0x5678,
)


class ProtocolTest(unittest.TestCase):
    def test_case_a_known_vector(self):
        values = Telemetry(cpu_temp=10, gpu_temp=20, ram_usage=30,
                           fahrenheit=False, **COMMON)
        plain = bytes.fromhex(
            "74 00 0a 01 02 34 12 34 56 56 78 01 02 03 04 "
            "12 34 56 78 56 78 14 1e"
        )
        transmitted = bytes.fromhex(
            "74 00 08 03 00 36 10 36 54 54 7a 03 00 01 06 "
            "10 36 54 7a 54 7a 16 1c"
        )
        self.assertEqual(build_plain_frame(values), plain)
        self.assertEqual(encode(values), transmitted)
        self.assertEqual(decode(transmitted), values)

    def test_case_b_and_c_differ_only_in_fahrenheit_flag(self):
        case_b = Telemetry(cpu_temp=11, gpu_temp=22, ram_usage=33,
                           fahrenheit=False, **COMMON)
        case_c = Telemetry(cpu_temp=11, gpu_temp=22, ram_usage=33,
                           fahrenheit=True, **COMMON)
        b = encode(case_b)
        c = encode(case_c)
        self.assertEqual(b[1], 0)
        self.assertEqual(c[1], 1)
        self.assertEqual(b[:1] + b[2:], c[:1] + c[2:])
        self.assertEqual(decode(c), case_c)

    def test_xor_is_its_own_inverse(self):
        values = Telemetry(cpu_temp=1, gpu_temp=2, ram_usage=3, **COMMON)
        plain = build_plain_frame(values)
        self.assertEqual(apply_transform(apply_transform(plain)), plain)

    def test_bounds_and_framing(self):
        with self.assertRaises(ValueError):
            encode(Telemetry(cpu_temp=256, gpu_temp=2, ram_usage=3, **COMMON))
        with self.assertRaises(ValueError):
            decode(b"\x74")
        with self.assertRaises(ValueError):
            decode(bytes([0x75, 0]) + bytes(21))


if __name__ == "__main__":
    unittest.main()

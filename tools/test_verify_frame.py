import hashlib
import unittest

from verify_frame import decode_1bit, validate_frame


class FrameContractTests(unittest.TestCase):
    def setUp(self):
        self.data = bytes(48_000)
        self.sha = hashlib.sha256(self.data).hexdigest()
        self.headers = {
            "content-type": "application/octet-stream",
            "content-length": "48000",
            "x-frame-bits": "1",
            "x-frame-width": "800",
            "x-frame-height": "480",
            "x-frame-sha256": self.sha,
        }

    def test_rejects_missing_or_wrong_headers(self):
        for key, value in (("x-frame-bits", None), ("x-frame-width", "799"),
                           ("content-length", "48001"), ("x-frame-sha256", "0" * 64)):
            with self.subTest(header=key):
                headers = dict(self.headers)
                if value is None:
                    del headers[key]
                else:
                    headers[key] = value
                with self.assertRaises(ValueError):
                    validate_frame(self.data, headers)

    def test_rejects_short_read(self):
        with self.assertRaises(ValueError):
            validate_frame(self.data[:-1], self.headers)

    def test_msb_first_polarity_and_row_order(self):
        pixels = decode_1bit(bytes([0x80, 0x01]), 8, 2)
        self.assertEqual(pixels, bytes([255] + [0] * 14 + [255]))

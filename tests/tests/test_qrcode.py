from unittest import TestCase
import qrcode


class QRCodeBufferTest(TestCase):
    def test_text_and_sliced_memoryview_encode_same_data(self):
        # The backing array contains extra non-NUL bytes after the view.
        # Neither QR API may encode those bytes or read beyond the view.
        backing = bytearray(b"prefixHELLOsuffix")
        view = memoryview(backing)[6:11]
        for encode in (qrcode.encode, qrcode.encode_to_string):
            self.assertEqual(encode(view), encode("HELLO"))
            self.assertEqual(encode(bytearray(b"HELLO")), encode("HELLO"))

    def test_binary_view_preserves_embedded_zero(self):
        backing = bytearray(b"xA\x00By")
        view = memoryview(backing)[1:4]
        for encode in (qrcode.encode, qrcode.encode_to_string):
            self.assertEqual(encode(view), encode(b"A\x00B"))
            self.assertNotEqual(encode(view), encode(b"A"))

    def test_empty_text_is_supported(self):
        for encode in (qrcode.encode, qrcode.encode_to_string):
            self.assertEqual(encode(""), encode(b""))

    def test_largest_binary_payload_and_first_invalid_size(self):
        self.assertTrue(qrcode.encode(b"\x00" * 2953))
        for encode in (qrcode.encode, qrcode.encode_to_string):
            self.assertRaises(ValueError, encode, b"\x00" * 2954)

    def test_byte_mode_text_capacity(self):
        self.assertTrue(qrcode.encode("a" * 2953))
        self.assertRaises(ValueError, qrcode.encode_to_string, "a" * 2954)

    def test_long_alphanumeric_text_is_preserved(self):
        # The valid QR capacity exceeds qrcodegen_BUFFER_LEN_MAX (3918).
        self.assertTrue(qrcode.encode_to_string("A" * 4296))
        self.assertRaises(ValueError, qrcode.encode, "A" * 4297)

    def test_largest_numeric_payload_and_first_invalid_size(self):
        self.assertTrue(qrcode.encode("1" * 7089))
        for encode in (qrcode.encode, qrcode.encode_to_string):
            self.assertRaises(ValueError, encode, "1" * 7090)

    def test_large_host_payloads_are_rejected(self):
        for encode in (qrcode.encode, qrcode.encode_to_string):
            self.assertRaises(ValueError, encode, b"\x00" * 8192)
            self.assertRaises(ValueError, encode, "a" * 8192)

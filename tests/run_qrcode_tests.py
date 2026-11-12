# Run the QR regression suite without importing unrelated crypto tests.
import sys
import unittest

sys.path.insert(0, sys.path[0] + "/tests")
import test_qrcode

unittest.main("test_qrcode")

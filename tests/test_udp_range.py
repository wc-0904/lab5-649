import socket
import struct
import sys
import unittest
from pathlib import Path
from unittest.mock import Mock

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "pi/demo")]
from send_bad_wheel import OFFSETS, packet
from cockpit import Cockpit
from protocol import FAULT, decode_wheel


class WheelInputTest(unittest.TestCase):
    def test_both_limits_for_every_axis(self):
        for axis, offset in OFFSETS.items():
            for side, limit in (("high", 32767), ("low", -32768)):
                with self.subTest(axis=axis, side=side), socket.socket(
                    socket.AF_INET, socket.SOCK_DGRAM
                ) as sender, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as receiver:
                    receiver.bind(("127.0.0.1", 0))
                    receiver.settimeout(1)
                    app = Cockpit.__new__(Cockpit)
                    app.udp = receiver
                    app.pins = app.agent = Mock()
                    app.send = Mock()
                    app.local_fail = app.error = app.inject = False
                    app.last_udp = 1
                    app.last_wheel_sequence = app.button_previous = 0
                    app.remote = ("127.0.0.1", 1234)
                    app.last_fault = float("-inf")
                    app.pending_command = b"old"
                    data = packet(axis, side)
                    sender.sendto(data, receiver.getsockname())
                    app.udp_rx(1.01)
                    self.assertTrue(app.local_fail and app.error)
                    self.assertIsNone(app.pending_command)
                    self.assertEqual(app.last_udp, 1)
                    self.assertEqual(app.remote[1], 1234)
                    app.send.assert_called_once_with(FAULT, bytes((1, 2)))
                    struct.pack_into("<i", data, offset, limit)
                    struct.pack_into("<I", data, 0, 1)
                    decode_wheel(data)
                    sender.sendto(data, receiver.getsockname())
                    app.udp_rx(1.02)
                    self.assertEqual(app.last_udp, 1.02)
                    self.assertTrue(app.local_fail and app.error)

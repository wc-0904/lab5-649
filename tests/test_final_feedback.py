import socket
import struct
import sys
import unittest
from pathlib import Path
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pi/demo"))
from cockpit import Cockpit
from protocol import CAN_FRAME, HB1, HB2, HB3, FORCE, Dedup, valid


class FinalFeedbackTest(unittest.TestCase):
    def test_tagged_feedback_and_reserved_bytes(self):
        steering = bytes([0, 0, 3, 15, 0, 0, 0, 165])
        self.assertTrue(valid(HB2, steering))
        self.assertFalse(valid(HB1, steering))
        self.assertFalse(valid(HB2, bytes([0, 0, 3, 15, 1, 0, 0, 165])))
        self.assertTrue(valid(HB3, bytes([0, 0, 3, 240, 15, 128, 10, 165])))
        self.assertTrue(valid(HB3, bytes(8)))

    def test_can_to_udp_and_timeout(self):
        c = Cockpit.__new__(Cockpit)
        c.last_rx = [0, 0]
        c.peer_ready = [False] * 3
        c.peer_waiting = [True] * 3
        c.heartbeat = [[0, 0] for _ in range(3)]
        c.seen_nodes = {1, 2, 3}
        c.agent = Mock()
        c.forward = Mock()
        c.dedup = Dedup()
        c.can = [Mock()]
        c.drive_feedback = None
        c.next_feedback = 0
        c.next_wheel_report = 10
        c.last_udp = 1
        c.error = False
        c.args = Mock()
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as rx, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as c.udp:
            rx.bind(("127.0.0.1", 0))
            rx.settimeout(1)
            c.remote = rx.getsockname()
            c.args.force_port = c.remote[1]
            for ident, data in [(HB2, [0,0,3,8,0,0,0,165]),
                                (HB3, [0,0,3,0xfe,20,8,128,165]),
                                (FORCE, [0,0xf4,0,0,0,0,0,0])]:
                c.can[0].recv.return_value = CAN_FRAME.pack(ident, 8, bytes(data))
                c.receive(0, 1.)
            self.assertEqual(c.drive_feedback, (-2,20,8,-128))
            c.wheel_feedback(1.)
            self.assertEqual(rx.recv(1), struct.pack("b",-12))
            c.wheel_feedback(1.2)
            self.assertEqual(rx.recv(1), b"\x00")

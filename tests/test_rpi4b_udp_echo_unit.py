# SPDX-License-Identifier: Apache-2.0

import socket
import unittest

from rpi4b_udp_echo import EchoPeer, SIZES, valid_payload


def payload(sequence):
    data = bytearray((sequence * 17 + i * 31) & 255
                     for i in range(SIZES[sequence % len(SIZES)]))
    data[:4] = b"SXGN"
    data[4:8] = sequence.to_bytes(4, "big")
    return bytes(data)


class EchoTests(unittest.TestCase):
    def test_patterns_and_corruption(self):
        for sequence in (0, 1, 2, 3, 4, 255, 256, 512, 528, 0x12345678):
            data = payload(sequence)
            self.assertTrue(valid_payload(data))
            self.assertFalse(valid_payload(data[:-1]))
            self.assertFalse(valid_payload(data[:-1] + bytes([data[-1] ^ 1])))
        self.assertFalse(valid_payload(b""))
        self.assertFalse(valid_payload(b"OTHER" * 10))

    def test_socket_lifecycle_and_source_filter(self):
        # Distinct loopback addresses keep the same board/server UDP port.
        with EchoPeer("127.0.0.1", "127.0.0.2", 0) as peer:
            port = peer.socket.getsockname()[1]
            peer.client = ("127.0.0.2", port)
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                client.bind(peer.client)
                client.settimeout(1)
                client.sendto(payload(4), ("127.0.0.1", port))
                self.assertEqual(client.recvfrom(2048)[0], payload(4))
                client.sendto(b"bad", ("127.0.0.1", port))
                client.settimeout(0.2)
                with self.assertRaises(socket.timeout):
                    client.recvfrom(2048)
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other:
                other.settimeout(0.2)
                other.sendto(payload(0), ("127.0.0.1", port))
                with self.assertRaises(socket.timeout):
                    other.recvfrom(2048)
        self.assertFalse(peer.thread.is_alive())
        self.assertEqual(peer.socket.fileno(), -1)
        self.assertIsNone(peer.error)
        self.assertEqual(peer.packets, 1)
        self.assertEqual(peer.rejected, 2)


if __name__ == "__main__":
    unittest.main()

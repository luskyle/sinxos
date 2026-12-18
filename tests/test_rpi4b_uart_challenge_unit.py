# SPDX-License-Identifier: Apache-2.0
import unittest

from test_rpi4b_hardware_ram import uart_irq_challenge


class ChallengeGuest:
    def __init__(self):
        self.payloads = []
        self.markers = []

    def send(self, payload, terminate=True):
        assert terminate is False
        self.payloads.append(payload)

    def until(self, marker, timeout, abort_on):
        assert abort_on == b"\nU-Boot "
        self.markers.append(marker)
        return marker.decode()


class ChallengeTests(unittest.TestCase):
    def test_bursts_wait_for_each_ack(self):
        guest = ChallengeGuest()
        output = uart_irq_challenge(guest)
        self.assertEqual(len(guest.payloads), 32)
        self.assertEqual(guest.markers[0], b"UARTIRQTEST READY\n")
        for block, data in enumerate(guest.payloads):
            self.assertEqual(len(data), 128)
            self.assertEqual(data, "".join("0123456789abcdef"[(block + i) % 16]
                                           for i in range(128)))
            self.assertEqual(guest.markers[block + 1],
                             f"UARTIRQTEST BLOCK {block}\n".encode())
        self.assertIn("UARTIRQTEST BLOCK 31\n", output)


if __name__ == "__main__":
    unittest.main()

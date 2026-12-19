"""Relay tests: python -m unittest test_voice_relay (run from this folder)."""

import asyncio
import hashlib
import hmac
import json
import socket
import struct
import time
import unittest

import voice_relay as v

SECRET = b"0123456789abcdef-test"
KEY_A = bytes(range(16))
KEY_B = bytes(range(16, 32))


def control(body: dict) -> bytes:
    raw = json.dumps({"ts": int(time.time()), **body}).encode()
    return raw + hmac.new(SECRET, raw, hashlib.sha256).digest()


def packet(key: bytes, talker: int, net: int, payload: bytes) -> bytes:
    signed_part = struct.pack("<BH", talker, net) + payload
    return struct.pack("<I", v.sign(key, signed_part)) + signed_part


class SignatureTest(unittest.TestCase):
    def test_matches_client(self):
        # Same vector as wowdecomp Engine/Source/ComSat/tests/ComSatOpusTest.cpp (ComSat::Network::ComputeSignature).
        self.assertEqual(v.sign(KEY_A, bytes([0, 5, 0]) + b"hello"), 0xDF27FDDB)


class RelayTest(unittest.TestCase):
    def setUp(self):
        self.relay = v.Relay(SECRET)
        # A (net 5) is heard by B as talker 3; B (net 9) is heard by A as talker 7.
        self.assertTrue(self.relay.control(control({"op": "set", "net": 5, "key": KEY_A.hex(), "to": [[9, 3]]})))
        self.assertTrue(self.relay.control(control({"op": "set", "net": 9, "key": KEY_B.hex(), "to": [[5, 7]]})))

    def test_forwards_rewritten_and_resigned(self):
        self.assertEqual(self.relay.route(packet(KEY_B, 0, 9, b""), ("b", 2)), [])  # keep-alive teaches B's address
        out = self.relay.route(packet(KEY_A, 0, 5, b"opus"), ("a", 1))
        self.assertEqual(len(out), 1)
        datagram, addr = out[0]
        self.assertEqual(addr, ("b", 2))
        signature, talker, net = v.HEADER.unpack_from(datagram)
        self.assertEqual((talker, net, datagram[7:]), (3, 9, b"opus"))
        self.assertEqual(signature, v.sign(KEY_B, datagram[4:]))

    def test_drops_bad_signature_and_unknown_session(self):
        self.relay.route(packet(KEY_B, 0, 9, b""), ("b", 2))
        self.assertEqual(self.relay.route(packet(KEY_B, 0, 5, b"forged"), ("x", 9)), [])
        self.assertEqual(self.relay.route(packet(KEY_A, 0, 77, b"x"), ("a", 1)), [])
        self.assertIsNone(self.relay.players[5].addr)  # a forged packet must not move A's address

    def test_listener_without_address_gets_nothing(self):
        self.assertEqual(self.relay.route(packet(KEY_A, 0, 5, b"opus"), ("a", 1)), [])

    def test_control_rejects_forged_stale_and_deletes(self):
        raw = json.dumps({"ts": int(time.time()), "op": "del", "net": 5}).encode()
        self.assertFalse(self.relay.control(raw + b"\0" * 32))
        stale = json.dumps({"ts": int(time.time()) - 100, "op": "del", "net": 5}).encode()
        self.assertFalse(self.relay.control(stale + hmac.new(SECRET, stale, hashlib.sha256).digest()))
        self.assertIn(5, self.relay.players)
        self.assertTrue(self.relay.control(control({"op": "del", "net": 5})))
        self.assertNotIn(5, self.relay.players)

    def test_rate_limit_and_expiry(self):
        self.relay.route(packet(KEY_B, 0, 9, b""), ("b", 2))
        now = time.time()
        sent = sum(len(self.relay.route(packet(KEY_A, 0, 5, b"x"), ("a", 1), now)) for _ in range(80))
        self.assertEqual(sent, v.PACKETS_PER_SECOND)
        self.relay.expire(now + v.EXPIRE_AFTER + 1)
        self.assertEqual(self.relay.players, {})


class SocketTest(unittest.TestCase):
    def test_end_to_end_over_udp(self):
        async def run():
            ready = asyncio.get_running_loop().create_future()
            server = asyncio.create_task(v.serve(SECRET, 0, "127.0.0.1", 0, ready))
            relay, voice_port, control_port = await ready
            sockets = []
            for _ in range(3):
                s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                s.bind(("127.0.0.1", 0))
                s.settimeout(2)
                sockets.append(s)
            ws, a, b = sockets
            ws.sendto(control({"op": "set", "net": 5, "key": KEY_A.hex(), "to": [[9, 3]]}), ("127.0.0.1", control_port))
            ws.sendto(control({"op": "set", "net": 9, "key": KEY_B.hex(), "to": []}), ("127.0.0.1", control_port))
            await asyncio.sleep(0.1)
            b.sendto(packet(KEY_B, 0, 9, b""), ("127.0.0.1", voice_port))
            await asyncio.sleep(0.1)
            a.sendto(packet(KEY_A, 0, 5, b"frame"), ("127.0.0.1", voice_port))
            data = await asyncio.get_running_loop().run_in_executor(None, lambda: b.recv(2048))
            server.cancel()
            for s in sockets:
                s.close()
            return data

        data = asyncio.run(run())
        signature, talker, net = v.HEADER.unpack_from(data)
        self.assertEqual((talker, net, data[7:]), (3, 9, b"frame"))
        self.assertEqual(signature, v.sign(KEY_B, data[4:]))


if __name__ == "__main__":
    unittest.main()

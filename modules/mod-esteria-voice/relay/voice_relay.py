#!/usr/bin/env python3
"""Esteria proximity voice relay.

Clients send ComSat voice packets here (the address mod-esteria-voice puts in their roster):
    u32 signature | u8 talker id | u16 session network id | payload
signature = XOR of the four little-endian words of HMAC-MD5(key, bytes 4..), key = that client's 16-byte session key.

The worldserver sends one signed control datagram per player (JSON body + HMAC-SHA256(secret, body)):
    {"ts": unix, "op": "set", "net": N, "key": "<32 hex>", "to": [[listener net, talker id in listener's session], ...]}
    {"ts": unix, "op": "del", "net": N}
and repeats "set" every 5 s; a player not refreshed for 15 s is dropped.

For a packet from player N (signature checked with N's key), the relay learns N's address and forwards the payload to
each listener with the talker id rewritten to the one N has in that listener's session, the session network id set to
the listener's, and the packet signed with the listener's key. Empty payloads are keep-alives.

Environment: VOICE_RELAY_SECRET (required, same as EsteriaVoice.Relay.Secret), VOICE_RELAY_PORT (3725),
VOICE_RELAY_CONTROL (127.0.0.1:3726; keep it off the internet).
"""

import asyncio
import hashlib
import hmac
import json
import logging
import os
import struct
import time

HEADER = struct.Struct("<IBH")
MAX_PACKET = 1024             # ComSat::Network::Packet
CONTROL_MAX_AGE = 30          # seconds a control message stays valid
EXPIRE_AFTER = 15             # seconds without a "set" before a player is dropped
PACKETS_PER_SECOND = 50       # per speaker; the client sends about 10 voice packets a second

log = logging.getLogger("voice-relay")


def sign(key: bytes, signed_part: bytes) -> int:
    digest = hmac.new(key, signed_part, hashlib.md5).digest()
    a, b, c, d = struct.unpack("<4I", digest)
    return a ^ b ^ c ^ d


class Player:
    __slots__ = ("key", "to", "addr", "refreshed", "window", "count")

    def __init__(self, key: bytes, to, now: float):
        self.key = key
        self.to = to
        self.addr = None
        self.refreshed = now
        self.window = now
        self.count = 0


class Relay:
    def __init__(self, secret: bytes):
        self.secret = secret
        self.players: dict[int, Player] = {}
        self.voice = None

    # --- control -------------------------------------------------------------------------------------------------
    def control(self, data: bytes, now: float | None = None) -> bool:
        now = time.time() if now is None else now
        if len(data) <= 32:
            return False
        body, mac = data[:-32], data[-32:]
        if not hmac.compare_digest(mac, hmac.new(self.secret, body, hashlib.sha256).digest()):
            log.warning("control message with a bad signature dropped")
            return False
        try:
            message = json.loads(body)
            if abs(now - message["ts"]) > CONTROL_MAX_AGE:
                return False
            net = int(message["net"])
            if message["op"] == "del":
                self.players.pop(net, None)
            elif message["op"] == "set":
                key = bytes.fromhex(message["key"])
                to = [(int(listener), int(talker)) for listener, talker in message["to"]]
                if len(key) != 16:
                    return False
                player = self.players.get(net)
                if player and player.key == key:
                    player.to = to
                    player.refreshed = now
                else:
                    self.players[net] = Player(key, to, now)
            else:
                return False
        except (ValueError, KeyError, TypeError):
            log.warning("malformed control message dropped")
            return False
        return True

    def expire(self, now: float | None = None):
        now = time.time() if now is None else now
        for net in [net for net, player in self.players.items() if now - player.refreshed > EXPIRE_AFTER]:
            del self.players[net]

    # --- voice ---------------------------------------------------------------------------------------------------
    def route(self, data: bytes, addr, now: float | None = None):
        """Returns [(datagram, address)] to send for one received voice packet."""
        now = time.time() if now is None else now
        if len(data) < HEADER.size or len(data) > MAX_PACKET:
            return []
        signature, _talker, net = HEADER.unpack_from(data)
        speaker = self.players.get(net)
        if not speaker or sign(speaker.key, data[4:]) != signature:
            return []
        speaker.addr = addr
        payload = data[HEADER.size:]
        if not payload:
            return []
        if now - speaker.window >= 1.0:
            speaker.window, speaker.count = now, 0
        speaker.count += 1
        if speaker.count > PACKETS_PER_SECOND:
            return []
        out = []
        for listener_net, talker in speaker.to:
            listener = self.players.get(listener_net)
            if listener and listener.addr:
                signed_part = struct.pack("<BH", talker, listener_net) + payload
                out.append((struct.pack("<I", sign(listener.key, signed_part)) + signed_part, listener.addr))
        return out


class VoiceProtocol(asyncio.DatagramProtocol):
    def __init__(self, relay: Relay):
        self.relay = relay

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, addr):
        for datagram, address in self.relay.route(data, addr):
            self.transport.sendto(datagram, address)


class ControlProtocol(asyncio.DatagramProtocol):
    def __init__(self, relay: Relay):
        self.relay = relay

    def datagram_received(self, data, addr):
        self.relay.control(data)


async def serve(secret: bytes, voice_port: int, control_host: str, control_port: int, ready=None):
    loop = asyncio.get_running_loop()
    relay = Relay(secret)
    voice, _ = await loop.create_datagram_endpoint(lambda: VoiceProtocol(relay), local_addr=("0.0.0.0", voice_port))
    control, _ = await loop.create_datagram_endpoint(lambda: ControlProtocol(relay), local_addr=(control_host, control_port))
    log.info("voice on udp %d, control on %s:%d", voice.get_extra_info("sockname")[1], control_host, control.get_extra_info("sockname")[1])
    if ready:
        ready.set_result((relay, voice.get_extra_info("sockname")[1], control.get_extra_info("sockname")[1]))
    try:
        while True:
            await asyncio.sleep(5)
            relay.expire()
    finally:
        voice.close()
        control.close()


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(name)s %(levelname)s %(message)s")
    secret = os.environ.get("VOICE_RELAY_SECRET", "")
    if len(secret) < 16:
        raise SystemExit("VOICE_RELAY_SECRET must be set (at least 16 characters, same as EsteriaVoice.Relay.Secret)")
    control_host, _, control_port = os.environ.get("VOICE_RELAY_CONTROL", "127.0.0.1:3726").rpartition(":")
    asyncio.run(serve(secret.encode(), int(os.environ.get("VOICE_RELAY_PORT", "3725")), control_host, int(control_port)))


if __name__ == "__main__":
    main()

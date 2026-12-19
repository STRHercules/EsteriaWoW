# mod-esteria-voice

Proximity voice chat for Esteria. Players who turn on **Enable Voice Chat** in the client's Voice options hear
nearby players who have also turned it on, subject to both players' audience settings, /ignore and voice bans.

## Pieces

| Piece | Where | Job |
|---|---|---|
| Client | wowdecomp `Engine/Source/ComSat` (Opus codec), `ComSatClient.cpp` | Captures, encodes with Opus, sends to the relay, plays what arrives. Talks in the "Proximity" session automatically. |
| Worldserver module | `src/EsteriaVoice.cpp` | Every 500 ms decides who hears whom; sends each player their roster (`SMSG_VOICE_SESSION_ROSTER_UPDATE`) and the routes to the relay. |
| Relay | `relay/voice_relay.py` | Public UDP service. Checks each packet's signature, forwards it to the speaker's listeners, rewritten and re-signed for each. |

Who hears whom: both opted in, same map/instance and phase, within `EsteriaVoice.Range` yards (40), each one's audience
allows the other, neither ignores the other, and the speaker is not voice-banned. A listener hears at most the 39
nearest speakers (the client keeps 40 session members).

## Setup

1. Apply `data/sql/db-characters/esteria_voice.sql` (the AzerothCore updater does it on start).
2. Copy `conf/esteria_voice.conf.dist` to `esteria_voice.conf`; set `Enable = 1`, the relay's public IPv4 address and
   a shared secret (16+ characters).
3. Run the relay where clients can reach UDP 3725 and the worldserver can reach UDP 3726 (keep 3726 private):

   ```
   VOICE_RELAY_SECRET=<same secret> VOICE_RELAY_CONTROL=0.0.0.0:3726 python3 relay/voice_relay.py
   ```

   Python 3.10+, standard library only. In Docker, publish `3725/udp` only.

## Commands

- `.voice`: your status (listening, speaking, audience, how many you hear).
- `.voice audience everyone|faction|party|guild|friends|off`: who you talk with (per character, default everyone).
- `.voice ban <player> <duration> [reason]` / `.voice unban <player>` (GM): the account can still listen but not speak.

## Tests

`cd relay && python -m unittest test_voice_relay`: routing, rewriting and signing, forged and stale packets, rate limit,
expiry, a real UDP round trip, and the signature vector the client's `ComSatOpusTest` also checks.

## Limits

- The stock client refuses voice in a second client on the same PC (single-instance mutex), so testing needs two machines.
- Hearing is all pairs each tick; fine for a few hundred players.

# Esteria Discord bot

Relays World, Trade and LookingForGroup chat both ways, each to its own Discord channel, and keeps two voice channels, `Server: 🟢Online` and `Players: 👥 14`, at the top of the
channel list. The game side is `mod-world-chat` with `WorldChat.Discord.Enable = true`; messages pass through the
`world_chat_relay` table in the characters database.

## Setup

1. In the Discord developer portal, create an application, then on its Bot page turn on **Message Content Intent**.
2. Invite it with the `bot` scope and View Channels, Send Messages, Read Message History, Add Reactions,
   Manage Channels and Connect (permissions value `1117264`).
3. Fill in the env file (default `G:\housing-build\stage\discord-bot\bot.env`), then run `start.ps1`:
   `DISCORD_TOKEN`, `GUILD_ID`, `CHAT_CHANNEL_ID` (World), optional `TRADE_CHANNEL_ID` and `LFG_CHANNEL_ID`, `WORLD_HOST`, `WORLD_PORT`, `DB_HOST`, `DB_USER`, `DB_PASSWORD`,
   `DB_CHARACTERS`, `DB_AUTH`.

The database user needs only `SELECT, INSERT, DELETE` on `world_chat_relay` and `SELECT` on `characters` and
`account` (`id`, `username`).

## Behavior

- Discord limits channel renames to two per 10 minutes, so the player count can be about 5 minutes old.
- Reactions on a Discord message mean it did not reach the game: 💤 server offline, 🐌 sending too fast, ⚠️ error.
- Game messages wait in the table for up to an hour if the bot is down. Moderate Discord users with Discord timeouts.

Tests: `python test_bot.py` (also run by the image build).

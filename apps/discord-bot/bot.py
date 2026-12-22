"""Esteria Discord bot: two-way World, Trade and LFG chat relay plus live Server and Players channels.

Chat passes through the `world_chat_relay` table; mod-world-chat is the other end.
"""
import asyncio
import logging
import os
import re
import time
import unicodedata

import discord
import pymysql
from discord.ext import tasks

log = logging.getLogger("esteria-bot")
GAME_TEXT_LIMIT = 240
DISCORD_LIMIT = 1900
USER_MESSAGES, USER_WINDOW = 5, 10  # Discord messages one person may send into the game per this many seconds


def env(name):
    value = os.environ.get(name, "").strip()
    if not value:
        raise SystemExit(f"{name} is not set")
    return value


def from_game(text):
    """Turn client chat codes into plain Discord-safe text: an item link becomes [Item Name]."""
    text = re.sub(r"\|c[0-9a-fA-F]{8}|\|r|\|H.*?\|h|\|h|\|T.*?\|t", "", text).replace("||", "|")
    return discord.utils.escape_markdown(text)


def to_game(text):
    """One line the 3.3.5 client can draw. It has no emoji, so those become their :name:."""
    text = re.sub(r"<a?(:\w+:)\d+>", r"\1", text)
    out = []
    for char in text:
        if ord(char) > 0xFFFF:
            out.append(f":{unicodedata.name(char, 'emoji').lower().replace(' ', '_')}:")
        elif unicodedata.category(char) in ("Cc", "Zl", "Zp"):
            out.append(" ")
        elif unicodedata.category(char) not in ("Cf", "Cs") and not 0xFE00 <= ord(char) <= 0xFE0F:
            out.append(char)
    line = " ".join("".join(out).split())
    return line if len(line) <= GAME_TEXT_LIMIT else line[:GAME_TEXT_LIMIT - 3] + "..."


def batches(rows):
    """Group (id, name, message) rows into as few Discord messages as fit."""
    ids, text = [], ""
    for row_id, name, message in rows:
        line = f"**{from_game(name)}**: {from_game(message)}"[:DISCORD_LIMIT]
        if text and len(text) + len(line) + 1 > DISCORD_LIMIT:
            yield ids, text
            ids, text = [], ""
        ids.append(row_id)
        text = f"{text}\n{line}" if text else line
    if ids:
        yield ids, text


class Limiter:
    """At most `count` uses per `window` seconds, at least `gap` seconds apart."""

    def __init__(self, count, window, gap=0):
        self.count, self.window, self.gap, self.used = count, window, gap, []

    def ready(self, now):
        self.used = [t for t in self.used if now - t < self.window]
        return len(self.used) < self.count and (not self.used or now - self.used[-1] >= self.gap)

    def take(self, now):
        if not self.ready(now):
            return False
        self.used.append(now)
        return True


class Database:
    def __init__(self):
        self.options = dict(host=env("DB_HOST"), user=env("DB_USER"), password=env("DB_PASSWORD"),
                            database=env("DB_CHARACTERS"), charset="utf8mb4", autocommit=True,
                            connect_timeout=5, read_timeout=10, write_timeout=10)

    async def run(self, sql, args=()):
        def work():
            connection = pymysql.connect(**self.options)
            try:
                with connection.cursor() as cursor:
                    cursor.execute(sql, args)
                    return cursor.fetchall()
            finally:
                connection.close()
        return await asyncio.to_thread(work)


class Bot(discord.Client):
    def __init__(self):
        intents = discord.Intents.none()
        intents.guilds = intents.guild_messages = intents.message_content = True
        super().__init__(intents=intents, allowed_mentions=discord.AllowedMentions.none())
        self.guild_id = int(env("GUILD_ID"))
        # Discord channel for each `world_chat_relay.channel` key; Trade and LFG are optional
        self.relays = {"world": int(env("CHAT_CHANNEL_ID"))}
        for key, name in (("trade", "TRADE_CHANNEL_ID"), ("lfg", "LFG_CHANNEL_ID")):
            if os.environ.get(name, "").strip():
                self.relays[key] = int(env(name))
        self.keys = {channel: key for key, channel in self.relays.items()}
        self.world = env("WORLD_HOST"), int(env("WORLD_PORT"))
        self.db = Database()
        self.online = False
        self.talkers = {}
        # Discord allows two renames per channel every 10 minutes. Server uses both at once, so a quick restart
        # shows right away; Players spreads them out, so the number is never more than about 5 minutes old.
        self.renames = {"Server:": Limiter(2, 610), "Players:": Limiter(2, 610, 305)}

    async def setup_hook(self):
        self.send_to_discord.start()
        self.update_status.start()

    async def on_ready(self):
        log.info("Connected as %s", self.user)

    async def on_message(self, message):
        key = self.keys.get(message.channel.id)
        if key is None or message.author.bot or message.webhook_id:
            return
        if message.type not in (discord.MessageType.default, discord.MessageType.reply):
            return
        text = to_game(message.clean_content)
        if message.attachments or message.stickers:
            text = f"{text} [attachment]".strip()
        if not text:
            return
        now = time.monotonic()
        self.talkers = {k: v for k, v in self.talkers.items() if now - v.used[-1] < USER_WINDOW}
        refused = None
        if not self.online:
            refused = "💤"
        elif not self.talkers.setdefault(message.author.id, Limiter(USER_MESSAGES, USER_WINDOW)).take(now):
            refused = "🐌"
        else:
            try:
                await self.db.run("INSERT INTO world_chat_relay (to_game, channel, name, message) VALUES (1, %s, %s, %s)",
                                  (key, to_game(message.author.display_name) or "Someone", text))
            except pymysql.MySQLError as error:
                log.warning("Message not passed to the game: %s", error)
                refused = "⚠️"
        if refused:
            try:
                await message.add_reaction(refused)
            except discord.HTTPException as error:
                log.warning("Could not react: %s", error)

    @tasks.loop(seconds=1)
    async def send_to_discord(self):
        try:
            rows = await self.db.run(
                "SELECT id, channel, name, message FROM world_chat_relay WHERE to_game = 0 ORDER BY id LIMIT 50")
            for key in dict.fromkeys(row[1] for row in rows):
                ids = [row[0] for row in rows if row[1] == key]
                channel = self.get_channel(self.relays.get(key, 0))
                if channel:
                    for sent, text in batches([(i, n, m) for i, k, n, m in rows if k == key]):
                        await channel.send(text, suppress_embeds=True)
                        await self.db.run(f"DELETE FROM world_chat_relay WHERE id IN ({','.join(['%s'] * len(sent))})",
                                          sent)
                elif key not in self.relays:
                    # No Discord channel for it here, so it would block the queue forever
                    await self.db.run(f"DELETE FROM world_chat_relay WHERE id IN ({','.join(['%s'] * len(ids))})", ids)
        except (pymysql.MySQLError, discord.DiscordException, OSError) as error:
            # Rows stay queued, so nothing is lost. Wait so an outage does not flood the log.
            log.warning("Relay to Discord paused: %s", error)
            await asyncio.sleep(15)

    @tasks.loop(seconds=10)
    async def update_status(self):
        try:
            self.online = await self.world_is_up()
            players = 0
            if self.online:
                # Accounts, so a player's own companions are not counted. Random bots have "rndbot" accounts.
                auth = env("DB_AUTH")
                players = (await self.db.run(
                    "SELECT COUNT(DISTINCT c.account) FROM characters c "
                    f"JOIN `{auth}`.account a ON a.id = c.account "
                    "WHERE c.online = 1 AND a.username NOT LIKE '%%rndbot%%'", ()))[0][0]
            guild = self.get_guild(self.guild_id)
            if guild:
                await self.show(guild, 0, "Server:", "Server: 🟢Online" if self.online else "Server: 🔴Offline")
                await self.show(guild, 1, "Players:", f"Players: 👥 {players}")
        except (pymysql.MySQLError, discord.DiscordException, OSError) as error:
            log.warning("Status update failed: %s", error)
            await asyncio.sleep(30)

    async def world_is_up(self):
        try:
            _, writer = await asyncio.wait_for(asyncio.open_connection(*self.world), 5)
        except (OSError, asyncio.TimeoutError):
            return False
        writer.close()
        return True

    async def show(self, guild, position, prefix, name):
        channel = next((c for c in guild.voice_channels if c.name.startswith(prefix)), None)
        if channel is None:
            # A voice channel keeps capitals and spaces in its name. Nobody may join it; the bot needs Connect
            # itself, or Discord will not let it rename the channel.
            await guild.create_voice_channel(name, position=position, overwrites={
                guild.default_role: discord.PermissionOverwrite(view_channel=True, connect=False),
                guild.me: discord.PermissionOverwrite(view_channel=True, connect=True, manage_channels=True)})
            log.info("Created channel %s", name)
        elif channel.name != name and self.renames[prefix].take(time.monotonic()):
            await channel.edit(name=name)


if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    logging.getLogger("discord").setLevel(logging.WARNING)
    Bot().run(env("DISCORD_TOKEN"), log_handler=None)

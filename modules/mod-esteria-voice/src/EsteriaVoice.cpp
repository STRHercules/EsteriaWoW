/*
 * Esteria proximity voice chat. The client keeps Blizzard's 3.3.5 voice stack (ComSat, Opus codec in Esteria's
 * client) and talks to an external UDP relay (relay/voice_relay.py). This module is the authority on who hears whom:
 *
 *  - Every 500 ms it works out, for each listener, the speakers they may hear: both opted in, same map/instance and
 *    phase, within Range yards, each one's audience setting allows the other, neither ignores the other, and the
 *    speaker is not voice-banned. The nearest MAX_TALKERS speakers make the listener's roster.
 *  - The roster goes to the client as SMSG_VOICE_SESSION_ROSTER_UPDATE: one "Proximity" session per player, its
 *    key and the relay's address. Each speaker gets a stable talker id (1-254) inside that listener's session.
 *  - The same graph goes to the relay over a signed UDP control message per player (see SendRelay), which then
 *    forwards each speaker's packets to their listeners, rewritten and re-signed for each.
 *
 * Opt-in comes from the client's CMSG_VOICE_SESSION_ENABLE (Enable Voice / Enable Microphone); the audience
 * (everyone, faction, party, guild, friends, off) is per character in esteria_voice_character.
 *
 * The EsteriaVoice addon (wowdecomp Addons/EsteriaVoice) uses addon whispers to self, prefix ESTVOICE:
 *   ESTVOICE\tget               -> state\t<audience>\t<listening 0|1>\t<speaking 0|1>\t<banned 0|1>\t<hearing>
 *   ESTVOICE\taudience\t<name>  -> state ... | err\t<reason>
 */

#include "CharacterCache.h"
#include "Chat.h"
#include "CommandScript.h"
#include "Config.h"
#include "CryptoRandom.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "HMAC.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SocialMgr.h"
#include "Util.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/udp.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <unordered_map>
#include <vector>

using namespace Acore::ChatCommands;

namespace
{
    constexpr size_t MAX_TALKERS = 39;           // the client stores 40 session members, self included
    constexpr uint32 TICK_MS = 500;
    constexpr uint32 RELAY_REFRESH_MS = 5000;    // relay drops a player it has not heard about for 15 s
    constexpr uint64 SESSION_BASE = 0x5650524F58000000ULL; // "VPROX" + guid counter
    constexpr char SESSION_NAME[] = "Proximity";
    constexpr char ADDON_PREFIX[] = "ESTVOICE\t";

    enum Audience : uint8
    {
        AUDIENCE_EVERYONE = 0,
        AUDIENCE_FACTION  = 1,
        AUDIENCE_PARTY    = 2,
        AUDIENCE_GUILD    = 3,
        AUDIENCE_FRIENDS  = 4,
        AUDIENCE_OFF      = 5,
        AUDIENCE_COUNT
    };

    constexpr std::array<char const*, AUDIENCE_COUNT> AUDIENCE_NAMES = { "everyone", "faction", "party", "guild", "friends", "off" };

    struct Config
    {
        bool enable = false;
        uint32 relayIp = 0;          // host order, what the client is told
        uint16 relayPort = 3725;
        std::string controlHost;
        uint16 controlPort = 3726;
        std::vector<uint8> secret;
        float range = 40.0f;
    } s_config;

    struct ClientFlags
    {
        bool voice = false;
        bool microphone = false;
    };

    struct Voice
    {
        std::array<uint8, 16> key{};
        uint16 netId = 0;
        Audience audience = AUDIENCE_EVERYONE;
        std::map<ObjectGuid, uint8> roster;      // speakers this player hears -> talker id in this player's session
        std::string relayState;                  // last body sent to the relay, to skip unchanged updates
        bool joined = false;                     // a roster has been sent since the last leave
    };

    std::unordered_map<ObjectGuid, Voice> s_players;          // logged-in players
    std::unordered_map<uint32, ClientFlags> s_clientFlags;    // account -> last CMSG_VOICE_SESSION_ENABLE
    std::unordered_map<uint32, time_t> s_bans;                // account -> unix time the voice ban ends
    std::vector<bool> s_usedNetIds(65536, false);
    uint32 s_tickTimer = 0;
    uint32 s_refreshTimer = 0;

    boost::asio::io_context s_io;
    std::unique_ptr<boost::asio::ip::udp::socket> s_controlSocket;
    boost::asio::ip::udp::endpoint s_controlEndpoint;

    uint64 SessionId(ObjectGuid guid) { return SESSION_BASE | guid.GetCounter(); }

    bool IsBanned(uint32 account)
    {
        auto it = s_bans.find(account);
        return it != s_bans.end() && it->second > GameTime::GetGameTime().count();
    }

    ClientFlags Flags(Player* player)
    {
        auto it = s_clientFlags.find(player->GetSession()->GetAccountId());
        return it == s_clientFlags.end() ? ClientFlags() : it->second;
    }

    bool Listens(Player* player, Voice const& voice)
    {
        return Flags(player).voice && voice.audience != AUDIENCE_OFF;
    }

    bool Speaks(Player* player, Voice const& voice)
    {
        ClientFlags flags = Flags(player);
        return flags.voice && flags.microphone && voice.audience != AUDIENCE_OFF && !IsBanned(player->GetSession()->GetAccountId());
    }

    // Whether `owner`'s audience setting lets `other` into a conversation with them.
    bool Permits(Player* owner, Voice const& voice, Player* other)
    {
        switch (voice.audience)
        {
            case AUDIENCE_EVERYONE: return true;
            case AUDIENCE_FACTION:  return owner->GetTeamId() == other->GetTeamId();
            case AUDIENCE_PARTY:    return owner->IsInSameGroupWith(other);
            case AUDIENCE_GUILD:    return owner->GetGuildId() && owner->GetGuildId() == other->GetGuildId();
            case AUDIENCE_FRIENDS:  return owner->GetSocial() && owner->GetSocial()->HasFriend(other->GetGUID());
            default:                return false;
        }
    }

    bool Ignores(Player* a, Player* b)
    {
        return a->GetSocial() && a->GetSocial()->HasIgnore(b->GetGUID());
    }

    bool CanHear(Player* listener, Voice const& lv, Player* speaker, Voice const& sv)
    {
        return listener != speaker
            && Listens(listener, lv) && Speaks(speaker, sv)
            && listener->GetMap() == speaker->GetMap() && listener->InSamePhase(speaker)
            && listener->GetExactDist(speaker) <= s_config.range
            && Permits(listener, lv, speaker) && Permits(speaker, sv, listener)
            && !Ignores(listener, speaker) && !Ignores(speaker, listener);
    }

    void SendRoster(Player* player, Voice& voice)
    {
        WorldPacket data(SMSG_VOICE_SESSION_ROSTER_UPDATE, 8 + 2 + 1 + sizeof(SESSION_NAME) + 16 + 6 + 1 + 10 + voice.roster.size() * 11);
        data << uint64(SessionId(player->GetGUID()));
        data << uint16(voice.netId);
        data << uint8(0);                         // channel-type session, shown by name
        data << SESSION_NAME;
        data.append(voice.key.data(), voice.key.size());
        data << uint32(s_config.relayIp);
        data << uint16(s_config.relayPort);
        data << uint8(voice.roster.size() + 1);   // self included
        data << player->GetGUID().GetRawValue();
        data << uint8(0);                         // own talker id in own session
        data << uint8(0);                         // own flags
        for (auto const& [guid, talkerId] : voice.roster)
        {
            data << guid.GetRawValue();
            data << uint8(talkerId);              // the client reads this as the talker's network id
            data << uint8(1);                     // talker priority
            data << uint8(0);                     // flags
        }
        player->SendDirectMessage(&data);
        voice.joined = true;
    }

    void SendLeave(Player* player, Voice& voice)
    {
        if (!voice.joined)
            return;
        WorldPacket data(SMSG_VOICE_SESSION_LEAVE, 16);
        data << player->GetGUID().GetRawValue();
        data << uint64(SessionId(player->GetGUID()));
        player->SendDirectMessage(&data);
        voice.joined = false;
        voice.roster.clear();
    }

    std::string Hex(uint8 const* data, size_t size)
    {
        static char const digits[] = "0123456789abcdef";
        std::string out;
        out.reserve(size * 2);
        for (size_t i = 0; i < size; ++i)
        {
            out += digits[data[i] >> 4];
            out += digits[data[i] & 15];
        }
        return out;
    }

    // Control datagram: JSON body followed by HMAC-SHA256(secret, body). The relay rejects stale or unsigned ones.
    void SendRelay(std::string const& body)
    {
        if (!s_controlSocket)
            return;
        std::string datagram = Acore::StringFormat("{{\"ts\":{},{}", GameTime::GetGameTime().count(), body.substr(1));
        auto digest = Acore::Crypto::HMAC_SHA256::GetDigestOf(s_config.secret, reinterpret_cast<uint8 const*>(datagram.data()), datagram.size());
        datagram.append(reinterpret_cast<char const*>(digest.data()), digest.size());
        boost::system::error_code error;
        s_controlSocket->send_to(boost::asio::buffer(datagram), s_controlEndpoint, 0, error);
        if (error)
            LOG_ERROR("module", "EsteriaVoice: relay control send failed: {}", error.message());
    }

    void RelayDelete(Voice& voice)
    {
        SendRelay(Acore::StringFormat("{{\"op\":\"del\",\"net\":{}}}", voice.netId));
        voice.relayState.clear();
    }

    void Remove(ObjectGuid guid)
    {
        auto it = s_players.find(guid);
        if (it == s_players.end())
            return;
        RelayDelete(it->second);
        s_usedNetIds[it->second.netId] = false;
        for (auto& [other, voice] : s_players)
            voice.roster.erase(guid);
        s_players.erase(it);
    }

    void Add(Player* player)
    {
        uint16 netId = 1;
        while (netId && s_usedNetIds[netId])
            ++netId;
        if (!netId)
        {
            LOG_ERROR("module", "EsteriaVoice: no free network id for {}", player->GetName());
            return;
        }
        s_usedNetIds[netId] = true;
        Voice voice;
        voice.netId = netId;
        Acore::Crypto::GetRandomBytes(voice.key);
        if (QueryResult result = CharacterDatabase.Query("SELECT audience FROM esteria_voice_character WHERE guid = {}", player->GetGUID().GetCounter()))
            voice.audience = Audience(std::min<uint8>((*result)[0].Get<uint8>(), AUDIENCE_OFF));
        s_players[player->GetGUID()] = voice;
    }

    void Tick(bool refreshRelay)
    {
        struct Live
        {
            Player* player;
            Voice* voice;
        };
        std::vector<Live> live;
        for (auto& [guid, voice] : s_players)
            if (Player* player = ObjectAccessor::FindPlayer(guid); player && player->IsInWorld())
                live.push_back({ player, &voice });

        // shortcut: all pairs every tick, fine for a few hundred players; bucket by map/grid when it shows in profiles.
        std::unordered_map<ObjectGuid, std::vector<std::pair<uint16, uint8>>> edges; // speaker -> (listener net id, talker id)
        for (Live& listener : live)
        {
            Voice& lv = *listener.voice;
            std::vector<std::pair<float, Live*>> heard;
            if (Listens(listener.player, lv))
                for (Live& speaker : live)
                    if (CanHear(listener.player, lv, speaker.player, *speaker.voice))
                        heard.emplace_back(listener.player->GetExactDist(speaker.player), &speaker);
            std::sort(heard.begin(), heard.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
            if (heard.size() > MAX_TALKERS)
                heard.resize(MAX_TALKERS);

            // Keep the ids of speakers still in range so the client's session state stays valid.
            std::map<ObjectGuid, uint8> roster;
            std::array<bool, 256> used{};
            for (auto const& [distance, speaker] : heard)
                if (auto it = lv.roster.find(speaker->player->GetGUID()); it != lv.roster.end())
                {
                    roster[it->first] = it->second;
                    used[it->second] = true;
                }
            uint8 next = 1;
            for (auto const& [distance, speaker] : heard)
                if (!roster.count(speaker->player->GetGUID()))
                {
                    while (used[next])
                        ++next;
                    used[next] = true;
                    roster[speaker->player->GetGUID()] = next;
                }

            if (!Listens(listener.player, lv) && !Speaks(listener.player, lv))
                SendLeave(listener.player, lv);
            else if (roster != lv.roster || !lv.joined)
            {
                lv.roster = std::move(roster);
                SendRoster(listener.player, lv);
            }
            for (auto const& [guid, talkerId] : lv.roster)
                edges[guid].emplace_back(lv.netId, talkerId);
        }

        for (Live& entry : live)
        {
            Voice& voice = *entry.voice;
            if (!voice.joined)
            {
                if (!voice.relayState.empty())
                    RelayDelete(voice);
                continue;
            }
            std::string to;
            for (auto const& [listenerNet, talkerId] : edges[entry.player->GetGUID()])
                to += Acore::StringFormat("{}[{},{}]", to.empty() ? "" : ",", listenerNet, talkerId);
            std::string body = Acore::StringFormat("{{\"op\":\"set\",\"net\":{},\"key\":\"{}\",\"to\":[{}]}}",
                voice.netId, Hex(voice.key.data(), voice.key.size()), to);
            if (refreshRelay || body != voice.relayState)
            {
                SendRelay(body);
                voice.relayState = body;
            }
        }
    }

    bool SetAudience(Player* player, std::string_view mode)
    {
        auto it = s_players.find(player->GetGUID());
        auto name = std::find(AUDIENCE_NAMES.begin(), AUDIENCE_NAMES.end(), mode);
        if (it == s_players.end() || name == AUDIENCE_NAMES.end())
            return false;
        it->second.audience = Audience(name - AUDIENCE_NAMES.begin());
        CharacterDatabase.Execute("REPLACE INTO esteria_voice_character (guid, audience) VALUES ({}, {})", player->GetGUID().GetCounter(), uint8(it->second.audience));
        return true;
    }

    void SendAddon(Player* player, std::string const& body)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, ADDON_PREFIX + body);
        player->GetSession()->SendPacket(&data);
    }

    void SendState(Player* player)
    {
        auto it = s_players.find(player->GetGUID());
        if (it == s_players.end())
        {
            SendAddon(player, "err\tVoice is not running on this realm.");
            return;
        }
        SendAddon(player, Acore::StringFormat("state\t{}\t{}\t{}\t{}\t{}", AUDIENCE_NAMES[it->second.audience],
            Listens(player, it->second) ? 1 : 0, Speaks(player, it->second) ? 1 : 0,
            IsBanned(player->GetSession()->GetAccountId()) ? 1 : 0, it->second.roster.size()));
    }

    void HandleAddon(Player* player, std::string_view request)
    {
        if (request == "get")
            SendState(player);
        else if (request.substr(0, 9) == "audience\t")
        {
            if (SetAudience(player, request.substr(9)))
                SendState(player);
            else
                SendAddon(player, "err\tUnknown audience.");
        }
    }

    bool LoadConfig()
    {
        s_config.enable = sConfigMgr->GetOption<bool>("EsteriaVoice.Enable", false);
        s_config.relayPort = sConfigMgr->GetOption<uint16>("EsteriaVoice.Relay.Port", 3725);
        s_config.controlHost = sConfigMgr->GetOption<std::string>("EsteriaVoice.Relay.ControlHost", "127.0.0.1");
        s_config.controlPort = sConfigMgr->GetOption<uint16>("EsteriaVoice.Relay.ControlPort", 3726);
        std::string secret = sConfigMgr->GetOption<std::string>("EsteriaVoice.Relay.Secret", "");
        s_config.secret.assign(secret.begin(), secret.end());
        s_config.range = sConfigMgr->GetOption<float>("EsteriaVoice.Range", 40.0f);
        std::string address = sConfigMgr->GetOption<std::string>("EsteriaVoice.Relay.PublicAddress", "");
        if (!s_config.enable)
            return false;

        boost::system::error_code error;
        auto ip = boost::asio::ip::make_address_v4(address, error);
        if (error || s_config.secret.size() < 16)
        {
            LOG_ERROR("module", "EsteriaVoice: disabled, EsteriaVoice.Relay.PublicAddress must be an IPv4 address and EsteriaVoice.Relay.Secret at least 16 characters");
            s_config.enable = false;
            return false;
        }
        s_config.relayIp = ip.to_uint();

        boost::asio::ip::udp::resolver resolver(s_io);
        auto results = resolver.resolve(boost::asio::ip::udp::v4(), s_config.controlHost, std::to_string(s_config.controlPort), error);
        if (error || results.empty())
        {
            LOG_ERROR("module", "EsteriaVoice: disabled, cannot resolve relay control {}:{}: {}", s_config.controlHost, s_config.controlPort, error.message());
            s_config.enable = false;
            return false;
        }
        s_controlEndpoint = *results.begin();
        s_controlSocket = std::make_unique<boost::asio::ip::udp::socket>(s_io, boost::asio::ip::udp::v4());

        if (QueryResult result = CharacterDatabase.Query("SELECT account, ends FROM esteria_voice_ban"))
            do
                s_bans[(*result)[0].Get<uint32>()] = (*result)[1].Get<uint32>();
            while (result->NextRow());
        LOG_INFO("module", "EsteriaVoice: relay {}:{}, control {}:{}, range {} yd", address, s_config.relayPort, s_config.controlHost, s_config.controlPort, s_config.range);
        return true;
    }
}

class esteria_voice_world : public WorldScript
{
public:
    esteria_voice_world() : WorldScript("esteria_voice_world", { WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE }) { }

    void OnStartup() override { LoadConfig(); }

    void OnUpdate(uint32 diff) override
    {
        if (!s_config.enable)
            return;
        s_tickTimer += diff;
        s_refreshTimer += diff;
        if (s_tickTimer < TICK_MS)
            return;
        s_tickTimer = 0;
        bool refresh = s_refreshTimer >= RELAY_REFRESH_MS;
        if (refresh)
            s_refreshTimer = 0;
        Tick(refresh);
    }
};

class esteria_voice_players : public PlayerScript
{
public:
    esteria_voice_players() : PlayerScript("esteria_voice_players", { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT }) { }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 language, std::string& msg, Player* receiver) override
    {
        if (language != LANG_ADDON || type != CHAT_MSG_WHISPER || receiver != player)
            return true;
        std::string_view view = msg;
        if (view.substr(0, sizeof(ADDON_PREFIX) - 1) != ADDON_PREFIX)
            return true;
        if (s_config.enable)
            HandleAddon(player, view.substr(sizeof(ADDON_PREFIX) - 1));
        else
            SendAddon(player, "err\tVoice is not running on this realm.");
        return false;
    }

    void OnPlayerLogin(Player* player) override
    {
        if (!s_config.enable)
            return;
        Add(player);
        WorldPacket data(SMSG_VOICE_CHAT_STATUS, 1);
        data << uint8(1);                         // the voice system is up: unlocks the client's voice UI
        player->SendDirectMessage(&data);
    }

    void OnPlayerLogout(Player* player) override
    {
        if (s_config.enable)
            Remove(player->GetGUID());
    }
};

class esteria_voice_packets : public ServerScript
{
public:
    esteria_voice_packets() : ServerScript("esteria_voice_packets", { SERVERHOOK_CAN_PACKET_RECEIVE }) { }

    bool CanPacketReceive(WorldSession* session, WorldPacket const& packet) override
    {
        if (s_config.enable && packet.GetOpcode() == CMSG_VOICE_SESSION_ENABLE && packet.size() >= 2)
            s_clientFlags[session->GetAccountId()] = { packet.read<uint8>(0) != 0, packet.read<uint8>(1) != 0 };
        return true;                              // the core handler only skips the bytes
    }
};

class esteria_voice_commands : public CommandScript
{
public:
    esteria_voice_commands() : CommandScript("esteria_voice_commands") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable voiceTable =
        {
            { "",         HandleStatus,   SEC_PLAYER,     Console::No },
            { "audience", HandleAudience, SEC_PLAYER,     Console::No },
            { "ban",      HandleBan,      SEC_GAMEMASTER, Console::Yes },
            { "unban",    HandleUnban,    SEC_GAMEMASTER, Console::Yes },
        };
        static ChatCommandTable root =
        {
            { "voice", voiceTable },
        };
        return root;
    }

    static bool HandleStatus(ChatHandler* handler)
    {
        Player* player = handler->GetSession()->GetPlayer();
        auto it = s_players.find(player->GetGUID());
        if (!s_config.enable || it == s_players.end())
        {
            handler->SendSysMessage("Proximity voice is not running on this realm.");
            return true;
        }
        ClientFlags flags = Flags(player);
        handler->PSendSysMessage("Proximity voice: listening {}, speaking {}, audience {}, hearing {} player(s).",
            Listens(player, it->second) ? "on" : "off", Speaks(player, it->second) ? "on" : "off",
            AUDIENCE_NAMES[it->second.audience], it->second.roster.size());
        if (!flags.voice)
            handler->SendSysMessage("Turn on Enable Voice Chat in the Voice options to take part.");
        else if (IsBanned(handler->GetSession()->GetAccountId()))
            handler->SendSysMessage("Your account is banned from speaking in voice chat.");
        return true;
    }

    static bool HandleAudience(ChatHandler* handler, std::string mode)
    {
        Player* player = handler->GetSession()->GetPlayer();
        if (!SetAudience(player, mode))
        {
            handler->SendSysMessage("Usage: .voice audience everyone|faction|party|guild|friends|off");
            return true;
        }
        SendState(player);
        handler->PSendSysMessage("Voice audience set to {}.", mode);
        return true;
    }

    static bool HandleBan(ChatHandler* handler, PlayerIdentifier target, std::string duration, Tail reason)
    {
        uint32 seconds = TimeStringToSecs(duration);
        uint32 account = sCharacterCache->GetCharacterAccountIdByGuid(target.GetGUID());
        if (!seconds || !account)
        {
            handler->SendSysMessage("Usage: .voice ban <player> <duration, e.g. 3d or 12h> [reason]");
            return true;
        }
        uint32 ends = uint32(GameTime::GetGameTime().count()) + seconds;
        s_bans[account] = ends;
        std::string by = handler->GetSession() ? handler->GetSession()->GetPlayerName() : "console";
        std::string why(reason);
        CharacterDatabase.EscapeString(by);
        CharacterDatabase.EscapeString(why);
        CharacterDatabase.Execute("REPLACE INTO esteria_voice_ban (account, ends, reason, banned_by) VALUES ({}, {}, '{}', '{}')", account, ends, why, by);
        handler->PSendSysMessage("{}'s account may not speak in voice chat for {}.", target.GetName(), secsToTimeString(seconds));
        return true;
    }

    static bool HandleUnban(ChatHandler* handler, PlayerIdentifier target)
    {
        uint32 account = sCharacterCache->GetCharacterAccountIdByGuid(target.GetGUID());
        s_bans.erase(account);
        CharacterDatabase.Execute("DELETE FROM esteria_voice_ban WHERE account = {}", account);
        handler->PSendSysMessage("{}'s voice ban is lifted.", target.GetName());
        return true;
    }
};

void AddSC_esteria_voice()
{
    new esteria_voice_world();
    new esteria_voice_players();
    new esteria_voice_packets();
    new esteria_voice_commands();
}

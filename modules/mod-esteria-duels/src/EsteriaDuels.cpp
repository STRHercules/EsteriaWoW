/*
 * Gold Duels (matched stakes, winner takes both) and Blood Duels (to the death, ranked), and the record of every duel.
 * The client half is wowdecomp/Addons/EsteriaWanted/Duels.lua.
 *
 * Friendly Duels keep the stock spell and packets. The other two start only when the challenged player accepts the
 * offer this module sent, so a client that cannot show the terms cannot agree to them by accident. The core marks the
 * duel (DuelInfo::Type) and decides how it ends; this module holds the stakes, pays and keeps the records.
 *
 *   both ways: an addon whisper to oneself, "EsteriaDuel\t<fields split by tabs>"
 *
 * client -> server
 *   offer <1 gold | 2 blood> <copper> <name>
 *   accept <id>    decline <id>    cancel
 *   top            the leaderboards
 *   record         the player's own totals and last duels
 *
 * server -> client
 *   O <id> <type> <copper> <challenger> <seconds>      terms to accept or decline
 *   W <id> <type> <copper> <opponent> <seconds>        waiting for the answer
 *   X <text>                                           nothing was started; text says why
 *   S <type> <copper> <opponent>                       both agreed: the countdown starts
 *   R <type> <W | L | V> <copper> <opponent> <damage> <healing> <their damage> <their healing> <mailed> <fled>
 *   T1 | T2 | T3 <name> <value>                        season blood wins, lifetime blood wins, gold won
 *   M <type> <wins> <losses> <copper won> <copper lost>
 *   H <type> <0 lost | 1 won | 2 void> <copper> <opponent> <unix time> <damage> <healing>
 *   E <T1 | T2 | T3 | M | H>                           end of one list
 *
 * Gold: the stakes leave both characters in the commit that opens the match row, and reach the winner in the commit
 * that closes it. Both commits are checked before anything else happens. Rows still open at startup are refunded by
 * mail. Offers and the title live on the world thread; duels end on map threads, which only touch the two duellists.
 */
#include "DuelRules.h"

#include "Chat.h"
#include "Config.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "EsteriaItems.h"
#include "Formulas.h"
#include "GameTime.h"
#include "Log.h"
#include "Mail.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "SocialMgr.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Tokenize.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldPvpRules.h"
#include "WorldScript.h"
#include "WorldSession.h"

#include <atomic>
#include <functional>
#include <unordered_map>
#include <utility>

namespace
{
using namespace EsteriaDuels;

constexpr char PREFIX[] = "EsteriaDuel\t";
constexpr uint32 SPELL_DUEL = 7266;
constexpr uint32 TITLE_THE_BLOODY = 217;
constexpr uint32 OFFER_SECONDS = 60;
constexpr float OFFER_RANGE = 10.0f;            // the reach of the duel spell

enum MatchState : uint8
{
    MATCH_SETTLED = 1,
    MATCH_VOID    = 2
};

struct Offer
{
    uint32 id = 0;
    DuelType type = DuelType::Gold;
    uint32 stake = 0;
    ObjectGuid target;
    uint32 expires = 0;
};

bool enabled = false;
StakeLimits stakes;
bool recording = false;                         // the tables exist
std::atomic<uint32> nextMatchId = 1;
std::atomic<bool> rankingChanged = false;

// World thread only
std::unordered_map<ObjectGuid, Offer> offers;   // by challenger: one offer each
uint32 nextOfferId = 1;
uint32 currentSeason = 0;
uint32 champion = 0;                            // guid of the Bloody, 0 while nobody has won this season

uint32 Now()
{
    return uint32(GameTime::GetGameTime().count());
}

bool IsDuelAddon(uint32 lang, std::string const& msg)
{
    return lang == LANG_ADDON && msg.starts_with(PREFIX);
}

void Reply(Player* player, std::string const& body)
{
    WorldPacket packet;
    ChatHandler::BuildChatPacket(packet, CHAT_MSG_WHISPER, LANG_ADDON, player, player, PREFIX + body);
    player->SendDirectMessage(&packet);
}

void Refuse(Player* player, std::string const& reason)
{
    Reply(player, "X\t" + reason);
}

std::string GoldText(uint64 copper)
{
    return Acore::StringFormat("{}g {}s {}c", copper / GOLD, copper % GOLD / SILVER, copper % SILVER);
}

char const* TypeName(DuelType type)
{
    switch (type)
    {
        case DuelType::Gold: return "Gold Duel";
        case DuelType::Blood: return "Blood Duel";
        default: return "Friendly Duel";
    }
}

// ------------------------------------------------------------------------------------------------ the title

void ApplyTitle(Player* player, bool holds)
{
    CharTitlesEntry const* title = sCharTitlesStore.LookupEntry(TITLE_THE_BLOODY);
    if (!title || player->HasTitle(title) == holds)
        return;

    player->SetTitle(title, !holds);
    if (holds)
        player->SetCurrentTitle(title);
}

// shortcut: a short blocking query on the world thread after each ranked Blood Duel, make it async if they get frequent
void RefreshChampion()
{
    uint32 leader = 0;
    if (QueryResult result = CharacterDatabase.Query(Acore::StringFormat(Sql::LEADER, currentSeason, champion)))
        leader = result->Fetch()[0].Get<uint32>();
    if (leader == champion)
        return;

    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE `esteria_duel_champion` SET `until` = NOW() WHERE `until` IS NULL");
    if (leader)
        trans->Append(Acore::StringFormat("INSERT INTO `esteria_duel_champion` (`guid`, `season`) VALUES ({}, {})",
            leader, currentSeason));
    CharacterDatabase.CommitTransaction(trans);
    LOG_INFO("module.duels", "The Bloody passes from character {} to {} in season {}.", champion, leader,
        currentSeason);

    // Whoever is offline gains or loses it at their next login.
    uint32 const previous = std::exchange(champion, leader);
    for (uint32 guid : { previous, leader })
        if (Player* player = guid ? ObjectAccessor::FindPlayerByLowGUID(guid) : nullptr)
        {
            ApplyTitle(player, guid == leader);
            ChatHandler(player->GetSession()).SendNotification(guid == leader ?
                "You lead the season's Blood Duels. You are now the Bloody." :
                "You no longer lead the season's Blood Duels.");
        }
}

// ------------------------------------------------------------------------------------------------ stakes

// True once the commit is on disk. The player waits a moment here so that gold never depends on a lost write.
bool Commit(CharacterDatabaseTransaction trans)
{
    return CharacterDatabase.AsyncCommitTransaction(trans).m_future.get();
}

// Into the bags, or by mail when they would pass the gold cap. True when mailed.
bool Pay(Player* player, CharacterDatabaseTransaction trans, uint32 copper, uint32 match)
{
    if (player->ModifyMoney(int32(copper), false))
    {
        player->SaveGoldToDB(trans);
        return false;
    }
    MailDraft("Gold Duel", Acore::StringFormat("Your gold from duel {} did not fit in your bags.", match))
        .AddMoney(copper)
        .SendMailTo(trans, MailReceiver(player), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM));
    return true;
}

// Startup: whatever a crash left open goes back to both sides.
void RefundOpenMatches()
{
    QueryResult open = CharacterDatabase.Query(
        "SELECT `id`, `challenger_guid`, `opponent_guid`, `stake` FROM `esteria_duel` WHERE `state` = 0");
    if (!open)
        return;

    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    do
    {
        Field* fields = open->Fetch();
        uint32 const id = fields[0].Get<uint32>();
        if (uint32 const stake = fields[3].Get<uint32>())
            for (uint32 guid : { fields[1].Get<uint32>(), fields[2].Get<uint32>() })
                MailDraft("Gold Duel refund", Acore::StringFormat(
                    "Duel {} was interrupted by a server restart. Your full stake is returned.", id))
                    .AddMoney(stake)
                    .SendMailTo(trans, MailReceiver(guid), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM));
        trans->Append(Acore::StringFormat(
            "UPDATE `esteria_duel` SET `state` = {}, `ended` = NOW() WHERE `id` = {} AND `state` = 0",
            uint32(MATCH_VOID), id));
    } while (open->NextRow());
    // Mail statements exist only on the asynchronous connection: DirectCommitTransaction would abort the server.
    if (Commit(trans))
        LOG_WARN("module.duels", "Refunded {} duel(s) left open by the last shutdown.", open->GetRowCount());
    else
        LOG_ERROR("module.duels", "Open duels could not be refunded; the next startup tries again.");
}

void Load()
{
    // Querying a missing table stops the server, so look for them first.
    QueryResult tables = CharacterDatabase.Query("SELECT COUNT(*) FROM `information_schema`.`TABLES` "
        "WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` IN ('esteria_duel', 'esteria_duel_champion')");
    if (!tables || tables->Fetch()[0].Get<uint64>() != 2)
    {
        LOG_ERROR("module.duels", "Apply mod-esteria-duels' characters SQL. Gold and Blood Duels are closed.");
        return;
    }
    if (!sCharTitlesStore.LookupEntry(TITLE_THE_BLOODY))
        LOG_ERROR("module.duels", "Title {} is missing; apply mod-esteria-duels' world SQL.", TITLE_THE_BLOODY);

    RefundOpenMatches();
    if (QueryResult last = CharacterDatabase.Query("SELECT COALESCE(MAX(`id`), 0) FROM `esteria_duel`"))
        nextMatchId = uint32(last->Fetch()[0].Get<uint64>()) + 1;
    if (QueryResult holder = CharacterDatabase.Query(
        "SELECT `guid` FROM `esteria_duel_champion` WHERE `until` IS NULL ORDER BY `id` DESC LIMIT 1"))
        champion = holder->Fetch()[0].Get<uint32>();
    recording = true;
}

// ------------------------------------------------------------------------------------------------ starting

// Why these two cannot fight this duel now, or nullptr. The text goes to both, so it never says whose gold is short.
char const* Refusal(Player* challenger, Player* target, DuelType type, uint32 stake)
{
    if (!enabled || !recording)
        return "Gold and Blood Duels are closed right now.";
    if (challenger == target)
        return "You can't duel yourself.";
    if (challenger->GetSession()->IsBot() || target->GetSession()->IsBot())
        return "Bots only accept Friendly Duels.";
    if (challenger->GetSession()->GetAccountId() == target->GetSession()->GetAccountId())
        return "Characters on one account can't fight for gold or blood.";
    if (!challenger->IsInMap(target) || !challenger->InSamePhase(target) ||
        !challenger->IsWithinDistInMap(target, OFFER_RANGE))
        return "Stand within 10 yards of each other.";
    if (target->GetSocial()->HasIgnore(challenger->GetGUID()))
        return "That player isn't accepting your challenges.";

    for (Player* player : { challenger, target })
    {
        if (player->IsGameMaster())
            return "Game masters can't fight for gold or blood.";
        if (!player->IsAlive())
            return "Both of you must be alive.";
        if (player->duel)
            return "One of you already has a duel.";
        if (player->IsInCombat())
            return "Both of you must be out of combat.";
        if (player->IsInFlight() || player->GetVehicle() || player->GetTransport() || player->IsBeingTeleported())
            return "Both of you must be on foot.";
        if (player->GetTradeData())
            return "Close your trades first.";
        if (player->GetDigitalInventory().Failed())
            return "One of you must log in again first.";

        AreaTableEntry const* area = sAreaTableStore.LookupEntry(player->GetAreaId());
        if (!player->GetMap()->IsWorldMap() || (area && !(area->flags & AREA_FLAG_ALLOW_DUELS)))
            return "Dueling isn't allowed here.";

        if (type == DuelType::Blood)
        {
            if (player->IsInActiveWilderness())
                return "Blood Duels can't start in the active Wilderness.";
            // mod-challenge-modes: 0 is Hardcore, 8 a dead Hardcore character. This death would be permanent.
            if (player->GetPlayerSetting("mod-challenge-modes", 0).value ||
                player->GetPlayerSetting("mod-challenge-modes", 8).value)
                return "Hardcore characters can't fight Blood Duels.";
        }
    }

    if (type == DuelType::Gold && !Acore::WorldPvp::CanUseBountyEscrow())
        return "Gold Duels are closed right now.";
    if (type == DuelType::Gold && !stakes.Allows(stake))
        return "That stake is outside the limits.";
    return nullptr;
}

void MakeOffer(Player* player, DuelType type, uint32 stake, std::string name)
{
    if (type == DuelType::Blood)
        stake = 0;
    Player* target = normalizePlayerName(name) ? ObjectAccessor::FindPlayerByName(name) : nullptr;
    if (!target)
        return Refuse(player, "That player isn't here.");
    if (char const* reason = Refusal(player, target, type, stake))
    {
        if (type == DuelType::Gold && enabled && recording && !stakes.Allows(stake))
            return Refuse(player, Acore::StringFormat("Stake between {} and {}.", GoldText(stakes.min),
                GoldText(stakes.max)));
        return Refuse(player, reason);
    }
    if (!player->HasEnoughMoney(stake))
        return Refuse(player, "You don't have that much gold.");

    uint32 const now = Now();
    std::erase_if(offers, [now](auto const& entry) { return entry.second.expires <= now; });
    if (offers.contains(player->GetGUID()))
        return Refuse(player, "You already have a challenge waiting.");
    if (std::any_of(offers.begin(), offers.end(), [target](auto const& entry)
        { return entry.second.target == target->GetGUID() || entry.first == target->GetGUID(); }))
        return Refuse(player, "That player already has a challenge waiting.");

    Offer const offer{ nextOfferId++, type, stake, target->GetGUID(), now + OFFER_SECONDS };
    offers.emplace(player->GetGUID(), offer);
    auto const terms = [&offer](char const* kind, Player const* other)
    {
        return Acore::StringFormat("{}\t{}\t{}\t{}\t{}\t{}", kind, offer.id, uint32(offer.type), offer.stake,
            other->GetName(), OFFER_SECONDS);
    };
    Reply(target, terms("O", player));
    Reply(player, terms("W", target));
}

// Both have agreed. Takes the stakes, then starts the countdown.
void Begin(Player* challenger, Player* target, Offer const& offer)
{
    for (Player* player : { challenger, target })
        Reply(player, Acore::StringFormat("S\t{}\t{}\t{}", uint32(offer.type), offer.stake,
            (player == challenger ? target : challenger)->GetName()));

    challenger->CastSpell(target, SPELL_DUEL, true);    // plants the flag and links the two
    if (!challenger->duel || challenger->duel->Opponent != target)
    {
        Refuse(challenger, "The duel could not start here.");
        return Refuse(target, "The duel could not start here.");
    }

    uint32 const id = nextMatchId++;
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append(Acore::StringFormat(Sql::OPEN, id, uint32(offer.type),
        challenger->GetGUID().GetCounter(), challenger->GetSession()->GetAccountId(),
        target->GetGUID().GetCounter(), target->GetSession()->GetAccountId(), offer.stake));
    if (offer.stake)
        for (Player* player : { challenger, target })
        {
            player->ModifyMoney(-int32(offer.stake));
            player->SaveGoldToDB(trans);
        }

    if (!Commit(trans))
    {
        LOG_ERROR("module.duels", "Duel {} could not be written; nothing was staked.", id);
        for (Player* player : { challenger, target })
        {
            player->ModifyMoney(int32(offer.stake), false);
            Refuse(player, "The duel could not be recorded. Nothing was staked.");
        }
        return challenger->DuelComplete(DUEL_INTERRUPTED);
    }

    for (Player* player : { challenger, target })
    {
        player->duel->Type = offer.type;
        player->duel->MatchId = id;
        player->duel->Stake = offer.stake;
    }
    challenger->StartDuelCountdown();
    LOG_INFO("module.duels", "{} {}: {} against {}, {} each", TypeName(offer.type), id, challenger->GetName(),
        target->GetName(), GoldText(offer.stake));
}

void Answer(Player* player, uint32 id, bool accept)
{
    auto const it = std::find_if(offers.begin(), offers.end(), [player, id](auto const& entry)
        { return entry.second.id == id && entry.second.target == player->GetGUID(); });
    if (it == offers.end() || it->second.expires <= Now())
        return Refuse(player, "That challenge has expired.");

    Offer const offer = it->second;
    Player* challenger = ObjectAccessor::FindPlayer(it->first);
    offers.erase(it);
    if (!challenger)
        return Refuse(player, "The challenger has left.");
    if (!accept)
    {
        Refuse(player, "Challenge declined.");
        return Refuse(challenger, player->GetName() + " declined your challenge.");
    }

    if (char const* reason = Refusal(challenger, player, offer.type, offer.stake))
    {
        Refuse(challenger, reason);
        return Refuse(player, reason);
    }
    for (Player* side : { challenger, player })
        if (!side->HasEnoughMoney(offer.stake))
        {
            Refuse(side, "You don't have enough gold for the stake.");
            return Refuse(side == player ? challenger : player, "The other side can't cover the stake.");
        }
    Begin(challenger, player, offer);
}

// Withdraws what this player offered and declines what they were offered.
void DropOffers(Player* player, bool answerPlayer)
{
    ObjectGuid const guid = player->GetGUID();
    for (auto it = offers.begin(); it != offers.end();)
    {
        if (it->first != guid && it->second.target != guid)
        {
            ++it;
            continue;
        }
        if (Player* other = ObjectAccessor::FindPlayer(it->first == guid ? it->second.target : it->first))
            Refuse(other, "The challenge was withdrawn.");
        if (answerPlayer)
            Refuse(player, "The challenge was withdrawn.");
        it = offers.erase(it);
    }
}

// ------------------------------------------------------------------------------------------------ ending

void SendResult(Player* player, Player* opponent, char outcome, bool mailed, bool fled)
{
    DuelInfo const& mine = *player->duel;
    DuelInfo const& theirs = *opponent->duel;
    Reply(player, Acore::StringFormat("R\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", uint32(mine.Type), outcome,
        mine.Stake, opponent->GetName(), mine.DamageDone, mine.HealingDone, theirs.DamageDone, theirs.HealingDone,
        mailed ? 1 : 0, fled ? 1 : 0));
}

// Runs once per duel: DuelComplete marks both sides completed before it calls the hook.
void EndDuel(Player* winner, Player* loser, DuelCompleteType type)
{
    DuelInfo const& duel = *winner->duel;
    bool const isVoid = type == DUEL_INTERRUPTED;
    bool const friendly = duel.Type == DuelType::Friendly;
    if (friendly ? isVoid || (winner->GetSession()->IsBot() && loser->GetSession()->IsBot()) : !duel.MatchId)
        return;

    bool winnerMailed = false;
    bool loserMailed = false;
    if (recording)
    {
        Player* challenger = duel.Initiator;
        Player* opponent = challenger == winner ? loser : winner;
        uint32 const id = friendly ? nextMatchId++ : duel.MatchId;
        // Opponents too weak to resist still fight and pay, but never rank.
        // shortcut: a second account can still feed one win a day; the realm's port forwarding gives every player the
        // same address, so compare addresses here once the real ones reach the server
        bool const ranked = !friendly && !isVoid && loser->GetLevel() > Acore::XP::GetGrayLevel(winner->GetLevel());

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        if (friendly)
            trans->Append(Acore::StringFormat(Sql::OPEN, id, uint32(duel.Type),
                challenger->GetGUID().GetCounter(), challenger->GetSession()->GetAccountId(),
                opponent->GetGUID().GetCounter(), opponent->GetSession()->GetAccountId(), 0));
        trans->Append(Acore::StringFormat(Sql::CLOSE, uint32(isVoid ? MATCH_VOID : MATCH_SETTLED),
            isVoid ? 0 : winner->GetGUID().GetCounter(), type == DUEL_FLED ? 1 : 0, ranked ? 1 : 0, SeasonOf(Now()),
            challenger->duel->DamageDone, challenger->duel->HealingDone,
            opponent->duel->DamageDone, opponent->duel->HealingDone, id));

        if (friendly)
            CharacterDatabase.CommitTransaction(trans);
        else
        {
            uint32 const winnerPay = isVoid ? duel.Stake : duel.Stake * 2;
            uint32 const loserPay = isVoid ? duel.Stake : 0;
            if (winnerPay)
                winnerMailed = Pay(winner, trans, winnerPay, id);
            if (loserPay)
                loserMailed = Pay(loser, trans, loserPay, id);

            if (!Commit(trans))
            {
                // The row stays open, so the next startup returns both stakes. Take back what never reached the disk.
                LOG_ERROR("module.duels", "Duel {} could not be settled; its stakes go back at the next restart.", id);
                if (winnerPay && !winnerMailed)
                    winner->ModifyMoney(-int32(winnerPay));
                if (loserPay && !loserMailed)
                    loser->ModifyMoney(-int32(loserPay));
                for (Player* player : { winner, loser })
                    ChatHandler(player->GetSession()).SendNotification(
                        "The duel could not be recorded. Stakes are returned by mail after the next restart.");
                return;
            }
            LOG_INFO("module.duels", "{} {} ended: {} {} {}, {} each{}", TypeName(duel.Type), id, winner->GetName(),
                isVoid ? "drew with" : "beat", loser->GetName(), GoldText(duel.Stake), ranked ? ", ranked" : "");
            if (ranked && duel.Type == DuelType::Blood)
            {
                rankingChanged = true;
                EsteriaItems::OnBloodDuelWin(*winner, *loser);
            }
        }
    }

    SendResult(winner, loser, isVoid ? 'V' : 'W', winnerMailed, type == DUEL_FLED);
    SendResult(loser, winner, isVoid ? 'V' : 'L', loserMailed, type == DUEL_FLED);
}

// ------------------------------------------------------------------------------------------------ lists

void Query(Player* player, std::string const& kind, std::string const& sql, std::function<std::string(Field*)> format)
{
    WorldSession* session = player->GetSession();
    ObjectGuid const viewer = player->GetGUID();
    session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(sql).WithCallback(
        [session, viewer, kind, format = std::move(format)](QueryResult result)
        {
            Player* player = session->GetPlayer();
            if (!player || player->GetGUID() != viewer)
                return;

            if (result)
                do
                    Reply(player, kind + "\t" + format(result->Fetch()));
                while (result->NextRow());
            Reply(player, "E\t" + kind);
        }));
}

void SendBoards(Player* player)
{
    auto const format = [](Field* row)
    {
        return Acore::StringFormat("{}\t{}", row[0].Get<std::string>(), row[1].Get<uint64>());
    };
    Query(player, "T1", Acore::StringFormat(Sql::BLOOD_BOARD, currentSeason, currentSeason, champion), format);
    Query(player, "T2", Acore::StringFormat(Sql::BLOOD_BOARD, 0, currentSeason, champion), format);
    Query(player, "T3", Sql::GOLD_BOARD, format);
}

void SendRecord(Player* player)
{
    uint32 const guid = player->GetGUID().GetCounter();
    Query(player, "M", Acore::StringFormat(Sql::RECORD, guid), [](Field* row)
    {
        return Acore::StringFormat("{}\t{}\t{}\t{}\t{}", row[0].Get<uint8>(), row[1].Get<uint64>(),
            row[2].Get<uint64>(), row[3].Get<uint64>(), row[4].Get<uint64>());
    });
    Query(player, "H", Acore::StringFormat(Sql::HISTORY, guid), [](Field* row)
    {
        return Acore::StringFormat("{}\t{}\t{}\t{}\t{}\t{}\t{}", row[0].Get<uint8>(), row[1].Get<uint64>(),
            row[2].Get<uint32>(), row[3].Get<std::string>(), row[4].Get<uint64>(), row[5].Get<uint64>(),
            row[6].Get<uint64>());
    });
}

void HandleMessage(Player* player, std::string_view body)
{
    std::vector<std::string_view> const args = Acore::Tokenize(body, '\t', true);
    auto const number = [&args](size_t i)
    { return i < args.size() ? Acore::StringTo<uint32>(args[i]).value_or(0) : 0; };
    if (args.empty())
        return;

    if (args[0] == "offer" && args.size() == 4 &&
        (number(1) == uint32(DuelType::Gold) || number(1) == uint32(DuelType::Blood)))
        MakeOffer(player, DuelType(number(1)), number(2), std::string(args[3]));
    else if (args[0] == "accept" || args[0] == "decline")
        Answer(player, number(1), args[0] == "accept");
    else if (args[0] == "cancel")
        DropOffers(player, true);
    else if (args[0] == "top" && recording)
        SendBoards(player);
    else if (args[0] == "record" && recording)
        SendRecord(player);
}

class esteria_duels_player final : public PlayerScript
{
public:
    esteria_duels_player() : PlayerScript("esteria_duels_player",
        { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_BEFORE_LOGOUT, PLAYERHOOK_ON_DUEL_END,
          PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE, PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT }) { }

    void OnPlayerLogin(Player* player) override
    {
        if (recording)
            ApplyTitle(player, player->GetGUID().GetCounter() == champion);
    }

    // Before the character is saved, so the save already holds the outcome.
    void OnPlayerBeforeLogout(Player* player) override
    {
        DropOffers(player, false);
        if (player->duel && player->duel->MatchId)
            player->DuelComplete(World::IsStopped() ? DUEL_INTERRUPTED : DUEL_FLED);
    }

    void OnPlayerDuelEnd(Player* winner, Player* loser, DuelCompleteType type) override
    {
        EndDuel(winner, loser, type);
    }

    void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
    {
        if (IsDuelAddon(lang, msg))
            HandleMessage(player, std::string_view(msg).substr(sizeof(PREFIX) - 1));
    }

    bool OnPlayerCanUseChat(Player* /*player*/, uint32 /*type*/, uint32 lang, std::string& msg, Player* /*receiver*/)
        override
    {
        return !IsDuelAddon(lang, msg);
    }
};

class esteria_duels_world final : public WorldScript
{
public:
    esteria_duels_world() : WorldScript("esteria_duels_world",
        { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE }) { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        enabled = sConfigMgr->GetOption<bool>("EsteriaDuels.Enable", true);
        stakes.Set(sConfigMgr->GetOption<uint32>("EsteriaDuels.MinStake", 10000),
            sConfigMgr->GetOption<uint32>("EsteriaDuels.MaxStake", 100000000));
    }

    void OnStartup() override
    {
        Load();
    }

    void OnUpdate(uint32 /*diff*/) override
    {
        if (!recording)
            return;

        uint32 const season = SeasonOf(Now());
        if (rankingChanged.exchange(false) || season != currentSeason)
        {
            currentSeason = season;
            RefreshChampion();
        }
    }
};
}

void AddSC_esteria_duels()
{
    new esteria_duels_player();
    new esteria_duels_world();
}

/* The parts of Gold and Blood Duels that need no server: seasons, stakes and every query.
 * tests/duel_rules_test.cpp covers the functions, tests/duels_mysql.py runs the queries against MySQL.
 */
#ifndef ESTERIA_DUEL_RULES_H
#define ESTERIA_DUEL_RULES_H

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace EsteriaDuels
{
    // Both stakes together have to fit ModifyMoney's int32 and one mail (2,000,000,000 copper).
    constexpr uint32_t STAKE_LIMIT = 1000000000;

    // A season is a calendar quarter in UTC: 20264 is October to December 2026.
    inline uint32_t SeasonOf(int64_t unixTime)
    {
        using namespace std::chrono;
        year_month_day const date{ floor<days>(sys_seconds{ seconds{ unixTime } }) };
        return uint32_t(int(date.year())) * 10 + (unsigned(date.month()) - 1) / 3 + 1;
    }

    struct StakeLimits
    {
        uint32_t min = 10000;
        uint32_t max = 100000000;

        void Set(uint32_t newMin, uint32_t newMax)
        {
            max = std::clamp<uint32_t>(newMax, 1, STAKE_LIMIT);
            min = std::clamp<uint32_t>(newMin, 1, max);
        }

        [[nodiscard]] bool Allows(uint32_t stake) const { return stake >= min && stake <= max; }
    };

    namespace Sql
    {
        // id, type, challenger guid and account, opponent guid and account, stake
        constexpr char OPEN[] = R"sql(
            INSERT INTO `esteria_duel` (`id`, `type`, `challenger_guid`, `challenger_account`, `opponent_guid`,
                `opponent_account`, `stake`) VALUES ({}, {}, {}, {}, {}, {}, {})
        )sql";

        // state, winner, fled, ranked, season, challenger damage and healing, opponent damage and healing, id
        constexpr char CLOSE[] = R"sql(
            UPDATE `esteria_duel` SET `state` = {}, `winner_guid` = {}, `fled` = {}, `ranked` = {}, `season` = {},
                `challenger_damage` = {}, `challenger_healing` = {}, `opponent_damage` = {}, `opponent_healing` = {},
                `ended` = NOW() WHERE `id` = {} AND `state` = 0
        )sql";

        // current holder: most wins this season, one per opposing account and day; the holder keeps a tie
        constexpr char LEADER[] = R"sql(
            SELECT d.`winner_guid`, COUNT(DISTINCT IF(d.`winner_guid` = d.`challenger_guid`, d.`opponent_account`,
                d.`challenger_account`), DATE(d.`ended`)) AS wins
            FROM `esteria_duel` d JOIN `characters` c ON c.`guid` = d.`winner_guid` AND c.`deleteDate` IS NULL
            WHERE d.`type` = 2 AND d.`ranked` = 1 AND d.`state` = 1 AND d.`season` = {}
            GROUP BY d.`winner_guid` ORDER BY wins DESC, d.`winner_guid` = {} DESC, MAX(d.`ended`), d.`winner_guid`
            LIMIT 1
        )sql";

        // first and last season, current holder
        constexpr char BLOOD_BOARD[] = R"sql(
            SELECT c.`name`, COUNT(DISTINCT IF(d.`winner_guid` = d.`challenger_guid`, d.`opponent_account`,
                d.`challenger_account`), DATE(d.`ended`)) AS wins
            FROM `esteria_duel` d JOIN `characters` c ON c.`guid` = d.`winner_guid` AND c.`deleteDate` IS NULL
            WHERE d.`type` = 2 AND d.`ranked` = 1 AND d.`state` = 1 AND d.`season` BETWEEN {} AND {}
            GROUP BY d.`winner_guid`, c.`name`
            ORDER BY wins DESC, d.`winner_guid` = {} DESC, MAX(d.`ended`), d.`winner_guid` LIMIT 10
        )sql";

        constexpr char GOLD_BOARD[] = R"sql(
            SELECT c.`name`, CAST(SUM(d.`stake`) AS UNSIGNED) AS won
            FROM `esteria_duel` d JOIN `characters` c ON c.`guid` = d.`winner_guid` AND c.`deleteDate` IS NULL
            WHERE d.`type` = 1 AND d.`ranked` = 1 AND d.`state` = 1
            GROUP BY d.`winner_guid`, c.`name` ORDER BY won DESC, d.`winner_guid` LIMIT 10
        )sql";

        // the character's guid
        constexpr char RECORD[] = R"sql(
            SELECT `type`, CAST(SUM(`winner_guid` = {0}) AS UNSIGNED), CAST(SUM(`winner_guid` <> {0}) AS UNSIGNED),
                CAST(SUM(IF(`winner_guid` = {0}, `stake`, 0)) AS UNSIGNED),
                CAST(SUM(IF(`winner_guid` <> {0}, `stake`, 0)) AS UNSIGNED)
            FROM `esteria_duel` WHERE (`challenger_guid` = {0} OR `opponent_guid` = {0}) AND `state` = 1
            GROUP BY `type` ORDER BY `type`
        )sql";

        // the character's guid
        constexpr char HISTORY[] = R"sql(
            SELECT d.`type`, CAST(IF(d.`state` = 2, 2, d.`winner_guid` = {0}) AS UNSIGNED), d.`stake`,
                COALESCE(c.`name`, '?'), CAST(UNIX_TIMESTAMP(d.`ended`) AS UNSIGNED),
                CAST(IF(d.`challenger_guid` = {0}, d.`challenger_damage`, d.`opponent_damage`) AS UNSIGNED),
                CAST(IF(d.`challenger_guid` = {0}, d.`challenger_healing`, d.`opponent_healing`) AS UNSIGNED)
            FROM `esteria_duel` d LEFT JOIN `characters` c
                ON c.`guid` = IF(d.`challenger_guid` = {0}, d.`opponent_guid`, d.`challenger_guid`)
            WHERE (d.`challenger_guid` = {0} OR d.`opponent_guid` = {0}) AND d.`state` <> 0
            ORDER BY d.`id` DESC LIMIT 25
        )sql";
    }
}

#endif

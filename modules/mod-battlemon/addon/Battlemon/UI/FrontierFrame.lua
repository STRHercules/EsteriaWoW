Battlemon = Battlemon or {}

-- BATTLE FRONTIER page: the Battle Tower (eight badges and the Champion's title; level-50 win streaks, no bag) and the
-- ranked ladder (Elo, a season a month, level 50, Species Clause). src/BattlemonFrontier.cpp.

local ui
Battlemon.state.frontier = Battlemon.state.frontier or { top = {} }

local function seasonName(season)
    local y, m = math.floor((season or 0) / 100), (season or 0) % 100
    local months = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
        "November", "December" }
    return (months[m] or "?") .. " " .. y
end

function Battlemon.RefreshFrontier()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local fr = Battlemon.state.frontier
    ui.towerInfo:SetText(fr.eligible and string.format(
        "Win streak: |cffffffff%d|r\nBest streak: |cffffffff%d|r\nBattles fought: |cffffffff%d|r\n\n"
        .. "Three of your party fight at Lv. 50 against random teams. No items. Each win pays Battlemon Points, "
        .. "more as the streak grows, with a bonus every seventh win.", fr.streak or 0, fr.best or 0, fr.battles or 0)
        or "|cffff8080Closed to you for now.|r\n\nThe Battle Tower opens to trainers with all eight badges who have "
        .. "beaten the Elite Four and the Champion.")
    Battlemon.SetButtonEnabled(ui.enter, fr.eligible)
    local played = (fr.wins or 0) + (fr.losses or 0)
    ui.rankInfo:SetText(string.format("Season: |cffffffff%s|r\nRating: |cffffffff%d|r%s\nRecord: |cffffffff%d-%d|r\n\n"
        .. "Target a player and challenge them: both teams fight at Lv. 50, one of each species.",
        seasonName(fr.season), fr.rating or 1000, (fr.rank or 0) > 0 and ("   (#" .. fr.rank .. ")") or "",
        fr.wins or 0, fr.losses or 0))
    for i, row in ipairs(ui.rows) do
        local t = fr.top[i]
        if t then
            row.place:SetText(t.place .. ".")
            row.name:SetText(t.name)
            row.rating:SetText(t.rating .. "   " .. t.wins .. "-" .. t.losses)
            row:Show()
        else
            row:Hide()
        end
    end
    ui.empty:SetText(#fr.top == 0 and (played == 0 and "No ranked battles yet this season." or "") or "")
end

function Battlemon.BuildFrontier()
    if ui then
        return ui.frame
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonFrontierFrame", 848, 552)
    local _, hint = ES.Header(f, "BATTLE FRONTIER")
    hint:SetText("Post-game battles: the Battle Tower's win streaks and the monthly ranked ladder.")
    ui = { frame = f, rows = {} }

    local tower = ES.Card(f, 400, 300, "BATTLE TOWER")
    tower:SetPoint("TOPLEFT", 18, -72)
    ui.towerInfo = ES.Text(tower, 12, ES.TEXT)
    ui.towerInfo:SetPoint("TOPLEFT", 14, -30)
    ui.towerInfo:SetWidth(372)
    ui.towerInfo:SetJustifyH("LEFT")
    ui.enter = ES.Button(tower, 240, 30, "Enter the Battle Tower", function() Battlemon.Send("TOWERSTART") end, true)
    ui.enter:SetPoint("BOTTOM", 0, 14)

    local ranked = ES.Card(f, 400, 300, "RANKED LADDER")
    ranked:SetPoint("TOPLEFT", 430, -72)
    ui.rankInfo = ES.Text(ranked, 12, ES.TEXT)
    ui.rankInfo:SetPoint("TOPLEFT", 14, -30)
    ui.rankInfo:SetWidth(372)
    ui.rankInfo:SetJustifyH("LEFT")
    local challenge = ES.Button(ranked, 240, 30, "Challenge target (ranked)", function()
        if BattlemonBattles and BattlemonBattles.Send then
            BattlemonBattles.Send("CHALLENGE\tRANKED")
        end
    end, true)
    challenge:SetPoint("BOTTOM", 0, 14)

    local top = ES.Card(f, 812, 160, "THIS SEASON'S TOP TEN")
    top:SetPoint("TOPLEFT", 18, -380)
    for i = 1, 10 do
        local row = CreateFrame("Frame", nil, top)
        row:SetSize(390, 22)
        row:SetPoint("TOPLEFT", 14 + math.floor((i - 1) / 5) * 400, -26 - ((i - 1) % 5) * 25)
        row.place = ES.Text(row, 12, ES.GOLD)
        row.place:SetPoint("LEFT", 0, 0)
        row.name = ES.Text(row, 12, ES.TEXT)
        row.name:SetPoint("LEFT", 34, 0)
        row.rating = ES.Text(row, 12, ES.MUTED)
        row.rating:SetPoint("RIGHT", -10, 0)
        row:Hide()
        ui.rows[i] = row
    end
    ui.empty = ES.Text(top, 12, ES.MUTED)
    ui.empty:SetPoint("CENTER", 0, -6)

    f:SetScript("OnShow", function()
        Battlemon.Send("FRONTIER")
        Battlemon.RefreshFrontier()
    end)
    f:Hide()
    return f
end

-- BM FRONTIER <eligible> <streak> <best> <battles> <season> <rating> <wins> <losses> <rank>; FRONTIERTOP <place>
-- <name> <rating> <wins> <losses>; FRONTIEREND.
local top = {}
Battlemon.OnNet("FRONTIER", function(a)
    local fr = Battlemon.state.frontier
    fr.eligible = a[2] == "1"
    fr.streak, fr.best, fr.battles = tonumber(a[3]) or 0, tonumber(a[4]) or 0, tonumber(a[5]) or 0
    fr.season, fr.rating = tonumber(a[6]) or 0, tonumber(a[7]) or 1000
    fr.wins, fr.losses, fr.rank = tonumber(a[8]) or 0, tonumber(a[9]) or 0, tonumber(a[10]) or 0
    top = {}
end)

Battlemon.OnNet("FRONTIERTOP", function(a)
    top[#top + 1] = { place = tonumber(a[2]) or 0, name = a[3] or "?", rating = tonumber(a[4]) or 0,
                      wins = tonumber(a[5]) or 0, losses = tonumber(a[6]) or 0 }
end)

Battlemon.OnNet("FRONTIEREND", function()
    Battlemon.state.frontier.top = top
    Battlemon.RefreshFrontier()
end)

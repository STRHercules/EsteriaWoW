Battlemon = Battlemon or {}

-- The GM panel (rail row GM PANEL, /bm admin). It exists only for accounts the server has flagged as GMs (BM GM on
-- STATUS); the server re-checks every request, so this file is convenience, never the gate. Five tabs:
--   TUNING   every live-tunable .conf option: the live value, the .conf value, LIVE when overridden, RESET
--   SPAWNS   the zone-aware spawn knobs, this zone's rule and a preview of what spawns here
--   PLAYERS  look a trainer up and heal, ready, end a battle, give points, items or Pokémon, level the party
--   WORLD    who is online and fighting, a test encounter, a server-wide announcement, shop prices, reload
--   LOG      the last changes any GM made
-- Every change is applied by the server at once and written to its audit log.

local ui
local tab = "tuning"
local optOffset = 0
local optFilter = ""

-- Spawn knobs (BattlemonSpawns): name, label, what it does.
local KNOBS = {
    { "enable", "Zone-aware spawns", "1 on, 0 off (off = the old global random pick)" },
    { "level_mode", "Level mode", "0 follow your lead, 1 zone range, 2 your level kept inside the zone range" },
    { "rarity_exponent", "Rarity strength", "0 ignore catch rate, 1 proportional, 2 rare things get very rare" },
    { "stage_step", "Stone/trade evo levels", "extra levels for evolving by stone, trade or friendship; 0 = no gate" },
    { "leak", "Off-type leak", "0-1 chance weight for a type the zone does not list; 0 keeps them out" },
    { "weight_normal", "Normal weight", "relative weight of ordinary Pokémon" },
    { "weight_starter", "Starter weight", "relative weight of starter lines" },
    { "weight_legendary", "Legendary weight", "relative weight of legendaries and mythicals" },
    { "time_rules", "Day / night", "1: species keep to their times from the games (Hoothoot at night); 0 off" },
    { "weather_boost", "Weather boost", "how much likelier a species is in a weather it is seen in (1-10)" },
    { "outbreak_every", "Outbreak every (min)", "minutes between mass outbreaks; 0 = only by .battlemon outbreak" },
    { "outbreak_minutes", "Outbreak length (min)", "how long a mass outbreak lasts" },
    { "outbreak_share", "Outbreak share (%)", "share of the zone's wild Pokémon that are the outbreak species" },
    { "outbreak_shiny_rolls", "Outbreak shiny rolls", "extra shiny chances for the outbreak species" },
}

-- Friendly names and help for the live options. An option the server sends that is not listed here still shows,
-- under its raw name.
local OPTION_TEXT = {
    ["Battlemon.Announce"] = { "Login announcement", "Tell trainers their lead and Fight timer when they log in." },
    ["Battlemon.StarterLevel"] = { "Starter level", "Level of the Pokémon a brand-new trainer receives." },
    ["Battlemon.EncounterCooldown"] = { "Fight cooldown (s)", "Seconds after a wild battle before FIGHT is ready." },
    ["Battlemon.CatchChance"] = { "Catch chance", "Base chance per throw after the foe faints (0-1)." },
    ["Battlemon.CatchThrows"] = { "Throws per catch", "Balls a trainer may throw at a fainted wild Pokémon; 0 = no limit." },
    ["Battlemon.GreatBallMult"] = { "Great Ball bonus", "Catch chance multiplier for a Great Ball." },
    ["Battlemon.UltraBallMult"] = { "Ultra Ball bonus", "Catch chance multiplier for an Ultra Ball." },
    ["Battlemon.ShinyEvery"] = { "Shiny every N fights", "Every Nth Fight is shiny; 1-in-N in the world. 0 = never." },
    ["Battlemon.PokerusOdds"] = { "Pokérus 1 in N", "Wild Pokémon carrying Pokérus. 0 turns it off." },
    ["Battlemon.WinPoints"] = { "Points per win", "Battlemon Points for winning a wild battle." },
    ["Battlemon.WinBalls"] = { "Balls per win", "Poké Balls for winning a wild battle." },
    ["Battlemon.DailyBalls"] = { "Daily balls", "Poké Balls granted on the first login of each day." },
    ["Battlemon.BagMaxStack"] = { "Bag stack cap", "Most of any one item a bag can hold." },
    ["Battlemon.TutorMoveCost"] = { "Tutor move cost", "Points to teach a TM/tutor move the first time." },
    ["Battlemon.HyperTrainLevel"] = { "Hyper Training level", "Level a Pokémon needs before a Bottle Cap works." },
    ["Battlemon.FaintReviveHours"] = { "Faint recovery (h)", "Hours until a fainted Pokémon recovers. 0 = Revives only." },
    ["Battlemon.Badges.LevelCap"] = { "Badge level cap", "Gym badges cap how far a trainer's Pokémon may go." },
    ["Battlemon.Badges.Obedience"] = { "Obedience", "Above the cap a Pokémon may disobey (on) or can't battle (off)." },
    ["Battlemon.League.CarryDamage"] = { "League carries damage", "Damage and fainting carry between League battles." },
    ["Battlemon.Trainers.RematchMinutes"] = { "Trainer rematch (min)", "Minutes before a beaten roaming trainer fights again." },
    ["Battlemon.Breeding.Enable"] = { "Day Care breeding", "Pairs at the Day Care can produce eggs." },
    ["Battlemon.Breeding.EggIntervalSeconds"] = { "Egg roll interval (s)", "Seconds between egg rolls for a pair." },
    ["Battlemon.Breeding.MaxEggs"] = { "Eggs held", "Most eggs waiting at the Day Care at once." },
    ["Battlemon.Breeding.YardsPerStep"] = { "Yards per egg step", "Yards walked, ridden or flown per egg step (1 = the games' steps)." },
    ["Battlemon.WalkFriendshipYards"] = { "Friendship walk (yd)", "Yards with a follower per friendship point; 0 off." },
    ["Battlemon.Breeding.HatchSecondsPer256StepsUnused"] = { "Hatch seconds / cycle", "Real seconds per 256-step cycle." },
    ["Battlemon.Breeding.HatchTimePercent"] = { "Hatch time %", "Scales every egg's hatch time." },
    ["Battlemon.Breeding.HatchLevel"] = { "Hatch level", "Level a hatched Pokémon starts at." },
    ["Battlemon.Follower.Enable"] = { "Followers", "A chosen Pokémon walks behind its trainer." },
    ["Battlemon.Follower.Scale"] = { "Follower size", "Fraction of the wild size (0.1-2)." },
    ["Battlemon.Follower.MaxScale"] = { "Follower max size", "A follower is never larger than this." },
    ["Battlemon.Follower.Distance"] = { "Follower distance", "Least yards between trainer and follower." },
    ["Battlemon.Follower.Angle"] = { "Follower angle", "Degrees from facing: 180 behind, 90 beside." },
    ["Battlemon.Follower.Debug"] = { "Follower debug log", "Logs every placement decision (very noisy)." },
    ["Battlemon.Trade.Enable"] = { "Trading", "Trainers can trade Pokémon one for one." },
    ["Battlemon.Trade.Remote"] = { "Remote trading", "Trade from anywhere instead of within the distance." },
    ["Battlemon.Trade.Distance"] = { "Trade distance", "Yards between traders when remote trading is off." },
    ["BattlemonOverworld.Enable"] = { "Overworld Pokémon", "Wild Pokémon roam the world as critters." },
    ["BattlemonOverworld.MorphCritters"] = { "Morph critters", "Turn ordinary critters into Pokémon." },
    ["BattlemonOverworld.RefreshMin"] = { "Respawn min (s)", "Shortest time before a roaming Pokémon changes." },
    ["BattlemonOverworld.RefreshMax"] = { "Respawn max (s)", "Longest time before a roaming Pokémon changes." },
    ["BattlemonOverworld.Scale"] = { "Overworld size", "Base size of roaming Pokémon." },
    ["BattlemonOverworld.ScaleMin"] = { "Overworld size min", "Smallest size after height scaling." },
    ["BattlemonOverworld.ScaleMax"] = { "Overworld size max", "Largest size after height scaling." },
    ["BattlemonOverworld.Hover"] = { "Overworld hover", "Extra height above the ground." },
    ["BattlemonBattles.EnableDuels"] = { "Player duels", "Trainers can challenge each other." },
    ["BattlemonBattles.EnableBotDuels"] = { "Bot duels", "Trainers can challenge playerbots." },
    ["BattlemonBattles.GenerateBotTeams"] = { "Generated bot teams", "Bots without Pokémon get a generated team." },
    ["BattlemonBattles.AllowClassic"] = { "Classic wild UI", "Players may pick the classic wild battle screen." },
    ["BattlemonBattles.NativeSpellVisuals"] = { "Native spell visuals", "Moves play WoW spell effects in duels." },
    ["BattlemonBattles.TeamSize"] = { "Duel team size", "Pokémon each side brings to a duel." },
    ["BattlemonBattles.TurnSeconds"] = { "Duel turn timer (s)", "Seconds to choose an action in a duel." },
    ["BattlemonBattles.InviteSeconds"] = { "Duel invite timeout", "Seconds an invitation stays open." },
    ["BattlemonBattles.BotThinkMilliseconds"] = { "Bot think time (ms)", "How long a bot takes to choose." },
    ["BattlemonBattles.MaxDistance"] = { "Duel distance", "Yards between duelists." },
}

local GROUPS = {
    { "Battlemon.Breeding.", "Breeding" }, { "Battlemon.Follower.", "Follower" }, { "Battlemon.Trade.", "Trade" },
    { "BattlemonOverworld.", "Overworld" }, { "BattlemonBattles.", "Duels" }, { "Battlemon.", "Core" },
}

local function groupOf(name)
    for _, g in ipairs(GROUPS) do
        if string.sub(name, 1, #g[1]) == g[1] then
            return g[2]
        end
    end
    return "Other"
end

local function clean(text)
    return (string.gsub(text or "", "[\t\r\n]", ""))
end

local function send(verb, ...)
    local parts = { verb, ... }
    for i = 2, #parts do
        parts[i] = clean(tostring(parts[i]))
    end
    Battlemon.Send("ADMIN", table.concat(parts, "\t"))
end

local function admin()
    Battlemon.state.admin = Battlemon.state.admin or { settings = {} }
    return Battlemon.state.admin
end

local OPT_ROW = 30
local OPT_VISIBLE = 13

-- The options matching the filter, in the order the server sent them (which keeps the groups together).
local function optionList()
    local opts = admin().opts
    if not opts then
        return {}
    end
    local needle = string.lower(optFilter)
    local out = {}
    for _, name in ipairs(opts.list) do
        local text = OPTION_TEXT[name]
        local hay = string.lower(name .. " " .. (text and text[1] or "") .. " " .. groupOf(name))
        if needle == "" or string.find(hay, needle, 1, true) then
            table.insert(out, name)
        end
    end
    return out
end

-- ------------------------------------------------------------------------------------------------------------
-- painting
-- ------------------------------------------------------------------------------------------------------------

local function paintTuning()
    local ES = Battlemon.ES
    local p = ui.pages.tuning
    local opts = admin().opts
    local list = optionList()
    optOffset = math.max(0, math.min(optOffset, #list - OPT_VISIBLE))
    local overridden = 0
    for _, name in ipairs(opts and opts.list or {}) do
        if opts.byName[name].live then overridden = overridden + 1 end
    end
    p.count:SetText(opts and string.format("%d options, %d changed live%s", #opts.list, overridden,
        #list > OPT_VISIBLE and string.format("   ·   %d-%d of %d (scroll)", optOffset + 1,
            math.min(#list, optOffset + OPT_VISIBLE), #list) or "") or "Loading options...")
    for i = 1, OPT_VISIBLE do
        local row = p.rows[i]
        local name = list[optOffset + i]
        local o = name and opts.byName[name]
        row.option = name
        if o then
            row:Show()
            local text = OPTION_TEXT[name]
            row.group:SetText(groupOf(name))
            row.label:SetText(text and text[1] or name)
            row.conf:SetText(".conf " .. o.conf)
            if o.kind == "b" then
                row.box:Hide()
                row.toggle:Show()
                local on = o.value == "1" or o.value == "true"
                row.toggle.text:SetText(on and "ON" or "OFF")
                ES.Tint(row.toggle.lines, on and ES.GOOD or ES.GOLD_DIM, 1)
            else
                row.toggle:Hide()
                row.box:Show()
                if not row.box:HasFocus() then
                    row.box:SetText(o.value)
                end
            end
            if o.live then row.live:Show() else row.live:Hide() end
            Battlemon.SetButtonEnabled(row.reset, o.live)
            Battlemon.Fill(row.stripe, o.live and ES.GOLD[1] or ES.GOLD_DIM[1], o.live and ES.GOLD[2] or ES.GOLD_DIM[2],
                o.live and ES.GOLD[3] or ES.GOLD_DIM[3], o.live and 1 or 0.4)
        else
            row:Hide()
        end
    end
end

local function paintSpawns()
    local p = ui.pages.spawns
    local a = admin()
    for _, knob in ipairs(KNOBS) do
        local box = p.boxes[knob[1]]
        -- Do not overwrite a value that is being typed.
        if box and not box:HasFocus() then
            box:SetText(a.settings[knob[1]] or "")
        end
    end
    local zone = a.zone
    if zone then
        local name = (GetRealZoneText and GetRealZoneText()) or ""
        p.zoneTitle:SetText(string.format("This zone: %s (id %d)%s", name, zone.id,
            zone.min > 0 and "" or "  |cffd0a050no rule yet: spawns as before|r"))
        if not p.minBox:HasFocus() then p.minBox:SetText(zone.min > 0 and tostring(zone.min) or "") end
        if not p.maxBox:HasFocus() then p.maxBox:SetText(zone.max > 0 and tostring(zone.max) or "") end
        if not p.typesBox:HasFocus() then p.typesBox:SetText(zone.types or "") end
    end
    local odds = a.odds
    if odds then
        local lines = { string.format("Likeliest wild Pokémon here at level %d:", odds.level) }
        -- The server sends twelve; eight fit under the zone controls.
        for i = 1, math.min(8, #odds.list) do
            lines[#lines + 1] = string.format("%2d. %s  %.1f%%", i, odds.list[i].name, odds.list[i].pct)
        end
        p.odds:SetText(table.concat(lines, "\n"))
    else
        p.odds:SetText("Press PREVIEW to see what would spawn here.")
    end
end

local function badgeCount(mask)
    local n = 0
    for gym = 0, 7 do
        if math.floor(mask / (2 ^ gym)) % 2 == 1 then n = n + 1 end
    end
    return n
end

local function paintPlayers()
    local p = ui.pages.players
    local who = admin().player
    if not who then
        p.card.name:SetText("No trainer looked up")
        p.card.info:SetText("Type a name (or press ME / TARGET) and LOOK UP. Every action below works on that trainer.")
        return
    end
    p.card.name:SetText(string.format("%s   |cff9a9990Lv.%d%s|r", who.name, who.level,
        who.sec >= 2 and "   GM " .. who.sec or ""))
    p.card.info:SetText(string.format(
        "Points |cffffffff%d|r    Poké Balls |cffffffff%d|r    Pokémon owned |cffffffff%d|r\n"
        .. "Lead |cffffffff%s|r    Zone |cffffffff%s|r    Badges |cffffffff%d/8|r (cap %d)\n%s    %s",
        who.points, who.balls, who.owned, who.lead, who.zone, badgeCount(who.badges or 0), who.cap or 100,
        who.fighting and "|cffff8060In a wild battle|r" or "|cff8cd980Not in a battle|r",
        who.readyIn > 0 and string.format("Fight ready in %dm %02ds", math.floor(who.readyIn / 60), who.readyIn % 60)
            or "Fight ready"))
end

local function paintWorld()
    local p = ui.pages.world
    local live = admin().live
    if live then
        p.stats:SetText(string.format("Online |cffffffff%d|r    Bots |cffffffff%d|r    Wild battles |cffffffff%d|r"
            .. "    Catalog |cffffffff%d|r species / |cffffffff%d|r forms", live.online, live.bots, live.battles,
            live.species, live.forms))
    else
        p.stats:SetText("Press REFRESH for live numbers.")
    end
    local lines = {}
    for i, w in ipairs(admin().who or {}) do
        lines[i] = string.format("%s%-14s|r  Lv.%-3d  %s", w.fighting and "|cffff8060" or "|cffffffff", w.name, w.level,
            w.zone)
    end
    p.who:SetText(#lines > 0 and table.concat(lines, "\n") or "")
end

local function paintLog()
    local p = ui.pages.log
    local lines = {}
    for i, e in ipairs(admin().log or {}) do
        local when = date and date("%m-%d %H:%M", e.at) or tostring(e.at)
        lines[i] = string.format("|cff9a9990%s|r  |cffe8c46b%s|r  %s", when, e.gm, e.action)
    end
    p.text:SetText(#lines > 0 and table.concat(lines, "\n") or "No GM changes recorded yet.")
end

function Battlemon.RefreshAdmin()
    if not ui or not ui.frame:IsShown() then
        return
    end
    paintTuning()
    paintSpawns()
    paintPlayers()
    paintWorld()
    paintLog()
end

-- What each tab asks the server for when it opens.
local TAB_REQUEST = { tuning = "OPTS", spawns = "SPAWN", world = "LIVE", log = "LOG" }

local function showTab(name)
    tab = name
    for key, page in pairs(ui.pages) do
        if key == name then page:Show() else page:Hide() end
    end
    for key, btn in pairs(ui.tabs) do
        btn:SetActive(key == name)
    end
    Battlemon.ES.FadeIn("bm-admin-tab", ui.pages[name], 0.16)
    if name == "log" then
        admin().log = {}
    end
    if TAB_REQUEST[name] then
        send("GET", TAB_REQUEST[name])
    end
    Battlemon.RefreshAdmin()
end

-- ------------------------------------------------------------------------------------------------------------
-- building
-- ------------------------------------------------------------------------------------------------------------

local function label(parent, text, x, y, size, color)
    local ES = Battlemon.ES
    local fs = ES.Text(parent, size or 11, color or ES.MUTED)
    fs:SetPoint("TOPLEFT", x, y)
    fs:SetJustifyH("LEFT")
    fs:SetText(text)
    return fs
end

local function buildTuning(parent)
    local ES = Battlemon.ES
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()
    p.search = ES.EditBox(p, 260, 26, "BattlemonAdmin_optSearch", "Filter options")
    p.search:SetPoint("TOPLEFT", 0, 0)
    p.search:SetScript("OnTextChanged", function(self)
        self.bmSync(self)
        optFilter = self:GetText() or ""
        optOffset = 0
        Battlemon.RefreshAdmin()
    end)
    p.count = label(p, "", 272, -7, 11)
    p.list = ES.Card(p, 816, OPT_VISIBLE * OPT_ROW + 8)
    p.list:SetPoint("TOPLEFT", 0, -34)
    p.list:EnableMouseWheel(true)
    p.list:SetScript("OnMouseWheel", function(_, delta)
        optOffset = optOffset - delta * 3
        Battlemon.RefreshAdmin()
    end)
    p.rows = {}
    for i = 1, OPT_VISIBLE do
        local row = CreateFrame("Frame", nil, p.list)
        row:SetSize(804, OPT_ROW - 3)
        row:SetPoint("TOPLEFT", 6, -(4 + (i - 1) * OPT_ROW))
        row:EnableMouse(true)
        row.bg = ES.Solid(row, "BACKGROUND", ES.INK, 1)
        row.bg:SetAllPoints()
        row.stripe = ES.Stripe(row)
        row.group = ES.Text(row, 10, ES.GOLD)
        row.group:SetPoint("LEFT", 12, 0)
        row.label = ES.Text(row, 12, ES.TEXT)
        row.label:SetPoint("LEFT", 90, 0)
        row.label:SetWidth(240)
        row.label:SetJustifyH("LEFT")
        row.box = ES.EditBox(row, 110, 22)
        row.box:SetPoint("LEFT", 340, 0)
        row.box:SetMaxLetters(16)
        row.box:SetScript("OnEnterPressed", function(self)
            self:ClearFocus()
            if row.option then
                send("OPT", row.option, self:GetText())
            end
        end)
        row.box:SetScript("OnEscapePressed", function(self)
            self:ClearFocus()
            Battlemon.RefreshAdmin()
        end)
        row.toggle = ES.Button(row, 110, 22, "OFF", function()
            local o = row.option and admin().opts.byName[row.option]
            if o then
                send("OPT", row.option, (o.value == "1" or o.value == "true") and "0" or "1")
            end
        end)
        row.toggle:SetPoint("LEFT", 340, 0)
        row.toggle:Hide()
        row.conf = ES.Text(row, 11, ES.MUTED)
        row.conf:SetPoint("LEFT", 466, 0)
        row.live = ES.Text(row, 10, ES.GOLD)
        row.live:SetPoint("LEFT", 600, 0)
        row.live:SetText("LIVE")
        row.reset = ES.Button(row, 80, 22, "RESET", function()
            if row.option then
                send("OPTRESET", row.option)
            end
        end)
        row.reset:SetPoint("RIGHT", -6, 0)
        row:SetScript("OnEnter", function(self)
            local o = self.option and admin().opts.byName[self.option]
            if not o or not GameTooltip then return end
            local text = OPTION_TEXT[self.option]
            GameTooltip:SetOwner(self, "ANCHOR_TOPLEFT")
            GameTooltip:SetText(text and text[1] or self.option, 1, 0.82, 0)
            if text then GameTooltip:AddLine(text[2], 1, 1, 1, true) end
            GameTooltip:AddLine(string.format("%s   range %s to %s", self.option, tostring(o.lo), tostring(o.hi)),
                0.6, 0.6, 0.6)
            GameTooltip:Show()
        end)
        row:SetScript("OnLeave", function() if GameTooltip then GameTooltip:Hide() end end)
        p.rows[i] = row
    end
    label(p, "Enter saves a value; it applies at once and survives restarts. RESET returns to the .conf value.",
        0, -(42 + OPT_VISIBLE * OPT_ROW), 11)
    return p
end

local function buildSpawns(parent)
    local ES = Battlemon.ES
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()
    local ROW = 26
    -- Two columns of knobs; what each does shows when hovering its box.
    local PER_COLUMN = math.ceil(#KNOBS / 2)
    p.boxes = {}
    for i, knob in ipairs(KNOBS) do
        local x = i > PER_COLUMN and 410 or 0
        local y = -((i - 1) % PER_COLUMN) * ROW
        local name = label(p, knob[2], x, y - 6, 12, ES.TEXT)
        name:SetWidth(170)
        local box = ES.EditBox(p, 70, 22, "BattlemonAdmin_" .. knob[1])
        box:SetPoint("TOPLEFT", x + 180, y)
        box:SetMaxLetters(8)
        box:SetScript("OnEnterPressed", function(self)
            self:ClearFocus()
            send("SET", knob[1], self:GetText())
        end)
        box:SetScript("OnEscapePressed", function(self)
            self:ClearFocus()
            Battlemon.RefreshAdmin()
        end)
        p.boxes[knob[1]] = box
        box:HookScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine(knob[2], 1, 0.82, 0)
            GameTooltip:AddLine(knob[3], 1, 1, 1, true)
            GameTooltip:Show()
        end)
        box:HookScript("OnLeave", function() GameTooltip:Hide() end)
    end
    local applyAll = ES.Button(p, 150, 26, "APPLY ALL", function()
        local a = admin()
        for _, knob in ipairs(KNOBS) do
            local text = clean(p.boxes[knob[1]]:GetText())
            if text ~= (a.settings[knob[1]] or "") then
                send("SET", knob[1], text)
            end
        end
    end, true)
    applyAll:SetPoint("TOPLEFT", 0, -(PER_COLUMN * ROW + 2))
    label(p, "Hover a box for what it does.", 160, -(PER_COLUMN * ROW + 8), 11)

    local zoneY = -(PER_COLUMN * ROW + 44)
    p.zoneTitle = label(p, "", 0, zoneY, 13, ES.GOLD)
    label(p, "Levels", 0, zoneY - 28, 12, ES.TEXT)
    p.minBox = ES.EditBox(p, 44, 22, "BattlemonAdmin_zoneMin")
    p.minBox:SetPoint("TOPLEFT", 56, zoneY - 22)
    p.minBox:SetMaxLetters(3)
    label(p, "to", 108, zoneY - 28, 12, ES.TEXT)
    p.maxBox = ES.EditBox(p, 44, 22, "BattlemonAdmin_zoneMax")
    p.maxBox:SetPoint("TOPLEFT", 128, zoneY - 22)
    p.maxBox:SetMaxLetters(3)
    label(p, "Types", 190, zoneY - 28, 12, ES.TEXT)
    p.typesBox = ES.EditBox(p, 420, 22, "BattlemonAdmin_zoneTypes")
    p.typesBox:SetPoint("TOPLEFT", 236, zoneY - 22)
    p.typesBox:SetMaxLetters(200)
    label(p, "TYPE:weight pairs, e.g. GRASS:3,BUG:2,NORMAL:1. A type not listed uses the off-type leak.",
        236, zoneY - 50, 11)
    local saveZone = ES.Button(p, 150, 26, "SAVE ZONE", function()
        send("ZONE", p.minBox:GetText(), p.maxBox:GetText(), p.typesBox:GetText())
    end, true)
    saveZone:SetPoint("TOPLEFT", 0, zoneY - 72)
    local preview = ES.Button(p, 150, 26, "PREVIEW", function()
        send("PREVIEW")
    end)
    preview:SetPoint("LEFT", saveZone, "RIGHT", 8, 0)
    local refresh = ES.Button(p, 110, 26, "REFRESH", function()
        send("GET")
    end)
    refresh:SetPoint("LEFT", preview, "RIGHT", 8, 0)
    p.odds = ES.Text(p, 11, ES.TEXT)
    p.odds:SetPoint("TOPLEFT", 440, zoneY - 76)
    p.odds:SetWidth(376)
    p.odds:SetJustifyH("LEFT")
    p.odds:SetJustifyV("TOP")
    return p
end

-- A labelled action card for the players and world tabs: a caption, some boxes and the button that sends them.
local function actionCard(parent, caption, x, y, w, h)
    local c = Battlemon.ES.Card(parent, w, h, caption)
    c:SetPoint("TOPLEFT", x, y)
    return c
end

local function buildPlayers(parent)
    local ES = Battlemon.ES
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()
    local function target()
        return clean(p.name:GetText())
    end

    p.name = ES.EditBox(p, 220, 26, "BattlemonAdmin_player", "Trainer name")
    p.name:SetPoint("TOPLEFT", 0, 0)
    p.name:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    p.name:SetScript("OnEnterPressed", function(self)
        self:ClearFocus()
        send("LOOKUP", target())
    end)
    local me = ES.Button(p, 60, 26, "ME", function()
        p.name:SetText(UnitName and UnitName("player") or "")
        send("LOOKUP", ".")
    end)
    me:SetPoint("LEFT", p.name, "RIGHT", 6, 0)
    local tgt = ES.Button(p, 80, 26, "TARGET", function()
        local name = UnitName and UnitIsPlayer and UnitIsPlayer("target") and UnitName("target")
        if name then
            p.name:SetText(name)
            send("LOOKUP", name)
        else
            Battlemon.Print("Target a player first.")
        end
    end)
    tgt:SetPoint("LEFT", me, "RIGHT", 6, 0)
    local look = ES.Button(p, 100, 26, "LOOK UP", function() send("LOOKUP", target()) end, true)
    look:SetPoint("LEFT", tgt, "RIGHT", 6, 0)

    p.card = ES.Card(p, 816, 84, "TRAINER")
    p.card:SetPoint("TOPLEFT", 0, -34)
    p.card.name = ES.Text(p.card, 15, ES.TEXT)
    p.card.name:SetPoint("TOPLEFT", 12, -24)
    p.card.info = ES.Text(p.card, 11, ES.MUTED)
    p.card.info:SetPoint("TOPLEFT", 12, -44)
    p.card.info:SetWidth(790)
    p.card.info:SetJustifyH("LEFT")

    -- Care: one click each.
    local care = actionCard(p, "CARE", 0, -128, 268, 96)
    local heal = ES.Button(care, 120, 28, "HEAL ALL", function() send("HEAL", target()) end)
    heal:SetPoint("TOPLEFT", 10, -26)
    local ready = ES.Button(care, 120, 28, "READY NOW", function() send("READY", target()) end)
    ready:SetPoint("TOPLEFT", 138, -26)
    local stop = ES.Button(care, 248, 28, "END WILD BATTLE", function() send("ENDBATTLE", target()) end)
    stop:SetPoint("TOPLEFT", 10, -60)

    local pts = actionCard(p, "POINTS  (negative takes)", 274, -128, 268, 96)
    p.points = ES.EditBox(pts, 120, 26, "BattlemonAdmin_points", "e.g. 500")
    p.points:SetPoint("TOPLEFT", 10, -28)
    p.points:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    local givePts = ES.Button(pts, 116, 26, "GIVE POINTS", function()
        send("POINTS", target(), p.points:GetText())
    end, true)
    givePts:SetPoint("TOPLEFT", 140, -28)
    for i, amount in ipairs({ 100, 1000, 10000 }) do
        local b = ES.Button(pts, 76, 22, "+" .. amount, function() send("POINTS", target(), amount) end)
        b:SetPoint("TOPLEFT", 10 + (i - 1) * 84, -62)
    end

    local lvl = actionCard(p, "PARTY LEVEL", 548, -128, 268, 96)
    p.level = ES.EditBox(lvl, 80, 26, "BattlemonAdmin_level", "1-100")
    p.level:SetPoint("TOPLEFT", 10, -28)
    p.level:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    local setLvl = ES.Button(lvl, 150, 26, "SET PARTY LEVEL", function()
        send("LEVEL", target(), p.level:GetText())
    end, true)
    setLvl:SetPoint("TOPLEFT", 100, -28)
    label(lvl, "Moves stay as they are.", 10, -64, 11)

    local items = actionCard(p, "ITEMS  (internal name, e.g. RARECANDY; negative takes)", 0, -232, 404, 96)
    p.item = ES.EditBox(items, 200, 26, "BattlemonAdmin_item", "Item")
    p.item:SetPoint("TOPLEFT", 10, -28)
    p.item:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    p.qty = ES.EditBox(items, 60, 26, "BattlemonAdmin_qty", "Qty")
    p.qty:SetPoint("TOPLEFT", 218, -28)
    p.qty:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    local giveItem = ES.Button(items, 108, 26, "GIVE ITEM", function()
        send("ITEM", target(), string.upper(clean(p.item:GetText())), p.qty:GetText() ~= "" and p.qty:GetText() or "1")
    end, true)
    giveItem:SetPoint("TOPLEFT", 286, -28)
    for i, item in ipairs({ "POKEBALL", "ULTRABALL", "MASTERBALL", "REVIVE" }) do
        local b = ES.Button(items, 92, 22, item == "MASTERBALL" and "MASTER" or item, function()
            send("ITEM", target(), item, item == "MASTERBALL" and 1 or 10)
        end)
        b:SetPoint("TOPLEFT", 10 + (i - 1) * 98, -62)
    end

    local mons = actionCard(p, "GIVE POKéMON  (name, Dex number or #formId)", 412, -232, 404, 96)
    p.species = ES.EditBox(mons, 180, 26, "BattlemonAdmin_species", "Species")
    p.species:SetPoint("TOPLEFT", 10, -28)
    p.species:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    p.monLevel = ES.EditBox(mons, 56, 26, "BattlemonAdmin_monLevel", "Lv")
    p.monLevel:SetPoint("TOPLEFT", 196, -28)
    p.monLevel:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    p.shiny = false
    local shiny
    shiny = ES.Button(mons, 70, 26, "SHINY", function()
        p.shiny = not p.shiny
        ES.Tint(shiny.lines, p.shiny and ES.GOLD or ES.GOLD_DIM, 1)
        shiny.text:SetTextColor(p.shiny and ES.GOLD[1] or ES.TEXT[1], p.shiny and ES.GOLD[2] or ES.TEXT[2],
            p.shiny and ES.GOLD[3] or ES.TEXT[3])
    end)
    shiny:SetPoint("TOPLEFT", 258, -28)
    local giveMon = ES.Button(mons, 384, 26, "GIVE POKéMON", function()
        send("MON", target(), p.species:GetText(), p.monLevel:GetText(), p.shiny and "1" or "0")
    end, true)
    giveMon:SetPoint("TOPLEFT", 10, -60)

    local badges = actionCard(p, "GYM BADGES  (1-8 in order; each raises the trainer's level cap)", 0, -336, 816, 60)
    p.badge = ES.EditBox(badges, 60, 26, "BattlemonAdmin_badge", "Gym")
    p.badge:SetPoint("TOPLEFT", 10, -26)
    p.badge:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    local grant = ES.Button(badges, 110, 26, "GRANT BADGE", function()
        send("BADGE", target(), p.badge:GetText(), "1")
    end, true)
    grant:SetPoint("TOPLEFT", 78, -26)
    local take = ES.Button(badges, 110, 26, "TAKE BADGE", function()
        send("BADGE", target(), p.badge:GetText(), "0")
    end)
    take:SetPoint("TOPLEFT", 196, -26)
    local all = ES.Button(badges, 130, 26, "GRANT ALL 8", function()
        for gym = 1, 8 do
            send("BADGE", target(), gym, "1")
        end
    end)
    all:SetPoint("TOPLEFT", 314, -26)
    local clear = ES.Button(badges, 130, 26, "CLEAR BADGES", function()
        send("BADGE", target(), 0, "0")
    end)
    clear:SetPoint("TOPLEFT", 452, -26)
    -- The rival normally turns up after each new badge; this calls it over now to test its team.
    local rival = ES.Button(badges, 130, 26, "SUMMON RIVAL", function()
        send("RIVAL", target())
    end)
    rival:SetPoint("TOPLEFT", 590, -26)

    label(p, "Every action is applied at once, told to the trainer when it affects them, and written to the LOG.",
        0, -404, 11)
    return p
end

local function buildWorld(parent)
    local ES = Battlemon.ES
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()

    local live = actionCard(p, "LIVE", 0, 0, 404, 330)
    p.stats = ES.Text(live, 11, ES.TEXT)
    p.stats:SetPoint("TOPLEFT", 10, -26)
    p.stats:SetWidth(384)
    p.stats:SetJustifyH("LEFT")
    p.who = ES.Text(live, 11, ES.TEXT, "OVERLAY")
    p.who:SetFont("Fonts\\ARIALN.TTF", 12, "")
    p.who:SetPoint("TOPLEFT", 10, -58)
    p.who:SetWidth(384)
    p.who:SetJustifyH("LEFT")
    p.who:SetJustifyV("TOP")
    local refresh = ES.Button(live, 100, 22, "REFRESH", function() send("GET", "LIVE") end)
    refresh:SetPoint("TOPRIGHT", -6, -3)
    refresh.text:SetFont(ES.FONT, 10, "")
    label(live, "Orange trainers are in a wild battle.", 10, -306, 10)

    local wild = actionCard(p, "TEST ENCOUNTER  (for you, no cooldown)", 412, 0, 404, 70)
    p.wildSpecies = ES.EditBox(wild, 200, 26, "BattlemonAdmin_wild", "Species, Dex no. or #form")
    p.wildSpecies:SetPoint("TOPLEFT", 10, -30)
    p.wildSpecies:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    p.wildShiny = false
    local wildShiny
    wildShiny = ES.Button(wild, 70, 26, "SHINY", function()
        p.wildShiny = not p.wildShiny
        ES.Tint(wildShiny.lines, p.wildShiny and ES.GOLD or ES.GOLD_DIM, 1)
    end)
    wildShiny:SetPoint("TOPLEFT", 216, -30)
    local start = ES.Button(wild, 100, 26, "START", function()
        send("WILD", p.wildSpecies:GetText(), p.wildShiny and "1" or "0")
    end, true)
    start:SetPoint("TOPLEFT", 292, -30)

    local ann = actionCard(p, "ANNOUNCE  (server-wide)", 412, -78, 404, 70)
    p.announce = ES.EditBox(ann, 280, 26, "BattlemonAdmin_announce", "Message to every player")
    p.announce:SetPoint("TOPLEFT", 10, -30)
    p.announce:SetMaxLetters(200)
    p.announce:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    local say = ES.Button(ann, 96, 26, "SEND", function()
        send("ANNOUNCE", p.announce:GetText())
        p.announce:SetText("")
    end, true)
    say:SetPoint("TOPLEFT", 298, -30)

    local shop = actionCard(p, "SHOP PRICE  (points; 0 takes it off the shelf)", 412, -156, 404, 70)
    p.priceItem = ES.EditBox(shop, 200, 26, "BattlemonAdmin_priceItem", "Item, e.g. RARECANDY")
    p.priceItem:SetPoint("TOPLEFT", 10, -30)
    p.priceItem:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    p.priceCost = ES.EditBox(shop, 76, 26, "BattlemonAdmin_priceCost", "Cost")
    p.priceCost:SetPoint("TOPLEFT", 216, -30)
    p.priceCost:SetScript("OnTextChanged", function(self) self.bmSync(self) end)
    local setPrice = ES.Button(shop, 96, 26, "SET PRICE", function()
        send("PRICE", string.upper(clean(p.priceItem:GetText())), p.priceCost:GetText())
    end, true)
    setPrice:SetPoint("TOPLEFT", 298, -30)

    local sys = actionCard(p, "SYSTEM", 412, -234, 404, 96)
    local reload = ES.Button(sys, 180, 28, "RELOAD CATALOG", function() send("RELOAD") end)
    reload:SetPoint("TOPLEFT", 10, -28)
    label(sys, "Re-reads the config and the world catalog (administrator accounts only). Live option overrides "
        .. "are kept.", 10, -62, 10):SetWidth(384)
    return p
end

local function buildLog(parent)
    local ES = Battlemon.ES
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()
    local card = ES.Card(p, 816, 380, "RECENT GM CHANGES")
    card:SetPoint("TOPLEFT", 0, 0)
    p.text = ES.Text(card, 12, ES.TEXT)
    p.text:SetPoint("TOPLEFT", 12, -28)
    p.text:SetWidth(792)
    p.text:SetJustifyH("LEFT")
    p.text:SetJustifyV("TOP")
    local refresh = ES.Button(card, 100, 22, "REFRESH", function()
        admin().log = {}
        send("GET", "LOG")
    end)
    refresh:SetPoint("TOPRIGHT", -6, -3)
    refresh.text:SetFont(ES.FONT, 10, "")
    return p
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonAdminFrame", 848, 552)
    local _, hint = ES.Header(f, "GM PANEL")
    hint:SetText("Live server controls for Game Masters. Changes apply immediately and are logged.")

    local tabsBar = CreateFrame("Frame", nil, f)
    tabsBar:SetSize(816, 28)
    tabsBar:SetPoint("TOPLEFT", 16, -64)
    local body = CreateFrame("Frame", nil, f)
    body:SetSize(816, 446)
    body:SetPoint("TOPLEFT", 16, -100)

    local pages = { tuning = buildTuning(body), spawns = buildSpawns(body), players = buildPlayers(body),
                    world = buildWorld(body), log = buildLog(body) }
    local tabs = {}
    for i, key in ipairs({ "tuning", "spawns", "players", "world", "log" }) do
        local b = ES.Button(tabsBar, 156, 28, string.upper(key), function() showTab(key) end)
        b:SetPoint("TOPLEFT", (i - 1) * 165, 0)
        b.SetActive = function(self, on)
            local fill = on and { 0.16, 0.12, 0.05 } or ES.PANEL
            Battlemon.Fill(self.bg, fill[1], fill[2], fill[3], 1)
            local c = on and ES.GOLD or ES.TEXT
            self.text:SetTextColor(c[1], c[2], c[3])
            ES.Tint(self.lines, on and ES.GOLD or ES.GOLD_DIM, 1)
        end
        tabs[key] = b
    end
    ui = { frame = f, pages = pages, tabs = tabs }

    f:SetScript("OnShow", function()
        -- The spawn page's state is what the server sends for a bare GET, as before; the tab asks for its own.
        send("GET")
        showTab(tab)
    end)
    f:Hide()
    return ui
end

function Battlemon.BuildAdmin()
    return build().frame
end

-- /bm admin and the rail row. A no-op for an account the server has not flagged as a GM.
function Battlemon.ShowAdmin()
    if not Battlemon.state.gm then
        return false
    end
    Battlemon.OpenPanel("admin")
    return true
end

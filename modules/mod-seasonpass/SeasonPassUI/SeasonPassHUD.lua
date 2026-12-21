-- SeasonPassHUD v4 — Saisonleiste + Minimap-Knopf + the window's strings (English only).

-- ===========================================================================
--  Lokalisierung (von SeasonPass.lua mitbenutzt)
-- ===========================================================================
BP_LOCALE = {
    en = {
        tab1 = "Rewards", tab2 = "Weekly Goals",
        tab4 = "Hero Sets", tab5 = "Events", tab6 = "Achievements",
        title = "Dream Path — Season %d",
        claim = "Claim rewards", claimN = "Claim rewards (%d)",
        claimed_all = "All claimed", page = "Page %d / %d",
        weekly_head = "Weekly Goals",
        weekly_sub = "Three rotating goals — new ones every Thursday. Progress counts automatically.",
        weekly_nodata = "(No data yet — sync incoming)",
        done_excl = "Done!",
        reroll_tip = "Dream swap: reroll this goal (once per week)",
        set_head = "Hero Sets",
        set_sub = "Every fifth Hero tier gives a Dreamforged Sigil: trade it for any piece, in any order, until you "
            .. "own all four sets. Heirlooms: wear them from level 1, their stats grow with you to level 80.",
        set_sigils = "Dreamforged Sigils: %d",
        set_owned = "Owned", set_claim = "Click: claim for 1 Sigil", set_need = "Needs a Dreamforged Sigil",
        ev_head = "Live Events",
        ev_zone = "Event zone (double points)", ev_bounty = "Bounty of the day",
        ev_dungeon = "Dungeon of the week", ev_boss = "Season world boss",
        ev_mutator = "Weekly mutator", ev_storm = "Dream storm",
        dungeon_done = "[done]", dungeon_hint = "(boss kill = bonus points)",
        boss_none = "All is quiet for now ...", boss_active = "ACTIVE NOW: %s!",
        storm_on = "RAGING NOW — triple points!", storm_off = "will gather eventually — keep watch ...",
        ev_chests = "Dream Crates (endgame)",
        chest_on = "ACTIVE: enemies drop Dream Crates!",
        chest_off = "at max tier enemies drop Dream Crates",
        info_welcome = "Welcome package (automatic on first login):",
        tab7 = "Character",
        tab9 = "Shop",
        fish_head = "Fishing contract (daily):",
        fish_text = "Catch %dx %s",
        char_played = "Time played",
        char_gold = "Gold",
        char_stats = "Attributes",
        char_season = "Season statistics",
        stat1 = "Strength", stat2 = "Agility", stat3 = "Stamina", stat4 = "Intellect", stat5 = "Spirit",
        char_ap = "Attack power", char_crit = "Critical strike chance", char_scrit = "Spell crit chance",
        cs_points = "Total points", cs_tier = "Dream Path tier", cs_prestige = "Prestige",
        cs_streak = "Login streak (days)", cs_crates = "Dream Crates collected",
        cs_boss = "Season world bosses", cs_bounty = "Bounties", cs_rare = "Rare enemies",
        cs_duel = "Duel wins", cs_weekly = "Weekly goals", cs_dungeon = "Dungeons of the week",
        cs_disc = "Lost places", cs_supply = "Deliveries",
        fish_bonus = "+ Dream Crate!",
        tab11 = "Prestige",
        pg_head = "Dream Forge — your prestige path",
        pg_sub = "Prestige %d / %d   —   Free points: |cff00FF00%d|r",
        pg_disabled_head = "Dream Forge disabled",
        pg_disabled_sub = "Paragon progress is disabled for this season.",
        pg_info = "Every prestige = 2 points, gold and +3%% experience. BUT: enemies gain +%d%% damage and health per prestige — forge yourself stronger!",
        pg_reset = "Reset points",
        pg_reset_confirm = "Reset all Dream Forge points and redistribute?",
        pg_pts = "%d / %d points",
        pg_eff = "current: |cff00FF00+%d%%|r",
        pg_stat1 = "Might", pg_desc1 = "+%d%% melee damage per point",
        pg_stat2 = "Sorcery", pg_desc2 = "+%d%% spell damage per point",
        pg_stat3 = "Devastation", pg_desc3 = "+%d%% area (AoE) damage per point",
        pg_stat4 = "Toxins", pg_desc4 = "+%d%% poison & DoT damage per point",
        pg_stat5 = "Vitality", pg_desc5 = "+%d%% maximum health per point",
        pg_stat6 = "Soul Power", pg_desc6 = "+%d%% maximum mana per point",
        pg_stat7 = "Healing Arts", pg_desc7 = "+%d%% healing done per point",
        pg_stat8 = "Wisdom", pg_desc8 = "+%d%% experience per point",
        oracle_head = "Dream Oracle (AI):",
        oracle1 = "Give me a prophecy!",
        oracle2 = "Tell me about the season",
        oracle3 = "Give me a battle cry!",
        oracle4 = "Joke about my class",
        prestige_btn = "Start prestige",
        prestige_confirm = "Prestige resets points and claims to 0 — you keep all rewards. In return: gold, +3% experience and 1 Dream Forge point (Paragon tab) — but enemies grow stronger! Really restart?",
        shop_head = "Season vendor — click to buy:",
        shop_count = "Amount: %d",
        shop_price = "Price: %d Dreamshards", shop_have = "You have %d Dreamshards",
        supply_head = "Supply run (daily):",
        supply_text = "Deliver %dx %s",
        supply_reward = "Reward: +%d points & %d gold",
        supply_deliver = "Deliver",
        hc_start = "Start hardcore (up to level 10)",
        hc_active = "HARDCORE ACTIVE — don't die!",
        hc_failed = "Hardcore failed",
        hc_done = "HARDCORE COMPLETE!",
        hc_confirm = "Hardcore challenge: reach level 80 without dying once. If you die, only the challenge ends — your character lives on normally. Accept?",
        welcome_slot = "Tier 0 — Welcome package",
        welcome_claimed = "Claimed!",
        welcome_click = "Click to claim!",
        info_points = "Total points: %d", info_shards = "Dreamshards: %d",
        info_renown = "Renown %d — %d / %d",
        wait_sync = "(waiting for sync)",
        info_rotation = "World boss rotation:",
        info_worldbuff = "World buff: when a season world boss falls, ALL of Azeroth gets Rallying Cry of the Dragonslayer!",
        info_weekend = "Bonus weekend: Sat+Sun double points and extra experience.",
        info_chests = "Dream Crates: open them with Dream Keys (bought with Dreamshards) in Collections, Crates. At max tier enemies drop them!",
        ach_head = "Season Achievements",
        ach_sub = "Earned: %d / %d — achievements grant points and are announced server-wide!",
        ach_done = "Earned! (+%d points)",
        pts_suffix = "(+%d pts)",
        info_prestige = "Prestige %d", info_streak = "Streak: %d days", info_weekend2 = "Bonus weekend!",
        fanfare = "Dream Path tier %d!",
        fanfare_prestige = "Prestige %d!",
        bar_max = "Max tier %d reached — prestige awaits!",
        bar_max_no_prestige = "Max tier %d reached — Dream Renown active!",
        bar_prog = "Tier %d  —  %d / %d",
        bar_prestige = "Prestige %d / %d  —  %d / %d points",
        hud_prestige = "Prestige %d  —  %d / %d",
        hud_renown = "Renown %d — %d / %d",
        char_prestige = "Prestige %d",
        need_points = "%d more points", already = "Already claimed", claim_now = "Claim now — click!",
        tier_label = "Dream Path tier %d", hero_tag = " (Hero path)",
        hud_name = "Dream Path",
        hud_max = "Max!", hud_max_no_prestige = "Max! Dream Renown active!",
        hud_level = "Character level %d  —  %d%%",
        tt_tier = "Tier %d / %d  (%d points)", tt_claim = "Rewards ready — open the window to claim!",
        tt_click = "Click: Dream Path window", tt_claimbtn = "Claim rewards!",
        hud_locked = "Season bar locked.", hud_unlocked = "Season bar unlocked — drag it, then /bp hud lock.",
        loaded = "loaded — click the dragon button at the minimap or the season bar!",
    },
}

-- English only: the module was German first, its data keeps `name` (and, in older tables, `en`).
function BP_Lang()
    return "en"
end

function BPL(key)
    return BP_LOCALE.en[key] or key
end

function BPName(t)
    if not t then return "?" end
    return t.en or t.name
end

function BPSeasonName()
    return BP_SEASON_NAME_EN or BP_SEASON_NAME
end

-- ===========================================================================
--  Saisonleiste
-- ===========================================================================
local DEFAULTS = {
    -- Standard: unten mittig über der Aktionsleiste (wie die klassische XP-Leiste)
    point = "BOTTOM", x = 0, y = 46,
    locked = true, hidden = false, scale = 1.0,
    minimapAngle = 3.8,
    version = 2,
}

local state = nil
local claimable = false

local function DB()
    if not SeasonPassDB then
        SeasonPassDB = {}
    end
    -- Positions-Migration: neue Standardposition (unten mittig) einmalig übernehmen
    if SeasonPassDB.version ~= DEFAULTS.version then
        SeasonPassDB.version = DEFAULTS.version
        SeasonPassDB.point, SeasonPassDB.x, SeasonPassDB.y = DEFAULTS.point, DEFAULTS.x, DEFAULTS.y
    end
    for k, v in pairs(DEFAULTS) do
        if SeasonPassDB[k] == nil then
            SeasonPassDB[k] = v
        end
    end
    return SeasonPassDB
end

-- Schlichte Doppel-Leiste: oben Traumpfad, darunter das echte Level. Keine Icons.
local hud = CreateFrame("Frame", "SeasonPassHUDFrame", UIParent)
hud:SetWidth(280)
hud:SetHeight(33)
hud:SetMovable(true)
hud:EnableMouse(true)
hud:SetClampedToScreen(true)
hud:RegisterForDrag("LeftButton")
hud:SetFrameStrata("MEDIUM")

local XP_TEX = "Interface\\AddOns\\DragonUI\\Textures\\XP\\"

-- Vanilla-style bar from DragonUI's XP art. Same interface as a StatusBar (the fill is cropped
-- by hand because a StatusBar would squash the texture); the holder's "border colour" tints the tick overlay.
local function MakeBar(parent, w, h, r, g, b)
    local holder = CreateFrame("Frame", nil, parent)
    holder:SetWidth(w)
    holder:SetHeight(h)
    local bg = holder:CreateTexture(nil, "BACKGROUND")
    bg:SetAllPoints()
    bg:SetTexture(XP_TEX .. "Background.tga")
    bg:SetTexCoord(0, 1130 / 2048, 3 / 32, 25 / 32)
    local sb = CreateFrame("Frame", nil, holder)
    sb:SetPoint("TOPLEFT", 2, -1)
    sb:SetPoint("BOTTOMRIGHT", -2, 1)
    local fill = sb:CreateTexture(nil, "ARTWORK")
    fill:SetPoint("TOPLEFT")
    fill:SetPoint("BOTTOMLEFT")
    fill:SetTexture(XP_TEX .. "Main.tga")
    fill:SetDesaturated(1)
    fill:SetVertexColor(r, g, b)
    local lo, hi, val = 0, 100, 0
    local function Refresh()
        local f = hi > lo and math.min(math.max((val - lo) / (hi - lo), 0), 1) or 0
        if f <= 0 then fill:Hide() return end
        fill:Show()
        fill:SetWidth(math.max(f * sb:GetWidth(), 1))
        fill:SetTexCoord(2 / 1024, (2 + f * 1018) / 1024, 4 / 32, 26 / 32)
    end
    function sb:SetMinMaxValues(a, c) lo, hi = a, c Refresh() end
    function sb:SetValue(v) val = v Refresh() end
    function sb:SetStatusBarColor(cr, cg, cb) fill:SetVertexColor(cr, cg, cb) end
    sb:SetScript("OnSizeChanged", Refresh)
    local ov = CreateFrame("Frame", nil, holder)
    ov:SetAllPoints()
    ov:SetFrameLevel(sb:GetFrameLevel() + 1)
    local ovTex = ov:CreateTexture(nil, "OVERLAY")
    ovTex:SetAllPoints()
    ovTex:SetTexture(XP_TEX .. "Overlay.tga")
    ovTex:SetTexCoord(0, 1139 / 2048, 0, 1)
    function holder:SetBackdropBorderColor(cr, cg, cb, ca) ovTex:SetVertexColor(cr, cg, cb, ca) end
    local txt = ov:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    txt:SetPoint("CENTER", 0, 0)
    return holder, sb, txt
end

local bpHolder, bpBar, bpText = MakeBar(hud, 280, 18, 1, 0.82, 0)
bpHolder:SetPoint("TOPLEFT", 0, 0)
local spark = bpBar:CreateTexture(nil, "OVERLAY")
spark:SetTexture("Interface\\CastingBar\\UI-CastingBar-Spark")
spark:SetBlendMode("ADD")
spark:SetWidth(14)
spark:SetHeight(24)
spark:Hide()

local xpHolder, xpBar, xpText = MakeBar(hud, 280, 14, 0.58, 0.0, 0.75)
xpHolder:SetPoint("TOPLEFT", 0, -19)

local function ApplySettings()
    local db = DB()
    hud:ClearAllPoints()
    hud:SetPoint(db.point, UIParent, db.point, db.x, db.y)
    hud:SetScale(db.scale)
    if db.hidden then hud:Hide() else hud:Show() end
end

function SeasonPassHUD_SetLocked(locked)
    DB().locked = locked
    DEFAULT_CHAT_FRAME:AddMessage("|cffFFD700[Season Pass]|r " .. (locked and BPL("hud_locked") or BPL("hud_unlocked")))
end

function SeasonPassHUD_SetSide(side)
    local db = DB()
    if side == "right" then
        db.point, db.x, db.y = "TOPRIGHT", -30, -140
    else
        db.point, db.x, db.y = "TOPLEFT", 30, -140
    end
    ApplySettings()
end

function SeasonPassHUD_SetHidden(hidden)
    DB().hidden = hidden
    ApplySettings()
end

function SeasonPassHUD_SetScale(scale)
    scale = tonumber(scale)
    if scale and scale >= 0.5 and scale <= 2 then
        DB().scale = scale
        ApplySettings()
    end
end

local function UpdateXP()
    -- Mit Prestige verschwindet die Charakter-Level-Zeile: nur noch der Traumpfad zählt
    if state and (state.prestige or 0) > 0 then
        xpHolder:Hide()
        hud:SetHeight(18)
        return
    end
    xpHolder:Show()
    hud:SetHeight(33)
    local level = UnitLevel("player") or 1
    local xp, xpMax = UnitXP("player") or 0, UnitXPMax("player") or 1
    if xpMax < 1 then xpMax = 1 end
    xpBar:SetMinMaxValues(0, xpMax)
    xpBar:SetValue(xp)
    xpText:SetText(string.format(BPL("hud_level"), level, math.floor(xp / xpMax * 100)))
end

-- Prestige ersetzt die Levelzahl am Spielerporträt (Paragon-Farbe)
local function UpdatePlayerLevelText()
    if not PlayerLevelText then
        return
    end
    if state and (state.prestige or 0) > 0 then
        PlayerLevelText:SetText(state.prestige)
        PlayerLevelText:SetTextColor(1, 0.53, 0)
    else
        PlayerLevelText:SetTextColor(1, 0.82, 0)
        PlayerLevelText:SetText(UnitLevel("player"))
    end
end
if hooksecurefunc then
    hooksecurefunc("PlayerFrame_Update", UpdatePlayerLevelText)
end

-- Prestige ersetzt auch die "Stufe 80"-Zeile im Charakterfenster
local function UpdateCharSheetLevel()
    if not CharacterLevelText then
        return
    end
    if state and (state.prestige or 0) > 0 then
        local race = UnitRace("player") or ""
        local class = UnitClass("player") or ""
        CharacterLevelText:SetText("|cffFF8800" .. string.format(BPL("char_prestige"), state.prestige)
            .. "|r - " .. race .. ", " .. class)
    end
end
if hooksecurefunc then
    hooksecurefunc("PaperDollFrame_SetLevel", UpdateCharSheetLevel)
end

function SeasonPassHUD_Update(BP)
    state = BP

    local cost = BP.perTier
    local into
    if (BP.prestige or 0) > 0 then
        -- Prestige-Modus: Leiste zeigt nur noch den Prestige-Fortschritt (Orange)
        into = math.min(BP.points, cost)
        bpBar:SetStatusBarColor(1, 0.53, 0)
        bpText:SetText(string.format(BPL("hud_prestige"), BP.prestige, into, cost))
    elseif BP.tier >= BP.maxTier then
        into = cost
        bpBar:SetStatusBarColor(1, 0.82, 0)
        local capKey = BP.prestigeEnabled == 1 and "hud_max" or "hud_max_no_prestige"
        local text = BPL("hud_name") .. " " .. BP.tier .. "  —  " .. BPL(capKey)
        if BP.renown > 0 or BP.renownPoints > 0 then
            text = text .. "  —  " .. string.format(BPL("hud_renown"),
                BP.renown, BP.renownPoints, BP.renownPer)
        end
        bpText:SetText(text)
    else
        into = BP.points - BP.tier * BP.perTier
        bpBar:SetStatusBarColor(1, 0.82, 0)
        bpText:SetText(BPL("hud_name") .. " " .. BP.tier .. "  —  " .. into .. " / " .. cost)
    end
    bpBar:SetMinMaxValues(0, cost)
    bpBar:SetValue(into)
    local frac = into / cost
    if frac > 0 and frac < 1 then
        spark:SetPoint("CENTER", bpBar, "LEFT", frac * bpBar:GetWidth(), 0)
        spark:Show()
    else
        spark:Hide()
    end

    claimable = (BP.tier > BP.claimed) or (BP.tier > BP.claimedEpic)
    if not claimable then
        bpHolder:SetBackdropBorderColor(1, 1, 1, 1)
    end

    UpdateXP()
    UpdatePlayerLevelText()
    UpdateCharSheetLevel()
end

hud:SetScript("OnDragStart", function(self)
    if IsShiftKeyDown() or not DB().locked then
        self.isMoving = true
        self:StartMoving()
    end
end)
hud:SetScript("OnDragStop", function(self)
    if self.isMoving then
        self.isMoving = false
        self:StopMovingOrSizing()
        local point, _, _, x, y = self:GetPoint()
        local db = DB()
        db.point, db.x, db.y = point, x, y
    end
end)
hud:SetScript("OnMouseUp", function(self, button)
    if not self.isMoving and button == "LeftButton" and SeasonPass_Toggle then
        SeasonPass_Toggle()
    end
end)

local function ShowMainTooltip(self)
    GameTooltip:SetOwner(self, "ANCHOR_BOTTOMRIGHT")
    GameTooltip:AddLine(string.format(BPL("title"), BP_SEASON or 1), 1, 0.82, 0)
    GameTooltip:AddLine(BPSeasonName(), 0.8, 0.6, 1)
    if state then
        GameTooltip:AddLine(" ")
        GameTooltip:AddLine(string.format(BPL("tt_tier"), state.tier, state.maxTier, state.points), 1, 1, 1)
        if state.prestige and state.prestige > 0 then
            GameTooltip:AddLine(string.format(BPL("info_prestige"), state.prestige), 1, 0.53, 0)
        end
        if state.streak and state.streak > 1 then
            GameTooltip:AddLine(string.format(BPL("info_streak"), state.streak), 0.7, 1, 0.7)
        end
        if state.weekend == 1 then
            GameTooltip:AddLine(BPL("info_weekend2"), 0, 1, 0)
        end
        if state.events then
            GameTooltip:AddLine(" ")
            GameTooltip:AddLine(BPL("ev_zone") .. ": " .. state.events.zone, 0, 0.8, 1)
            GameTooltip:AddLine(BPL("ev_bounty") .. ": " .. state.events.bounty, 1, 0.53, 0)
            GameTooltip:AddLine(BPL("ev_dungeon") .. ": " .. state.events.dungeon
                .. (state.events.dungeonDone == 1 and " " .. BPL("dungeon_done") or ""), 0.7, 0.7, 1)
            GameTooltip:AddLine(BPL("ev_mutator") .. ": " .. (state.events.mutator or "-"), 1, 0.82, 0)
            if state.events.storm == 1 then
                GameTooltip:AddLine(BPL("ev_storm") .. ": " .. BPL("storm_on"), 0, 0.8, 1)
            end
            if state.events.boss ~= "-" then
                GameTooltip:AddLine(string.format(BPL("boss_active"), state.events.boss), 1, 0.27, 0.27)
            end
        end
        if claimable then
            GameTooltip:AddLine(" ")
            GameTooltip:AddLine(BPL("tt_claim"), 1, 0.82, 0)
        end
    end
    GameTooltip:AddLine(" ")
    GameTooltip:AddLine(BPL("tt_click"), 0.5, 0.5, 0.5)
    GameTooltip:Show()
end
hud:SetScript("OnEnter", ShowMainTooltip)
hud:SetScript("OnLeave", function() GameTooltip:Hide() end)

local pulse = 0
local syncTimer = 0
local loginTimer = nil
hud:SetScript("OnUpdate", function(self, elapsed)
    if claimable then
        -- Goldener Puls-Rahmen um den BP-Balken, solange etwas abholbar ist
        pulse = pulse + elapsed
        local a = 0.55 + 0.45 * math.sin(pulse * 4)
        bpHolder:SetBackdropBorderColor(1, 0.82, 0, a)
    end
    if loginTimer then
        loginTimer = loginTimer - elapsed
        if loginTimer <= 0 then
            loginTimer = nil
            SendChatMessage(".bp sync", "SAY")
        end
    end
    syncTimer = syncTimer + elapsed
    if syncTimer >= 30 then
        syncTimer = 0
        SendChatMessage(".bp sync", "SAY")
    end
end)

-- ===========================================================================
--  Minimap-Knopf
-- ===========================================================================
local mmBtn = CreateFrame("Button", "SeasonPassMinimapButton", Minimap)
mmBtn:SetWidth(33)
mmBtn:SetHeight(33)
mmBtn:SetFrameStrata("MEDIUM")
mmBtn:SetFrameLevel(8)
mmBtn:RegisterForClicks("LeftButtonUp")
mmBtn:RegisterForDrag("LeftButton")

local mmIcon = mmBtn:CreateTexture(nil, "BACKGROUND")
mmIcon:SetTexture("Interface\\Icons\\INV_Misc_Head_Dragon_01")
mmIcon:SetTexCoord(0.07, 0.93, 0.07, 0.93)
mmIcon:SetWidth(20)
mmIcon:SetHeight(20)
mmIcon:SetPoint("CENTER", 0, 1)

local mmBorder = mmBtn:CreateTexture(nil, "OVERLAY")
mmBorder:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder")
mmBorder:SetWidth(54)
mmBorder:SetHeight(54)
mmBorder:SetPoint("TOPLEFT", 0, 0)
mmBtn:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")

local function MinimapSetPosition()
    local angle = DB().minimapAngle or 3.8
    mmBtn:ClearAllPoints()
    mmBtn:SetPoint("CENTER", Minimap, "CENTER", math.cos(angle) * 80, math.sin(angle) * 80)
end

mmBtn:SetScript("OnClick", function()
    if SeasonPass_Toggle then SeasonPass_Toggle() end
end)
mmBtn:SetScript("OnDragStart", function(self)
    self:SetScript("OnUpdate", function()
        local mx, my = Minimap:GetCenter()
        local cx, cy = GetCursorPosition()
        local scale = Minimap:GetEffectiveScale()
        DB().minimapAngle = math.atan2(cy / scale - my, cx / scale - mx)
        MinimapSetPosition()
    end)
end)
mmBtn:SetScript("OnDragStop", function(self)
    self:SetScript("OnUpdate", nil)
end)
mmBtn:SetScript("OnEnter", ShowMainTooltip)
mmBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

local events = CreateFrame("Frame")
events:RegisterEvent("VARIABLES_LOADED")
events:RegisterEvent("PLAYER_ENTERING_WORLD")
events:RegisterEvent("PLAYER_XP_UPDATE")
events:RegisterEvent("PLAYER_LEVEL_UP")
events:SetScript("OnEvent", function(_, event)
    if event == "VARIABLES_LOADED" then
        ApplySettings()
        MinimapSetPosition()
        if SeasonPass_ApplyTexts then SeasonPass_ApplyTexts() end
    elseif event == "PLAYER_ENTERING_WORLD" then
        loginTimer = 8
        UpdateXP()
    else
        UpdateXP()
    end
end)

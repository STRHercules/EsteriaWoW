Battlemon = Battlemon or {}

-- Home: a hero card with the party lead turning in 3D over its habitat, the FIGHT call to action, the whole party as
-- a strip of models, and the shortcuts. Every shortcut also sits on the rail; they stay for separate-windows mode.

local hub

local function fmtWait(sec)
    sec = tonumber(sec) or 0
    if sec <= 0 then
        return "FIGHT"
    end
    return string.format("FIGHT  %d:%02d", math.floor(sec / 60), math.floor(sec % 60))
end

local function speciesOf(row)
    local form = row and Battlemon.Forms and Battlemon.Forms[row.formId]
    return form and Battlemon.Species and Battlemon.Species[form.species_id]
end

function Battlemon.RefreshHub()
    if not hub then
        return
    end
    local ES = Battlemon.ES
    if hub.split then
        hub.split.bmSync()
    end
    local st = Battlemon.state
    if st.ready then
        Battlemon.SetButtonEnabled(hub.fight, true)
        hub.fight.text:SetText("FIGHT")
        hub.fightGlow:Show()
        hub.status:SetText("A wild Battlemon is nearby.")
    else
        Battlemon.SetButtonEnabled(hub.fight, false)
        hub.fight.text:SetText(fmtWait(st.readyIn))
        hub.fightGlow:Hide()
        hub.status:SetText("Searching the tall grass...")
    end
    hub.balls:SetText(string.format("Poké Balls |cffffffff%d|r        Points |cffffffff%d|r",
        (st.bag and st.bag.POKEBALL) or 0, st.points or 0))

    local bs = st.badges
    local earned = 0
    for gym = 1, 8 do
        local b = hub.badges[gym]
        local info = bs and bs.list[gym]
        local has = bs and math.floor((bs.mask or 0) / (2 ^ (gym - 1))) % 2 == 1
        if has then
            earned = earned + 1
            local r, g, bl = Battlemon.TypeRGB(info and info.type)
            Battlemon.Fill(b.bg, r, g, bl, 1)
            ES.Tint(b.lines, ES.GOLD, 1)
            -- Flat lettering on the coloured chip, as on the type pills: a shadow under it reads as a smudge. Dark
            -- text on light types, white on dark ones (Dragon, Ghost).
            b.num:SetShadowOffset(0, 0)
            if 0.299 * r + 0.587 * g + 0.114 * bl > 0.55 then
                b.num:SetTextColor(0.06, 0.06, 0.08)
            else
                b.num:SetTextColor(1, 1, 1)
            end
        else
            Battlemon.Fill(b.bg, ES.INK[1], ES.INK[2], ES.INK[3], 1)
            ES.Tint(b.lines, ES.GOLD_DIM, 0.6)
            b.num:SetShadowOffset(1, -1)
            b.num:SetTextColor(ES.MUTED[1], ES.MUTED[2], ES.MUTED[3])
        end
    end
    local league = ""
    if bs and (bs.champion or 0) > 0 then
        league = string.format("   ·   |cffe8c46bChampion%s|r", bs.champion > 1 and (" x" .. bs.champion) or "")
    elseif bs and (bs.league or 0) > 1 then
        league = string.format("   ·   League |cffffffff%d/5|r", bs.league - 1)
    elseif earned == 8 then
        league = "   ·   |cffe8c46bThe League awaits in Icecrown|r"
    end
    hub.capText:SetText(bs and string.format("%d/8 badges   ·   level cap |cffffffff%d|r%s", earned, bs.cap or 100,
        league) or "")

    local lead
    for i = 1, 6 do
        local row = st.owned[st.partySlots[i] or 0]
        if row then
            lead = row
            break
        end
    end
    local sp = speciesOf(lead)
    hub.scene:SetTexture(Battlemon.HabitatBackground(sp and sp.habitat))
    if lead then
        hub.lead:SetText(string.format("%s   |cff9a9990Lv.%d|r",
            Battlemon.ShinyName(Battlemon.OwnedName(lead), lead.shiny), lead.level or 1))
        Battlemon.SetPokemonTexture(hub.leadIcon, "Front", Battlemon.FormSprite(lead.formId, lead.sprite), lead.shiny)
        hub.leadIcon:Show()
        ES.Turntable(hub.leadIcon, 0.3)
        hub.leadTypes[1]:SetType(sp and sp.type1 or "")
        hub.leadTypes[2]:SetType(sp and sp.type2 or "")
    else
        hub.lead:SetText("No Pokémon in your party yet.")
        hub.leadIcon:Hide()
        hub.leadTypes[1]:SetType("")
        hub.leadTypes[2]:SetType("")
    end

    for i = 1, 6 do
        local tile = hub.tiles[i]
        local row = st.owned[st.partySlots[i] or 0]
        tile.ownedId = row and row.id or nil
        if row then
            local down = (row.hp or 0) <= 0
            tile.name:SetText(Battlemon.ShinyName(Battlemon.ShortName(row, 14), row.shiny))
            tile.info:SetText(down and "|cffd05050FAINTED|r" or ("Lv." .. (row.level or 1)))
            Battlemon.SetPokemonTexture(tile.icon, "Front", Battlemon.FormSprite(row.formId, row.sprite), row.shiny)
            tile.icon:Show()
            tile.icon:SetAlpha(down and 0.45 or 1)
            local tsp = speciesOf(row)
            local r, g, b = Battlemon.TypeRGB(tsp and tsp.type1)
            Battlemon.Fill(tile.stripe, r, g, b, 1)
            tile.stripe:Show()
        else
            tile.name:SetText("|cff6f7480empty|r")
            tile.info:SetText("")
            tile.icon:Hide()
            tile.stripe:Hide()
        end
    end
end

local function build()
    if hub then
        return hub
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonHubFrame", 848, 552)

    -- The hero card: habitat art under an ink wash that clears toward the model on the right.
    local hero = ES.Card(f, 816, 262)
    hero:SetPoint("TOPLEFT", 16, -16)
    local scene = hero:CreateTexture(nil, "BORDER")
    scene:SetPoint("TOPLEFT", 1, -1)
    scene:SetPoint("BOTTOMRIGHT", -1, 1)
    scene:SetTexture(Battlemon.Media("bg_grass"))
    local wash = ES.Gradient(hero:CreateTexture(nil, "ARTWORK"), "HORIZONTAL", ES.INK, 0.96, ES.INK, 0.15)
    wash:SetPoint("TOPLEFT", 1, -1)
    wash:SetPoint("BOTTOMRIGHT", -1, 1)

    local leadIcon = hero:CreateTexture(nil, "OVERLAY")
    -- The model gets the space above the name line (which sits 40 px from the bottom) and nothing below it.
    leadIcon:SetSize(300, 196)
    leadIcon:SetPoint("TOPRIGHT", -30, -8)

    local title = ES.Text(hero, 30, ES.GOLD)
    title:SetPoint("TOPLEFT", 24, -24)
    title:SetText("BATTLEMON")

    local status = ES.Text(hero, 14, ES.TEXT)
    status:SetPoint("TOPLEFT", 24, -66)
    status:SetJustifyH("LEFT")
    status:SetWidth(420)

    local balls = ES.Text(hero, 13, ES.GOLD)
    balls:SetPoint("TOPLEFT", 24, -92)
    balls:SetJustifyH("LEFT")

    -- The badge case: eight gym badges in their type colours, lit once earned, with the level cap beside them.
    local badges = {}
    for gym = 1, 8 do
        local b = CreateFrame("Button", nil, hero)
        b:SetSize(24, 24)
        b:SetPoint("TOPLEFT", 24 + (gym - 1) * 30, -120)
        b.bg = ES.Solid(b, "BACKGROUND", ES.INK, 1)
        b.bg:SetAllPoints()
        b.lines = ES.Border(b, ES.GOLD_DIM, 0.6)
        b.glow = ES.Solid(b, "OVERLAY", ES.GOLD, 0)
        b.glow:SetAllPoints()
        b.num = ES.Text(b, 11, ES.MUTED)
        b.num:SetPoint("CENTER", 0, 0)
        b.num:SetText(tostring(gym))
        b:SetScript("OnEnter", function(self)
            local info = Battlemon.state.badges and Battlemon.state.badges.list[gym]
            if not info or not GameTooltip then return end
            GameTooltip:SetOwner(self, "ANCHOR_BOTTOMRIGHT")
            GameTooltip:SetText(info.name, 1, 0.82, 0)
            GameTooltip:AddLine(info.type:sub(1, 1) .. info.type:sub(2):lower() .. " gym", 1, 1, 1)
            GameTooltip:AddLine("Alliance: " .. info.alliance, 0.45, 0.65, 1)
            GameTooltip:AddLine("Horde: " .. info.horde, 0.95, 0.42, 0.36)
            GameTooltip:AddLine("Raises the level cap to " .. info.cap .. ".", 0.8, 0.8, 0.8)
            GameTooltip:Show()
        end)
        b:SetScript("OnLeave", function() if GameTooltip then GameTooltip:Hide() end end)
        badges[gym] = b
    end
    local capText = ES.Text(hero, 12, ES.MUTED)
    capText:SetPoint("TOPLEFT", 24, -150)

    local lead = ES.Text(hero, 15, ES.TEXT)
    lead:SetPoint("BOTTOMRIGHT", -20, 40)
    lead:SetJustifyH("RIGHT")
    lead:SetWidth(320)
    local leadTypes = { ES.TypePill(hero, 64), ES.TypePill(hero, 64) }
    leadTypes[2]:SetPoint("BOTTOMRIGHT", -20, 14)
    leadTypes[1]:SetPoint("RIGHT", leadTypes[2], "LEFT", -6, 0)

    -- The call to action breathes while a fight is waiting.
    local fightGlow = ES.Solid(hero, "ARTWORK", ES.GOLD, 0.1)
    local fight = ES.Button(hero, 280, 58, "FIGHT", function()
        if Battlemon.state.ready then
            Battlemon.Send("WILD")
        end
    end, true)
    fight:SetPoint("BOTTOMLEFT", 24, 24)
    fight.text:SetFont(ES.FONT, 24, "")
    fightGlow:SetPoint("TOPLEFT", fight, "TOPLEFT", -6, 6)
    fightGlow:SetPoint("BOTTOMRIGHT", fight, "BOTTOMRIGHT", 6, -6)
    ES.Breathe(hero, fightGlow, ES.GOLD, 0.05, 0.28, 2.2)

    -- The party, as models. A tile opens that Pokémon's summary; an empty one opens the party screen.
    local strip = ES.Card(f, 816, 150, "YOUR PARTY")
    strip:SetPoint("TOPLEFT", 16, -290)
    local tiles = {}
    for i = 1, 6 do
        local tile = CreateFrame("Button", nil, strip)
        tile:SetSize(127, 112)
        tile:SetPoint("TOPLEFT", 8 + (i - 1) * 134, -28)
        tile.bg = ES.Solid(tile, "BACKGROUND", ES.INK, 0.9)
        tile.bg:SetAllPoints()
        tile.lines = ES.Border(tile, ES.GOLD_DIM, 0.6)
        tile.stripe = ES.Stripe(tile)
        tile.icon = tile:CreateTexture(nil, "ARTWORK")
        tile.icon:SetSize(80, 72)
        tile.icon:SetPoint("TOP", 0, -2)
        tile.name = ES.Text(tile, 11, ES.TEXT)
        tile.name:SetPoint("BOTTOM", 0, 20)
        tile.name:SetWidth(118)
        tile.name:SetHeight(14)
        tile.info = ES.Text(tile, 10, ES.MUTED)
        tile.info:SetPoint("BOTTOM", 0, 6)
        tile:SetScript("OnEnter", function(self)
            ES.Tint(self.lines, ES.GOLD, 1)
            Battlemon.Fill(self.bg, 0.10, 0.11, 0.15, 1)
        end)
        tile:SetScript("OnLeave", function(self)
            ES.Tint(self.lines, ES.GOLD_DIM, 0.6)
            Battlemon.Fill(self.bg, ES.INK[1], ES.INK[2], ES.INK[3], 0.9)
        end)
        tile:SetScript("OnClick", function(self)
            Battlemon.ClickSound()
            if self.ownedId and Battlemon.ShowSummary then
                Battlemon.ShowSummary(self.ownedId)
            else
                Battlemon.ShowParty()
            end
        end)
        tiles[i] = tile
    end

    -- Shortcuts, five across.
    local shortcuts = {
        { "PARTY", function() Battlemon.Send("PARTY"); Battlemon.ShowParty() end },
        { "TEAMS", function() Battlemon.ShowTeams() end },
        { "BAG", function() Battlemon.Send("PARTY"); Battlemon.ShowBag() end },
        { "SHOP", function() Battlemon.ShowShop() end },
        { "POKéDEX", function() Battlemon.ShowDex() end },
    }
    for i, s in ipairs(shortcuts) do
        local b = ES.Button(f, 152, 40, s[1], s[2])
        b:SetPoint("TOPLEFT", 16 + (i - 1) * 166, -456)
    end

    -- Home is the one page that exists in both presentations, so the mode switch
    -- lives here where it is reachable either way.
    local split = Battlemon.MakeCheckbox(f, "BattlemonSplitCheck", "Separate windows",
        function()
            return BattlemonDB and BattlemonDB.splitWindows
        end,
        function(on)
            Battlemon.SetSplitMode(on)
        end)
    split:SetPoint("BOTTOMLEFT", 16, 12)

    local splitHint = ES.Text(f, 11, ES.MUTED)
    splitHint:SetPoint("BOTTOMRIGHT", -20, 20)
    splitHint:SetJustifyH("RIGHT")
    splitHint:SetText("Unchecked keeps every page in this one window.")

    local elapsed = 0
    f:SetScript("OnUpdate", function(_, dt)
        elapsed = elapsed + dt
        if elapsed < 1 then
            return
        end
        elapsed = 0
        local st = Battlemon.state
        if not st.ready and st.readyIn and st.readyIn > 0 then
            st.readyIn = st.readyIn - 1
            if st.readyIn <= 0 then
                st.ready = true
                st.readyIn = 0
            end
            Battlemon.RefreshHub()
        end
    end)

    f:SetScript("OnShow", function()
        Battlemon.Send("STATUS")
        Battlemon.RefreshHub()
        ES.FadeIn("bm-hub-hero", hero, 0.3)
        ES.FadeIn("bm-hub-strip", strip, 0.3, 0.08)
        ES.Stagger("bm-hub-tile", tiles, 0.04)
    end)

    hub = { frame = f, fight = fight, fightGlow = fightGlow, status = status, balls = balls, lead = lead,
            leadIcon = leadIcon, leadTypes = leadTypes, scene = scene, tiles = tiles, split = split,
            badges = badges, capText = capText }
    return hub
end

-- A badge just earned: say so, then light it up in the case with a flash when Home is next shown.
function Battlemon.CelebrateBadge(gym)
    local info = Battlemon.state.badges and Battlemon.state.badges.list[gym]
    if PlaySoundFile then
        pcall(PlaySoundFile, "Sound\\Interface\\LevelUp.wav")
    end
    if UIErrorsFrame and info then
        UIErrorsFrame:AddMessage("You earned the " .. info.name .. "!", 0.91, 0.77, 0.42)
    end
    if hub and hub.badges[gym] then
        local b = hub.badges[gym]
        Battlemon.ES.Tween("bm-badge-won", 1.6, 0, function(p)
            Battlemon.Fill(b.glow, 1, 0.9, 0.5, 0.8 * (1 - p) * math.abs(math.sin(p * 4 * math.pi)))
        end)
    end
end

-- Crowned Champion: a fanfare, a banner, and every badge in the case flashes gold.
function Battlemon.CelebrateChampion(times)
    if PlaySoundFile then
        pcall(PlaySoundFile, "Sound\\Interface\\LevelUp.wav")
    end
    if UIErrorsFrame then
        UIErrorsFrame:AddMessage(times > 1 and "Champion again!" or "You are the Battlemon Champion!", 0.91, 0.77, 0.42)
    end
    if hub then
        for gym = 1, 8 do
            local b = hub.badges[gym]
            Battlemon.ES.Tween("bm-champion" .. gym, 2.4, gym * 0.08, function(p)
                Battlemon.Fill(b.glow, 1, 0.9, 0.5, 0.85 * (1 - p) * math.abs(math.sin(p * 5 * math.pi)))
            end)
        end
    end
    Battlemon.RefreshHub()
end

function Battlemon.BuildHub()
    return build().frame
end

function Battlemon.ShowHub()
    Battlemon.EnsureData()
    Battlemon.OpenPanel("home")
    Battlemon.RefreshHub()
end

function Battlemon.ToggleHub()
    if Battlemon.Unified() then
        if Battlemon.MainShown() then
            Battlemon.HideMain()
        else
            Battlemon.ShowHub()
        end
        return
    end
    if hub and hub.frame:IsShown() then
        hub.frame:Hide()
    else
        Battlemon.ShowHub()
    end
end

function Battlemon.CreateMinimapButton()
    if Battlemon.minimapButton then
        return Battlemon.minimapButton
    end
    if not Minimap then
        error("Minimap frame does not exist yet")
    end
    BattlemonDB = BattlemonDB or {}
    if BattlemonDB.minimapAngle == nil then
        BattlemonDB.minimapAngle = 220
    end

    local btn = CreateFrame("Button", "BattlemonMinimapButton", Minimap)
    btn:SetWidth(32)
    btn:SetHeight(32)
    btn:SetFrameStrata("MEDIUM")
    btn:SetFrameLevel((Minimap:GetFrameLevel() or 0) + 8)
    btn:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")
    btn:RegisterForClicks("LeftButtonUp")
    btn:RegisterForDrag("LeftButton")
    btn:SetMovable(true)

    local icon = btn:CreateTexture(nil, "BACKGROUND")
    icon:SetWidth(20)
    icon:SetHeight(20)
    icon:SetPoint("TOPLEFT", 6, -6)
    if not Battlemon.SetPokemonTexture(icon, "Front", "0025_Pikachu") then
        icon:SetTexture("Interface\\Icons\\INV_Misc_Ball_01")
    end
    icon:SetTexCoord(0.12, 0.88, 0.08, 0.84)

    local border = btn:CreateTexture(nil, "OVERLAY")
    border:SetWidth(53)
    border:SetHeight(53)
    border:SetPoint("TOPLEFT")
    border:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder")

    local function place()
        local angle = math.rad(BattlemonDB.minimapAngle or 220)
        local r = (Minimap:GetWidth() / 2) + 5
        btn:ClearAllPoints()
        btn:SetPoint("CENTER", Minimap, "CENTER", math.cos(angle) * r, math.sin(angle) * r)
    end

    btn:SetScript("OnClick", function()
        Battlemon.ClickSound()
        Battlemon.ToggleHub()
    end)
    btn:SetScript("OnDragStart", function(self)
        self:SetScript("OnUpdate", function()
            local mx, my = Minimap:GetCenter()
            local scale = Minimap:GetEffectiveScale()
            local px, py = GetCursorPosition()
            px, py = px / scale, py / scale
            BattlemonDB.minimapAngle = math.deg(math.atan2(py - my, px - mx))
            place()
        end)
    end)
    btn:SetScript("OnDragStop", function(self)
        self:SetScript("OnUpdate", nil)
    end)
    btn:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_LEFT")
        GameTooltip:SetText("Battlemon", 1, 0.82, 0)
        GameTooltip:AddLine("Left-click to open", 1, 1, 1)
        GameTooltip:AddLine("Drag to move", 0.7, 0.7, 0.7)
        GameTooltip:Show()
    end)
    btn:SetScript("OnLeave", function()
        GameTooltip:Hide()
    end)

    place()
    Battlemon.minimapButton = btn
    return btn
end

Battlemon = Battlemon or {}

-- The DexNav: which Pokemon live in this zone right now, and a search that puts the chosen one nearby. The server
-- owns everything (src/BattlemonDexNav.h for the messages); this page lists, picks and points the way. Using the
-- DexNav item or /bm dexnav opens it, in a window of its own (never a page of the main Battlemon window). The radar
-- keeps tracking while it is closed. The - button folds it into a small radar (the mini); a find folds it as well.

local ui
local mini
local ROW = 30
local VISIBLE = 12
local selected
local PING_EVERY = 1.0
local RADAR = 68          -- radar radius in pixels
local RADAR_YARDS = 60    -- a find this far or further sits on the rim

local DIRECTIONS = { "ahead", "ahead-left", "left", "behind-left", "behind", "behind-right", "right", "ahead-right" }

Battlemon.state.dexnav = Battlemon.state.dexnav or { list = {}, chain = 0, chainSpecies = 0 }
local nav = Battlemon.state.dexnav

local function species(id)
    return (Battlemon.Species or {})[id]
end

-- Caught (normal or shiny) beats seen (searched for before) beats not yet seen, as in the Pokedex.
local function caughtSpecies()
    local t = {}
    for _, set in ipairs({ Battlemon.state.dexOwned or {}, Battlemon.state.dexShiny or {} }) do
        for fid in pairs(set) do
            local form = (Battlemon.Forms or {})[fid]
            if form and form.species_id then
                t[tonumber(form.species_id)] = true
            end
        end
    end
    return t
end

function Battlemon.DexNavStatus(entry, caught)
    if (caught or caughtSpecies())[entry.id] then
        return "caught"
    end
    return entry.searches > 0 and "seen" or "unseen"
end

function Battlemon.DexNavDirection(angle)
    return DIRECTIONS[math.floor(((angle or 0) + 22.5) / 45) % 8 + 1]
end

local function speciesName(entry, status)
    if status == "unseen" then
        return "???"
    end
    local sp = species(entry.id)
    return (sp and sp.name) or ("#" .. entry.id)
end

local function percent(permille)
    if permille >= 100 then
        return string.format("%d%%", math.floor(permille / 10 + 0.5))
    end
    return string.format("%.1f%%", permille / 10)
end

-- The radar: you in the middle, facing up; the find as a gold dot. `radius` in pixels.
local function makeRadar(parent, radius)
    local ES = Battlemon.ES
    local radar = CreateFrame("Frame", nil, parent)
    radar:SetSize(radius * 2, radius * 2)
    radar.radius = radius
    local disc = ES.Solid(radar, "BACKGROUND", ES.INK, 1)
    disc:SetAllPoints()
    ES.Border(radar, ES.GOLD_DIM)
    local h = ES.Solid(radar, "ARTWORK", ES.GOLD_DIM, 0.5)
    h:SetPoint("LEFT", 0, 0)
    h:SetPoint("RIGHT", 0, 0)
    h:SetHeight(1)
    local v = ES.Solid(radar, "ARTWORK", ES.GOLD_DIM, 0.5)
    v:SetPoint("TOP", 0, 0)
    v:SetPoint("BOTTOM", 0, 0)
    v:SetWidth(1)
    local me = ES.Solid(radar, "OVERLAY", ES.TEXT, 1)
    me:SetSize(4, 4)
    me:SetPoint("CENTER")
    radar.dot = ES.Solid(radar, "OVERLAY", ES.GOLD, 1)
    radar.dot:SetSize(8, 8)
    radar.dot:Hide()
    ES.Breathe(radar, radar.dot, ES.GOLD, 0.55, 1, 1.2)
    return radar
end

-- Ahead is up; the angle runs counter-clockwise, so a Pokemon to the left sits left of centre.
local function placeDot(radar, target)
    if not target then
        radar.dot:Hide()
        return
    end
    local r = math.min(target.yards or 0, RADAR_YARDS) / RADAR_YARDS * (radar.radius - 6)
    local rad = math.rad(target.angle or 0)
    radar.dot:ClearAllPoints()
    radar.dot:SetPoint("CENTER", radar, "CENTER", -math.sin(rad) * r, math.cos(rad) * r)
    radar.dot:Show()
end

local function trackingText()
    local t = nav.target
    if not t then
        return ""
    end
    local sp = species(t.speciesId)
    local name = Battlemon.ShinyName((sp and sp.name) or "?", t.shiny)
    if t.yards <= 4 then
        return string.format("%s Lv.%d is right here. Click it to battle!", name, t.level)
    end
    return string.format("%s Lv.%d: %d yd %s", name, t.level, t.yards, Battlemon.DexNavDirection(t.angle))
end

-- The mini: the radar, one line of text, DEXNAV (unfold), STOP and an X. Up while the window is closed and either
-- the player folded it (nav.collapsed) or a find is out, unless its X put it away (until the next find).
local function pageShown()
    return ui ~= nil and ui.frame:IsShown()
end

local function refreshMini()
    if not mini then
        return
    end
    if not pageShown() and not nav.miniDismissed and (nav.collapsed or nav.target) then
        mini.text:SetText(nav.status or (nav.target and trackingText()) or "No search. DEXNAV to pick a Pokemon.")
        placeDot(mini.radar, nav.target)
        Battlemon.SetButtonEnabled(mini.stop, nav.target ~= nil)
        mini.frame:Show()
    else
        mini.frame:Hide()
    end
end

local function buildMini()
    if mini then
        return mini
    end
    local ES = Battlemon.ES
    local f = CreateFrame("Frame", "BattlemonDexNavMini", UIParent)
    f:SetSize(150, 186)
    f:SetPoint("TOP", UIParent, "TOP", 0, -120)
    f:SetFrameStrata("MEDIUM")
    f:EnableMouse(true)
    f:SetMovable(true)
    f:SetClampedToScreen(true)
    f:RegisterForDrag("LeftButton")
    f:SetScript("OnDragStart", function(self) self:StartMoving() end)
    f:SetScript("OnDragStop", function(self) self:StopMovingOrSizing() end)
    local bg = ES.Solid(f, "BACKGROUND", ES.INK, 0.88)
    bg:SetAllPoints()
    ES.Border(f, ES.GOLD_DIM)
    local radar = makeRadar(f, 52)
    radar:SetPoint("TOP", 0, -8)
    local text = ES.Text(f, 10, ES.TEXT)
    text:SetPoint("TOP", radar, "BOTTOM", 0, -4)
    text:SetWidth(140)
    local open = ES.Button(f, 70, 22, "DEXNAV", function()
        nav.collapsed = false
        Battlemon.ShowDexNav()
    end, true)
    open:SetPoint("BOTTOMLEFT", 4, 4)
    local stop = ES.Button(f, 68, 22, "STOP", function()
        Battlemon.Send("DEXNAV", "STOP")
        nav.target, nav.status = nil, nil
        Battlemon.RefreshDexNav()
    end)
    stop:SetPoint("BOTTOMRIGHT", -4, 4)
    local close = CreateFrame("Button", nil, f, "UIPanelCloseButton")
    close:SetSize(24, 24)
    close:SetPoint("TOPRIGHT", 2, 2)
    close:SetScript("OnClick", function()
        nav.miniDismissed = true
        refreshMini()
    end)
    f:Hide()
    mini = { frame = f, radar = radar, text = text, stop = stop }
    return mini
end

function Battlemon.RefreshDexNav()
    if nav.target or nav.collapsed then
        buildMini()
    end
    refreshMini()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local ES = Battlemon.ES
    local list = nav.list or {}
    local caught = caughtSpecies()
    ui.hint:SetText(string.format("%s: %d Pokemon can appear here now. Pick one and SEARCH; walk to the flag.",
        (GetRealZoneText and GetRealZoneText()) or "This zone", #list))
    if #list == 0 then ui.empty:Show() else ui.empty:Hide() end

    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    for i = 1, VISIBLE do
        local entry = list[offset + i]
        local row = ui.rows[i]
        if entry then
            local status = Battlemon.DexNavStatus(entry, caught)
            row.entry = entry
            row.speciesId = entry.id
            row.name:SetText(speciesName(entry, status))
            row.chance:SetText(percent(entry.permille))
            row.level:SetText((entry.aquatic == 2 and "|cff6fb7ffWater|r  " or "")
                .. (entry.searches > 0 and ("Search Lv." .. entry.searches) or ""))
            local color = status == "caught" and ES.GOLD or status == "seen" and ES.COOL or ES.MUTED
            Battlemon.Fill(row.stripe, color[1], color[2], color[3], status == "unseen" and 0.5 or 1)
            local on = selected == entry.id
            local bg = on and { 0.16, 0.14, 0.09 } or ES.PANEL
            Battlemon.Fill(row.bg, bg[1], bg[2], bg[3], 1)
            row:Show()
        else
            row.entry, row.speciesId = nil, nil
            row:Hide()
        end
    end

    local pick
    for _, entry in ipairs(list) do
        if entry.id == selected then pick = entry end
    end
    if pick then
        local status = Battlemon.DexNavStatus(pick, caught)
        local sp = species(pick.id)
        ui.pickName:SetText(speciesName(pick, status))
        ui.type1:SetType(status ~= "unseen" and sp and sp.type1 or nil)
        ui.type2:SetType(status ~= "unseen" and sp and sp.type2 or nil)
        ui.pickInfo:SetText(string.format("%s\nChance here: |cffffffff%s|r\nSearch level: |cffffffff%d|r%s",
            status == "caught" and "|cffe8c46aCaught|r" or status == "seen" and "|cff73a6ffSeen|r" or "Not seen yet",
            percent(pick.permille), pick.searches,
            pick.aquatic == 2 and "\n|cff6fb7ffLives in the water: search near water.|r" or ""))
        Battlemon.SetButtonEnabled(ui.search, true)
    else
        ui.pickName:SetText("Pick a Pokemon")
        ui.type1:SetType(nil)
        ui.type2:SetType(nil)
        ui.pickInfo:SetText("")
        Battlemon.SetButtonEnabled(ui.search, false)
    end

    local chainSp = species(nav.chainSpecies or 0)
    ui.chain:SetText(nav.chain and nav.chain > 0 and chainSp
        and string.format("Chain: |cffffffff%d|r %s", nav.chain, chainSp.name) or "No chain yet")
    ui.track:SetText(nav.status or trackingText())
    Battlemon.SetButtonEnabled(ui.stop, nav.target ~= nil)
    placeDot(ui.radar, nav.target)
end

local function search()
    if selected then
        nav.status = "Searching..."
        Battlemon.Send("DEXNAV", "SEARCH\t" .. selected)
        Battlemon.RefreshDexNav()
    end
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonDexNavFrame", 720, 500)
    local _, hint = ES.Header(f, "DEXNAV")
    local fold = ES.Button(f, 26, 22, "-", function()
        nav.collapsed, nav.miniDismissed = true, false
        buildMini()
        f:Hide()
    end)
    fold:SetPoint("TOPRIGHT", -30, -8)

    local listFrame = ES.Card(f, 360, VISIBLE * ROW + 8)
    listFrame:SetPoint("TOPLEFT", 16, -68)
    local empty = ES.Text(listFrame, 13, ES.MUTED)
    empty:SetPoint("CENTER")
    empty:SetWidth(300)
    empty:SetText("No wild Pokemon live here right now.")

    local scroll = CreateFrame("ScrollFrame", "BattlemonDexNavScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -4)
    scroll:SetPoint("BOTTOMRIGHT", -26, 4)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, Battlemon.RefreshDexNav)
    end)

    local rows = {}
    for i = 1, VISIBLE do
        local row = CreateFrame("Button", nil, listFrame)
        row:SetSize(326, ROW - 2)
        row:SetPoint("TOPLEFT", 4, -((i - 1) * ROW) - 4)
        row.bg = ES.Solid(row, "BACKGROUND", ES.PANEL, 1)
        row.bg:SetAllPoints()
        row.stripe = ES.Stripe(row)
        row.name = ES.Text(row, 13, ES.TEXT)
        row.name:SetPoint("LEFT", 12, 0)
        row.name:SetWidth(164)
        row.name:SetJustifyH("LEFT")
        row.level = ES.Text(row, 10, ES.MUTED)
        row.level:SetPoint("LEFT", 180, 0)
        row.chance = ES.Text(row, 12, ES.GOLD)
        row.chance:SetPoint("RIGHT", -8, 0)
        row:SetScript("OnClick", function(self)
            if self.speciesId then
                selected = self.speciesId
                Battlemon.RefreshDexNav()
            end
        end)
        row:SetScript("OnDoubleClick", function(self)
            if self.speciesId then
                selected = self.speciesId
                search()
            end
        end)
        rows[i] = row
    end

    local card = ES.Card(f, 312, VISIBLE * ROW + 8, "SEARCH")
    card:SetPoint("TOPLEFT", listFrame, "TOPRIGHT", 16, 0)
    local pickName = ES.Text(card, 18, ES.TEXT)
    pickName:SetPoint("TOPLEFT", 12, -26)
    local type1 = ES.TypePill(card, 70)
    type1:SetPoint("TOPLEFT", 12, -52)
    local type2 = ES.TypePill(card, 70)
    type2:SetPoint("LEFT", type1, "RIGHT", 6, 0)
    local pickInfo = ES.Text(card, 11, ES.MUTED)
    pickInfo:SetPoint("TOPLEFT", 12, -78)
    pickInfo:SetJustifyH("LEFT")

    local searchBtn = ES.Button(card, 136, 28, "SEARCH", search, true)
    searchBtn:SetPoint("TOPLEFT", 12, -132)
    local stopBtn = ES.Button(card, 136, 28, "STOP", function()
        Battlemon.Send("DEXNAV", "STOP")
        nav.target, nav.status = nil, nil
        Battlemon.RefreshDexNav()
    end)
    stopBtn:SetPoint("LEFT", searchBtn, "RIGHT", 16, 0)

    local radar = makeRadar(card, RADAR)
    radar:SetPoint("TOP", card, "TOP", 0, -172)

    local track = ES.Text(card, 12, ES.TEXT)
    track:SetPoint("TOP", radar, "BOTTOM", 0, -8)
    track:SetWidth(290)
    local chain = ES.Text(f, 12, ES.MUTED)
    chain:SetPoint("BOTTOMLEFT", 18, 16)
    chain:SetJustifyH("LEFT")

    f:SetScript("OnShow", function()
        Battlemon.RefreshDexNav()
        ES.Stagger("bm-dexnav-row", rows, 0.02)
    end)
    -- Closing the page (or the main window around it) with a find out brings up the mini radar.
    f:SetScript("OnHide", function() refreshMini() end)

    ui = { frame = f, hint = hint, scroll = scroll, rows = rows, empty = empty, pickName = pickName, type1 = type1,
           type2 = type2, pickInfo = pickInfo, search = searchBtn, stop = stopBtn, radar = radar,
           track = track, chain = chain }
    return ui
end

-- A page of the main window (its DEXNAV row), or its own window in separate-windows mode.
function Battlemon.ShowDexNav()
    Battlemon.EnsureData()
    nav.collapsed = false
    local f = build().frame
    if not f:IsShown() then
        f:Show()
        Battlemon.ES.PopIn("bm-dexnav", f)
    end
    Battlemon.RefreshDexNav()
end

-- Without the item: show the page now and ask for this zone's list (DNEND fills it in).
function Battlemon.OpenDexNav()
    Battlemon.ShowDexNav()
    Battlemon.Send("DEXNAV", "LIST")
end

-- The ticker: asks where the find is once a second while one is out, whether or not the window is open.
local ticker = CreateFrame("Frame")
local since = 0
ticker:SetScript("OnUpdate", function(_, elapsed)
    if not nav.target then
        return
    end
    since = since + (elapsed or 0)
    if since >= PING_EVERY then
        since = 0
        Battlemon.Send("DEXNAV", "PING")
    end
end)

Battlemon.OnNet("DNLIST", function(a)
    nav.open = a[2] == "1"
    nav.zoneId = tonumber(a[3]) or 0
    nav.level = tonumber(a[4]) or 0
    nav.chainSpecies = tonumber(a[5]) or 0
    nav.chain = tonumber(a[6]) or 0
    nav.incoming = {}
end)

Battlemon.OnNet("DNSP", function(a)
    nav.incoming = nav.incoming or {}
    for i = 2, #a do
        -- species:permille:searches[:aquatic] (aquatic 0 land, 1 both, 2 water only)
        local id, permille, searches, aquatic = string.match(a[i], "^(%d+):(%d+):(%d+):?(%d*)$")
        if id then
            table.insert(nav.incoming, { id = tonumber(id), permille = tonumber(permille),
                searches = tonumber(searches), aquatic = tonumber(aquatic) or 0 })
        end
    end
end)

Battlemon.OnNet("DNEND", function()
    nav.list = nav.incoming or {}
    nav.incoming = nil
    if nav.open then
        Battlemon.ShowDexNav()
    else
        Battlemon.RefreshDexNav()
    end
end)

Battlemon.OnNet("DNFOUND", function(a)
    local t = {
        speciesId = tonumber(a[2]) or 0, formId = tonumber(a[3]) or 0, level = tonumber(a[4]) or 1,
        shiny = a[5] == "1", yards = tonumber(a[8]) or 0, angle = tonumber(a[9]) or 0,
    }
    nav.target, nav.status = t, nil
    nav.chainSpecies, nav.chain = t.speciesId, tonumber(a[6]) or 0
    local searches = tonumber(a[7]) or 0
    for _, entry in ipairs(nav.list or {}) do
        if entry.id == t.speciesId then entry.searches = searches end
    end
    since = 0
    Battlemon.Print(trackingText() .. (t.shiny and " |cffffd200It's shiny!|r" or "") .. " A flag marks it on your map.")
    -- Fold the page away to the mini radar so it stops covering the screen while you walk.
    nav.collapsed, nav.miniDismissed = true, false
    buildMini()
    if pageShown() then
        ui.frame:Hide()
    end
    Battlemon.RefreshDexNav()
end)

Battlemon.OnNet("DNPOS", function(a)
    if nav.target then
        nav.target.yards = tonumber(a[2]) or 0
        nav.target.angle = tonumber(a[3]) or 0
        Battlemon.RefreshDexNav()
    end
end)

Battlemon.OnNet("DNGONE", function(a)
    nav.target = nil
    nav.chain = tonumber(a[3]) or nav.chain
    nav.status = a[2] == "1" and "Battled! Search the same Pokemon again to grow the chain."
        or "It wandered off. Search again."
    Battlemon.RefreshDexNav()
end)

Battlemon.OnNet("DNFAIL", function(a)
    nav.status = a[2] or "The search failed."
    Battlemon.Print(nav.status)
    Battlemon.RefreshDexNav()
end)

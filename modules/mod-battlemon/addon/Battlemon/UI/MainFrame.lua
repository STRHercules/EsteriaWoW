Battlemon = Battlemon or {}

-- The all-in-one shell. Every page is one of the existing panel windows, adopted
-- as a child and stripped of its own chrome, so there is a single copy of each
-- layout serving both the unified window and the separate-windows mode.

local PAD = 10
-- A bare strip above the pages. The pages cover the whole content area and eat
-- their own mouse input, so without it there is nowhere left to grab and drag.
local TITLE_H = 30
-- The rail down the left: one row per page, in the look of the Incarnations screen.
local RAIL_W = 150
local RAIL_ROW_H = 29 -- fifteen pages above the GM and battle rows
local RAIL_GAP = 2
-- Fits the widest page (Pokedex, 848x552) and the battle scene (780x540).
local CONTENT_W, CONTENT_H = 848, 552
local FRAME_W = RAIL_W + CONTENT_W + PAD * 3
local FRAME_H = CONTENT_H + TITLE_H + PAD * 2

local SHELL_NAME = "BattlemonMainFrame"

local main
local current
local panels = {}

local PAGES = {
    { key = "home",   label = "HOME",
      build = function() return Battlemon.BuildHub() end,
      refresh = function() return Battlemon.RefreshHub and Battlemon.RefreshHub() end },
    { key = "party",  label = "PARTY",
      build = function() return Battlemon.BuildParty() end,
      refresh = function() return Battlemon.RefreshParty and Battlemon.RefreshParty() end },
    -- The summary of one Pokemon: portrait, info, stats and moves. Opened from the party (STATS), never bare.
    { key = "summary", label = "SUMMARY",
      build = function() return Battlemon.BuildSummary() end,
      refresh = function() return Battlemon.RefreshSummary and Battlemon.RefreshSummary() end },
    { key = "teams",  label = "TEAMS",
      build = function() return Battlemon.BuildTeams() end,
      refresh = function() return Battlemon.RefreshTeams and Battlemon.RefreshTeams() end },
    -- The move manager needs a Pokemon chosen and its pool requested, which is
    -- what ShowMoves does; opening the bare page would show an empty manager.
    { key = "moves",  label = "MOVES",
      build = function() return Battlemon.BuildMoves() end,
      open = function() return Battlemon.ShowMoves() end,
      refresh = function() return Battlemon.RefreshMoves and Battlemon.RefreshMoves() end },
    { key = "dex",    label = "POKéDEX",
      build = function() return Battlemon.BuildDex() end,
      refresh = function() return Battlemon.RefreshDex and Battlemon.RefreshDex() end },
    { key = "bag",    label = "BAG",
      build = function() return Battlemon.BuildBag() end,
      refresh = function() return Battlemon.RefreshBag and Battlemon.RefreshBag() end },
    { key = "shop",   label = "SHOP",
      build = function() return Battlemon.BuildShop() end,
      refresh = function() return Battlemon.RefreshShop and Battlemon.RefreshShop() end },
    { key = "wonder", label = "WONDER TRADE",
      build = function() return Battlemon.BuildWonder() end,
      refresh = function() return Battlemon.RefreshWonder and Battlemon.RefreshWonder() end },
    { key = "auction", label = "AUCTION HOUSE",
      build = function() return Battlemon.BuildAuction() end,
      refresh = function() return Battlemon.RefreshAuction and Battlemon.RefreshAuction() end },
    -- Anyone's Trainer Card (CARD); your own is edited here.
    { key = "card", label = "TRAINER CARD",
      build = function() return Battlemon.BuildCard() end,
      refresh = function() return Battlemon.RefreshCard and Battlemon.RefreshCard() end },
    -- The Breeding Pen: status from anywhere, changes only at a pen (PENOPEN brings it up there).
    { key = "pen", label = "BREEDING PEN",
      build = function() return Battlemon.BuildPen() end,
      refresh = function() return Battlemon.RefreshPen and Battlemon.RefreshPen() end },
    -- Eggs: carried ones are Pokemon Egg items that hatch as you walk; the box keeps the rest.
    { key = "eggs", label = "EGG BOX",
      build = function() return Battlemon.BuildEggs() end,
      refresh = function() return Battlemon.RefreshEggs and Battlemon.RefreshEggs() end },
    -- Post-game: the Battle Tower and the ranked ladder.
    { key = "frontier", label = "BATTLE FRONTIER",
      build = function() return Battlemon.BuildFrontier() end,
      refresh = function() return Battlemon.RefreshFrontier and Battlemon.RefreshFrontier() end },
    { key = "options", label = "OPTIONS",
      build = function() return Battlemon.BuildOptions() end,
      refresh = function() return Battlemon.RefreshOptions and Battlemon.RefreshOptions() end },
    -- The GM panel: its rail row exists only while the server says this account is a GM.
    { key = "admin",  label = "GM PANEL", gmOnly = true,
      build = function() return Battlemon.BuildAdmin() end,
      refresh = function() return Battlemon.RefreshAdmin and Battlemon.RefreshAdmin() end },
    { key = "battle", label = "BATTLE", battleOnly = true,
      build = function() return Battlemon.BuildBattle() end },
}

local function pageFor(key)
    for i = 1, #PAGES do
        if PAGES[i].key == key then
            return PAGES[i]
        end
    end
end

function Battlemon.Unified()
    BattlemonDB = BattlemonDB or {}
    return BattlemonDB.splitWindows ~= true
end

local function battleLive()
    return Battlemon.InBattle and Battlemon.InBattle() or false
end

-- Unified mode hides each page's X; closing the shell (X or Escape) must RUN if a
-- fight is live. Split-window toggles suppress this so the battle panel survives.
local function hideShell(suppressForfeit)
    if not main then
        return
    end
    if suppressForfeit then
        main.frame.bmSuppressForfeit = true
    end
    main.frame:Hide()
end

-- Adopting a panel: it keeps its own size and centres in the content area, so a
-- layout built against a fixed frame size still lands where its author put it.
local function embed(frame, host)
    if not frame or frame.bmEmbedded then
        return
    end
    frame:SetParent(host)
    frame:ClearAllPoints()
    frame:SetPoint("CENTER", host, "CENTER", 0, 0)
    -- Dragging must go dead as well as being pointless: StartMoving on a frame
    -- that is no longer movable throws.
    frame:RegisterForDrag()
    frame:SetMovable(false)
    frame:SetClampedToScreen(false)
    frame:SetToplevel(false)
    frame:SetFrameStrata(host:GetFrameStrata())
    if frame.bmEdge then frame.bmEdge:Hide() end
    if frame.bmBg then frame.bmBg:Hide() end
    if frame.bmClose then frame.bmClose:Hide() end
    if frame.bmGrip then frame.bmGrip:Hide() end
    Battlemon.EscClose(frame.bmName, false)
    frame.bmEmbedded = true
end

local function detach(frame)
    if not frame or not frame.bmEmbedded then
        return
    end
    frame:Hide()
    frame:SetParent(UIParent)
    frame:ClearAllPoints()
    frame:SetPoint("CENTER")
    frame:SetMovable(true)
    frame:SetClampedToScreen(true)
    frame:RegisterForDrag("LeftButton")
    frame:SetToplevel(true)
    frame:SetFrameStrata("DIALOG")
    if frame.bmEdge then frame.bmEdge:Show() end
    if frame.bmBg then frame.bmBg:Show() end
    if frame.bmClose then frame.bmClose:Show() end
    if frame.bmGrip then frame.bmGrip:Show() end
    Battlemon.EscClose(frame.bmName, true)
    frame.bmEmbedded = nil
end

local function updateTabs()
    if not main then
        return
    end
    local st = Battlemon.state or {}
    main.purse:SetText(string.format("Poké Balls |cffffffff%d|r    Points |cffffffff%d|r",
        (st.bag and st.bag.POKEBALL) or 0, st.points or 0))
    for i = 1, #PAGES do
        local page = PAGES[i]
        local btn = main.tabs[page.key]
        if btn then
            Battlemon.SetButtonEnabled(btn, (not page.battleOnly) or battleLive())
            btn:SetActive(page.key == current)
            if page.gmOnly then
                if st.gm then btn:Show() else btn:Hide() end
            end
        end
    end
end

-- One rail row: a flat button with a gold bar on its left edge while its page is open.
local function railButton(parent, page)
    local ES = Battlemon.ES
    local btn = ES.Button(parent, RAIL_W - 8, RAIL_ROW_H, page.label, function()
        if page.open then
            page.open()
        else
            Battlemon.OpenPanel(page.key)
        end
    end)
    btn.bar = ES.Solid(btn, "OVERLAY", ES.GOLD, 1)
    btn.bar:SetPoint("TOPLEFT", 0, 0)
    btn.bar:SetPoint("BOTTOMLEFT", 0, 0)
    btn.bar:SetWidth(3)
    btn.bar:Hide()
    btn.text:ClearAllPoints()
    btn.text:SetPoint("LEFT", 14, 1)
    btn.text:SetJustifyH("LEFT")
    btn.text:SetFont(ES.FONT, 13, "")
    btn.SetActive = function(self, on)
        if on then
            self.bar:Show()
            Battlemon.Fill(self.bg, 0.16, 0.12, 0.05, 1)
            self.text:SetTextColor(ES.GOLD[1], ES.GOLD[2], ES.GOLD[3])
        else
            self.bar:Hide()
            Battlemon.Fill(self.bg, ES.PANEL[1], ES.PANEL[2], ES.PANEL[3], 0.92)
            self.text:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
        end
    end
    return btn
end

local function buildShell()
    if main then
        return main
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow(SHELL_NAME, FRAME_W, FRAME_H)

    local titleBar = f:CreateTexture(nil, "ARTWORK")
    titleBar:SetPoint("TOPLEFT", 1, -1)
    titleBar:SetPoint("TOPRIGHT", -1, -1)
    titleBar:SetHeight(TITLE_H)
    Battlemon.Fill(titleBar, ES.PANEL[1], ES.PANEL[2], ES.PANEL[3], 1)
    local titleRule = f:CreateTexture(nil, "OVERLAY")
    titleRule:SetPoint("TOPLEFT", titleBar, "BOTTOMLEFT", 0, 0)
    titleRule:SetPoint("TOPRIGHT", titleBar, "BOTTOMRIGHT", 0, 0)
    titleRule:SetHeight(1)
    Battlemon.Fill(titleRule, ES.GOLD_DIM[1], ES.GOLD_DIM[2], ES.GOLD_DIM[3], 1)

    local title = ES.Text(f, 15, ES.GOLD)
    title:SetPoint("TOPLEFT", 16, -9)
    title:SetText("BATTLEMON")

    -- Worth carrying in the title bar: with one window the wallet would
    -- otherwise only be readable on Home and in the shop.
    local purse = ES.Text(f, 12, ES.TEXT)
    purse:SetPoint("TOPRIGHT", -36, -9)
    purse:SetJustifyH("RIGHT")

    local rail = CreateFrame("Frame", nil, f)
    rail:SetSize(RAIL_W, CONTENT_H)
    rail:SetPoint("TOPLEFT", PAD, -(PAD + TITLE_H))
    local railBg = ES.Solid(rail, "BACKGROUND", ES.INK, 0.92)
    railBg:SetAllPoints()
    ES.Border(rail, ES.GOLD_DIM)

    local tabs = {}
    local row = 0
    for i = 1, #PAGES do
        local page = PAGES[i]
        local btn = railButton(rail, page)
        if page.battleOnly then
            -- The battle row sits at the foot of the rail, away from the browsing pages.
            btn:SetPoint("BOTTOMLEFT", 4, 4)
        elseif page.gmOnly then
            -- Just above it, apart from the ordinary pages.
            btn:SetPoint("BOTTOMLEFT", 4, 8 + RAIL_ROW_H)
            btn:Hide()
        else
            btn:SetPoint("TOPLEFT", 4, -(4 + row * (RAIL_ROW_H + RAIL_GAP)))
            row = row + 1
        end
        btn:SetActive(false)
        tabs[page.key] = btn
    end

    local content = CreateFrame("Frame", nil, f)
    content:SetSize(CONTENT_W, CONTENT_H)
    content:SetPoint("TOPLEFT", PAD * 2 + RAIL_W, -(PAD + TITLE_H))
    local contentBg = ES.Solid(content, "BACKGROUND", ES.INK, 0.92)
    contentBg:SetAllPoints()

    f:SetScript("OnHide", function(self)
        if self.bmSuppressForfeit then
            self.bmSuppressForfeit = nil
            return
        end
        if battleLive() and Battlemon.ForfeitBattle then
            Battlemon.ForfeitBattle()
        end
    end)
    f.bmClose:SetScript("OnClick", function()
        f:Hide()
    end)

    main = { frame = f, content = content, tabs = tabs, purse = purse }
    return main
end

local function panelFor(page)
    local f = panels[page.key]
    if not f then
        f = page.build()
        if not f then
            return nil
        end
        panels[page.key] = f
        f:Hide()
    end
    if Battlemon.Unified() then
        buildShell()
        embed(f, main.content)
    end
    Battlemon.ApplyUIScale()
    return f
end

-- The single entry point every Show* funnels into. In split mode it is just
-- "show that window"; in unified mode it raises the shell and swaps the page.
function Battlemon.OpenPanel(key)
    if Battlemon.Off() then key = "options" end
    local page = pageFor(key)
    if not page then
        return nil
    end
    if not Battlemon.Unified() then
        local f = panelFor(page)
        if f then
            f:Show()
        end
        return f
    end

    buildShell()
    if not main.frame:IsShown() then
        Battlemon.ES.PopIn("bm-shell", main.frame)
    end
    main.frame:Show()
    local f = panelFor(page)
    if not f then
        return nil
    end
    if current and current ~= key and panels[current] then
        panels[current]:Hide()
    end
    local changed = current ~= key
    current = key
    f:Show()
    if changed then
        Battlemon.ES.Tween("bm-page", 0.16, 0, function(p) f:SetAlpha(p) end)
    end
    updateTabs()
    if page.refresh then
        pcall(page.refresh)
    end
    return f
end

-- A page that hides itself (a finished battle, mostly) would leave the shell
-- showing an empty content area, so hand focus back to Home.
function Battlemon.PanelClosed(key)
    if not main or not Battlemon.Unified() or current ~= key then
        return
    end
    if main.frame:IsShown() then
        Battlemon.OpenPanel("home")
    else
        current = nil
    end
end

function Battlemon.MainShown()
    return (main ~= nil) and main.frame:IsShown() and true or false
end

function Battlemon.HideMain()
    hideShell(false)
end

function Battlemon.RefreshMain()
    if main and main.frame:IsShown() then
        updateTabs()
    end
end

-- Options: the window scale for the shell and every page (split windows too).
function Battlemon.ApplyUIScale()
    local scale = Battlemon.GetOption and Battlemon.GetOption("uiScale") or 1
    if main then
        main.frame:SetScale(scale)
    end
    for _, f in pairs(panels) do
        if not f.bmEmbedded then
            f:SetScale(scale)
        else
            f:SetScale(1) -- an embedded page scales with the shell
        end
    end
end

-- Options: put the shell and every split window back in the middle of the screen.
function Battlemon.ResetWindows()
    for _, f in pairs(panels) do
        if not f.bmEmbedded then
            f:ClearAllPoints()
            f:SetPoint("CENTER")
        end
    end
    if main then
        main.frame:ClearAllPoints()
        main.frame:SetPoint("CENTER")
    end
end

function Battlemon.SetSplitMode(on)
    BattlemonDB = BattlemonDB or {}
    local want = on and true or false
    if BattlemonDB.splitWindows == want then
        return
    end
    BattlemonDB.splitWindows = want

    local was = current
    if want then
        if main then
            hideShell(true)
            Battlemon.EscClose(SHELL_NAME, false)
        end
        for _, f in pairs(panels) do
            detach(f)
        end
        current = nil
        Battlemon.ShowHub()
        -- Detaching hid every panel, which would abandon a fight in progress.
        if battleLive() and panels.battle then
            panels.battle:Show()
        end
    else
        buildShell()
        Battlemon.EscClose(SHELL_NAME, true)
        for _, f in pairs(panels) do
            f:Hide()
            embed(f, main.content)
        end
        current = nil
        Battlemon.OpenPanel(battleLive() and "battle" or (was or "home"))
    end
end

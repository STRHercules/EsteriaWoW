Battlemon = Battlemon or {}

-- EGG BOX page: every egg this character has. Eggs carried in the bags are Pokemon Egg items and hatch as you walk;
-- eggs in the Egg Box wait. Carry / Store move one between the two (EGGCARRY / EGGSTORE, src/BattlemonEggs.cpp).
-- Any Pokemon Egg item's tooltip also shows how close it is to hatching (EGGINFO).

local ui
local COLS, ROWS = 6, 3
local PER_PAGE = COLS * ROWS
local EGG_ICON = "Interface\\Icons\\INV_Egg_02"
local EGG_ENTRY = 964002          -- BattlemonBall::EGG_ITEM_ENTRY
local EGG_TAG = 2000000000        -- BattlemonBall::EGG_TAG_BASE
local RUN_SPEED, MOUNT_SPEED = 7, 14 -- yards per second on foot and on a 100% mount

Battlemon.state.eggs = Battlemon.state.eggs or { list = {} }

-- How close an egg is, in the words of the games' Summary screen, plus yards and time left.
function Battlemon.EggStatus(left, total, yardsPerStep)
    left, total = tonumber(left) or 0, math.max(1, tonumber(total) or 1)
    local yards = left * (yardsPerStep or 1)
    local words
    if left == 0 then
        words = "It's about to hatch!"
    elseif left / total <= 0.1 then
        words = "Sounds can be heard coming from inside! It will hatch soon!"
    elseif left / total <= 0.4 then
        words = "It moves around inside sometimes. It must be close to hatching."
    elseif left / total <= 0.75 then
        words = "What will hatch from this? It doesn't seem close to hatching."
    else
        words = "It looks as though this Egg will take a long time to hatch."
    end
    local function mins(speed)
        local m = math.ceil(yards / speed / 60)
        return m >= 60 and string.format("%dh %02dm", math.floor(m / 60), m % 60) or (m .. "m")
    end
    local eta = left == 0 and "" or string.format("About %d yards: %s on foot, %s mounted.", math.ceil(yards),
        mins(RUN_SPEED), mins(MOUNT_SPEED))
    return words, eta
end

local function eggs()
    return Battlemon.state.eggs
end

local function paintCell(cell, egg)
    if not egg then
        cell:Hide()
        return
    end
    local e = eggs()
    cell.egg = egg
    local done = egg.total - egg.left
    cell.bar:SetValue(done, egg.total, egg.inBag and 0.55 or 0.6, egg.inBag and 0.85 or 0.59, egg.inBag and 0.5 or 0.55)
    cell.where:SetText(egg.inBag and "|cff8cd980In your bags|r" or "|cff9a978cIn the box|r")
    cell.steps:SetText(egg.left == 0 and "Ready!" or (math.ceil(egg.left * (e.yards or 1)) .. " yd"))
    cell.action.text:SetText(egg.inBag and "Store" or "Carry")
    Battlemon.SetButtonEnabled(cell.action, egg.inBag and (e.boxed or 0) < (e.boxSize or 30) or
        (not egg.inBag))
    cell.icon:SetDesaturated(not egg.inBag)
    cell:Show()
end

function Battlemon.RefreshEggs()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local e = eggs()
    ui.hint:SetText(string.format("Carried: %d (new eggs fill your bags up to %d)   Egg Box: %d / %d   "
        .. "Only eggs in your bags hatch.", e.carried or 0, e.carryLimit or 6, e.boxed or 0, e.boxSize or 30))
    local pages = math.max(1, math.ceil(#e.list / PER_PAGE))
    ui.page = math.max(0, math.min(ui.page or 0, pages - 1))
    for i = 1, PER_PAGE do
        paintCell(ui.cells[i], e.list[ui.page * PER_PAGE + i])
    end
    ui.empty:SetText(#e.list == 0 and "No eggs yet. Leave two Pokémon at a Breeding Pen or the Day Care." or "")
    ui.pageText:SetText(pages > 1 and string.format("Page %d / %d", ui.page + 1, pages) or "")
    Battlemon.SetButtonEnabled(ui.prev, ui.page > 0)
    Battlemon.SetButtonEnabled(ui.next, ui.page + 1 < pages)
end

function Battlemon.BuildEggs()
    if ui then
        return ui.frame
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonEggFrame", 848, 552)
    local _, hint = ES.Header(f, "EGG BOX")
    hint:SetWidth(810)
    ui = { frame = f, hint = hint, cells = {}, page = 0 }

    for i = 1, PER_PAGE do
        local cell = ES.Card(f, 128, 140)
        cell:SetPoint("TOPLEFT", 18 + ((i - 1) % COLS) * 136, -70 - math.floor((i - 1) / COLS) * 148)
        cell:EnableMouse(true)
        cell.icon = cell:CreateTexture(nil, "ARTWORK")
        cell.icon:SetSize(48, 48)
        cell.icon:SetPoint("TOP", 0, -10)
        cell.icon:SetTexture(EGG_ICON)
        cell.where = ES.Text(cell, 10, ES.MUTED)
        cell.where:SetPoint("TOP", 0, -62)
        cell.bar = ES.Bar(cell, 108, 6)
        cell.bar:SetPoint("TOP", 0, -78)
        cell.steps = ES.Text(cell, 10, ES.TEXT)
        cell.steps:SetPoint("TOP", 0, -88)
        cell.action = ES.Button(cell, 100, 22, "Carry", function(self)
            local egg = self:GetParent().egg
            if egg then
                Battlemon.Send(egg.inBag and "EGGSTORE" or "EGGCARRY", tostring(egg.id))
            end
        end)
        cell.action:SetPoint("BOTTOM", 0, 8)
        cell:SetScript("OnEnter", function(self)
            if not self.egg then return end
            local words, eta = Battlemon.EggStatus(self.egg.left, self.egg.total, eggs().yards)
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine("Pokémon Egg", 1, 0.82, 0)
            GameTooltip:AddLine(words, 1, 1, 1, true)
            if eta ~= "" then GameTooltip:AddLine(eta, 0.75, 0.85, 1, true) end
            if not self.egg.inBag then
                GameTooltip:AddLine("Eggs in the box do not hatch. Carry it to start walking it.", 0.6, 0.6, 0.6, true)
            end
            GameTooltip:Show()
        end)
        cell:SetScript("OnLeave", function() GameTooltip:Hide() end)
        cell:Hide()
        ui.cells[i] = cell
    end
    ui.empty = ES.Text(f, 12, ES.MUTED)
    ui.empty:SetPoint("TOP", 0, -200)
    ui.prev = ES.Button(f, 100, 24, "Previous", function() ui.page = ui.page - 1; Battlemon.RefreshEggs() end)
    ui.prev:SetPoint("BOTTOMLEFT", 18, 16)
    ui.next = ES.Button(f, 100, 24, "Next", function() ui.page = ui.page + 1; Battlemon.RefreshEggs() end)
    ui.next:SetPoint("BOTTOMLEFT", 126, 16)
    ui.pageText = ES.Text(f, 11, ES.MUTED)
    ui.pageText:SetPoint("BOTTOMLEFT", 240, 22)

    -- Steps change as you walk: ask again every few seconds while the page is up.
    local since = 0
    f:SetScript("OnUpdate", function(_, elapsed)
        since = since + elapsed
        if since >= 5 then
            since = 0
            Battlemon.Send("EGGS")
        end
    end)
    f:SetScript("OnShow", function()
        since = 0
        Battlemon.Send("EGGS")
        Battlemon.RefreshEggs()
    end)
    f:Hide()
    return f
end

-- BM EGG <id> <left> <total> <in bags>; EGGEND <carried> <carry limit> <boxed> <box size> <yards per step x100>.
local incoming = {}
Battlemon.OnNet("EGG", function(a)
    incoming[#incoming + 1] = { id = tonumber(a[2]) or 0, left = tonumber(a[3]) or 0,
                                total = math.max(1, tonumber(a[4]) or 1), inBag = a[5] == "1" }
end)

Battlemon.OnNet("EGGEND", function(a)
    local e = eggs()
    e.list, incoming = incoming, {}
    e.carried, e.carryLimit = tonumber(a[2]) or 0, tonumber(a[3]) or 6
    e.boxed, e.boxSize = tonumber(a[4]) or 0, tonumber(a[5]) or 30
    e.yards = (tonumber(a[6]) or 100) / 100
    Battlemon.RefreshEggs()
end)

Battlemon.OnNet("EGGOPEN", function()
    if Battlemon.OpenPanel then
        Battlemon.OpenPanel("eggs")
    end
end)

-- A Pokemon Egg item's tooltip, wherever it is shown: its link carries 2000000000 + the egg id.
local infos = {} -- egg id -> { at, left, total, yards }

local function eggId(link)
    local entry, enchant = string.match(link or "", "item:(%d+):(%d+)")
    entry, enchant = tonumber(entry), tonumber(enchant)
    if entry == EGG_ENTRY and enchant and enchant > EGG_TAG then
        return enchant - EGG_TAG
    end
end

local function addEggLines(tip, info)
    local words, eta = Battlemon.EggStatus(info.left, info.total, info.yards)
    tip:AddLine(" ")
    tip:AddLine(words, 1, 1, 1, true)
    if eta ~= "" then
        tip:AddLine(eta, 0.75, 0.85, 1, true)
    end
    tip:Show()
end

local function onItem(tip)
    local _, link = tip:GetItem()
    local id = eggId(link)
    if not id then
        return
    end
    local info = infos[id]
    if info and info.left and GetTime() - info.at < 10 then
        addEggLines(tip, info)
    elseif not info or GetTime() - info.at >= 3 then
        infos[id] = { at = GetTime() }
        tip.bmEgg = id
        Battlemon.Send("EGGINFO", tostring(id))
    end
end

for _, tip in ipairs({ GameTooltip, ItemRefTooltip }) do
    if tip then
        tip:HookScript("OnTooltipSetItem", onItem)
        tip:HookScript("OnHide", function(self) self.bmEgg = nil end)
    end
end

Battlemon.OnNet("EGGINFO", function(a)
    local id = tonumber(a[2]) or 0
    infos[id] = { at = GetTime(), left = tonumber(a[3]) or 0, total = math.max(1, tonumber(a[4]) or 1),
                  yards = (tonumber(a[5]) or 100) / 100 }
    -- A tooltip still showing this egg gets its lines now.
    for _, tip in ipairs({ GameTooltip, ItemRefTooltip }) do
        if tip and tip:IsShown() and tip.bmEgg == id then
            tip.bmEgg = nil
            addEggLines(tip, infos[id])
        end
    end
end)

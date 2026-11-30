Battlemon = Battlemon or {}

-- BREEDING PEN page: the two Pokémon in this character's pen, how they get along, the next egg and the eggs waiting.
-- Using the pen in a house opens it (PENOPEN) with every button live; anywhere else it is the same page as a status
-- view, since the server only accepts PENPUT / PENTAKE / PENCOLLECT next to a pen (src/BattlemonPen.cpp).

local ui
local LIST = 7
local EGG_ICON = "Interface\\Icons\\INV_Egg_02"

Battlemon.state.pen = Battlemon.state.pen or { mons = {} }

local function pen()
    return Battlemon.state.pen
end

local function clock(seconds)
    seconds = math.max(0, math.floor(seconds))
    local h, m, s = math.floor(seconds / 3600), math.floor(seconds % 3600 / 60), seconds % 60
    if h > 0 then
        return string.format("%dh %02dm", h, m)
    end
    return string.format("%dm %02ds", m, s)
end

-- Stored Pokémon that may go in: owned and not in the party (the server checks again).
local function boxed()
    local party = {}
    for _, id in ipairs(Battlemon.state.partySlots or {}) do
        party[id] = true
    end
    local out = {}
    for id, row in pairs(Battlemon.state.owned or {}) do
        if not party[id] and (row.hp or 0) >= 0 then
            out[#out + 1] = row
        end
    end
    table.sort(out, function(a, b) return a.id < b.id end)
    return out
end

local function paintCard(card, mon, at)
    if not mon then
        card.name:SetText("|cff9a978cEmpty|r")
        card.sub:SetText(at and "Leave a Pokémon from the list." or "")
        card.model:Hide()
        card.take:Hide()
        return
    end
    local gender = mon.gender == "M" and "|cff6fa8ff♂|r" or mon.gender == "F" and "|cffff7fa8♀|r" or ""
    card.name:SetText((mon.shiny and "|cffffd200*|r " or "") .. mon.name .. "  " .. gender)
    card.sub:SetText("Lv. " .. mon.level)
    local sprite = Battlemon.FormSprite and Battlemon.FormSprite(mon.formId)
    if sprite and Battlemon.SetPokemonTexture(card.model, "Front", sprite, mon.shiny) then
        card.model:Show()
    else
        card.model:Hide()
    end
    card.take.ownedId = mon.ownedId
    card.take:Show()
    Battlemon.SetButtonEnabled(card.take, at)
end

function Battlemon.RefreshPen()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local ES = Battlemon.ES
    local p = pen()
    local at = p.atPen and true or false
    ui.hint:SetText(at and "|cffe8c46bAt your Breeding Pen.|r Leave two Pokémon, take them back, collect eggs."
        or "Viewing from afar. Visit a Breeding Pen in your house to change the pair or collect eggs.")
    paintCard(ui.cards[1], p.mons[1], at)
    paintCard(ui.cards[2], p.mons[2], at)
    if (p.verdict or "") ~= "" then
        ui.verdict:SetText("They " .. p.verdict .. ".")
        ui.verdict:SetTextColor(ES.GOOD[1], ES.GOOD[2], ES.GOOD[3])
    else
        ui.verdict:SetText(p.why or "")
        ui.verdict:SetTextColor(ES.MUTED[1], ES.MUTED[2], ES.MUTED[3])
    end
    local eggs = p.eggs or 0
    for i, icon in ipairs(ui.eggs) do
        icon:SetAlpha(i <= eggs and 1 or 0.18)
    end
    ui.eggText:SetText(eggs == 0 and "No eggs waiting" or eggs == 1 and "1 egg waiting" or (eggs .. " eggs waiting"))
    ui.collect.text:SetText(eggs > 0 and ("Collect " .. (eggs == 1 and "the egg" or (eggs .. " eggs"))) or "Collect")
    Battlemon.SetButtonEnabled(ui.collect, at and eggs > 0)

    local list = boxed()
    local room = at and #p.mons < 2
    ui.listTitle:SetText(room and "LEAVE A POKÉMON" or "")
    ui.page = math.max(0, math.min(ui.page or 0, math.floor(math.max(#list - 1, 0) / LIST)))
    for i = 1, LIST do
        local row, mon = ui.rows[i], list[ui.page * LIST + i]
        if room and mon then
            row.ownedId = mon.id
            row.text:SetText(string.format("Lv.%d %s%s", mon.level or 1, mon.shiny and "Shiny " or "",
                Battlemon.FormName and Battlemon.FormName(mon.formId, mon.name) or mon.name or "?"))
            row:Show()
        else
            row:Hide()
        end
    end
    if room and #list == 0 then
        ui.listEmpty:SetText("No stored Pokémon. Party Pokémon cannot stay; move one to a box first.")
    else
        ui.listEmpty:SetText("")
    end
    local pages = math.ceil(#list / LIST)
    if room and pages > 1 then ui.prev:Show(); ui.next:Show() else ui.prev:Hide(); ui.next:Hide() end
    Battlemon.SetButtonEnabled(ui.prev, ui.page > 0)
    Battlemon.SetButtonEnabled(ui.next, ui.page + 1 < pages)
end

function Battlemon.BuildPen()
    if ui then
        return ui.frame
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonPenFrame", 848, 552)
    local _, hint = ES.Header(f, "BREEDING PEN")
    ui = { frame = f, hint = hint, cards = {}, eggs = {}, rows = {}, page = 0 }

    for i = 1, 2 do
        local card = ES.Card(f, 230, 300, i == 1 and "FIRST" or "SECOND")
        card:SetPoint("TOPLEFT", 18 + (i - 1) * 244, -72)
        card.model = card:CreateTexture(nil, "ARTWORK")
        card.model:SetSize(200, 200)
        card.model:SetPoint("TOP", 0, -24)
        card.name = ES.Text(card, 14, ES.TEXT)
        card.name:SetPoint("TOP", 0, -228)
        card.sub = ES.Text(card, 11, ES.MUTED)
        card.sub:SetPoint("TOP", 0, -248)
        card.sub:SetWidth(210)
        card.take = ES.Button(card, 140, 24, "Take back", function(self)
            Battlemon.Send("PENTAKE", tostring(self.ownedId or 0))
        end)
        card.take:SetPoint("BOTTOM", 0, 10)
        ui.cards[i] = card
    end

    local status = ES.Card(f, 230, 300, "EGGS")
    status:SetPoint("TOPLEFT", 506, -72)
    ui.verdict = ES.Text(status, 12, ES.TEXT)
    ui.verdict:SetPoint("TOPLEFT", 14, -30)
    ui.verdict:SetWidth(202)
    ui.verdict:SetJustifyH("LEFT")
    ui.timer = ES.Text(status, 20, ES.GOLD)
    ui.timer:SetPoint("TOP", 0, -96)
    ui.timerLabel = ES.Text(status, 10, ES.MUTED)
    ui.timerLabel:SetPoint("TOP", 0, -122)
    for i = 1, 3 do
        local icon = status:CreateTexture(nil, "ARTWORK")
        icon:SetSize(44, 44)
        icon:SetPoint("TOP", (i - 2) * 56, -150)
        icon:SetTexture(EGG_ICON)
        ui.eggs[i] = icon
    end
    ui.eggText = ES.Text(status, 12, ES.TEXT)
    ui.eggText:SetPoint("TOP", 0, -202)
    ui.collect = ES.Button(status, 200, 30, "Collect", function() Battlemon.Send("PENCOLLECT") end, true)
    ui.collect:SetPoint("BOTTOM", 0, 14)

    ui.listTitle = ES.Text(f, 10, ES.GOLD)
    ui.listTitle:SetPoint("TOPLEFT", 18, -384)
    ui.listEmpty = ES.Text(f, 11, ES.MUTED)
    ui.listEmpty:SetPoint("TOPLEFT", 18, -402)
    for i = 1, LIST do
        local row = ES.Button(f, 340, 20, "", function(self)
            Battlemon.Send("PENPUT", tostring(self.ownedId or 0))
        end)
        row:SetPoint("TOPLEFT", 18 + ((i - 1) % 2) * 350, -400 - math.floor((i - 1) / 2) * 24)
        row.text:ClearAllPoints()
        row.text:SetPoint("LEFT", 10, 0)
        row:Hide()
        ui.rows[i] = row
    end
    ui.prev = ES.Button(f, 90, 22, "Previous", function() ui.page = ui.page - 1; Battlemon.RefreshPen() end)
    ui.prev:SetPoint("TOPLEFT", 718, -400)
    ui.next = ES.Button(f, 90, 22, "Next", function() ui.page = ui.page + 1; Battlemon.RefreshPen() end)
    ui.next:SetPoint("TOPLEFT", 718, -426)

    -- The next egg counts down here between server updates.
    f:SetScript("OnUpdate", function()
        local p = pen()
        if (p.nextIn or 0) > 0 and p.at then
            local left = p.nextIn - (GetTime() - p.at)
            ui.timer:SetText(clock(left))
            ui.timerLabel:SetText(left > 0 and "until the next egg" or "an egg should be waiting")
        else
            ui.timer:SetText((p.eggs or 0) >= 3 and "Full" or "-")
            ui.timerLabel:SetText((p.eggs or 0) >= 3 and "collect to make room" or "no egg on the way")
        end
    end)
    f:SetScript("OnShow", function()
        Battlemon.Send("PEN")
        Battlemon.RefreshPen()
    end)
    f:Hide()
    return f
end

-- BM PEN <at pen> <eggs> <seconds to next> <verdict> <why>; PENMON <slot> <owned> <form> <shiny> <level> <gender>
-- <name>; PENEND; PENOPEN (someone used a pen: bring the page up).
Battlemon.OnNet("PEN", function(a)
    local p = pen()
    p.atPen = a[2] == "1"
    p.eggs = tonumber(a[3]) or 0
    p.nextIn = tonumber(a[4]) or 0
    p.at = GetTime()
    p.verdict = a[5] or ""
    p.why = a[6] or ""
    p.mons = {}
end)

Battlemon.OnNet("PENMON", function(a)
    local p = pen()
    p.mons[#p.mons + 1] = { slot = tonumber(a[2]) or 0, ownedId = tonumber(a[3]) or 0, formId = tonumber(a[4]) or 0,
                            shiny = a[5] == "1", level = tonumber(a[6]) or 1, gender = a[7] or "N",
                            name = a[8] or "Pokémon" }
end)

Battlemon.OnNet("PENEND", function()
    Battlemon.RefreshPen()
end)

Battlemon.OnNet("PENOPEN", function()
    if Battlemon.OpenPanel then
        Battlemon.OpenPanel("pen")
    end
end)

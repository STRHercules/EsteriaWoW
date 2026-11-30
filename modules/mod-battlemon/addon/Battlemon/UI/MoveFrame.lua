Battlemon = Battlemon or {}

local ui
local ownedId = 0
local picks = { "", "", "", "" }
local selectedSlot = 1
local filter = ""
local freeOnly = false
local ROW = 24
local VISIBLE = 17

-- The server refuses move changes mid-battle; mirror that in the UI so the
-- button never looks available when it isn't. BattleFrame owns the answer.
local function inBattle()
    return Battlemon.InBattle and Battlemon.InBattle() or false
end

-- Ignore a pool that belongs to a Pokemon we are no longer looking at.
local function learnset()
    local ls = Battlemon.state.learnset
    if not ls or ls.ownedId ~= ownedId then
        return { ownedId = ownedId, cost = 0, moves = {}, ready = false }
    end
    return ls
end

local function moveDef(internal)
    return (Battlemon.MovesByInternal or {})[internal or ""]
end

local function moveLabel(internal)
    local mv = moveDef(internal)
    return (mv and mv.name) or internal or ""
end

local function pointsLeft()
    return Battlemon.state.points or 0
end

-- What this set of picks would cost right now: tutor moves that have never been
-- paid for on this Pokemon, and only the ones actually slotted.
local function pendingCost()
    local ls = learnset()
    local cost = 0
    for i = 1, 4 do
        if picks[i] ~= "" then
            for _, m in ipairs(ls.moves or {}) do
                if m.internal == picks[i] and m.tutor and not m.paid then
                    cost = cost + (ls.cost or 0)
                end
            end
        end
    end
    return cost
end

local function isPicked(internal)
    for i = 1, 4 do
        if picks[i] == internal then
            return i
        end
    end
end

local function resetPicks()
    local row = (Battlemon.state.owned or {})[ownedId]
    for i = 1, 4 do
        picks[i] = (row and row.move and row.move[i]) or ""
    end
    selectedSlot = 1
end

local function poolEntries()
    local ls = learnset()
    local needle = string.lower(filter)
    local out = {}
    for _, m in ipairs(ls.moves or {}) do
        local mv = moveDef(m.internal)
        local name = (mv and mv.name) or m.internal
        local free = (not m.tutor) or m.paid
        if (not freeOnly or free)
            and (needle == "" or string.find(string.lower(name), needle, 1, true)
                or (mv and mv.type and string.find(string.lower(mv.type), needle, 1, true))) then
            table.insert(out, { entry = m, def = mv, name = name, free = free })
        end
    end
    table.sort(out, function(a, b)
        if a.free ~= b.free then
            return a.free
        end
        if a.free and (a.entry.level or 0) ~= (b.entry.level or 0) then
            return (a.entry.level or 0) < (b.entry.level or 0)
        end
        return a.name < b.name
    end)
    return out
end

local function assign(internal)
    local at = isPicked(internal)
    if at then
        picks[at] = ""
    else
        picks[selectedSlot] = internal
        selectedSlot = (selectedSlot % 4) + 1
    end
    Battlemon.RefreshMoves()
end

function Battlemon.RefreshMoves()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local ES = Battlemon.ES
    local ls = learnset()
    local row = (Battlemon.state.owned or {})[ownedId]

    if row then
        ui.title:SetText(Battlemon.ShinyName(Battlemon.FormName(row.formId, row.name), row.shiny))
        ui.sub:SetText(string.format("Level %d   ·   |cffffd45a%d|r points   ·   tutor move |cffffd45a%d|r",
            row.level or 1, pointsLeft(), ls.cost or 0))
        Battlemon.SetPokemonTexture(ui.icon, "Front", Battlemon.FormSprite(row.formId, row.sprite), row.shiny)
        ui.icon:Show()
        ES.Turntable(ui.icon, 0.3)
    else
        ui.title:SetText("MOVES")
        ui.sub:SetText("")
        ui.icon:Hide()
    end

    for i = 1, 4 do
        local btn = ui.slots[i]
        local mv = moveDef(picks[i])
        if picks[i] == "" then
            btn.name:SetText("(empty)")
            btn.name:SetTextColor(0.55, 0.56, 0.60)
            btn.info:SetText("")
            btn.pill:SetType("")
            Battlemon.Fill(btn.stripe, ES.GOLD_DIM[1], ES.GOLD_DIM[2], ES.GOLD_DIM[3], 0.4)
        else
            btn.name:SetText(moveLabel(picks[i]))
            btn.name:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
            btn.info:SetText(mv and string.format("%s   ·   Pow %s   ·   PP %s",
                mv.category or "", tostring(mv.power or "-"), tostring(mv.pp or "-")) or "")
            btn.pill:SetType(mv and mv.type or "")
            local r, g, b = Battlemon.TypeRGB(mv and mv.type)
            Battlemon.Fill(btn.stripe, r, g, b, 1)
        end
        local chosen = i == selectedSlot
        local fill = chosen and { 0.16, 0.12, 0.05 } or ES.PANEL
        Battlemon.Fill(btn.bg, fill[1], fill[2], fill[3], 1)
        ES.Tint(btn.lines, chosen and ES.GOLD or ES.GOLD_DIM, 1)
    end

    local list = poolEntries()
    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    for i = 1, VISIBLE do
        local e = list[offset + i]
        local btn = ui.rows[i]
        if e then
            btn:Show()
            btn.internal = e.entry.internal
            btn.name:SetText(e.name)
            local mv = e.def
            local r, g, b = Battlemon.TypeRGB(mv and mv.type)
            btn.name:SetTextColor(r, g, b)
            Battlemon.Fill(btn.stripe, r, g, b, 1)
            btn.info:SetText(mv and string.format("%s  ·  %s  ·  Pow %s  ·  PP %s",
                mv.type or "", mv.category or "", tostring(mv.power or "-"), tostring(mv.pp or "-")) or "")
            if not e.entry.tutor then
                -- Level 0 is the catalog's marker for a move known on evolution.
                local lv = e.entry.level or 1
                btn.tag:SetText(lv == 0 and "evo" or ("Lv." .. tostring(lv)))
                btn.tag:SetTextColor(0.62, 0.86, 0.62)
            elseif e.entry.paid then
                btn.tag:SetText("owned")
                btn.tag:SetTextColor(0.62, 0.86, 0.62)
            else
                btn.tag:SetText(tostring(ls.cost or 0) .. " pts")
                btn.tag:SetTextColor(1, 0.82, 0.36)
            end
            if isPicked(e.entry.internal) then
                Battlemon.Fill(btn.bg, 0.08, 0.14, 0.09, 1)
                btn.check:Show()
            else
                Battlemon.Fill(btn.bg, ES.INK[1], ES.INK[2], ES.INK[3], 1)
                btn.check:Hide()
            end
        else
            btn:Hide()
            btn.internal = nil
        end
    end

    local cost = pendingCost()
    if not ls.ready then
        ui.hint:SetText("Loading move pool...")
    elseif cost > pointsLeft() then
        ui.hint:SetText(string.format("|cffff6060Costs %d points, you have %d.|r", cost, pointsLeft()))
    elseif cost > 0 then
        ui.hint:SetText(string.format("Saving will spend |cffffd45a%d|r points.", cost))
    else
        ui.hint:SetText("Click a slot, then a move. Click a picked move again to clear it.")
    end
    Battlemon.SetButtonEnabled(ui.save, ls.ready and cost <= pointsLeft())
    ui.freeBtn.text:SetText(freeOnly and "ALL MOVES" or "FREE ONLY")
    if freeOnly then
        ES.Tint(ui.freeBtn.lines, ES.GOOD, 1)
    else
        ES.Tint(ui.freeBtn.lines, ES.GOLD_DIM, 1)
    end
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonMoveFrame", 848, 552)

    local title, sub = ES.Header(f, "MOVES")

    -- Left column: the Pokémon on a small turntable, then its four slots.
    local stage = ES.Card(f, 300, 132)
    stage:SetPoint("TOPLEFT", 16, -68)
    local scene = ES.Gradient(stage:CreateTexture(nil, "BORDER"), "VERTICAL", ES.INK, 1, { 0.12, 0.10, 0.06 }, 1)
    scene:SetPoint("TOPLEFT", 1, -1)
    scene:SetPoint("BOTTOMRIGHT", -1, 1)
    local icon = stage:CreateTexture(nil, "ARTWORK")
    icon:SetSize(296, 128)
    icon:SetPoint("CENTER")

    local slots = {}
    for i = 1, 4 do
        local btn = CreateFrame("Button", nil, f)
        btn:SetSize(300, 58)
        btn:SetPoint("TOPLEFT", 16, -208 - ((i - 1) * 64))
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.PANEL, 1)
        btn.bg:SetAllPoints()
        btn.lines = ES.Border(btn, ES.GOLD_DIM)
        btn.stripe = ES.Stripe(btn)
        btn.slot = ES.Text(btn, 10, ES.GOLD)
        btn.slot:SetPoint("TOPLEFT", 12, -7)
        btn.slot:SetText("MOVE " .. i)
        btn.pill = ES.TypePill(btn, 64)
        btn.pill:SetPoint("TOPRIGHT", -8, -7)
        btn.name = ES.Text(btn, 14, ES.TEXT)
        btn.name:SetPoint("TOPLEFT", 12, -22)
        btn.name:SetJustifyH("LEFT")
        btn.info = ES.Text(btn, 11, ES.MUTED)
        btn.info:SetPoint("BOTTOMLEFT", 12, 6)
        btn.info:SetJustifyH("LEFT")
        btn:RegisterForClicks("LeftButtonUp", "RightButtonUp")
        btn:SetScript("OnEnter", function(self) ES.Tint(self.lines, ES.GOLD, 1) end)
        btn:SetScript("OnLeave", function() Battlemon.RefreshMoves() end)
        btn:SetScript("OnClick", function(_, button)
            Battlemon.ClickSound()
            if button == "RightButton" then
                picks[i] = ""
            end
            selectedSlot = i
            Battlemon.RefreshMoves()
        end)
        slots[i] = btn
    end

    local hint = ES.Text(f, 11, ES.MUTED)
    hint:SetPoint("TOPLEFT", 18, -466)
    hint:SetWidth(296)
    hint:SetJustifyH("LEFT")

    local save = ES.Button(f, 180, 36, "SAVE MOVES", function()
        local parts = { tostring(ownedId) }
        for i = 1, 4 do
            table.insert(parts, picks[i])
        end
        Battlemon.Send("SETMOVES", table.concat(parts, ","))
    end, true)
    save:SetPoint("BOTTOMLEFT", 16, 16)

    local revert = ES.Button(f, 112, 36, "REVERT", function()
        resetPicks()
        Battlemon.RefreshMoves()
    end)
    revert:SetPoint("LEFT", save, "RIGHT", 8, 0)

    -- Right column: search, the free-only toggle, and the move pool.
    local search = ES.EditBox(f, 360, 26, "BattlemonMoveSearch", "Search by move or type")
    search:SetPoint("TOPLEFT", 332, -68)
    search:SetMaxLetters(24)
    search:SetScript("OnTextChanged", function(self)
        self.bmSync(self)
        filter = self:GetText() or ""
        if ui then
            FauxScrollFrame_SetOffset(ui.scroll, 0)
            local bar = getglobal("BattlemonMoveScrollScrollBar")
            if bar then
                bar:SetValue(0)
            end
        end
        Battlemon.RefreshMoves()
    end)
    search:SetScript("OnEscapePressed", function(self)
        self:SetText("")
        self:ClearFocus()
    end)

    local freeBtn = ES.Button(f, 124, 26, "FREE ONLY", function()
        freeOnly = not freeOnly
        Battlemon.RefreshMoves()
    end)
    freeBtn:SetPoint("TOPRIGHT", -16, -68)

    local listFrame = ES.Card(f, 500, VISIBLE * ROW + 10)
    listFrame:SetPoint("TOPLEFT", 332, -102)

    local scroll = CreateFrame("ScrollFrame", "BattlemonMoveScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -5)
    scroll:SetPoint("BOTTOMRIGHT", -26, 5)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, Battlemon.RefreshMoves)
    end)

    local rows = {}
    for i = 1, VISIBLE do
        local btn = CreateFrame("Button", nil, listFrame)
        btn:SetSize(464, ROW - 2)
        btn:SetPoint("TOPLEFT", 6, -((i - 1) * ROW) - 5)
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.INK, 1)
        btn.bg:SetAllPoints()
        btn.hover = ES.Solid(btn, "BORDER", ES.GOLD, 0)
        btn.hover:SetAllPoints()
        btn.stripe = ES.Stripe(btn)
        btn.check = ES.Text(btn, 12, ES.GOOD)
        btn.check:SetPoint("LEFT", 8, 0)
        btn.check:SetText("+")
        btn.check:Hide()
        btn.name = ES.Text(btn, 13, ES.TEXT)
        btn.name:SetPoint("LEFT", 20, 0)
        btn.name:SetJustifyH("LEFT")
        btn.name:SetWidth(140)
        btn.info = ES.Text(btn, 11, ES.MUTED)
        btn.info:SetPoint("LEFT", 164, 0)
        btn.info:SetJustifyH("LEFT")
        btn.info:SetWidth(236)
        btn.tag = ES.Text(btn, 11, ES.GOLD)
        btn.tag:SetPoint("RIGHT", -8, 0)
        btn.tag:SetJustifyH("RIGHT")
        btn:SetScript("OnEnter", function(self)
            Battlemon.Fill(self.hover, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0.08)
            local mv = moveDef(self.internal)
            if mv and mv.description and GameTooltip then
                GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
                GameTooltip:SetText(mv.name or self.internal, 1, 0.82, 0)
                GameTooltip:AddLine(string.format("Accuracy %s", tostring(mv.accuracy or "-")), 0.8, 0.8, 0.8)
                GameTooltip:AddLine(mv.description, 1, 1, 1, true)
                GameTooltip:Show()
            end
        end)
        btn:SetScript("OnLeave", function(self)
            Battlemon.Fill(self.hover, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0)
            if GameTooltip then GameTooltip:Hide() end
        end)
        btn:SetScript("OnClick", function(self)
            if self.internal then
                Battlemon.ClickSound()
                assign(self.internal)
            end
        end)
        rows[i] = btn
    end

    f:SetScript("OnShow", function()
        ES.FadeIn("bm-moves-stage", stage, 0.25)
        ES.Stagger("bm-moves-slot", slots, 0.05)
    end)

    ui = {
        frame = f, slots = slots, rows = rows, scroll = scroll, search = search,
        title = title, sub = sub, icon = icon, hint = hint, save = save, freeBtn = freeBtn,
    }
    return ui
end

-- The MOVES tab can be clicked with nothing selected on the Party page, so fall
-- back to whoever leads the party rather than opening a manager with no Pokemon
-- behind it, which just sits on "Loading move pool..." forever.
local function defaultOwnedId()
    local owned = Battlemon.state.owned or {}
    if ownedId ~= 0 and owned[ownedId] then
        return ownedId
    end
    local slots = Battlemon.state.partySlots or {}
    for i = 1, 6 do
        local id = slots[i] or 0
        if id ~= 0 and owned[id] then
            return id
        end
    end
    local first
    for id in pairs(owned) do
        if not first or id < first then
            first = id
        end
    end
    return first or 0
end

function Battlemon.ShowMoves(id)
    if inBattle() then
        Battlemon.Print("You can't change moves during a battle.")
        return
    end
    id = tonumber(id) or 0
    if id == 0 then
        id = defaultOwnedId()
    end
    if id == 0 then
        Battlemon.Print("Catch a Pokémon first.")
        return
    end
    Battlemon.EnsureData()
    ownedId = id
    filter = ""
    build()
    ui.search:SetText("")
    resetPicks()
    -- The pool is level and purchase dependent, so always ask the server.
    Battlemon.state.learnset = { ownedId = id, cost = 0, moves = {}, ready = false }
    Battlemon.Send("LEARNSET", tostring(id))
    Battlemon.OpenPanel("moves")
    Battlemon.RefreshMoves()
end

function Battlemon.BuildMoves()
    return build().frame
end

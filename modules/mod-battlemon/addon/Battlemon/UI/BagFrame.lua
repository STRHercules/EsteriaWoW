Battlemon = Battlemon or {}

-- The out-of-battle bag: every item, one tab per pocket. Revives, training items, TMs and stones are used here;
-- potions and cures only work in battle because damage and status never carry over. TAKE OUT turns bag items into
-- WoW items (trade, mail, auction house); right-clicking one, or FROM WOW BAGS, puts them back.

local ui
local selectedItem = nil
local ROW = 34
local VISIBLE = 8

-- The catalog's pockets, in the order of the tabs; mail (6) sits with the other items.
local POCKETS = {
    { id = 2, label = "MEDICINE" }, { id = 3, label = "BALLS" }, { id = 7, label = "BATTLE ITEMS" },
    { id = 5, label = "BERRIES" }, { id = 4, label = "TMs & HMs" }, { id = 1, label = "ITEMS" },
    { id = 8, label = "KEY ITEMS" },
}
local pocket = 2

local function pocketOf(internal)
    local def = (Battlemon.Items or {})[internal]
    local p = def and tonumber(def.pocket) or 1
    if p == 6 or p < 1 or p > 8 then
        p = 1
    end
    return p
end

local REVIVES = { REVIVE = true, MAXREVIVE = true, REVIVALHERB = true }

-- Out-of-battle training and evolution items: EV vitamins, feathers and berries, Rare Candy and Exp. Candies, and the mints.
local TRAINING = {
    HPUP = true, PROTEIN = true, IRON = true, CALCIUM = true, ZINC = true, CARBOS = true,
    HEALTHFEATHER = true, MUSCLEFEATHER = true, RESISTFEATHER = true, GENIUSFEATHER = true,
    CLEVERFEATHER = true, SWIFTFEATHER = true, POMEGBERRY = true, KELPSYBERRY = true, QUALOTBERRY = true,
    HONDEWBERRY = true, GREPABERRY = true, TAMATOBERRY = true, RARECANDY = true, EXPCANDYXS = true,
    EXPCANDYS = true, EXPCANDYM = true, EXPCANDYL = true, EXPCANDYXL = true,
    BOTTLECAP = true, GOLDBOTTLECAP = true, TARTAPPLE = true, SWEETAPPLE = true, CRACKEDPOT = true,
    FIRESTONE = true, WATERSTONE = true, THUNDERSTONE = true, LEAFSTONE = true, MOONSTONE = true, SUNSTONE = true,
    SHINYSTONE = true, DUSKSTONE = true, DAWNSTONE = true, ICESTONE = true,
    PPUP = true, PPMAX = true,
}
-- Items that need a choice before the Pokemon: a stat for the Bottle Cap, a move slot for PP Up / PP Max.
local PICKS_MOVE = { PPUP = true, PPMAX = true }

-- Items the catalog data may not know yet (they were added after it was generated).
local EXTRA_NAMES = { BOTTLECAP = "Bottle Cap", GOLDBOTTLECAP = "Gold Bottle Cap" }
local STATS = { "HP", "Atk", "Def", "SpA", "SpD", "Spe" }
local selectedStat = 1 -- Stat order index (0 = HP) sent with a Bottle Cap

-- TMs and HMs are never used up: they teach their move to a Pokemon that can learn it.
local function isMachine(internal)
    return internal ~= nil and string.find(internal, "^[TH]M%d+$") ~= nil
end

local function isTraining(internal)
    return internal ~= nil and (TRAINING[internal] or string.find(internal, "MINT$") ~= nil or isMachine(internal))
        or false
end

local function itemName(internal)
    local def = (Battlemon.Items or {})[internal]
    return (def and def.name) or EXTRA_NAMES[internal] or internal
end

-- What the bag holds in one pocket.
local function bagList(which)
    local t = {}
    for internal, count in pairs(Battlemon.state.bag or {}) do
        if count > 0 and pocketOf(internal) == which then
            table.insert(t, { internal = internal, count = count, name = itemName(internal) })
        end
    end
    table.sort(t, function(a, b) return a.name < b.name end)
    return t
end

local function ownedList()
    local t = {}
    for _, row in pairs(Battlemon.state.owned or {}) do
        table.insert(t, row)
    end
    local name = {}
    for i = 1, #t do
        name[t[i]] = string.lower(Battlemon.FormName(t[i].formId, t[i].name) or "")
    end
    table.sort(t, function(a, b)
        -- Fainted first: they are the only ones anything here can help.
        local ad, bd = (a.hp or 0) <= 0, (b.hp or 0) <= 0
        if ad ~= bd then
            return ad
        end
        if name[a] ~= name[b] then
            return name[a] < name[b]
        end
        return (a.id or 0) < (b.id or 0)
    end)
    return t
end

local function reviveText(secs)
    if secs <= 0 then
        return "|cffd05050FAINTED|r"
    elseif secs < 60 then
        return string.format("|cffd05050FAINTED|r |cff8a8f99back in %ds|r", secs)
    end
    return string.format("|cffd05050FAINTED|r |cff8a8f99back in %dm|r", math.ceil(secs / 60))
end

-- Colour of the accent stripe on an item row: revives red, training gold, the rest (battle-only medicine) cool.
local function itemAccent(internal)
    local ES = Battlemon.ES
    if REVIVES[internal] then return ES.BAD end
    if isTraining(internal) then return ES.GOLD end
    return ES.COOL
end

function Battlemon.RefreshBag()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local ES = Battlemon.ES

    local items = bagList(pocket)
    if selectedItem and ((Battlemon.state.bag or {})[selectedItem] == nil or pocketOf(selectedItem) ~= pocket) then
        selectedItem = nil
    end
    for _, tab in ipairs(ui.tabs) do
        local n = #bagList(tab.pocket)
        tab.text:SetText(n > 0 and (tab.label .. "  |cff9a9990" .. n .. "|r") or tab.label)
        tab:SetActive(tab.pocket == pocket)
    end
    Battlemon.SetButtonEnabled(ui.takeOne, selectedItem ~= nil)
    Battlemon.SetButtonEnabled(ui.takeAll, selectedItem ~= nil)
    FauxScrollFrame_Update(ui.itemScroll, #items, VISIBLE, ROW)
    local itemOffset = FauxScrollFrame_GetOffset(ui.itemScroll) or 0
    for i = 1, VISIBLE do
        local e = items[itemOffset + i]
        local btn = ui.items[i]
        if e then
            btn:Show()
            btn.internal = e.internal
            btn.name:SetText(e.name)
            btn.icon:SetTexture(Battlemon.ItemIcon(e.internal))
            btn.count:SetText("x" .. e.count)
            local c = itemAccent(e.internal)
            Battlemon.Fill(btn.stripe, c[1], c[2], c[3], 1)
            local chosen = e.internal == selectedItem
            local fill = chosen and { 0.16, 0.12, 0.05 } or ES.INK
            Battlemon.Fill(btn.bg, fill[1], fill[2], fill[3], 1)
            ES.Tint(btn.lines, chosen and ES.GOLD or ES.GOLD_DIM, chosen and 1 or 0.35)
            if chosen then
                btn.name:SetTextColor(ES.GOLD[1], ES.GOLD[2], ES.GOLD[3])
            else
                btn.name:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
            end
        else
            btn:Hide()
            btn.internal = nil
        end
    end
    if #items == 0 then
        ui.emptyBag:Show()
    else
        ui.emptyBag:Hide()
    end

    local def = selectedItem and (Battlemon.Items or {})[selectedItem]
    if selectedItem then
        ui.itemIcon:SetTexture(Battlemon.ItemIcon(selectedItem))
        ui.itemIcon:Show()
        ui.itemName:SetText(itemName(selectedItem))
        ui.itemDesc:SetText((def and def.description) or "")
    else
        ui.itemIcon:Hide()
        ui.itemName:SetText("No item chosen")
        ui.itemDesc:SetText("Pick an item. Revives, training items, TMs and stones are used here; TAKE OUT makes "
            .. "WoW items to trade or sell.")
    end

    local movePick = PICKS_MOVE[selectedItem]
    for i = 1, 6 do
        local b = ui.statButtons[i]
        if selectedItem == "BOTTLECAP" or (movePick and i <= 4) then
            b:Show()
            b.text:SetText(movePick and ("Move " .. i) or STATS[i])
            b:SetActive(selectedStat == i - 1)
        else
            b:Hide()
        end
    end

    local list = ownedList()
    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    local training = isTraining(selectedItem)
    local usable = selectedItem and (REVIVES[selectedItem] or training)
    for i = 1, VISIBLE do
        local row = list[offset + i]
        local btn = ui.rows[i]
        if row then
            btn:Show()
            btn.ownedId = row.id
            local down = (row.hp or 0) <= 0
            Battlemon.SetPokemonTexture(btn.icon, "Front",
                Battlemon.FormSprite(row.formId, row.sprite), row.shiny)
            btn.icon:SetAlpha(down and 0.5 or 1)
            btn.name:SetText(Battlemon.ShinyName(Battlemon.FormName(row.formId, row.name), row.shiny))
            btn.info:SetText(down
                and reviveText(row.reviveIn or 0)
                or string.format("Lv.%d   |cff70a070ready|r", row.level or 1))
            btn.usable = (usable and (training or down)) or false
            if btn.usable then
                btn.name:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
                Battlemon.Fill(btn.bg, 0.10, 0.12, 0.10, 1)
                ES.Tint(btn.lines, ES.GOOD, 0.6)
            else
                btn.name:SetTextColor(0.58, 0.60, 0.66)
                Battlemon.Fill(btn.bg, ES.INK[1], ES.INK[2], ES.INK[3], 1)
                ES.Tint(btn.lines, ES.GOLD_DIM, 0.25)
            end
        else
            btn:Hide()
            btn.ownedId = nil
            btn.usable = false
        end
    end

    if #items == 0 then
        ui.hint:SetText("Nothing in this pocket. Buy items in the SHOP, or bring them in with FROM WOW BAGS.")
    elseif not selectedItem then
        ui.hint:SetText("Pick an item on the left, then the Pokémon to use it on.")
    elseif selectedItem == "BOTTLECAP" then
        ui.hint:SetText("Pick the stat below, then the Pokémon to Hyper Train (needs a high level).")
    elseif movePick then
        ui.hint:SetText("Pick the move slot below (1-4), then the Pokémon whose move gets more PP.")
    elseif isMachine(selectedItem) then
        ui.hint:SetText("Teach " .. itemName(selectedItem) .. " to which Pokémon? The machine is not used up.")
    elseif training then
        ui.hint:SetText("Use the " .. itemName(selectedItem) .. " on which Pokémon?")
    elseif pocket == 3 then
        ui.hint:SetText("Balls are thrown in wild battles. TAKE OUT makes WoW items to trade or sell.")
    elseif not REVIVES[selectedItem] and not (def and def.battle_use == "OnPokemon") then
        ui.hint:SetText("Held items are given from the Party screen; the rest work in battle. TAKE OUT makes WoW items.")
    elseif not REVIVES[selectedItem] then
        ui.hint:SetText("|cffd0a050" .. itemName(selectedItem) ..
            " only works during a battle.|r Damage and status never carry over.")
    else
        ui.hint:SetText("Use the " .. itemName(selectedItem) .. " on which fainted Pokémon?")
    end
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonBagFrame", 848, 560)

    local _, hint = ES.Header(f, "BAG")
    hint:SetWidth(620)
    -- One line: the pocket tabs sit just under it, and a second line ran into them.
    hint:SetHeight(14)

    -- Every Battlemon item in the WoW bags back into this bag.
    local deposit = ES.Button(f, 150, 26, "FROM WOW BAGS", function()
        Battlemon.Send("BAGIN", "")
    end)
    deposit:SetPoint("TOPRIGHT", -16, -16)

    -- One tab per pocket.
    local tabs = {}
    for i, p in ipairs(POCKETS) do
        local b = ES.Button(f, 112, 28, p.label, function()
            pocket = p.id
            selectedItem = nil
            local bar = _G["BattlemonBagItemScrollScrollBar"]
            if bar then
                bar:SetValue(0)
            end
            Battlemon.RefreshBag()
        end)
        b:SetPoint("TOPLEFT", 16 + (i - 1) * 117, -66)
        b.pocket, b.label = p.id, p.label
        b.SetActive = function(self, on)
            if on then
                Battlemon.Fill(self.bg, 0.16, 0.12, 0.05, 1)
                self.text:SetTextColor(ES.GOLD[1], ES.GOLD[2], ES.GOLD[3])
                ES.Tint(self.lines, ES.GOLD, 1)
            else
                Battlemon.Fill(self.bg, ES.PANEL[1], ES.PANEL[2], ES.PANEL[3], 0.92)
                self.text:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
                ES.Tint(self.lines, ES.GOLD_DIM, 1)
            end
        end
        tabs[i] = b
    end

    -- Left: the items, then the chosen item's card (and the Bottle Cap's stat picker).
    local itemFrame = ES.Card(f, 330, 26 + VISIBLE * ROW + 6, "ITEMS")
    itemFrame:SetPoint("TOPLEFT", 16, -104)

    local itemScroll = CreateFrame("ScrollFrame", "BattlemonBagItemScroll", itemFrame, "FauxScrollFrameTemplate")
    itemScroll:SetPoint("TOPLEFT", 2, -26)
    itemScroll:SetPoint("BOTTOMRIGHT", -26, 4)
    itemScroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, Battlemon.RefreshBag)
    end)

    local emptyBag = ES.Text(itemFrame, 13, ES.MUTED)
    emptyBag:SetPoint("CENTER")
    emptyBag:SetText("Nothing in this pocket.")

    local items = {}
    for i = 1, VISIBLE do
        local btn = CreateFrame("Button", nil, itemFrame)
        btn:SetSize(296, ROW - 3)
        btn:SetPoint("TOPLEFT", 6, -(26 + (i - 1) * ROW))
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.INK, 1)
        btn.bg:SetAllPoints()
        btn.lines = ES.Border(btn, ES.GOLD_DIM, 0.35)
        btn.stripe = ES.Stripe(btn)
        btn.icon = btn:CreateTexture(nil, "ARTWORK")
        btn.icon:SetSize(24, 24)
        btn.icon:SetPoint("LEFT", 10, 0)
        btn.name = ES.Text(btn, 13, ES.TEXT)
        btn.name:SetPoint("LEFT", 40, 0)
        btn.name:SetJustifyH("LEFT")
        btn.name:SetWidth(190)
        btn.count = ES.Text(btn, 12, ES.MUTED)
        btn.count:SetPoint("RIGHT", -10, 0)
        btn.count:SetJustifyH("RIGHT")
        btn:SetScript("OnClick", function(self)
            if self.internal then
                Battlemon.ClickSound()
                selectedItem = self.internal
                if PICKS_MOVE[selectedItem] and selectedStat > 3 then
                    selectedStat = 0 -- a stat picked for a Bottle Cap may be past the fourth move
                end
                Battlemon.RefreshBag()
            end
        end)
        items[i] = btn
    end

    local itemCard = ES.Card(f, 330, 126, "SELECTED")
    itemCard:SetPoint("TOPLEFT", itemFrame, "BOTTOMLEFT", 0, -10)
    -- The chosen item into the WoW bags as real items: one, or the whole stack (as many as fit).
    local takeAll = ES.Button(itemCard, 76, 20, "TAKE ALL", function()
        if selectedItem then
            Battlemon.Send("BAGOUT", selectedItem .. "," .. ((Battlemon.state.bag or {})[selectedItem] or 0))
        end
    end)
    takeAll:SetPoint("TOPRIGHT", -8, -4)
    local takeOne = ES.Button(itemCard, 76, 20, "TAKE OUT 1", function()
        if selectedItem then
            Battlemon.Send("BAGOUT", selectedItem .. ",1")
        end
    end)
    takeOne:SetPoint("RIGHT", takeAll, "LEFT", -6, 0)
    local itemIcon = itemCard:CreateTexture(nil, "ARTWORK")
    itemIcon:SetSize(32, 32)
    itemIcon:SetPoint("TOPLEFT", 12, -24)
    itemIcon:Hide()
    local itemNameText = ES.Text(itemCard, 14, ES.TEXT)
    itemNameText:SetPoint("TOPLEFT", 52, -26)
    itemNameText:SetWidth(266)
    itemNameText:SetJustifyH("LEFT")
    local itemDesc = ES.Text(itemCard, 11, ES.MUTED)
    itemDesc:SetPoint("TOPLEFT", 52, -46)
    itemDesc:SetWidth(266)
    itemDesc:SetHeight(42)
    itemDesc:SetJustifyH("LEFT")
    itemDesc:SetJustifyV("TOP")

    local statButtons = {}
    for i = 1, 6 do
        local b = ES.Button(itemCard, 48, 24, STATS[i], function()
            selectedStat = i - 1
            Battlemon.RefreshBag()
        end)
        b:SetPoint("BOTTOMLEFT", 12 + (i - 1) * 51, 10)
        b.SetActive = function(self, on)
            if on then
                Battlemon.Fill(self.bg, 0.16, 0.12, 0.05, 1)
                self.text:SetTextColor(ES.GOLD[1], ES.GOLD[2], ES.GOLD[3])
                ES.Tint(self.lines, ES.GOLD, 1)
            else
                Battlemon.Fill(self.bg, ES.PANEL[1], ES.PANEL[2], ES.PANEL[3], 0.92)
                self.text:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
                ES.Tint(self.lines, ES.GOLD_DIM, 1)
            end
        end
        b:Hide()
        statButtons[i] = b
    end

    -- Right: everyone you own, fainted first; rows light up green when the chosen item works on them.
    local listFrame = ES.Card(f, 470, 26 + VISIBLE * ROW + 6, "POKéMON")
    listFrame:SetPoint("TOPRIGHT", -16, -104)

    local scroll = CreateFrame("ScrollFrame", "BattlemonBagScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -26)
    scroll:SetPoint("BOTTOMRIGHT", -26, 4)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, Battlemon.RefreshBag)
    end)

    local rows = {}
    for i = 1, VISIBLE do
        local btn = CreateFrame("Button", nil, listFrame)
        btn:SetSize(430, ROW - 3)
        btn:SetPoint("TOPLEFT", 6, -(26 + (i - 1) * ROW))
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.INK, 1)
        btn.bg:SetAllPoints()
        btn.lines = ES.Border(btn, ES.GOLD_DIM, 0.25)
        btn.icon = btn:CreateTexture(nil, "ARTWORK")
        btn.icon:SetSize(30, 30)
        btn.icon:SetPoint("LEFT", 4, 0)
        btn.name = ES.Text(btn, 13, ES.TEXT)
        btn.name:SetPoint("LEFT", 40, 0)
        btn.name:SetJustifyH("LEFT")
        btn.name:SetWidth(190)
        btn.info = ES.Text(btn, 11, ES.MUTED)
        btn.info:SetPoint("RIGHT", -10, 0)
        btn.info:SetJustifyH("RIGHT")
        btn:SetScript("OnEnter", function(self)
            if self.usable then ES.Tint(self.lines, ES.GOOD, 1) end
        end)
        btn:SetScript("OnLeave", function(self)
            if self.usable then ES.Tint(self.lines, ES.GOOD, 0.6) end
        end)
        btn:SetScript("OnClick", function(self)
            if not self.ownedId or not self.usable or not selectedItem then
                return
            end
            Battlemon.ClickSound()
            local arg = selectedItem .. "," .. self.ownedId
            if selectedItem == "BOTTLECAP" or PICKS_MOVE[selectedItem] then
                arg = arg .. "," .. selectedStat
            end
            Battlemon.Send("BAGUSE", arg)
        end)
        rows[i] = btn
    end

    f:SetScript("OnShow", function()
        Battlemon.Send("PARTY")
        Battlemon.RefreshBag()
        ES.Stagger("bm-bag-item", items, 0.02)
        ES.Stagger("bm-bag-row", rows, 0.02)
    end)

    ui = { frame = f, scroll = scroll, itemScroll = itemScroll, rows = rows, items = items, itemName = itemNameText, itemDesc = itemDesc,
           hint = hint, emptyBag = emptyBag, statButtons = statButtons, tabs = tabs, takeOne = takeOne,
           takeAll = takeAll, itemIcon = itemIcon }
    return ui
end

function Battlemon.BuildBag()
    return build().frame
end

function Battlemon.ShowBag()
    Battlemon.EnsureData()
    Battlemon.OpenPanel("bag")
    Battlemon.RefreshBag()
end

-- ------------------------------------------------------------------------------------------------------------
-- Sealed Pokémon: any item tooltip of a ball (bags, bank, trade, mail, auction house, chat links) shows the Pokémon
-- inside. The ball's permanent enchant in its link is 1000000000 + the Pokémon's id (src/BattlemonBall.h); the server
-- answers MONINFO with MON1-3 for Pokémon sealed in a ball only.
-- ------------------------------------------------------------------------------------------------------------

local TAG_BASE = 1000000000
local CACHE_SECONDS = 60
local mons = {}      -- owned id -> { at = time asked, [1] = MON1 fields, [2] = MON2, [3] = MON3 }
local STAT_NAMES = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" }
local MET = { [1] = "Caught", [2] = "Hatched", [3] = "Received", [4] = "Given by a GM" }

-- The Pokémon id a ball's item link names, or nil for anything else.
local function sealedId(link)
    local entry, enchant = string.match(link or "", "item:(%d+):(%d+)")
    entry, enchant = tonumber(entry), tonumber(enchant)
    if not entry or not enchant or enchant <= TAG_BASE then
        return nil
    end
    if (entry >= 960000 and entry < 964000) or (entry >= 4935000 and entry <= 4996599) then
        return enchant - TAG_BASE
    end
end

local function name(t, key)
    local row = t and t[key or ""]
    return (row and row.name) or key
end

local function addLines(tip, id)
    local m = mons[id]
    local one, two, three = m[1], m[2], m[3]
    local gender = one[5] == "M" and "Male" or (one[5] == "F" and "Female" or "Genderless")
    local nature = Battlemon.NatureInfo and Battlemon.NatureInfo(tonumber(one[6]) or 0) or ""
    tip:AddLine(" ")
    Battlemon.EnsureData() -- the catalogs load on first use; the tooltip may come before the Battlemon window
    local species = Battlemon.FormName(tonumber(one[2]) or 0)
    if one[10] ~= "-" then
        species = "\"" .. one[10] .. "\"  (" .. species .. ")"
    end
    tip:AddDoubleLine(species .. (one[3] == "1" and "  |cffffd200Shiny|r" or ""), "Lv. " .. (one[4] or "?"),
        1, 0.82, 0, 1, 1, 1)
    tip:AddDoubleLine(gender .. "   " .. nature, "Ability: " .. name(Battlemon.Abilities, one[7]),
        0.85, 0.85, 0.85, 0.85, 0.85, 0.85)
    tip:AddDoubleLine("Held item", one[8] == "-" and "none" or name(Battlemon.Items, one[8]),
        0.85, 0.85, 0.85, 0.85, 0.85, 0.85)
    tip:AddDoubleLine("Stat   value", "IV  /  EV", 0.6, 0.6, 0.6, 0.6, 0.6, 0.6)
    for i = 1, 6 do
        local iv = tonumber(two[7 + i]) or 0
        tip:AddDoubleLine(string.format("%-8s %s", STAT_NAMES[i], two[1 + i] or "?"),
            string.format("%s%d|r  /  %s", iv == 31 and "|cff70ff70" or "|cffffffff", iv, two[13 + i] or "0"),
            1, 1, 1, 1, 1, 1)
    end
    local moves = {}
    for i = 6, 9 do
        if three[i] and three[i] ~= "-" then
            local move = (Battlemon.MovesByInternal or {})[three[i]]
            table.insert(moves, (move and move.name) or three[i])
        end
    end
    tip:AddLine("Moves: " .. (#moves > 0 and table.concat(moves, ", ") or "none"), 0.75, 0.85, 1, true)
    local how, level, at = tonumber(three[3]) or 0, tonumber(three[4]) or 0, tonumber(three[5]) or 0
    local met = (MET[how] or "Met") .. " in " .. name(Battlemon.Items, three[2])
        .. (level > 0 and (" at Lv. " .. level) or "") .. (at > 0 and (", " .. date("%Y-%m-%d", at)) or "")
    tip:AddLine("OT: " .. (one[9] == "-" and "Unknown" or one[9]) .. "   " .. met, 0.75, 0.75, 0.75, true)
    tip:Show()
end

-- Every item tooltip passes through here, whichever frame or API set it.
local function onItem(tip)
    local _, link = tip:GetItem()
    local id = sealedId(link)
    tip.bmMon = id
    if not id then
        return
    end
    local m = mons[id]
    if m and m[1] and m[2] and m[3] and GetTime() - m.at < CACHE_SECONDS then
        addLines(tip, id)
    elseif not m or GetTime() - m.at >= 5 then
        mons[id] = { at = GetTime() }
        Battlemon.Send("MONINFO", tostring(id))
    end
end

local tips = { GameTooltip, ItemRefTooltip }
for _, tip in ipairs(tips) do
    if tip then
        tip:HookScript("OnTooltipSetItem", onItem)
        tip:HookScript("OnHide", function(self) self.bmMon = nil end)
    end
end

local function onPart(part)
    return function(a)
        local id = tonumber(a[2]) or 0
        local m = mons[id]
        if not m then
            return
        end
        local fields = {}
        for i = 2, #a do
            fields[i - 1] = a[i]
        end
        m[part] = fields
        if m[1] and m[2] and m[3] then
            m.at = GetTime()
            for _, tip in ipairs(tips) do
                if tip and tip:IsShown() and tip.bmMon == id then
                    addLines(tip, id)
                end
            end
        end
    end
end
Battlemon.OnNet("MON1", onPart(1))
Battlemon.OnNet("MON2", onPart(2))
Battlemon.OnNet("MON3", onPart(3))

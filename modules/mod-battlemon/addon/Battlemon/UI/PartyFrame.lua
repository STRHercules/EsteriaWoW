Battlemon = Battlemon or {}

local ui
local selectedId = 0
-- One grid for the whole page (848 x 552): a 16 px margin, the header to y 56, the body from y 68 to 486, the footer
-- buttons from y 502. The collection card and the 2 x 3 party grid share the body's top and bottom.
local ROW = 42
local VISIBLE = 9
local BODY_TOP, BODY_H = 68, 418
local CARD_W, CARD_H, GAP = 196, 134, 8
-- Storage view: 0 shows every Pokemon, 1-8 one box; the search text filters either.
local viewBox = 0
local searchText = ""
local editMode -- "nick" or "box" while the name field is open

local function ownedList()
    return Battlemon.GetSortedOwnedRows()
end

local function slotOf(ownedId)
    for s = 1, 6 do
        if Battlemon.state.partySlots[s] == ownedId then
            return s
        end
    end
end

local function editBlocked()
    if Battlemon.InBattle and Battlemon.InBattle() then
        Battlemon.Print("You can't rearrange your party during a battle.")
        return true
    end
    return false
end

local function refreshSortLabel()
    if ui and ui.sortBtn then
        ui.sortBtn.text:SetText("Sort: " .. Battlemon.SortModeLabel())
    end
end

-- Cache of the sorted owned-Pokemon list. GetSortedOwnedRows() rebuilds and
-- fully re-sorts the whole owned collection (IsFavorite() called on both
-- sides of every comparison) every time it's called. Scrolling calls
-- RefreshParty on every wheel tick/drag update but never changes the
-- collection or its sort order, so redoing that sort every tick is wasted
-- work that shows up as choppy scrolling. scrollOnly=true reuses the last
-- computed list instead.
local cachedList

function Battlemon.RefreshParty(scrollOnly)
    if not ui or not ui.frame:IsShown() then
        return
    end
    refreshSortLabel()
    local list
    if scrollOnly and cachedList then
        list = cachedList
    else
        list = Battlemon.FilterOwnedRows(ownedList(), viewBox, searchText)
        cachedList = list
    end
    ui.boxLabel.text:SetText(viewBox == 0 and "ALL BOXES" or string.upper(Battlemon.BoxName(viewBox)))
    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    for i = 1, VISIBLE do
        local row = list[offset + i]
        local btn = ui.rows[i]
        if row then
            btn:Show()
            Battlemon.PaintOwnedRow(btn, row, selectedId, slotOf(row.id), "party")
        else
            btn:Hide()
            btn.ownedId = nil
        end
    end
    if #list == 0 then
        local filtered = viewBox ~= 0 or searchText ~= ""
        ui.empty:SetText(filtered and "No Pokémon here." or "No Pokémon caught yet.")
        ui.empty:Show()
    else
        ui.empty:Hide()
    end

    local locked = Battlemon.InBattle and Battlemon.InBattle()

    for s = 1, 6 do
        local slot = ui.slots[s]
        local row = Battlemon.state.owned[Battlemon.state.partySlots[s] or 0]
        slot.label:SetText(s == 1 and "LEAD" or ("SLOT " .. s))
        if row then
            slot.name:SetText(Battlemon.ShinyName(Battlemon.ShortName(row, 24), row.shiny))
            slot.level:SetText("Lv." .. (row.level or 1) .. Battlemon.PokerusTag(row) .. Battlemon.OwnedFaintTag(row))
            local held = (row.held or "") ~= "" and (((Battlemon.Items or {})[row.held] or {}).name or row.held) or ""
            local follows = row.id == (Battlemon.state.followerId or 0)
            slot.info:SetText((held ~= "" and ("|T" .. Battlemon.ItemIcon(row.held) .. ":14|t |cffa8c8ff" .. held .. "|r")
                or "|cff6f7480No item|r")
                .. (follows and "   |cff80ff80FOLLOWS|r" or ""))
            Battlemon.SetPokemonTexture(slot.icon, "Front", Battlemon.FormSprite(row.formId, row.sprite), row.shiny)
            slot.icon:Show()
            if held ~= "" then slot.held:Show() else slot.held:Hide() end
            slot.empty:Hide()
            Battlemon.Fill(slot.bg, locked and 0.06 or 0.075, locked and 0.065 or 0.085, locked and 0.08 or 0.115, 1)
        else
            slot.name:SetText("")
            slot.level:SetText("")
            slot.info:SetText("")
            slot.icon:Hide()
            slot.held:Hide()
            slot.empty:Show()
            Battlemon.Fill(slot.bg, 0.045, 0.05, 0.07, 1)
        end
        slot.name:SetTextColor(locked and 0.62 or 0.94, locked and 0.64 or 0.95, locked and 0.70 or 0.98)
        local chosen = row and row.id == selectedId
        Battlemon.ES.Tint(slot.lines, chosen and Battlemon.ES.GOLD or Battlemon.ES.GOLD_DIM, 1)
    end

    Battlemon.SetButtonEnabled(ui.moves, selectedId ~= 0 and not locked)
    Battlemon.SetButtonEnabled(ui.save, not locked)
    Battlemon.SetButtonEnabled(ui.favorite, selectedId ~= 0 and not locked)
    -- Following is cosmetic, so it also works mid-battle and for Pokémon that are not in the party.
    Battlemon.SetButtonEnabled(ui.follow, selectedId ~= 0)
    Battlemon.SetButtonEnabled(ui.stats, selectedId ~= 0)
    Battlemon.SetButtonEnabled(ui.item, selectedId ~= 0)
    Battlemon.SetButtonEnabled(ui.nick, selectedId ~= 0 and not locked)
    Battlemon.SetButtonEnabled(ui.megaLook, selectedId ~= 0)
    Battlemon.SetButtonEnabled(ui.ballUp, selectedId ~= 0 and not locked)
    Battlemon.SetButtonEnabled(ui.toBox, selectedId ~= 0 and viewBox ~= 0 and not locked)
    Battlemon.SetButtonEnabled(ui.more, selectedId ~= 0)
    if selectedId == 0 and ui.menu:IsShown() then
        ui.menu:Hide()
    end
    ui.toBox.text:SetText(viewBox ~= 0 and ("TO " .. string.upper(Battlemon.BoxName(viewBox))) or "TO BOX")
    if ui.follow then
        local following = selectedId ~= 0 and selectedId == (Battlemon.state.followerId or 0)
        ui.follow.text:SetText(following and "UNFOLLOW" or "FOLLOW")
    end
    if ui.favorite then
        local fav = selectedId ~= 0 and Battlemon.IsFavorite(selectedId)
        ui.favorite.text:SetText(fav and "UNFAVORITE" or "FAVORITE")
    end

    if editMode then
        ui.hint:SetText("")
    elseif locked then
        ui.hint:SetText("|cffd0a050Your party is locked while a battle is running.|r Switch Pokémon from the battle menu.")
    elseif selectedId ~= 0 then
        local row = Battlemon.state.owned[selectedId]
        ui.hint:SetText(row
            and ("Selected " .. Battlemon.OwnedName(row) .. " — click a slot to place it. Right-click a slot to clear it.")
            or "Click a Pokémon, then a slot.")
    elseif viewBox ~= 0 then
        ui.hint:SetText("Viewing " .. Battlemon.BoxName(viewBox) .. ". TO BOX stores the selected Pokémon here; "
            .. "right-click the box name to rename it.")
    else
        ui.hint:SetText("Click a Pokémon on the left, then click a slot. Slot 1 leads the battle.")
    end
end

local function closeEdit()
    editMode = nil
    if ui then
        ui.nameEdit:ClearFocus()
        ui.nameEdit:Hide()
        Battlemon.RefreshParty()
    end
end

local function openEdit(mode)
    if editBlocked() then
        return
    end
    local current = ""
    if mode == "nick" then
        local row = Battlemon.state.owned[selectedId]
        if not row then
            return
        end
        current = row.nick or ""
    elseif viewBox ~= 0 then
        current = (Battlemon.state.boxes or {})[viewBox] or ""
    else
        return
    end
    editMode = mode
    ui.nameEdit:SetText(current)
    if ui.nameEdit.placeholder then
        ui.nameEdit.placeholder:SetText(mode == "nick" and "Nickname (empty clears it)" or "Box name (empty resets it)")
    end
    ui.nameEdit:Show()
    ui.nameEdit:SetFocus()
    Battlemon.RefreshParty()
end

-- Tabs, pipes and other markup never leave the client; the server cleans the name again.
local function cleanName(text)
    text = string.gsub(text or "", "[|%c,]", "")
    return (string.gsub(text, "^%s*(.-)%s*$", "%1"))
end

local function submitEdit()
    local text = cleanName(ui.nameEdit:GetText())
    if editMode == "nick" and selectedId ~= 0 then
        Battlemon.Send("NICK", selectedId .. "," .. text)
    elseif editMode == "box" and viewBox ~= 0 then
        Battlemon.Send("BOXNAME", viewBox .. "," .. text)
    end
    closeEdit()
end

local function stepBox(delta)
    viewBox = (viewBox + delta) % 9
    cachedList = nil
    FauxScrollFrame_SetOffset(ui.scroll, 0)
    Battlemon.RefreshParty()
end

local function assignToSlot(slot)
    if selectedId == 0 or editBlocked() then
        return
    end
    for i = 1, 6 do
        if Battlemon.state.partySlots[i] == selectedId then
            Battlemon.state.partySlots[i] = 0
        end
    end
    Battlemon.state.partySlots[slot] = selectedId
    Battlemon.RefreshParty()
end

-- The ride buttons: click one to ride, or drag it to an action bar as a macro.
local RIDES = {
    { word = "land", send = "LAND", option = "rideland", title = "Ride: Land", icon = "Ability_Mount_RidingHorse" },
    { word = "water", send = "SURF", option = "ridesurf", title = "Ride: Water", icon = "Ability_Druid_AquaticForm" },
    { word = "air", send = "FLY", option = "ridefly", title = "Ride: Air", icon = "Ability_Mount_Gryphon_01" },
    { word = "random", send = "RANDOM", title = "Ride: Random", icon = "INV_Misc_Dice_01" },
}

-- CreateMacro takes an index into the client's icon list, not a path. 1 is the question mark.
local function macroIcon(icon)
    icon = string.lower(icon)
    for i = 1, GetNumMacroIcons() do
        if string.match(string.lower(GetMacroIconInfo(i) or ""), "([^\\]+)$") == icon then
            return i
        end
    end
    return 1
end

local function rideMacro(ride)
    -- Blizzard_MacroUI, which sets these limits, loads only when the macro window is first opened.
    local maxAccount, maxCharacter = MAX_ACCOUNT_MACROS or 36, MAX_CHARACTER_MACROS or 18
    local body = "/bm ride " .. ride.word
    local account, character = GetNumMacros()
    for i = 1, maxAccount + character do
        if (i <= account or i > maxAccount) and strtrim(GetMacroBody(i) or "") == body then
            return i
        end
    end
    if account >= maxAccount and character >= maxCharacter then
        Battlemon.Print("You have no free macro slot. Delete a macro, then drag the button again.")
        return
    end
    return CreateMacro(ride.title:gsub(":", ""), macroIcon(ride.icon), body, account >= maxAccount and 1 or nil)
end

local function rideButton(parent, ride)
    local ES = Battlemon.ES
    local b = CreateFrame("Button", nil, parent)
    b:SetSize(26, 26)
    b.icon = b:CreateTexture(nil, "ARTWORK")
    b.icon:SetAllPoints()
    b.icon:SetTexture("Interface\\Icons\\" .. ride.icon)
    b.lines = ES.Border(b, ES.GOLD_DIM)
    b.ride = ride
    b:RegisterForDrag("LeftButton")
    b:SetScript("OnClick", function() Battlemon.Send("RIDE", ride.send) end)
    b:SetScript("OnDragStart", function()
        if InCombatLockdown() then
            Battlemon.Print("You can't change your action bars in combat.")
            return
        end
        local macro = rideMacro(ride)
        if macro then
            PickupMacro(macro)
        end
    end)
    b:SetScript("OnEnter", function(self)
        ES.Tint(self.lines, ES.GOLD, 1)
        GameTooltip:SetOwner(self, "ANCHOR_BOTTOMRIGHT")
        GameTooltip:SetText(ride.title, 1, 0.82, 0)
        if ride.option then
            local row = Battlemon.state.owned[Battlemon.GetServerOption(ride.option, 0)]
            GameTooltip:AddLine(row and ("Summons " .. Battlemon.OwnedName(row) .. ".")
                or "Summons a random one you own. Pick a favourite with MORE > SET RIDE.", 1, 1, 1, true)
        else
            GameTooltip:AddLine("Summons any Pokémon you own that can carry you where you are.", 1, 1, 1, true)
        end
        GameTooltip:AddLine("Click to ride, or drag it to your action bar.", 0.5, 1, 0.5, true)
        GameTooltip:Show()
    end)
    b:SetScript("OnLeave", function(self)
        ES.Tint(self.lines, ES.GOLD_DIM, 1)
        GameTooltip:Hide()
    end)
    return b
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonPartyFrame", 848, 552)
    local _, hint = ES.Header(f, "PARTY")
    hint:SetWidth(520)

    -- Header, right side: search and sort on the title line.
    local sortBtn = ES.Button(f, 130, 24, "Sort: Default", function()
        Battlemon.CyclePartySort()
        refreshSortLabel()
        cachedList = nil
        Battlemon.RefreshParty()
        if Battlemon.RefreshTeams then
            Battlemon.RefreshTeams()
        end
    end)
    sortBtn:SetPoint("TOPRIGHT", -16, -14)
    local search = ES.EditBox(f, 180, 24, "BattlemonPartySearch", "Search name, type, item...")
    search:SetPoint("RIGHT", sortBtn, "LEFT", -8, 0)
    search:SetScript("OnTextChanged", function(self)
        if self.bmSync then self.bmSync(self) end
        searchText = self:GetText() or ""
        cachedList = nil
        Battlemon.RefreshParty()
    end)
    search:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    search:SetScript("OnEnterPressed", function(self) self:ClearFocus() end)

    -- Left of the search: the ride buttons, right to left.
    local beside = search
    for i = #RIDES, 1, -1 do
        local b = rideButton(f, RIDES[i])
        b:SetPoint("RIGHT", beside, "LEFT", beside == search and -14 or -4, 0)
        beside = b
    end
    local rideLabel = ES.Text(f, 10, ES.GOLD)
    rideLabel:SetPoint("RIGHT", beside, "LEFT", -8, 0)
    rideLabel:SetText("RIDE")

    -- Nickname / box-name field: takes the hint line's place while open.
    local nameEdit = ES.EditBox(f, 300, 22, "BattlemonPartyNameEdit", "Nickname (empty clears it)")
    nameEdit:SetPoint("TOPLEFT", 16, -32)
    nameEdit:SetMaxLetters(12)
    nameEdit:SetScript("OnEnterPressed", function() submitEdit() end)
    nameEdit:SetScript("OnEscapePressed", function() closeEdit() end)
    nameEdit:Hide()

    -- Left: the collection, with the box browser on its title row.
    local listFrame = ES.Card(f, 402, BODY_H, "COLLECTION")
    listFrame:SetPoint("TOPLEFT", 16, -BODY_TOP)
    local nextBox = ES.Button(listFrame, 22, 20, ">", function() stepBox(1) end)
    nextBox:SetPoint("TOPRIGHT", -6, -3)
    local boxLabel = ES.Button(listFrame, 150, 20, "ALL BOXES", function() stepBox(1) end)
    boxLabel:SetPoint("RIGHT", nextBox, "LEFT", -3, 0)
    boxLabel:SetScript("OnClick", function(_, button)
        if button == "RightButton" then
            openEdit("box")
        else
            stepBox(1)
        end
    end)
    local prevBox = ES.Button(listFrame, 22, 20, "<", function() stepBox(-1) end)
    prevBox:SetPoint("RIGHT", boxLabel, "LEFT", -3, 0)

    local empty = ES.Text(listFrame, 13, ES.MUTED)
    empty:SetPoint("CENTER")
    empty:SetText("No Pokémon caught yet.")

    local scroll = CreateFrame("ScrollFrame", "BattlemonPartyScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -26)
    scroll:SetPoint("BOTTOMRIGHT", -26, 6)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, function() Battlemon.RefreshParty(true) end)
    end)

    local rows = {}
    for i = 1, VISIBLE do
        local btn = Battlemon.MakeOwnedRow(listFrame, ROW, function(ownedId)
            selectedId = ownedId
            Battlemon.RefreshParty()
        end, function(ownedId)
            if ownedId and ownedId > 0 then
                Battlemon.ToggleFavorite(ownedId)
                cachedList = nil
                Battlemon.RefreshParty()
                if Battlemon.RefreshTeams then
                    Battlemon.RefreshTeams()
                end
            end
        end)
        btn:SetSize(366, ROW - 2)
        btn:SetPoint("TOPLEFT", 6, -(28 + (i - 1) * ROW))
        rows[i] = btn
    end

    -- Right: the six party slots, two across, filling the same height as the collection.
    local slots = {}
    for s = 1, 6 do
        local btn = CreateFrame("Button", nil, f)
        btn:SetSize(CARD_W, CARD_H)
        local col, line = (s - 1) % 2, math.floor((s - 1) / 2)
        btn:SetPoint("TOPLEFT", 16 + 402 + 14 + col * (CARD_W + GAP), -(BODY_TOP + line * (CARD_H + GAP)))
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.PANEL, 1)
        btn.bg:SetAllPoints()
        btn.lines = ES.Border(btn, ES.GOLD_DIM)
        btn.label = ES.Text(btn, 10, ES.GOLD)
        btn.label:SetPoint("TOPLEFT", 10, -8)
        btn.label:SetJustifyH("LEFT")
        -- Model on the left, name and level stacked beside it, item and follower along the bottom.
        btn.icon = btn:CreateTexture(nil, "ARTWORK")
        btn.icon:SetSize(72, 72)
        btn.icon:SetPoint("TOPLEFT", 8, -24)
        btn.held = btn:CreateTexture(nil, "OVERLAY")
        btn.held:SetSize(18, 18)
        btn.held:SetPoint("BOTTOMRIGHT", btn.icon, "BOTTOMRIGHT", 0, 2)
        btn.held:SetTexture(Battlemon.HELD_BADGE)
        btn.held:Hide()
        btn.name = ES.Text(btn, 13, { 0.94, 0.95, 0.98 })
        btn.name:SetPoint("TOPLEFT", 88, -28)
        btn.name:SetSize(CARD_W - 96, 34)
        btn.name:SetJustifyH("LEFT")
        btn.name:SetJustifyV("TOP")
        btn.level = ES.Text(btn, 11, { 0.80, 0.84, 0.90 })
        btn.level:SetPoint("TOPLEFT", 88, -66)
        btn.level:SetSize(CARD_W - 96, 28)
        btn.level:SetJustifyH("LEFT")
        btn.level:SetJustifyV("TOP")
        btn.info = ES.Text(btn, 11, { 0.80, 0.84, 0.90 })
        btn.info:SetPoint("BOTTOMLEFT", 10, 10)
        btn.info:SetSize(CARD_W - 20, 14)
        btn.info:SetJustifyH("LEFT")
        btn.empty = ES.Text(btn, 11, ES.MUTED)
        btn.empty:SetPoint("CENTER", 0, -6)
        btn.empty:SetText("Empty  ·  pick a Pokémon, then click here")
        btn.empty:SetWidth(CARD_W - 24)
        btn:RegisterForClicks("LeftButtonUp", "RightButtonUp")
        btn:SetScript("OnClick", function(_, button)
            if button == "RightButton" then
                if editBlocked() then
                    return
                end
                Battlemon.state.partySlots[s] = 0
                Battlemon.RefreshParty()
                return
            end
            assignToSlot(s)
        end)
        btn:SetScript("OnEnter", function(self)
            Battlemon.Fill(self.bg, 0.12, 0.13, 0.18, 1)
            ES.Tint(self.lines, ES.GOLD, 1)
        end)
        btn:SetScript("OnLeave", function()
            Battlemon.RefreshParty()
        end)
        slots[s] = btn
    end

    -- Footer: seven equal buttons across the page; MORE holds the rarer actions for the selected Pokemon.
    local BW, BH, BG = 111, 34, 6
    local function action(index, label, onClick, primary)
        local b = ES.Button(f, BW, BH, label, onClick, primary)
        b:SetPoint("BOTTOMLEFT", 16 + (index - 1) * (BW + BG), 16)
        return b
    end
    local save = action(1, "SAVE PARTY", function()
        if editBlocked() then
            return
        end
        local parts = {}
        for i = 1, 6 do
            parts[i] = tostring(Battlemon.state.partySlots[i] or 0)
        end
        Battlemon.Send("SETPARTY", table.concat(parts, ","))
        Battlemon.Print("Party saved.")
    end, true)
    -- The summary: portrait, info, the six stats with IVs and EVs, and the moves.
    local stats = action(2, "STATS", function()
        if selectedId ~= 0 then
            Battlemon.ShowSummary(selectedId)
        end
    end)
    local moves = action(3, "MOVES", function()
        Battlemon.ShowMoves(selectedId)
    end)
    -- Give the selected Pokémon an item to hold, or take its item back.
    local itemBtn = action(4, "ITEM", function()
        if selectedId ~= 0 then
            Battlemon.ShowItemPicker(selectedId)
        end
    end)
    local follow = action(5, "FOLLOW", function()
        if selectedId == 0 then
            return
        end
        local following = selectedId == (Battlemon.state.followerId or 0)
        Battlemon.Send("FOLLOW", following and "0" or tostring(selectedId))
    end)
    -- Trade with the player you are targeting (or use /bm trade <name>).
    action(6, "TRADE", function()
        Battlemon.StartTrade()
    end)

    -- MORE opens a small menu above itself: nickname, store in the box being viewed, favourite, Mega look as follower,
    -- and ball it up (a WoW item holding this one Pokemon).
    local menu = ES.Card(f, BW, 8 * 30 + 12)
    menu:SetFrameLevel((f:GetFrameLevel() or 1) + 10)
    menu:Hide()
    local more = action(7, "MORE  ^", function()
        if menu:IsShown() then menu:Hide() else menu:Show() end
    end)
    menu:SetPoint("BOTTOM", more, "TOP", 0, 6)
    local function menuButton(index, label, onClick)
        local b = ES.Button(menu, BW - 12, 26, label, function()
            menu:Hide()
            onClick()
        end)
        b:SetPoint("TOP", 0, -6 - (index - 1) * 30)
        return b
    end
    local nick = menuButton(1, "NICKNAME", function() openEdit("nick") end)
    local toBox = menuButton(2, "TO BOX", function()
        if selectedId ~= 0 and viewBox ~= 0 and not editBlocked() then
            Battlemon.Send("BOX", selectedId .. "," .. viewBox)
        end
    end)
    local favorite = menuButton(3, "FAVORITE", function()
        if selectedId == 0 or editBlocked() then
            return
        end
        Battlemon.ToggleFavorite(selectedId)
        cachedList = nil
        Battlemon.RefreshParty()
        if Battlemon.RefreshTeams then
            Battlemon.RefreshTeams()
        end
    end)
    -- The server says whether it has a Mega form and turns that look on or off for when it follows.
    local megaLook = menuButton(4, "MEGA LOOK", function()
        if selectedId ~= 0 then
            Battlemon.Send("FOLLOWMEGA", tostring(selectedId))
        end
    end)
    -- The server refuses party members and anything mid-battle; the ball is the one it was caught in.
    local ballUp = menuButton(5, "BALL UP", function()
        if selectedId ~= 0 and not editBlocked() then
            Battlemon.Send("SEAL", tostring(selectedId))
        end
    end)
    -- Rotom, Shaymin, Giratina, the fusions...: the next form it can take (the server checks the key item).
    menuButton(6, "FORM", function()
        if selectedId ~= 0 and not editBlocked() then
            Battlemon.Send("FORM", tostring(selectedId))
        end
    end)
    -- A big party Pokemon carries you: Arcanine on land, Lapras on water, Pidgeot in the sky (again: get off).
    menuButton(7, "RIDE", function()
        if selectedId ~= 0 then
            Battlemon.Send("RIDE", tostring(selectedId))
        end
    end)
    -- Makes it the Pokemon its LAND, WATER or AIR button summons (again: clears it). It need not be in the party.
    menuButton(8, "SET RIDE", function()
        if selectedId ~= 0 then
            Battlemon.Send("RIDESET", tostring(selectedId))
        end
    end)

    f:SetScript("OnShow", function()
        Battlemon.Send("PARTY")
        Battlemon.Send("LEARNQ")
        Battlemon.RefreshParty()
    end)

    ui = { frame = f, scroll = scroll, rows = rows, slots = slots, hint = hint,
           empty = empty, moves = moves, stats = stats, save = save, favorite = favorite, follow = follow, item = itemBtn,
           sortBtn = sortBtn, search = search, nameEdit = nameEdit, nick = nick, megaLook = megaLook, ballUp = ballUp, toBox = toBox, boxLabel = boxLabel,
           more = more, menu = menu }
    return ui
end

function Battlemon.BuildParty()
    return build().frame
end

function Battlemon.ShowParty()
    Battlemon.EnsureData()
    Battlemon.OpenPanel("party")
    Battlemon.RefreshParty()
end

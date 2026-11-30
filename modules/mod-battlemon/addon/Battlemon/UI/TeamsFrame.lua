Battlemon = Battlemon or {}

local ui
local selectedId = 0
local ROW = 36
local VISIBLE = 12
local PRESET_ROW = 30
local PRESET_VISIBLE = 6

StaticPopupDialogs["BATTLEMON_DELETE_TEAM"] = {
    text = "Delete team \"%s\"?",
    button1 = YES,
    button2 = NO,
    OnAccept = function(_, data)
        if data and Battlemon.RemoveTeamPreset(data.index) then
            Battlemon.ResetTeamDraft()
            if ui and ui.nameBox then
                ui.nameBox:SetText("")
            end
            if ui and ui.presetScroll then
                ui.presetScroll:SetVerticalScroll(0)
            end
            Battlemon.RefreshTeams()
        end
    end,
    timeout = 0,
    whileDead = 1,
    hideOnEscape = 1,
}

local function editBlocked()
    if Battlemon.InBattle and Battlemon.InBattle() then
        Battlemon.Print("You can't edit teams during a battle.")
        return true
    end
    return false
end

local function draftSlotOf(ownedId)
    for s = 1, 6 do
        if Battlemon.teamDraft.party[s] == ownedId then
            return s
        end
    end
end

local function refreshSortLabel()
    if ui and ui.sortBtn then
        ui.sortBtn.text:SetText("Sort: " .. Battlemon.SortModeLabel())
    end
end

local function syncNameBox()
    if ui and ui.nameBox and not ui.nameBox:HasFocus() then
        ui.nameBox:SetText(Battlemon.teamDraft.name or "")
    end
end

local function paintDraftSlot(btn, slot)
    local locked = Battlemon.InBattle and Battlemon.InBattle()
    local id = Battlemon.teamDraft.party[slot] or 0
    local row = Battlemon.state.owned[id]
    btn.label:SetText(tostring(slot) .. ".")
    if row then
        local down = (row.hp or 0) <= 0 and " |cffd05050(down)|r" or ""
        btn.name:SetText(Battlemon.ShinyName(Battlemon.FormName(row.formId, row.name), row.shiny) .. down)
        Battlemon.SetPokemonTexture(btn.icon, "Front", Battlemon.FormSprite(row.formId, row.sprite), row.shiny)
        btn.icon:Show()
        Battlemon.Fill(btn.bg, locked and 0.06 or 0.075, locked and 0.065 or 0.085, locked and 0.08 or 0.115, 1)
        Battlemon.ES.Tint(btn.lines, Battlemon.ES.GOLD_DIM, 1)
    else
        btn.name:SetText("|cff6f7480empty|r")
        btn.icon:Hide()
        Battlemon.Fill(btn.bg, 0.045, 0.05, 0.07, 1)
        Battlemon.ES.Tint(btn.lines, Battlemon.ES.GOLD_DIM, 0.4)
    end
    btn.name:SetTextColor(locked and 0.62 or 0.94, locked and 0.64 or 0.95, locked and 0.70 or 0.98)
end

local function assignDraftSlot(slot)
    if selectedId == 0 or editBlocked() then
        return
    end
    local party = Battlemon.teamDraft.party
    if party[slot] == selectedId then
        party[slot] = 0
    else
        for i = 1, 6 do
            if party[i] == selectedId then
                party[i] = 0
            end
        end
        party[slot] = selectedId
    end
    Battlemon.teamDraft.party = Battlemon.SanitizeParty(party)
    Battlemon.RefreshTeams()
end

function Battlemon.RefreshTeams()
    if not ui or not ui.frame:IsShown() then
        return
    end
    refreshSortLabel()
    syncNameBox()

    local list = Battlemon.GetSortedOwnedRows()
    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    for i = 1, VISIBLE do
        local row = list[offset + i]
        local btn = ui.rows[i]
        if row then
            btn:Show()
            Battlemon.PaintOwnedRow(btn, row, selectedId, draftSlotOf(row.id), "draft")
        else
            btn:Hide()
            btn.ownedId = nil
        end
    end
    if #list == 0 then
        ui.empty:Show()
    else
        ui.empty:Hide()
    end

    local locked = Battlemon.InBattle and Battlemon.InBattle()
    for s = 1, 6 do
        paintDraftSlot(ui.slots[s], s)
    end

    local presets = Battlemon.GetTeamPresets()
    FauxScrollFrame_Update(ui.presetScroll, #presets, PRESET_VISIBLE, PRESET_ROW)
    local presetOffset = FauxScrollFrame_GetOffset(ui.presetScroll) or 0
    for i = 1, PRESET_VISIBLE do
        local preset = presets[presetOffset + i]
        local btn = ui.presetRows[i]
        if preset then
            btn:Show()
            btn.index = presetOffset + i
            btn.label:SetText(preset.name or "?")
            local chosen = btn.index == Battlemon.teamDraft.selectedIndex
            Battlemon.Fill(btn.bg, chosen and 0.16 or 0.03, chosen and 0.12 or 0.04, chosen and 0.05 or 0.055, 1)
            if chosen then btn.bar:Show() else btn.bar:Hide() end
            btn.label:SetTextColor(chosen and 0.91 or 0.88, chosen and 0.77 or 0.86, chosen and 0.42 or 0.80)
            -- How full the saved team is, beside its name.
            local n = 0
            for k = 1, 6 do
                if ((preset.party or {})[k] or 0) > 0 then n = n + 1 end
            end
            btn.count:SetText(n .. " / 6")
        else
            btn:Hide()
            btn.index = nil
        end
    end
    if #presets == 0 then
        ui.presetEmpty:Show()
    else
        ui.presetEmpty:Hide()
    end

    Battlemon.SetButtonEnabled(ui.loadBtn, not locked)
    Battlemon.SetButtonEnabled(ui.saveBtn, not locked)
    Battlemon.SetButtonEnabled(ui.newBtn, not locked)
    Battlemon.SetButtonEnabled(ui.delBtn, not locked and Battlemon.teamDraft.selectedIndex > 0)
    for s = 1, 6 do
        Battlemon.SetButtonEnabled(ui.slots[s], not locked)
    end

    if locked then
        ui.hint:SetText("|cffd0a050Team editing is locked while a battle is running.|r")
    elseif selectedId ~= 0 then
        local row = Battlemon.state.owned[selectedId]
        ui.hint:SetText(row
            and ("Selected " .. Battlemon.FormName(row.formId, row.name) .. " — click a draft slot on the right.")
            or "Click a Pokémon, then a draft slot.")
    else
        ui.hint:SetText("Build a lineup, save it, then load it as your active party.")
    end
end

local function selectPreset(index)
    if not Battlemon.LoadTeamDraftFromPreset(index) then
        return
    end
    syncNameBox()
    Battlemon.RefreshTeams()
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonTeamsFrame", 848, 552)

    local _, hint = ES.Header(f, "TEAMS")

    local sortBtn = ES.Button(f, 150, 26, "Sort: Default", function()
        Battlemon.CyclePartySort()
        refreshSortLabel()
        Battlemon.RefreshTeams()
        if Battlemon.RefreshParty then
            Battlemon.RefreshParty()
        end
    end)
    sortBtn:SetPoint("TOPRIGHT", -16, -16)

    -- Left: the collection to draft from.
    local listFrame = ES.Card(f, 402, 26 + VISIBLE * ROW + 6, "COLLECTION")
    listFrame:SetPoint("TOPLEFT", 16, -68)

    local empty = ES.Text(listFrame, 13, ES.MUTED)
    empty:SetPoint("CENTER")
    empty:SetText("No Pokémon caught yet.")

    local scroll = CreateFrame("ScrollFrame", "BattlemonTeamsScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -26)
    scroll:SetPoint("BOTTOMRIGHT", -26, 4)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, Battlemon.RefreshTeams)
    end)

    local rows = {}
    for i = 1, VISIBLE do
        local btn = Battlemon.MakeOwnedRow(listFrame, ROW, function(ownedId)
            selectedId = ownedId
            Battlemon.RefreshTeams()
        end, function(ownedId)
            if ownedId and ownedId > 0 then
                Battlemon.ToggleFavorite(ownedId)
                Battlemon.RefreshTeams()
                if Battlemon.RefreshParty then
                    Battlemon.RefreshParty()
                end
            end
        end)
        btn:SetSize(366, ROW - 2)
        btn:SetPoint("TOPLEFT", 6, -(26 + (i - 1) * ROW))
        rows[i] = btn
    end

    -- Right: the draft (name, six slots) and the saved teams.
    local right = CreateFrame("Frame", nil, f)
    right:SetPoint("TOPLEFT", 432, -68)
    right:SetSize(400, 468)

    local nameBox = ES.EditBox(right, 194, 28, nil, "Team name")
    nameBox:SetPoint("TOPLEFT", 0, 0)
    nameBox:SetScript("OnTextChanged", function(self)
        Battlemon.teamDraft.name = self:GetText() or ""
        self.bmSync(self)
    end)

    local saveBtn = ES.Button(right, 80, 28, "SAVE", function()
        if editBlocked() then
            return
        end
        Battlemon.teamDraft.name = nameBox:GetText() or ""
        local ok, msg, index = Battlemon.SaveTeamPreset(
            Battlemon.teamDraft.name,
            Battlemon.teamDraft.party,
            Battlemon.teamDraft.selectedIndex
        )
        if not ok then
            Battlemon.Print(msg or "Could not save team.")
            return
        end
        Battlemon.teamDraft.selectedIndex = index
        Battlemon.RefreshTeams()
    end)
    saveBtn:SetPoint("LEFT", nameBox, "RIGHT", 6, 0)

    local loadBtn = ES.Button(right, 114, 28, "LOAD PARTY", function()
        Battlemon.ApplyDraftToParty()
    end, true)
    loadBtn:SetPoint("LEFT", saveBtn, "RIGHT", 6, 0)

    local slots = {}
    for s = 1, 6 do
        local col = (s - 1) % 3
        local line = math.floor((s - 1) / 3)
        local btn = CreateFrame("Button", nil, right)
        btn:SetSize(128, 84)
        btn:SetPoint("TOPLEFT", col * 136, -38 - line * 92)
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.PANEL, 1)
        btn.bg:SetAllPoints()
        btn.lines = ES.Border(btn, ES.GOLD_DIM)
        btn.label = ES.Text(btn, 10, ES.GOLD)
        btn.label:SetPoint("TOPLEFT", 6, -5)
        btn.icon = btn:CreateTexture(nil, "ARTWORK")
        btn.icon:SetSize(60, 56)
        btn.icon:SetPoint("TOP", 0, -4)
        btn.name = ES.Text(btn, 11, ES.TEXT)
        btn.name:SetPoint("BOTTOM", 0, 6)
        btn.name:SetWidth(120)
        btn.name:SetHeight(14)
        btn:SetScript("OnEnter", function(self) ES.Tint(self.lines, ES.GOLD, 1) end)
        btn:SetScript("OnLeave", function() Battlemon.RefreshTeams() end)
        btn:SetScript("OnClick", function()
            Battlemon.ClickSound()
            assignDraftSlot(s)
        end)
        slots[s] = btn
    end

    local presetFrame = ES.Card(right, 400, 26 + PRESET_VISIBLE * PRESET_ROW + 6, "SAVED TEAMS")
    presetFrame:SetPoint("TOPLEFT", 0, -230)

    local presetEmpty = ES.Text(presetFrame, 12, ES.MUTED)
    presetEmpty:SetPoint("CENTER")
    presetEmpty:SetText("No saved teams yet.")

    local presetScroll = CreateFrame("ScrollFrame", "BattlemonTeamsPresetScroll", presetFrame, "FauxScrollFrameTemplate")
    presetScroll:SetPoint("TOPLEFT", 2, -26)
    presetScroll:SetPoint("BOTTOMRIGHT", -26, 4)
    presetScroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, PRESET_ROW, Battlemon.RefreshTeams)
    end)

    local presetRows = {}
    for i = 1, PRESET_VISIBLE do
        local btn = CreateFrame("Button", nil, presetFrame)
        btn:SetSize(362, PRESET_ROW - 3)
        btn:SetPoint("TOPLEFT", 6, -(26 + (i - 1) * PRESET_ROW))
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.INK, 1)
        btn.bg:SetAllPoints()
        btn.bar = ES.Stripe(btn)
        btn.bar:Hide()
        btn.label = ES.Text(btn, 13, ES.TEXT)
        btn.label:SetPoint("LEFT", 12, 0)
        btn.label:SetJustifyH("LEFT")
        btn.count = ES.Text(btn, 11, ES.MUTED)
        btn.count:SetPoint("RIGHT", -10, 0)
        btn:SetScript("OnClick", function(self)
            if self.index then
                Battlemon.ClickSound()
                selectPreset(self.index)
            end
        end)
        presetRows[i] = btn
    end

    -- New and Delete ride in the saved-teams caption row.
    local newBtn = ES.Button(presetFrame, 70, 20, "NEW", function()
        Battlemon.ResetTeamDraft()
        nameBox:SetText("")
        presetScroll:SetVerticalScroll(0)
        Battlemon.RefreshTeams()
    end)
    newBtn:SetPoint("TOPRIGHT", -80, -3)
    newBtn.text:SetFont(ES.FONT, 10, "")

    local delBtn = ES.Button(presetFrame, 70, 20, "DELETE", function()
        local idx = Battlemon.teamDraft.selectedIndex
        if idx <= 0 then
            Battlemon.Print("Select a saved team to delete.")
            return
        end
        local presets = Battlemon.GetTeamPresets()
        local preset = presets[idx]
        local name = preset and preset.name or "this team"
        StaticPopup_Show("BATTLEMON_DELETE_TEAM", name, nil, { index = idx })
    end)
    delBtn:SetPoint("TOPRIGHT", -4, -3)
    delBtn.text:SetFont(ES.FONT, 10, "")

    f:SetScript("OnShow", function()
        Battlemon.Send("PARTY")
        Battlemon.RefreshTeams()
        ES.Stagger("bm-teams-row", rows, 0.02)
        ES.Stagger("bm-teams-slot", slots, 0.04)
    end)

    ui = {
        frame = f, scroll = scroll, rows = rows, empty = empty, hint = hint,
        sortBtn = sortBtn, nameBox = nameBox, saveBtn = saveBtn, loadBtn = loadBtn,
        slots = slots, presetScroll = presetScroll, presetRows = presetRows,
        presetEmpty = presetEmpty, newBtn = newBtn, delBtn = delBtn,
    }
    return ui
end

function Battlemon.BuildTeams()
    return build().frame
end

function Battlemon.ShowTeams()
    Battlemon.EnsureData()
    Battlemon.OpenPanel("teams")
    Battlemon.RefreshTeams()
end

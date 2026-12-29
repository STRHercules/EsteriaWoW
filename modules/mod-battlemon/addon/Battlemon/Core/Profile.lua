Battlemon = Battlemon or {}

local MAX_TEAM_PRESETS = 20
local SORT_MODES = { "Default", "Dex", "Level" }
local SORT_LABELS = { Default = "Default", Dex = "Dex #", Level = "Level" }

Battlemon.partySortMode = Battlemon.partySortMode or "Default"
Battlemon.teamDraft = Battlemon.teamDraft or {
    selectedIndex = 0,
    name = "",
    party = { 0, 0, 0, 0, 0, 0 },
}

function Battlemon.EnsureProfileDB()
    BattlemonDB = BattlemonDB or {}
    if type(BattlemonDB.favorites) ~= "table" then
        BattlemonDB.favorites = {}
    end
    if type(BattlemonDB.teamPresets) ~= "table" then
        BattlemonDB.teamPresets = {}
    end
    if type(BattlemonDB.battleMusicTheme) ~= "string" then
        BattlemonDB.battleMusicTheme = "random"
    end
    if type(BattlemonDB.options) ~= "table" then
        BattlemonDB.options = {}
    end
end

-- Options kept on this client (BattlemonDB.options). The server-side ones (expshare, battlespeed) live in
-- Battlemon.state.serverOptions and change through Battlemon.SetServerOption.
local OPTION_DEFAULTS = {
    enabled = true,          -- false hides everything Battlemon on this client (Battlemon.SetEnabled)
    transition = true,       -- the curtain cut into and out of a battle
    toasts = true,           -- catch and encounter cards
    levelUpWindow = true,    -- the level-up stats box
    announcements = true,    -- [Battlemon] world announcements (outbreaks) in chat
    nickname = true,         -- offer a nickname after a catch
    learnMoves = "ask",      -- ask | skip: a fifth move offer is declined without asking
    evolve = "ask",          -- ask | always | never
    music = true,            -- battle music
    cries = true,            -- Pokémon cries (battle start, send-outs, faints, the Pokédex)
    uiSounds = true,         -- button clicks
    uiScale = 1.0,
    reduceMotion = false,
}

function Battlemon.GetOption(key)
    Battlemon.EnsureProfileDB()
    local value = BattlemonDB.options[key]
    if value == nil then
        return OPTION_DEFAULTS[key]
    end
    return value
end

function Battlemon.SetOption(key, value)
    Battlemon.EnsureProfileDB()
    BattlemonDB.options[key] = value
    if key == "reduceMotion" then
        Battlemon.ES.reduceMotion = value and true or false
    elseif key == "uiScale" and Battlemon.ApplyUIScale then
        Battlemon.ApplyUIScale()
    end
end

function Battlemon.Off()
    return Battlemon.GetOption("enabled") == false
end

-- The off switch, on this client only: the client hides the creatures and furniture (EsteriaBattlemon_SetOff), the
-- add-on stops talking to the server and shows nothing but the Options page. Returns false during a battle.
function Battlemon.SetEnabled(on)
    local PB = BattlemonBattles
    if not on and ((Battlemon.InBattle and Battlemon.InBattle()) or (PB and PB.state and PB.state.active)) then
        return false
    end
    Battlemon.SetOption("enabled", on and true or false)
    Battlemon.ApplyEnabled()
    if on then
        Battlemon.Send("HELLO")
        Battlemon.Send("LEARNQ")
        if PB and PB.Send then PB.Send("HELLO") end
    else
        for _, f in ipairs(Battlemon.windows or {}) do
            if f.bmName ~= "BattlemonMainFrame" and f.bmName ~= "BattlemonOptionsFrame" then f:Hide() end
        end
        for _, name in ipairs({ "BattlemonDexNavMini", "BattlemonLevelUpToast", "BattlemonRideFitter" }) do
            if _G[name] then _G[name]:Hide() end
        end
        if PB and PB.HideAll then PB.HideAll() end
    end
    return true
end

function Battlemon.ApplyEnabled()
    local off = Battlemon.Off()
    if EsteriaBattlemon_SetOff then EsteriaBattlemon_SetOff(off) end
    if Battlemon.minimapButton then
        if off then Battlemon.minimapButton:Hide() else Battlemon.minimapButton:Show() end
    end
end

function Battlemon.GetServerOption(key, fallback)
    local opts = Battlemon.state.serverOptions or {}
    return opts[key] ~= nil and opts[key] or fallback
end

function Battlemon.SetServerOption(key, value)
    Battlemon.Send("OPTION", key .. "\t" .. tostring(value))
end

-- A Pokémon's cry (Cries/<species id>.mp3, made by tools/build_cries.py; missing ones are simply silent). Cries
-- asked for together play one after another rather than over each other. now: skip the queue (the Dex button).
local cryQueue, cryFrame, cryNext = {}, nil, 0
local CRY_GAP = 1.1
local function playNow(speciesId)
    pcall(PlaySoundFile, "Interface\\AddOns\\Battlemon\\Cries\\" .. speciesId .. ".mp3")
end
function Battlemon.PlayCry(speciesId, fainted, now)
    speciesId = tonumber(speciesId)
    if not speciesId or speciesId <= 0 or not Battlemon.GetOption("cries") or not PlaySoundFile then
        return
    end
    local clock = GetTime and GetTime() or 0
    if now or (clock >= cryNext and #cryQueue == 0) then
        playNow(speciesId)
        cryNext = clock + CRY_GAP
        return
    end
    cryQueue[#cryQueue + 1] = speciesId
    if not cryFrame and CreateFrame then
        cryFrame = CreateFrame("Frame")
        cryFrame:SetScript("OnUpdate", function(self)
            local t = GetTime()
            if t < cryNext or #cryQueue == 0 then
                if #cryQueue == 0 then self:Hide() end
                return
            end
            playNow(table.remove(cryQueue, 1))
            cryNext = t + CRY_GAP
        end)
    end
    if cryFrame then cryFrame:Show() end
end

-- The click every Battlemon button makes, unless Options turned UI sounds off.
function Battlemon.ClickSound()
    if Battlemon.GetOption("uiSounds") then
        pcall(PlaySound, "igMainMenuOptionCheckBoxOn")
    end
end

function Battlemon.IsFavorite(ownedId)
    Battlemon.EnsureProfileDB()
    ownedId = tonumber(ownedId) or 0
    if ownedId <= 0 then
        return false
    end
    for i = 1, #BattlemonDB.favorites do
        if BattlemonDB.favorites[i] == ownedId then
            return true
        end
    end
    return false
end

local function sortFavoriteIds()
    table.sort(BattlemonDB.favorites, function(a, b) return a < b end)
end

function Battlemon.SetFavorite(ownedId, on)
    Battlemon.EnsureProfileDB()
    ownedId = tonumber(ownedId) or 0
    if ownedId <= 0 or not Battlemon.state.owned[ownedId] then
        return false
    end

    local found
    for i = #BattlemonDB.favorites, 1, -1 do
        if BattlemonDB.favorites[i] == ownedId then
            table.remove(BattlemonDB.favorites, i)
            found = true
        end
    end
    if on then
        table.insert(BattlemonDB.favorites, ownedId)
        sortFavoriteIds()
    end
    return true
end

function Battlemon.ToggleFavorite(ownedId)
    return Battlemon.SetFavorite(ownedId, not Battlemon.IsFavorite(ownedId))
end

function Battlemon.SortModeLabel(mode)
    mode = mode or Battlemon.partySortMode or "Default"
    return SORT_LABELS[mode] or "Default"
end

function Battlemon.CyclePartySort()
    local cur = Battlemon.partySortMode or "Default"
    local idx = 1
    for i = 1, #SORT_MODES do
        if SORT_MODES[i] == cur then
            idx = i
            break
        end
    end
    idx = (idx % #SORT_MODES) + 1
    Battlemon.partySortMode = SORT_MODES[idx]
    return Battlemon.partySortMode
end

-- What a Pokemon is called: its nickname, else its form / species name.
function Battlemon.OwnedName(row)
    if row and (row.nick or "") ~= "" then
        return row.nick
    end
    return row and Battlemon.FormName(row.formId, row.name) or "???"
end

-- A name that fits a small label: the form note in brackets goes first ("Charizard (Zombie, Statue form)" ->
-- "Charizard"), then the end is cut. The full name stays on the Summary.
function Battlemon.ShortName(row, maxChars)
    local name = Battlemon.OwnedName(row)
    maxChars = maxChars or 18
    if string.len(name) > maxChars then
        name = string.gsub(name, "%s*%b()", "")
    end
    if string.len(name) > maxChars then
        name = string.sub(name, 1, maxChars - 2) .. ".."
    end
    return name
end

-- The name of storage box n (1-8): what the player called it, else "Box n".
function Battlemon.BoxName(n)
    local name = ((Battlemon.state.boxes or {})[n]) or ""
    return name ~= "" and name or ("Box " .. n)
end

-- Pokerus on a row: a purple PKRS tag while infected, a small smiley once cured.
function Battlemon.PokerusTag(row)
    if (row and row.pokerus) == 1 then
        return "  |cffc070ffPKRS|r"
    elseif (row and row.pokerus) == 2 then
        return "  |cff9a80c0:)|r"
    end
    return ""
end

-- Rows that match a storage box (0 = every box) and a search text (name, nickname, species, type or held item).
function Battlemon.FilterOwnedRows(rows, box, search)
    local needle = string.lower(string.gsub(search or "", "^%s*(.-)%s*$", "%1"))
    if (box or 0) == 0 and needle == "" then
        return rows
    end
    local out = {}
    for _, row in ipairs(rows) do
        local ok = (box or 0) == 0 or (row.box or 0) == box
        if ok and needle ~= "" then
            local form = (Battlemon.Forms or {})[row.formId or 0]
            local species = form and (Battlemon.Species or {})[form.species_id]
            local item = (Battlemon.Items or {})[row.held or ""]
            local hay = string.lower(table.concat({ row.nick or "", Battlemon.FormName(row.formId, row.name) or "",
                species and species.name or "", species and species.type1 or "", species and species.type2 or "",
                item and item.name or "" }, " "))
            ok = string.find(hay, needle, 1, true) ~= nil
        end
        if ok then
            table.insert(out, row)
        end
    end
    return out
end

function Battlemon.GetSortedOwnedRows(mode)
    mode = mode or Battlemon.partySortMode or "Default"
    local rows = {}
    for _, row in pairs(Battlemon.state.owned or {}) do
        table.insert(rows, row)
    end

    local names = {}
    for i = 1, #rows do
        names[rows[i]] = string.lower(Battlemon.OwnedName(rows[i]))
    end

    table.sort(rows, function(a, b)
        local af = Battlemon.IsFavorite(a.id) and 0 or 1
        local bf = Battlemon.IsFavorite(b.id) and 0 or 1
        if af ~= bf then
            return af < bf
        end
        if mode == "Dex" then
            if (a.formId or 0) ~= (b.formId or 0) then
                return (a.formId or 0) < (b.formId or 0)
            end
            return (a.id or 0) < (b.id or 0)
        end
        if mode == "Level" then
            if (a.level or 1) ~= (b.level or 1) then
                return (a.level or 1) > (b.level or 1)
            end
            if names[a] ~= names[b] then
                return names[a] < names[b]
            end
            return (a.id or 0) < (b.id or 0)
        end
        if names[a] ~= names[b] then
            return names[a] < names[b]
        end
        return (a.id or 0) < (b.id or 0)
    end)
    return rows
end

function Battlemon.ResolvePartyIds(party)
    local out = { 0, 0, 0, 0, 0, 0 }
    if type(party) ~= "table" then
        if type(party) == "string" and party ~= "" then
            local i = 1
            for part in string.gmatch(party, "[^,%s]+") do
                if i <= 6 then
                    out[i] = tonumber(part) or 0
                    i = i + 1
                end
            end
        end
        return out
    end
    for i = 1, 6 do
        out[i] = tonumber(party[i]) or 0
    end
    return out
end

function Battlemon.SanitizeParty(party)
    local src = Battlemon.ResolvePartyIds(party)
    local out = { 0, 0, 0, 0, 0, 0 }
    local seen = {}
    for i = 1, 6 do
        local id = src[i] or 0
        if id > 0 and Battlemon.state.owned[id] and not seen[id] then
            out[i] = id
            seen[id] = true
        end
    end
    return out
end

function Battlemon.GetTeamPresets()
    Battlemon.EnsureProfileDB()
    return BattlemonDB.teamPresets
end

function Battlemon.SaveTeamPreset(name, party, index)
    Battlemon.EnsureProfileDB()
    name = string.gsub(name or "", "^%s*(.-)%s*$", "%1")
    if name == "" then
        return false, "Enter a team name."
    end

    local clean = Battlemon.SanitizeParty(party)
    if clean[1] <= 0 then
        return false, "Slot 1 must be filled."
    end

    local presets = BattlemonDB.teamPresets
    index = tonumber(index) or 0
    local entry = { name = name, party = clean }

    if index >= 1 and index <= #presets then
        presets[index] = entry
    else
        if #presets >= MAX_TEAM_PRESETS then
            return false, string.format("You can save at most %d teams.", MAX_TEAM_PRESETS)
        end
        table.insert(presets, entry)
        index = #presets
    end
    return true, nil, index
end

function Battlemon.RemoveTeamPreset(index)
    Battlemon.EnsureProfileDB()
    index = tonumber(index) or 0
    if index < 1 or index > #BattlemonDB.teamPresets then
        return false
    end
    table.remove(BattlemonDB.teamPresets, index)
    return true
end

function Battlemon.ResetTeamDraft()
    Battlemon.teamDraft.selectedIndex = 0
    Battlemon.teamDraft.name = ""
    Battlemon.teamDraft.party = { 0, 0, 0, 0, 0, 0 }
end

function Battlemon.LoadTeamDraftFromPreset(index)
    local presets = Battlemon.GetTeamPresets()
    index = tonumber(index) or 0
    if index < 1 or index > #presets then
        return false
    end
    local preset = presets[index]
    Battlemon.teamDraft.selectedIndex = index
    Battlemon.teamDraft.name = preset.name or ""
    Battlemon.teamDraft.party = Battlemon.SanitizeParty(preset.party)
    return true
end

function Battlemon.ApplyDraftToParty()
    if Battlemon.InBattle and Battlemon.InBattle() then
        Battlemon.Print("You can't rearrange your party during a battle.")
        return false
    end
    local party = Battlemon.SanitizeParty(Battlemon.teamDraft.party)
    if party[1] <= 0 then
        Battlemon.Print("Slot 1 must be filled before loading a team.")
        return false
    end
    for i = 1, 6 do
        Battlemon.state.partySlots[i] = party[i]
    end
    local parts = {}
    for i = 1, 6 do
        parts[i] = tostring(party[i])
    end
    Battlemon.Send("SETPARTY", table.concat(parts, ","))
    Battlemon.Print("Current party updated.")
    if Battlemon.RefreshParty then
        Battlemon.RefreshParty()
    end
    return true
end

function Battlemon.OwnedFaintTag(row)
    if (row.hp or 0) > 0 then
        return ""
    end
    local secs = row.reviveIn or 0
    if secs <= 0 then
        return "   |cffd05050FAINTED|r"
    elseif secs < 60 then
        return "   |cffd05050FAINTED|r |cff8a8f99" .. secs .. "s|r"
    end
    return string.format("   |cffd05050FAINTED|r |cff8a8f99%dm|r", math.ceil(secs / 60))
end

-- The Pixelmon item art installed by tools/stage_item_icons.py (Interface\Icons\BM_<INTERNAL>.blp).
function Battlemon.ItemIcon(internal)
    return "Interface\\Icons\\BM_" .. (internal or "")
end
Battlemon.HELD_BADGE = "Interface\\Icons\\BM_HeldItem"

function Battlemon.PaintOwnedRow(btn, row, selectedId, slotNum, slotStyle)
    btn.ownedId = row.id
    Battlemon.SetPokemonTexture(btn.icon, "Front", Battlemon.FormSprite(row.formId, row.sprite), row.shiny)
    if (row.held or "") ~= "" then btn.held:Show() else btn.held:Hide() end
    local shown = Battlemon.ShortName(row, 22)
    btn.name:SetText(Battlemon.ShinyName(shown, row.shiny))

    local slotText = ""
    if slotNum then
        if slotStyle == "draft" then
            slotText = string.format("  |cffffd45aS%d|r", slotNum)
        else
            slotText = string.format("  |cffffd45aS%d|r", slotNum)
        end
    end
    local boxText = (row.box or 0) > 0 and ("  |cff8a8f99B" .. row.box .. "|r") or ""
    btn.info:SetText(string.format("Lv.%d  |cff6f7480#%d|r%s%s%s%s",
        row.level or 1, row.id or 0, slotText, boxText, Battlemon.PokerusTag(row), Battlemon.OwnedFaintTag(row)))

    local fav = Battlemon.IsFavorite(row.id)
    btn.star:SetText(fav and "|cffffd200*|r" or "|cff6f7480*|r")

    if row.id == selectedId then
        Battlemon.Fill(btn.bg, 0.20, 0.15, 0.06, 1)
        btn.name:SetTextColor(1, 0.92, 0.55)
    else
        Battlemon.Fill(btn.bg, 0.075, 0.085, 0.115, 1)
        btn.name:SetTextColor(0.94, 0.95, 0.98)
    end
end

function Battlemon.MakeOwnedRow(parent, rowH, onSelect, onStar)
    local btn = CreateFrame("Button", nil, parent)
    btn:SetHeight(rowH - 2)
    btn.bg = btn:CreateTexture(nil, "BACKGROUND")
    btn.bg:SetAllPoints()
    Battlemon.Fill(btn.bg, 0.12, 0.13, 0.17, 1)

    btn.star = CreateFrame("Button", nil, btn)
    btn.star:SetSize(18, rowH - 2)
    btn.star:SetPoint("LEFT", 0, 0)
    btn.star.text = Battlemon.Font(btn.star, 14, "", 1, 0.82, 0.30)
    btn.star.text:SetPoint("CENTER")
    btn.star:SetScript("OnClick", function()
        if onStar then
            onStar(btn.ownedId)
        end
    end)

    btn.icon = btn:CreateTexture(nil, "ARTWORK")
    btn.icon:SetSize(36, 36)
    btn.icon:SetPoint("LEFT", 20, 0)
    -- The held-item badge on the portrait's corner.
    btn.held = btn:CreateTexture(nil, "OVERLAY")
    btn.held:SetSize(14, 14)
    btn.held:SetPoint("BOTTOMRIGHT", btn.icon, "BOTTOMRIGHT", 2, -2)
    btn.held:SetTexture(Battlemon.HELD_BADGE)
    btn.held:Hide()
    btn.name = Battlemon.Font(btn, 14, "", 0.94, 0.95, 0.98)
    btn.name:SetPoint("LEFT", 60, 0)
    btn.name:SetJustifyH("LEFT")
    btn.name:SetWidth(180)
    btn.name:SetHeight(16)
    btn.info = Battlemon.Font(btn, 12, "", 0.78, 0.82, 0.88)
    btn.info:SetPoint("RIGHT", -8, 0)
    btn.info:SetJustifyH("RIGHT")
    btn:SetScript("OnClick", function(self)
        if self.ownedId and onSelect then
            onSelect(self.ownedId)
        end
    end)
    return btn
end

-- Only called after a complete authoritative ownership snapshot, never per chunk.
function Battlemon.PruneRemovedOwned()
    Battlemon.EnsureProfileDB()
    for _, preset in ipairs(BattlemonDB.teamPresets) do
        preset.party = Battlemon.SanitizeParty(preset.party)
    end
    Battlemon.teamDraft.party = Battlemon.SanitizeParty(Battlemon.teamDraft.party)
    for i = #BattlemonDB.favorites, 1, -1 do
        if not Battlemon.state.owned[BattlemonDB.favorites[i]] then
            table.remove(BattlemonDB.favorites, i)
        end
    end
end

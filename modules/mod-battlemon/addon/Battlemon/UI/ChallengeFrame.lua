Battlemon = Battlemon or {}

-- The Challenge window (Options > Challenge mode): Nuzlocke, Hardcore Nuzlocke or Monotype, chosen before the run
-- really begins, and the graveyard of a Nuzlocke (src/BattlemonChallenge.cpp: CHALLENGE / CHALLENGESET).

local ui
local MODES = {
    { id = 1, name = "Nuzlocke", rules = "Catch only the first wild Pokémon you meet in each zone (shinies always; a "
        .. "species you already caught doesn't use the zone up). A Pokémon that faints is gone for good. Blacking out "
        .. "ends the run." },
    { id = 2, name = "Hardcore Nuzlocke", rules = "Nuzlocke rules, and no items from the bag in battle. Poké Balls "
        .. "are still fine." },
    { id = 3, name = "Monotype", rules = "Only Pokémon of one type may be caught or join your party. Your starter is "
        .. "the one exception." },
}
local TYPES = { "NORMAL", "FIRE", "WATER", "GRASS", "ELECTRIC", "ICE", "FIGHTING", "POISON", "GROUND", "FLYING",
    "PSYCHIC", "BUG", "ROCK", "GHOST", "DRAGON", "DARK", "STEEL", "FAIRY" }

Battlemon.state.challenge = Battlemon.state.challenge or { mode = 0, grave = {} }

local function nice(t)
    return t and (string.sub(t, 1, 1) .. string.lower(string.sub(t, 2))) or "?"
end

function Battlemon.ChallengeLabel()
    local c = Battlemon.state.challenge
    for _, m in ipairs(MODES) do
        if m.id == c.mode then
            return (c.failed and "|cffff6060" or "|cff8cd980") .. m.name .. (m.id == 3 and (" " .. nice(c.type)) or "")
                .. "|r"
        end
    end
    return "|cff9a978cOff|r"
end

local function refresh()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local c = Battlemon.state.challenge
    local m = MODES[ui.pick or 1]
    ui.status:SetText("Current: " .. Battlemon.ChallengeLabel() .. (c.failed and "  (run over)" or "")
        .. ((c.mode == 1 or c.mode == 2) and ("   Zones used: " .. (c.zones or 0)) or ""))
    ui.modeBtn.text:SetText(m.name)
    ui.rules:SetText(m.rules)
    if m.id == 3 then ui.typeBtn:Show() else ui.typeBtn:Hide() end
    ui.typeBtn.text:SetText("Type: " .. nice(TYPES[ui.type or 2]))
    local running = (c.mode or 0) ~= 0
    ui.start.text:SetText(running and "Give up challenge" or "Start challenge")
    Battlemon.SetButtonEnabled(ui.start, running or c.eligible)
    ui.lock:SetText(running and "" or (c.eligible and
        "|cffe8c46bStart it now:|r it can only begin before you catch a second Pokémon or your starter levels up."
        or "|cffff8080Too late for this character:|r a challenge must begin before your second catch or your "
        .. "starter's first level-up."))
    local names = {}
    for _, g in ipairs(c.grave or {}) do
        names[#names + 1] = g.name .. " Lv." .. g.level
    end
    ui.grave:SetText(#names > 0 and ("|cffe8c46bGraveyard:|r " .. table.concat(names, ", ")) or "")
end

local function build()
    if ui then
        return ui.frame
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonChallengeFrame", 520, 380)
    f:SetFrameStrata("FULLSCREEN_DIALOG")
    ui = { frame = f, pick = 1, type = 2 }
    local title = ES.Text(f, 16, ES.GOLD)
    title:SetPoint("TOPLEFT", 18, -14)
    title:SetText("CHALLENGE MODE")
    ui.status = ES.Text(f, 11, ES.TEXT)
    ui.status:SetPoint("TOPLEFT", 18, -40)
    ui.modeBtn = ES.Button(f, 220, 26, "", function()
        ui.pick = ui.pick % #MODES + 1
        refresh()
    end)
    ui.modeBtn:SetPoint("TOPLEFT", 18, -66)
    ui.typeBtn = ES.Button(f, 180, 26, "", function()
        ui.type = ui.type % #TYPES + 1
        refresh()
    end)
    ui.typeBtn:SetPoint("TOPLEFT", 250, -66)
    ui.rules = ES.Text(f, 11, ES.MUTED)
    ui.rules:SetPoint("TOPLEFT", 18, -104)
    ui.rules:SetWidth(484)
    ui.rules:SetJustifyH("LEFT")
    ui.lock = ES.Text(f, 11, ES.TEXT)
    ui.lock:SetPoint("TOPLEFT", 18, -170)
    ui.lock:SetWidth(484)
    ui.lock:SetJustifyH("LEFT")
    ui.grave = ES.Text(f, 10, ES.MUTED)
    ui.grave:SetPoint("TOPLEFT", 18, -214)
    ui.grave:SetWidth(484)
    ui.grave:SetHeight(110)
    ui.grave:SetJustifyH("LEFT")
    ui.grave:SetJustifyV("TOP")
    ui.start = ES.Button(f, 200, 28, "", function()
        local c = Battlemon.state.challenge
        if (c.mode or 0) ~= 0 then
            Battlemon.Send("CHALLENGESET", "0\t")
        else
            local m = MODES[ui.pick]
            Battlemon.Send("CHALLENGESET", m.id .. "\t" .. (m.id == 3 and TYPES[ui.type] or ""))
        end
    end, true)
    ui.start:SetPoint("BOTTOMLEFT", 18, 16)
    local close = ES.Button(f, 120, 28, "Close", function() f:Hide() end)
    close:SetPoint("BOTTOMRIGHT", -18, 16)
    f:SetScript("OnShow", function()
        Battlemon.Send("CHALLENGE")
        refresh()
    end)
    f:Hide()
    return f
end

function Battlemon.ShowChallenge()
    local f = build()
    f:Show()
    f:Raise()
end

-- BM CHALLENGE <mode> <type> <failed> <eligible> <zones>; CHALLENGEGRAVE <form> <level> <name>; CHALLENGEEND.
local grave = {}
Battlemon.OnNet("CHALLENGE", function(a)
    local c = Battlemon.state.challenge
    c.mode, c.type = tonumber(a[2]) or 0, a[3] ~= "-" and a[3] or nil
    c.failed, c.eligible, c.zones = a[4] == "1", a[5] == "1", tonumber(a[6]) or 0
    grave = {}
end)

Battlemon.OnNet("CHALLENGEGRAVE", function(a)
    grave[#grave + 1] = { formId = tonumber(a[2]) or 0, level = tonumber(a[3]) or 1, name = a[4] or "?" }
end)

Battlemon.OnNet("CHALLENGEEND", function()
    Battlemon.state.challenge.grave = grave
    refresh()
    if Battlemon.RefreshOptions then Battlemon.RefreshOptions() end
end)

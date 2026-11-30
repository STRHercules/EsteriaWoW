Battlemon = Battlemon or {}

-- The mainline level-up box: "<Pokémon> grew to Lv. 13!" with each stat's gain (+3), then the new totals. Never
-- blocks a battle: it sits on the right, a click flips to the totals or closes it, and several level-ups queue.
-- Server line: BM LEVELUP <formId> <name> <old level> <new level> <hp,atk,def,spa,spd,spe before> <... after>.

local STATS = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" }
local GAIN_SECONDS, TOTAL_SECONDS = 2.6, 2.6
local ui
local queue = {}

local function numbers(csv)
    local out = {}
    for n in string.gmatch(csv or "", "[^,]+") do
        out[#out + 1] = tonumber(n) or 0
    end
    return out
end

local showNext

local function paint(page)
    local cur = ui.current
    ui.page = page
    ui.pageAt = GetTime()
    for i = 1, 6 do
        local before, after = cur.before[i] or 0, cur.after[i] or 0
        if page == 1 then
            local diff = after - before
            ui.values[i]:SetText((diff >= 0 and "+" or "") .. diff)
            local c = diff > 0 and Battlemon.ES.GOOD or Battlemon.ES.MUTED
            ui.values[i]:SetTextColor(c[1], c[2], c[3])
        else
            ui.values[i]:SetText(after)
            local c = Battlemon.ES.TEXT
            ui.values[i]:SetTextColor(c[1], c[2], c[3])
        end
    end
end

local function advance()
    if ui.page == 1 then
        paint(2)
    else
        ui.frame:Hide()
        showNext()
    end
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = CreateFrame("Button", "BattlemonLevelUpToast", UIParent)
    f:SetWidth(220)
    f:SetHeight(196)
    f:SetPoint("RIGHT", UIParent, "RIGHT", -40, 40)
    f:SetFrameStrata("FULLSCREEN_DIALOG")
    ES.Solid(f, "BACKGROUND", ES.INK, 0.94)
    ES.Border(f, ES.GOLD_DIM)
    ES.Stripe(f, ES.GOLD)
    local icon = f:CreateTexture(nil, "ARTWORK")
    icon:SetWidth(36)
    icon:SetHeight(36)
    icon:SetPoint("TOPLEFT", 12, -10)
    local title = ES.Text(f, 13, ES.GOLD)
    title:SetPoint("TOPLEFT", icon, "TOPRIGHT", 8, -2)
    title:SetWidth(156)
    title:SetJustifyH("LEFT")
    local sub = ES.Text(f, 11, ES.MUTED)
    sub:SetPoint("BOTTOMLEFT", icon, "BOTTOMRIGHT", 8, 2)
    local values = {}
    for i, name in ipairs(STATS) do
        local y = -56 - (i - 1) * 21
        local row = ES.Solid(f, "BORDER", ES.PANEL, i % 2 == 0 and 0.9 or 0.5)
        row:SetPoint("TOPLEFT", 8, y + 3)
        row:SetPoint("TOPRIGHT", -8, y + 3)
        row:SetHeight(20)
        local label = ES.Text(f, 12, ES.TEXT)
        label:SetPoint("TOPLEFT", 18, y)
        label:SetText(name)
        local value = ES.Text(f, 12, ES.GOOD)
        value:SetPoint("TOPRIGHT", -18, y)
        value:SetJustifyH("RIGHT")
        values[i] = value
    end
    f:SetScript("OnClick", advance)
    f:SetScript("OnUpdate", function()
        if ui.pageAt and GetTime() - ui.pageAt >= (ui.page == 1 and GAIN_SECONDS or TOTAL_SECONDS) then
            advance()
        end
    end)
    f:Hide()
    ui = { frame = f, icon = icon, title = title, sub = sub, values = values }
    return ui
end

showNext = function()
    local cur = table.remove(queue, 1)
    if not cur then
        return
    end
    build()
    ui.current = cur
    ui.title:SetText(string.format("%s grew to Lv. %d!", cur.name, cur.level))
    ui.sub:SetText(cur.from < cur.level - 1 and string.format("from Lv. %d", cur.from) or "")
    local sprite = Battlemon.FormSprite and Battlemon.FormSprite(cur.formId)
    if not (sprite and sprite ~= "" and Battlemon.SetPokemonTexture
            and Battlemon.SetPokemonTexture(ui.icon, "Front", sprite, false)) then
        ui.icon:SetTexture("Interface\\Icons\\Spell_Holy_SurgeOfLight")
    end
    paint(1)
    ui.frame:Show()
    Battlemon.ES.PopIn("bm-levelup", ui.frame)
end

function Battlemon.ShowLevelUp(a)
    if Battlemon.GetOption and not Battlemon.GetOption("levelUpWindow") then
        return
    end
    queue[#queue + 1] = { formId = tonumber(a[2]) or 0, name = a[3] or "Your Pokémon", from = tonumber(a[4]) or 0,
                          level = tonumber(a[5]) or 0, before = numbers(a[6]), after = numbers(a[7]) }
    if not (ui and ui.frame:IsShown()) then
        showNext()
    end
end

Battlemon.OnNet("LEVELUP", Battlemon.ShowLevelUp)

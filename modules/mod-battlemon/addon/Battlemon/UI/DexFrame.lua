Battlemon = Battlemon or {}

local ui
local selectedForm = 1
local ROW = 26
local VISIBLE = 17
local filter = ""
local filtered = nil
local catalog = nil
local catalogById = {}
local shinyMode = false
local page = "entry" -- the text card under the stats: entry, data or wild

-- Mega forms are only reached by Mega Evolving in battle (src/BattlemonMega.h IsMegaForm): listed, never counted.
local function isMega(form)
    local name = form and form.name or ""
    return string.find(name, "^Mega ") ~= nil or string.find(name, "%(Mega,") ~= nil
end

local GENDER = {
    Genderless = "Genderless", AlwaysMale = "Always male", AlwaysFemale = "Always female",
    FemaleOneEighth = "87.5% male", Female25Percent = "75% male", Female50Percent = "50% male",
    Female75Percent = "25% male", FemaleSevenEighths = "12.5% male",
}
local GROWTH = { Medium = "Medium Fast", Parabolic = "Medium Slow", Fast = "Fast", Slow = "Slow",
                 Erratic = "Erratic", Fluctuating = "Fluctuating" }
local EV_NAMES = { "HP", "Atk", "Def", "Sp. Atk", "Sp. Def", "Speed" }
local WEATHER_NAMES = { normal = "clear", overcast = "overcast", ["intense-sun"] = "harsh sun", fog = "fog",
                        thunderstorm = "thunderstorms", raining = "rain", sandstorm = "sandstorms",
                        snowing = "snow", snowstorm = "snowstorms" }
local GOLD = "|cffffd100"

local function itemName(internal)
    local item = (Battlemon.Items or {})[internal or ""]
    return (item and item.name) or internal or "?"
end

local function moveName(internal)
    local move = (Battlemon.MovesByInternal or {})[internal or ""]
    return (move and move.name) or internal or "?"
end

local function abilityName(internal)
    local ability = (Battlemon.Abilities or {})[internal or ""]
    return (ability and ability.name) or internal
end

-- internal name -> species row, and species id -> what evolves into it (built once).
local byInternal, preEvolution
local function evolutionMaps()
    if byInternal then
        return
    end
    byInternal, preEvolution = {}, {}
    for _, sp in ipairs(Battlemon.SpeciesList or {}) do
        if sp.internal_name then
            byInternal[sp.internal_name] = sp
        end
    end
    for _, sp in ipairs(Battlemon.SpeciesList or {}) do
        local parts = {}
        for part in string.gmatch((sp.evolutions or "") .. ",", "([^,]*),") do
            table.insert(parts, part)
        end
        for i = 1, #parts - 2, 3 do
            local target = byInternal[parts[i]]
            if target and not preEvolution[target.id] then
                preEvolution[target.id] = sp
            end
        end
    end
end

-- How one evolution happens, in words ("at Lv. 16", "with a Water Stone").
local function howEvolves(method, param)
    local n = tonumber(param)
    if method == "Level" then return "at Lv. " .. (param or "?")
    elseif method == "LevelDay" then return "at Lv. " .. (param or "?") .. " by day"
    elseif method == "LevelNight" then return "at Lv. " .. (param or "?") .. " at night"
    elseif method == "LevelMale" then return "at Lv. " .. (param or "?") .. " (male)"
    elseif method == "LevelFemale" then return "at Lv. " .. (param or "?") .. " (female)"
    elseif method == "LevelRain" then return "at Lv. " .. (param or "?") .. " in the rain"
    elseif method == "Item" then return "with a " .. itemName(param)
    elseif method == "ItemMale" then return "with a " .. itemName(param) .. " (male)"
    elseif method == "ItemFemale" then return "with a " .. itemName(param) .. " (female)"
    elseif method == "Trade" then return "when traded"
    elseif method == "TradeItem" then return "when traded holding a " .. itemName(param)
    elseif method == "TradeSpecies" then return "when traded for a " .. ((byInternal[param] or {}).name or param)
    elseif method == "HoldItem" then return "levelling up holding a " .. itemName(param)
    elseif method == "DayHoldItem" then return "levelling up by day holding a " .. itemName(param)
    elseif method == "NightHoldItem" then return "levelling up at night holding a " .. itemName(param)
    elseif method == "Happiness" then return "with high friendship"
    elseif method == "HappinessDay" then return "with high friendship by day"
    elseif method == "HappinessNight" then return "with high friendship at night"
    elseif method == "HappinessMoveType" then return "with high friendship knowing a " .. (param or "") .. " move"
    elseif method == "HasMove" then return "knowing " .. moveName(param)
    elseif method == "HasInParty" then return "with a " .. ((byInternal[param] or {}).name or param) .. " in the party"
    elseif method == "AttackGreater" then return "at Lv. " .. (param or "?") .. " if Attack > Defense"
    elseif method == "DefenseGreater" then return "at Lv. " .. (param or "?") .. " if Defense > Attack"
    elseif method == "AtkDefEqual" then return "at Lv. " .. (param or "?") .. " if Attack = Defense"
    elseif method == "LocationFlag" then return "near a special place"
    elseif n then return "at Lv. " .. n
    end
    return "in a special way"
end

local function evolutionText(s)
    evolutionMaps()
    local lines = {}
    local from = preEvolution[s.id]
    if from then
        table.insert(lines, "Evolves from " .. (from.name or "?"))
    end
    local parts, seen = {}, {}
    for part in string.gmatch((s.evolutions or "") .. ",", "([^,]*),") do
        table.insert(parts, part)
    end
    local into = {}
    for i = 1, #parts - 2, 3 do
        local target = byInternal[parts[i]]
        local key = parts[i] .. parts[i + 1]
        if target and not seen[key] then
            seen[key] = true
            table.insert(into, (target.name or parts[i]) .. " " .. howEvolves(parts[i + 1], parts[i + 2]))
        end
    end
    if #into > 0 then
        table.insert(lines, "Evolves into " .. table.concat(into, "; "))
    end
    return #lines > 0 and table.concat(lines, "\n") or "Does not evolve"
end

-- The DATA page: abilities, breeding, growth, EV yield, evolution.
local function dataText(s)
    local abilities = {}
    for _, key in ipairs({ "ability1", "ability2" }) do
        if s[key] and s[key] ~= "" then
            table.insert(abilities, abilityName(s[key]))
        end
    end
    local text = GOLD .. "Abilities:|r " .. table.concat(abilities, " / ")
    if s.hidden_ability and s.hidden_ability ~= "" then
        text = text .. "  |cff9a9990(hidden: " .. abilityName(s.hidden_ability) .. ")|r"
    end
    local w = (Battlemon.Wild or {})[s.id]
    local ev = {}
    local i = 0
    for v in string.gmatch((w and w.ev or "") .. ",", "([^,]*),") do
        i = i + 1
        if (tonumber(v) or 0) > 0 then
            table.insert(ev, v .. " " .. EV_NAMES[i])
        end
    end
    local eggGroups = string.gsub(s.egg_groups or "", ",", ", ")
    text = text .. "\n" .. GOLD .. "Gender:|r " .. (GENDER[s.gender_ratio] or s.gender_ratio or "?")
        .. "   " .. GOLD .. "Catch rate:|r " .. (s.catch_rate or "?")
        .. "   " .. GOLD .. "Growth:|r " .. (GROWTH[s.growth_rate] or s.growth_rate or "?")
    text = text .. "\n" .. GOLD .. "Egg groups:|r " .. (eggGroups ~= "" and eggGroups or "-")
        .. "   " .. GOLD .. "Egg steps:|r " .. (s.hatch_steps or "?")
    text = text .. "\n" .. GOLD .. "EV yield:|r " .. (#ev > 0 and table.concat(ev, ", ") or "-")
    return text .. "\n" .. evolutionText(s)
end

-- The WILD page: where, when, in what weather, and what it holds.
local function wildText(s, form)
    if isMega(form) then
        return "A Mega form: it appears only when a Pokemon holding its Mega Stone Mega Evolves in battle, and "
            .. "never in the wild."
    end
    local w = (Battlemon.Wild or {})[s.id] or { t = 7, w = 0, h = "", x = 0 }
    local found = Battlemon.Habitat and Battlemon.Habitat[s.id]
    local lines = { GOLD .. "Found in:|r " .. (found or "anywhere its types are at home") }
    local times = {}
    if w.t ~= 7 then
        if bit.band(w.t, 1) ~= 0 then table.insert(times, "mornings (4-10)") end
        if bit.band(w.t, 2) ~= 0 then table.insert(times, "days (10-20)") end
        if bit.band(w.t, 4) ~= 0 then table.insert(times, "nights (20-4)") end
    end
    table.insert(lines, GOLD .. "Time:|r " .. (#times > 0 and ("only " .. table.concat(times, " and ")) or "any time"))
    local weathers = {}
    for i, name in ipairs(Battlemon.WildWeathers or {}) do
        if bit.band(w.w or 0, 2 ^ (i - 1)) ~= 0 then
            table.insert(weathers, WEATHER_NAMES[name] or name)
        end
    end
    table.insert(lines, GOLD .. "Weather:|r " .. (#weathers > 0 and ("more common in " .. table.concat(weathers, ", "))
        or "no preference"))
    local held = {}
    for item, pct in string.gmatch(w.h or "", "([%w]+):(%d+)") do
        table.insert(held, itemName(item) .. " " .. pct .. "%")
    end
    table.insert(lines, GOLD .. "Wild held items:|r " .. (#held > 0 and table.concat(held, ", ") or "none"))
    if w.x == 1 then
        table.insert(lines, "|cff9a9990Legendary or mythical: not needed for the Shiny Charm.|r")
    end
    return table.concat(lines, "\n")
end

-- The two modes share one form list; only which entries count as caught, and
-- which sprite folder they load from, differ.
local function caughtForms()
    if shinyMode then
        return Battlemon.state.dexShiny or {}
    end
    return Battlemon.state.dexOwned or {}
end

local function caughtSpecies(forms)
    local t = {}
    for fid in pairs(forms) do
        local form = Battlemon.Forms[fid]
        if form and form.species_id then
            t[form.species_id] = true
        end
    end
    return t
end

-- One row per form, grouped under its species number so every variant of a
-- Pokemon sits directly beneath the base entry.
local function buildCatalog()
    if catalog then
        return catalog
    end
    local out = {}
    local forms = Battlemon.FormsList or {}
    for i = 1, #forms do
        local form = forms[i]
        if form.species_id and Battlemon.ModelForms[form.id]
            and Battlemon.ModelForms[form.id][shinyMode and 1 or 0] then
            table.insert(out, {
                form = form,
                speciesId = form.species_id,
                mega = isMega(form),
                base = (form.variant or "") == "",
                label = Battlemon.FormLabel(form),
                plain = string.lower(Battlemon.FormLabel(form)),
            })
        end
    end
    table.sort(out, function(a, b)
        if a.speciesId ~= b.speciesId then
            return a.speciesId < b.speciesId
        end
        if a.base ~= b.base then
            return a.base
        end
        return (a.form.id or 0) < (b.form.id or 0)
    end)
    catalog = out
    catalogById = {}
    for i = 1, #out do
        catalogById[out[i].form.id] = i
    end
    return out
end

function Battlemon.ResetDexCatalog()
    catalog = nil
    filtered = nil
end

local function entries()
    if filtered then
        return filtered
    end
    local all = buildCatalog()
    if filter == "" then
        filtered = all
        return filtered
    end
    local needle = string.lower(filter)
    local out = {}
    for i = 1, #all do
        local e = all[i]
        if string.find(e.plain, needle, 1, true)
            or string.find(string.format("%03d", e.speciesId or 0), needle, 1, true)
            or string.find(tostring(e.speciesId or ""), needle, 1, true) then
            table.insert(out, e)
        end
    end
    filtered = out
    return out
end

local function entryFor(formId)
    local all = buildCatalog()
    local idx = catalogById[formId]
    if idx then
        return all[idx]
    end
    return all[1]
end

local STAT_ROWS = {
    { "HP", "hp" }, { "Attack", "atk" }, { "Defense", "def" }, { "Sp. Atk", "spa" }, { "Sp. Def", "spd" },
    { "Speed", "spe" },
}

local function paintDetail(row, owned)
    local ES = Battlemon.ES
    local s = row and Battlemon.Species[row.speciesId]
    if not row or not s then
        ui.num:SetText("")
        ui.name:SetText("POKéDEX")
        ui.pills[1]:SetType("")
        ui.pills[2]:SetType("")
        ui.meta:SetText("")
        for i = 1, 6 do
            ui.statRows[i].bar:SetValue(0, 1)
            ui.statRows[i].value:SetText("")
        end
        ui.total:SetText("")
        ui.ownedTag:SetText("")
        ui.desc:SetText(#(Battlemon.SpeciesList or {}) == 0
            and "Pokedex data did not load. Type /bm debug in chat to see which payload failed."
            or "Select an entry on the left.")
        ui.sprite:Hide()
        return
    end
    -- Opening an entry plays its cry, as in the games (only when the entry changes, not on every refresh).
    if ui.crySpecies ~= row.speciesId then
        ui.crySpecies = row.speciesId
        if Battlemon.PlayCry then Battlemon.PlayCry(row.speciesId) end
    end
    -- The form words ride on the number line above rather than doubling up with
    -- the big name, which used to print the whole label twice.
    local prefix, base = Battlemon.SplitFormName(
        Battlemon.FormLabel(row.form), row.speciesId, row.form.id)
    if prefix then
        ui.num:SetText(string.format("No. %03d   -   %s", s.id or 0, prefix))
    else
        ui.num:SetText(string.format("No. %03d", s.id or 0))
    end
    ui.name:SetText(shinyMode
        and ("|cffffd200*|r " .. base .. " |cffffd200*|r")
        or base)
    ui.pills[1]:SetType(s.type1 or "")
    ui.pills[2]:SetType(s.type2 or "")
    ui.scene:SetTexture(Battlemon.HabitatBackground(s.habitat))

    local bits = {}
    if s.category and s.category ~= "" then
        table.insert(bits, s.category .. " Pokemon")
    end
    if s.height and s.height ~= "" then
        table.insert(bits, tostring(s.height) .. " m")
    end
    if s.weight and s.weight ~= "" then
        table.insert(bits, tostring(s.weight) .. " kg")
    end
    ui.meta:SetText(table.concat(bits, "\n"))

    local total = 0
    for i, def in ipairs(STAT_ROWS) do
        local v = tonumber(s[def[2]]) or 0
        total = total + v
        local r = ui.statRows[i]
        r.value:SetText(tostring(s[def[2]] or "-"))
        -- Low stats read red, high ones green, the middle gold.
        local c = v >= 100 and ES.GOOD or (v < 50 and ES.BAD or ES.GOLD)
        r.bar:SetValue(v, 200, c[1], c[2], c[3])
    end
    ui.total:SetText("Base total |cffffffff" .. total .. "|r")

    local flavor = s.pokedex
    if not flavor or flavor == "" then
        flavor = "No Pokedex entry recorded."
    end
    if page == "data" then
        ui.desc:SetText(dataText(s))
    elseif page == "wild" then
        ui.desc:SetText(wildText(s, row.form))
    else
        ui.desc:SetText(row.mega and (flavor .. "\n\n|cff9a9990Mega Evolution: only in battle.|r") or flavor)
    end
    for key, tab in pairs(ui.tabs) do
        tab:SetActive(key == page)
    end

    if owned then
        ui.ownedTag:SetText(shinyMode and "SHINY CAUGHT" or "CAUGHT")
        ui.ownedTag:SetTextColor(ES.GOOD[1], ES.GOOD[2], ES.GOOD[3])
    else
        ui.ownedTag:SetText(shinyMode and "NO SHINY" or "NOT CAUGHT")
        ui.ownedTag:SetTextColor(0.58, 0.58, 0.62)
    end

    local sprite = row.form.sprite
    if sprite == nil or sprite == "" then
        sprite = Battlemon.SpeciesSprite(s.id)
    end
    -- Open-shell Pecharunt is very flat; center it within this preview only.
    ui.sprite.battlemonPreviewZ = (sprite == "1025_Pecharunt" or sprite == "BM3D_2971") and 0.35 or 0
    if Battlemon.SetPokemonTexture(ui.sprite, "Front", sprite, shinyMode) then
        ui.sprite:SetDesaturated(not owned)
        if owned then
            ui.sprite:SetVertexColor(1, 1, 1)
        else
            ui.sprite:SetVertexColor(0.35, 0.35, 0.40)
        end
        ui.sprite:Show()
        ES.Turntable(ui.sprite, 0.35)
        -- A new entry fades its model in, so scrolling the list reads as flipping pages.
        if ui.shownForm ~= row.form.id then
            ui.shownForm = row.form.id
            ES.FadeIn("bm-dex-model", ui.sprite, 0.3)
        end
    else
        ui.sprite:Hide()
    end
end

-- Cache of the per-refresh, catalog-wide work (caughtForms/caughtSpecies and
-- the counts derived from them). Scrolling calls RefreshDex on every wheel
-- tick/drag update but never changes which forms/species are caught, so
-- redoing these full-table walks every tick is wasted work that shows up as
-- choppy scrolling. scrollOnly=true reuses the last computed values instead.
local cachedForms, cachedSpecies, cachedCaughtSpec, cachedCaughtForm

function Battlemon.RefreshDex(scrollOnly)
    if not ui or not ui.frame:IsShown() then
        return
    end
    local list = entries()
    local forms, species, caughtSpec, caughtForm
    if scrollOnly and cachedForms then
        forms, species = cachedForms, cachedSpecies
        caughtSpec, caughtForm = cachedCaughtSpec, cachedCaughtForm
    else
        forms = caughtForms()
        species = caughtSpecies(forms)
        caughtSpec = 0
        for _ in pairs(species) do
            caughtSpec = caughtSpec + 1
        end
        caughtForm = 0
        for _ in pairs(forms) do
            caughtForm = caughtForm + 1
        end
        cachedForms, cachedSpecies = forms, species
        cachedCaughtSpec, cachedCaughtForm = caughtSpec, caughtForm
    end

    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    for i = 1, VISIBLE do
        local e = list[offset + i]
        local btn = ui.rows[i]
        if e then
            btn:Show()
            btn.formId = e.form.id
            local have = forms[e.form.id] and true or false
            if e.base then
                btn.text:SetText(string.format("%03d   %s", e.speciesId or 0, e.label))
            else
                btn.text:SetText(string.format("%03d   -  %s", e.speciesId or 0, e.label))
            end
            local sp = Battlemon.Species[e.speciesId]
            local tr, tg, tb = Battlemon.TypeRGB(sp and sp.type1)
            Battlemon.Fill(btn.stripe, tr, tg, tb, have and 1 or 0.35)
            if e.form.id == selectedForm then
                Battlemon.Fill(btn.bg, 0.16, 0.12, 0.05, 1)
                btn.text:SetTextColor(0.91, 0.77, 0.42)
            elseif have then
                Battlemon.Fill(btn.bg, 0.075, 0.085, 0.115, 1)
                btn.text:SetTextColor(0.88, 0.86, 0.80)
            else
                Battlemon.Fill(btn.bg, 0.03, 0.04, 0.055, 1)
                btn.text:SetTextColor(0.50, 0.50, 0.50)
            end
            local sprite = e.form.sprite
            if sprite == nil or sprite == "" then
                sprite = Battlemon.SpeciesSprite(e.speciesId)
            end
            if Battlemon.SetPokemonTexture(btn.icon, "Front", sprite, shinyMode) then
                btn.icon:SetDesaturated(not have)
                if have then
                    btn.icon:SetVertexColor(1, 1, 1)
                else
                    btn.icon:SetVertexColor(0.42, 0.42, 0.46)
                end
                btn.icon:Show()
            else
                btn.icon:Hide()
            end
        else
            btn:Hide()
            btn.formId = nil
        end
    end

    local speciesSeen = {}
    local totalForm = 0
    for _, entry in ipairs(buildCatalog()) do
        if not entry.mega then
            speciesSeen[entry.speciesId] = true
            totalForm = totalForm + 1
        end
    end
    local totalSpec = 0
    for _ in pairs(speciesSeen) do totalSpec = totalSpec + 1 end
    local text = string.format(
        "%s |cffffffff%d|r / |cffffffff%d|r species   -   |cffffffff%d|r / |cffffffff%d|r forms",
        shinyMode and "Shinies caught" or "Caught",
        caughtSpec, totalSpec, caughtForm, totalForm)
    local charm = Battlemon.state.dexCharm
    if charm and not shinyMode then
        text = text .. (charm.has and "   -   |cffffd100Shiny Charm|r"
            or string.format("   -   Shiny Charm |cffffffff%d|r / |cffffffff%d|r", charm.have, charm.need))
    end
    if filter ~= "" then
        text = text .. string.format("   -   %d match%s", #list, #list == 1 and "" or "es")
    end
    ui.count:SetText(text)
    ui.title:SetText(shinyMode and "SHINY POKéDEX" or "POKéDEX")
    ui.shinyBtn.text:SetText(shinyMode and "NORMAL" or "SHINY")

    local row = entryFor(selectedForm)
    paintDetail(row, row and forms[row.form.id] and true or false)
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonDexFrame", 848, 552)

    local title, count = ES.Header(f, "POKéDEX")
    count:SetWidth(480)

    local search = ES.EditBox(f, 220, 26, "BattlemonDexSearch", "Name, number or form")
    search:SetPoint("TOPRIGHT", -112, -16)
    search:SetMaxLetters(32)
    search:SetScript("OnTextChanged", function(self)
        self.bmSync(self)
        if not ui then
            return
        end
        filter = self:GetText() or ""
        filtered = nil
        FauxScrollFrame_SetOffset(ui.scroll, 0)
        local bar = getglobal("BattlemonDexScrollScrollBar")
        if bar then
            bar:SetValue(0)
        end
        Battlemon.RefreshDex()
    end)
    search:SetScript("OnEscapePressed", function(self)
        self:SetText("")
        self:ClearFocus()
    end)

    local shinyBtn
    shinyBtn = ES.Button(f, 88, 26, "SHINY", function()
        catalog = nil
        filtered = nil
        shinyMode = not shinyMode
        ES.Tint(shinyBtn.lines, shinyMode and ES.GOLD or ES.GOLD_DIM, 1)
        Battlemon.RefreshDex()
    end)
    shinyBtn:SetPoint("TOPRIGHT", -16, -16)
    local cryBtn = ES.Button(f, 70, 26, "CRY", function()
        if ui.crySpecies and Battlemon.PlayCry then Battlemon.PlayCry(ui.crySpecies, false, true) end
    end)
    cryBtn:SetPoint("TOPRIGHT", -110, -16)

    -- Left: the catalog.
    local listFrame = ES.Card(f, 340, VISIBLE * ROW + 10)
    listFrame:SetPoint("TOPLEFT", 16, -68)

    local scroll = CreateFrame("ScrollFrame", "BattlemonDexScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -5)
    scroll:SetPoint("BOTTOMRIGHT", -26, 5)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, function() Battlemon.RefreshDex(true) end)
    end)

    local rows = {}
    for i = 1, VISIBLE do
        local btn = CreateFrame("Button", nil, listFrame)
        btn:SetSize(306, ROW - 2)
        btn:SetPoint("TOPLEFT", 6, -((i - 1) * ROW) - 5)
        btn.bg = ES.Solid(btn, "BACKGROUND", ES.INK, 1)
        btn.bg:SetAllPoints()
        btn.stripe = ES.Stripe(btn)
        btn.icon = btn:CreateTexture(nil, "ARTWORK")
        btn.icon:SetSize(22, 22)
        btn.icon:SetPoint("LEFT", 6, 0)
        btn.text = ES.Text(btn, 12, ES.TEXT)
        btn.text:SetPoint("LEFT", 32, 0)
        btn.text:SetJustifyH("LEFT")
        btn.text:SetWidth(268)
        btn.text:SetHeight(ROW - 2)
        btn.text:SetWordWrap(false)
        btn:SetScript("OnClick", function(self)
            if self.formId then
                selectedForm = self.formId
                Battlemon.RefreshDex()
            end
        end)
        rows[i] = btn
    end

    -- Right: the entry. Habitat art behind a turning model, the name block beside it, base stats, then the text.
    local detail = ES.Card(f, 466, 468)
    detail:SetPoint("TOPLEFT", listFrame, "TOPRIGHT", 10, 0)

    local scene = detail:CreateTexture(nil, "BORDER")
    scene:SetPoint("TOPLEFT", 1, -1)
    scene:SetPoint("TOPRIGHT", -1, -1)
    scene:SetHeight(206)
    scene:SetAlpha(0.6)
    local wash = ES.Gradient(detail:CreateTexture(nil, "ARTWORK"), "HORIZONTAL", ES.PANEL, 0.1, ES.PANEL, 0.96)
    wash:SetAllPoints(scene)
    local fade = ES.Gradient(detail:CreateTexture(nil, "ARTWORK"), "VERTICAL", ES.PANEL, 1, ES.PANEL, 0)
    fade:SetPoint("BOTTOMLEFT", scene, "BOTTOMLEFT")
    fade:SetPoint("BOTTOMRIGHT", scene, "BOTTOMRIGHT")
    fade:SetHeight(60)

    local sprite = detail:CreateTexture(nil, "OVERLAY")
    sprite:SetSize(230, 200)
    sprite:SetPoint("TOPLEFT", 6, -4)

    local num = ES.Text(detail, 11, ES.MUTED)
    num:SetPoint("TOPLEFT", 246, -16)
    num:SetWidth(208)
    num:SetJustifyH("LEFT")

    local name = ES.Text(detail, 20, ES.GOLD)
    name:SetPoint("TOPLEFT", 246, -34)
    name:SetWidth(208)
    name:SetHeight(26)
    name:SetJustifyH("LEFT")
    name:SetWordWrap(false)

    local pills = { ES.TypePill(detail, 66), ES.TypePill(detail, 66) }
    pills[1]:SetPoint("TOPLEFT", 246, -66)
    pills[2]:SetPoint("LEFT", pills[1], "RIGHT", 6, 0)

    local meta = ES.Text(detail, 12, ES.TEXT)
    meta:SetPoint("TOPLEFT", 246, -96)
    meta:SetWidth(208)
    meta:SetJustifyH("LEFT")
    meta:SetJustifyV("TOP")

    local ownedTag = ES.Text(detail, 11, ES.GOOD)
    ownedTag:SetPoint("TOPLEFT", 246, -170)

    local statRows = {}
    for i, def in ipairs(STAT_ROWS) do
        local y = -214 - (i - 1) * 18
        local label = ES.Text(detail, 11, ES.MUTED)
        label:SetPoint("TOPLEFT", 16, y)
        label:SetText(def[1])
        local bar = ES.Bar(detail, 300, 8)
        bar:SetPoint("TOPLEFT", 90, y - 3)
        local value = ES.Text(detail, 11, ES.TEXT)
        value:SetPoint("TOPLEFT", 400, y)
        statRows[i] = { bar = bar, value = value }
    end
    local total = ES.Text(detail, 11, ES.MUTED)
    total:SetPoint("TOPLEFT", 16, -214 - 6 * 18 - 2)

    local descCard = CreateFrame("Frame", nil, detail)
    descCard:SetPoint("TOPLEFT", 10, -344)
    descCard:SetPoint("BOTTOMRIGHT", -10, 10)
    local descBg = ES.Solid(descCard, "BACKGROUND", ES.INK, 0.9)
    descBg:SetAllPoints()
    ES.Stripe(descCard, ES.GOLD_DIM)

    -- ENTRY / DATA / WILD over the text card.
    local tabs = {}
    for i, key in ipairs({ "entry", "data", "wild" }) do
        local tab = ES.Button(detail, 70, 20, string.upper(key), function()
            page = key
            Battlemon.RefreshDex(true)
        end)
        tab:SetPoint("BOTTOMRIGHT", descCard, "TOPRIGHT", -(3 - i) * 74, 2)
        tab.SetActive = function(self, on)
            Battlemon.Fill(self.bg, on and 0.16 or ES.PANEL[1], on and 0.12 or ES.PANEL[2], on and 0.05 or ES.PANEL[3], 1)
            ES.Tint(self.lines, on and ES.GOLD or ES.GOLD_DIM, 1)
            self.text:SetTextColor(on and ES.GOLD[1] or ES.TEXT[1], on and ES.GOLD[2] or ES.TEXT[2],
                on and ES.GOLD[3] or ES.TEXT[3])
        end
        tabs[key] = tab
    end

    local desc = ES.Text(descCard, 12, ES.TEXT)
    desc:SetPoint("TOPLEFT", 12, -8)
    desc:SetPoint("BOTTOMRIGHT", -10, 8)
    desc:SetJustifyH("LEFT")
    desc:SetJustifyV("TOP")

    f:SetScript("OnShow", function()
        filtered = nil
        Battlemon.RefreshDex()
        ES.FadeIn("bm-dex-detail", detail, 0.25)
    end)

    ui = {
        frame = f, scroll = scroll, rows = rows, count = count, search = search,
        sprite = sprite, scene = scene, name = name, pills = pills, meta = meta, statRows = statRows, total = total,
        desc = desc, num = num, ownedTag = ownedTag, title = title, shinyBtn = shinyBtn, tabs = tabs,
    }
    return ui
end

function Battlemon.BuildDex()
    return build().frame
end

function Battlemon.ShowDex()
    Battlemon.EnsureData()
    catalog = nil
    filtered = nil
    Battlemon.OpenPanel("dex")
    Battlemon.RefreshDex()
end

-- DEXCHARM have need charm: species owned toward the Shiny Charm (BattlemonMgr::DexProgress).
Battlemon.OnNet("DEXCHARM", function(a)
    Battlemon.state.dexCharm = { have = tonumber(a[2]) or 0, need = tonumber(a[3]) or 0, has = a[4] == "1" }
    Battlemon.RefreshDex()
end)

Battlemon = Battlemon or {}

-- The Pokémon summary: one Pokémon's portrait with its INFO, STATS and MOVES pages, the way the games lay it out.
-- Everything about the species comes from the addon's own catalog; what differs between two individuals (nature,
-- ability, original trainer, IVs, EVs, the computed stats, experience) comes from the server (BM INFO / INFOSTAT,
-- answering the INFO request), so a number on this screen is always the one the battle uses.

local ES = Battlemon.ES
local ui
local shownId = 0
local tab = "info"

local STAT_NAMES = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" }
local STAT_KEYS = { "hp", "atk", "def", "spa", "spd", "spe" }
-- The 25 natures in the mainline order: nature = up * 5 + down over Attack, Defense, Speed, Sp. Atk, Sp. Def.
local NATURES = {
    "Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish", "Lax",
    "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet", "Bashful", "Rash",
    "Calm", "Gentle", "Sassy", "Careful", "Quirky",
}
local NATURE_AXIS = { 2, 3, 6, 4, 5 } -- indexes into STAT_NAMES

-- name, raised stat, lowered stat (both nil for the five neutral natures)
function Battlemon.NatureInfo(index)
    index = tonumber(index) or 0
    local name = NATURES[index + 1] or NATURES[1]
    local up, down = NATURE_AXIS[math.floor(index / 5) + 1], NATURE_AXIS[index % 5 + 1]
    if not up or up == down then
        return name, nil, nil
    end
    return name, up, down
end

-- The games' "overall potential" line from the six IVs.
function Battlemon.IvVerdict(total)
    if total >= 170 then return "Outstanding" end
    if total >= 140 then return "Very good" end
    if total >= 100 then return "Good" end
    if total >= 60 then return "Decent" end
    return "Not great"
end

-- The games' Characteristic: the highest IV (ties go to the first stat found, starting from a per-Pokemon point in
-- the order HP, Attack, Defense, Speed, Sp. Atk, Sp. Def) names a phrase picked by that IV modulo 5.
local CHARACTERISTIC = {
    { "Loves to eat", "Takes plenty of siestas", "Nods off a lot", "Scatters things often", "Likes to relax" },
    { "Proud of its power", "Likes to thrash about", "A little quick tempered", "Likes to fight", "Quick tempered" },
    { "Sturdy body", "Capable of taking hits", "Highly persistent", "Good endurance", "Good perseverance" },
    { "Likes to run", "Alert to sounds", "Impetuous and silly", "Somewhat of a clown", "Quick to flee" },
    { "Highly curious", "Mischievous", "Thoroughly cunning", "Often lost in thought", "Very finicky" },
    { "Strong willed", "Somewhat vain", "Strongly defiant", "Hates to lose", "Somewhat stubborn" },
}
local CHAR_ORDER = { 1, 2, 3, 6, 4, 5 } -- iv[] holds HP, Atk, Def, SpA, SpD, Spe

function Battlemon.Characteristic(iv, seed)
    local best, bestStat
    local start = (seed or 0) % 6
    for k = 0, 5 do
        local slot = CHAR_ORDER[((start + k) % 6) + 1]
        local value = iv[slot] or 0
        if not best or value > best then
            best, bestStat = value, ({ [1] = 1, [2] = 2, [3] = 3, [6] = 4, [4] = 5, [5] = 6 })[slot]
        end
    end
    return CHARACTERISTIC[bestStat][(best % 5) + 1]
end

local function info(id)
    Battlemon.state.info = Battlemon.state.info or {}
    local entry = Battlemon.state.info[id]
    if not entry then
        entry = {}
        Battlemon.state.info[id] = entry
    end
    return entry
end

-- "0.47 m / 6.6 kg (XL)": this Pokémon's own height and weight from its size scalars (BattlemonStats::HeightMul and
-- WeightMul), with the Scarlet/Violet size mark at the extremes.
function Battlemon.BodyText(sp, row)
    if not sp then
        return "?"
    end
    local h, w = tonumber(sp.height), tonumber(sp.weight)
    if not h or not w or not row then
        return string.format("%s m  /  %s kg", tostring(sp.height or "?"), tostring(sp.weight or "?"))
    end
    local hs, ws = row.heightScalar or 128, row.weightScalar or 128
    local heightMul = 0.8 + 0.4 * hs / 255
    local weightMul = heightMul * (0.9 + 0.2 * ws / 255)
    local mark = hs == 0 and "  (XXS)" or hs == 255 and "  (XXL)" or hs <= 30 and "  (XS)" or hs >= 225 and "  (XL)"
        or ""
    return string.format("%.2f m  /  %.1f kg%s", h * heightMul, w * weightMul, mark)
end

local function speciesOf(row)
    local form = row and Battlemon.Forms and Battlemon.Forms[row.formId]
    return form and Battlemon.Species and Battlemon.Species[form.species_id], form
end

local function moveOf(internal)
    return (Battlemon.MovesByInternal or {})[internal]
end

local function line(parent, y, label)
    local l = ES.Text(parent, 12, ES.MUTED)
    l:SetPoint("TOPLEFT", 16, y)
    l:SetText(label)
    return l
end

local function value(parent, y, width)
    local v = ES.Text(parent, 13, ES.TEXT)
    v:SetPoint("TOPLEFT", 150, y)
    v:SetWidth(width or 330)
    v:SetJustifyH("LEFT")
    return v
end

-- ------------------------------------------------------------------------------------------------------------
-- pages
-- ------------------------------------------------------------------------------------------------------------

local function buildInfoPage(parent)
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()
    local y = -14
    p.dexL = line(p, y, "Pokédex"); p.dex = value(p, y); y = y - 28
    p.typeL = line(p, y, "Type")
    p.pills = { ES.TypePill(p, 70), ES.TypePill(p, 70) }
    p.pills[1]:SetPoint("TOPLEFT", 150, y + 2)
    p.pills[2]:SetPoint("LEFT", p.pills[1], "RIGHT", 6, 0)
    y = y - 28
    p.otL = line(p, y, "Original Trainer"); p.ot = value(p, y); y = y - 28
    p.metL = line(p, y, "Met"); p.met = value(p, y, 340); y = y - 28
    p.natL = line(p, y, "Nature"); p.nature = value(p, y); y = y - 28
    p.friendL = line(p, y, "Friendship"); p.friend = value(p, y, 340); y = y - 28
    p.abL = line(p, y, "Ability"); p.ability = value(p, y, 340); y = y - 52
    p.itemL = line(p, y, "Held item"); p.item = value(p, y, 340); y = y - 44
    p.bodyL = line(p, y, "Height / Weight"); p.body = value(p, y); y = y - 28
    p.eggL = line(p, y, "Egg groups"); p.egg = value(p, y); y = y - 32
    p.entry = ES.Text(p, 12, ES.TEXT)
    p.entry:SetPoint("TOPLEFT", 16, y)
    p.entry:SetWidth(472)
    p.entry:SetJustifyH("LEFT")
    p.entry:SetJustifyV("TOP")
    return p
end

local function buildStatsPage(parent)
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()
    local heads = { { "STAT", 16 }, { "", 120 }, { "BASE", 190 }, { "IV", 378 }, { "EV", 448 } }
    for _, h in ipairs(heads) do
        local t = ES.Text(p, 11, ES.MUTED)
        t:SetPoint("TOPLEFT", h[2], -12)
        t:SetText(h[1])
    end
    p.rows = {}
    for i = 1, 6 do
        local y = -34 - (i - 1) * 46
        local r = {}
        r.back = ES.Solid(p, "BACKGROUND", ES.PANEL, i % 2 == 0 and 0.5 or 0.9)
        r.back:SetPoint("TOPLEFT", 8, y + 4)
        r.back:SetPoint("TOPRIGHT", -8, y + 4)
        r.back:SetHeight(42)
        r.name = ES.Text(p, 13, ES.TEXT)
        r.name:SetPoint("TOPLEFT", 16, y - 8)
        r.value = ES.Text(p, 18, ES.GOLD)
        r.value:SetPoint("TOPLEFT", 120, y - 5)
        r.base = ES.Text(p, 12, ES.MUTED)
        r.base:SetPoint("TOPLEFT", 160, y - 8)
        r.bar = ES.Bar(p, 120, 8)
        r.bar:SetPoint("TOPLEFT", 190, y - 10)
        r.baseNum = ES.Text(p, 12, ES.TEXT)
        r.baseNum:SetPoint("TOPLEFT", 190 + 128, y - 8)
        r.baseNum:SetWidth(36)
        r.baseNum:SetJustifyH("LEFT")
        r.iv = ES.Text(p, 13, ES.TEXT)
        r.iv:SetPoint("TOPLEFT", 378, y - 8)
        r.iv:SetWidth(66)
        r.iv:SetJustifyH("LEFT")
        r.ev = ES.Text(p, 13, ES.TEXT)
        r.ev:SetPoint("TOPLEFT", 448, y - 8)
        r.ev:SetWidth(58)
        r.ev:SetJustifyH("LEFT")
        p.rows[i] = r
    end
    p.total = ES.Text(p, 12, ES.MUTED)
    p.total:SetPoint("TOPLEFT", 16, -34 - 6 * 46 - 10)
    p.total:SetWidth(472)
    p.total:SetJustifyH("LEFT")
    p.verdict = ES.Text(p, 14, ES.GOLD)
    p.verdict:SetPoint("TOPLEFT", 16, -34 - 6 * 46 - 34)
    p.verdict:SetWidth(472)
    p.verdict:SetJustifyH("LEFT")
    return p
end

local function buildMovesPage(parent)
    local p = CreateFrame("Frame", nil, parent)
    p:SetAllPoints()
    p.cards = {}
    for i = 1, 4 do
        local y = -8 - (i - 1) * 104
        local c = CreateFrame("Frame", nil, p)
        c:SetSize(486, 98)
        c:SetPoint("TOPLEFT", 10, y)
        c.back = ES.Solid(c, "BACKGROUND", ES.PANEL, 0.9)
        c.back:SetAllPoints()
        c.lines = ES.Border(c, ES.GOLD_DIM)
        c.name = ES.Text(c, 15, ES.TEXT)
        c.name:SetPoint("TOPLEFT", 12, -10)
        c.pill = ES.TypePill(c, 70)
        c.pill:SetPoint("TOPRIGHT", -12, -10)
        c.stats = ES.Text(c, 12, ES.MUTED)
        c.stats:SetPoint("TOPLEFT", 12, -34)
        c.desc = ES.Text(c, 12, ES.TEXT)
        c.desc:SetPoint("TOPLEFT", 12, -52)
        c.desc:SetWidth(462)
        c.desc:SetJustifyH("LEFT")
        c.desc:SetJustifyV("TOP")
        p.cards[i] = c
    end
    p.edit = ES.Button(p, 200, 28, "CHANGE MOVES", function()
        if shownId ~= 0 and Battlemon.ShowMoves then
            Battlemon.ShowMoves(shownId)
        end
    end)
    p.edit:SetPoint("BOTTOMRIGHT", -12, 10)
    return p
end

-- ------------------------------------------------------------------------------------------------------------
-- painting
-- ------------------------------------------------------------------------------------------------------------

local function statColour(i, up, down)
    if up == i then return ES.GOOD end
    if down == i then return ES.BAD end
    return ES.TEXT
end

local function paintInfo(p, row, sp, st)
    local name, up, down = Battlemon.NatureInfo(st.nature)
    p.dex:SetText(sp and string.format("#%03d  %s  —  %s", tonumber(sp.id) or 0, sp.name or "?", sp.category or "") or "?")
    p.pills[1]:SetType(sp and sp.type1 or "")
    p.pills[2]:SetType(sp and sp.type2 or "")
    p.ot:SetText(st.ot or "…")
    p.met:SetText(st.met or "…")
    local f = st.friendship
    if f then
        local mood = f >= 255 and "Adores you" or f >= 200 and "Devoted" or f >= 150 and "Fond" or f >= 100 and "Friendly"
            or f >= 50 and "Cautious" or "Distrustful"
        local rus = st.pokerus == 1 and "   |cffd96ad9Pokérus|r" or (st.pokerus == 2 and "   |cff9a9990Pokérus cured|r" or "")
        p.friend:SetText(string.format("%d / 255   |cff9a9990%s|r%s", f, mood, rus))
    else
        p.friend:SetText("…")
    end
    if up then
        p.nature:SetText(string.format("%s   |cff8cd980+%s|r  |cfff26b5c-%s|r", name, STAT_NAMES[up], STAT_NAMES[down]))
    else
        p.nature:SetText(name .. "   |cff9a9990neutral|r")
    end
    local ability = st.ability and (Battlemon.Abilities or {})[st.ability]
    local hidden = st.abilitySlot == 2 and "  |cffe8c46bhidden|r" or ""
    if ability then
        p.ability:SetText(string.format("%s%s\n|cff9a9990%s|r", ability.name or st.ability, hidden, ability.description or ""))
    else
        p.ability:SetText((st.ability or "…") .. hidden)
    end
    -- The collection row is resent after GIVE/TAKE; the INFO snapshot is only fetched when the page opens.
    local heldName = row and (row.held or "") or (st.held ~= "-" and st.held or "")
    local held = heldName ~= "" and (Battlemon.Items or {})[heldName]
    if held then
        p.item:SetText(string.format("%s\n|cff9a9990%s|r", held.name or heldName, held.description or ""))
    else
        p.item:SetText(heldName ~= "" and heldName or "|cff9a9990nothing|r")
    end
    p.body:SetText(Battlemon.BodyText(sp, row))
    p.egg:SetText(sp and (sp.egg_groups or ""):gsub(",", ", ") or "?")
    p.entry:SetText(sp and sp.pokedex or "")
end

local function paintStats(p, row, sp, st)
    local _, up, down = Battlemon.NatureInfo(st.nature)
    local ivTotal, evTotal, baseTotal = 0, 0, 0
    for i = 1, 6 do
        local r = p.rows[i]
        local base = sp and tonumber(sp[STAT_KEYS[i]]) or 0
        local iv = st.iv and st.iv[i]
        local ev = st.ev and st.ev[i]
        local colour = statColour(i, up, down)
        r.name:SetText(STAT_NAMES[i] .. (up == i and " |cff8cd980+|r" or (down == i and " |cfff26b5c-|r" or "")))
        r.name:SetTextColor(colour[1], colour[2], colour[3])
        r.value:SetText(st.stats and tostring(st.stats[i]) or "…")
        r.baseNum:SetText(tostring(base))
        r.bar:SetValue(base, 255, ES.COOL[1], ES.COOL[2], ES.COOL[3])
        local trained = st.hyper and (math.floor(st.hyper / (2 ^ (i - 1))) % 2 == 1)
        r.iv:SetText(iv and (trained and (iv .. ">31 HT") or (iv .. "/31")) or "…")
        r.ev:SetText(ev and (ev .. "/252") or "…")
        if iv == 31 or trained then r.iv:SetTextColor(ES.GOLD[1], ES.GOLD[2], ES.GOLD[3]) else r.iv:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3]) end
        baseTotal = baseTotal + base
        ivTotal = ivTotal + (iv or 0)
        evTotal = evTotal + (ev or 0)
    end
    p.total:SetText(string.format("Base total %d    IV total %d / 186    EV total %d / 510", baseTotal, ivTotal, evTotal))
    p.verdict:SetText(st.iv and ("Potential: " .. Battlemon.IvVerdict(ivTotal) .. "   -   " ..
        Battlemon.Characteristic(st.iv, shownId)) or "")
end

local function paintMoves(p, row, st)
    for i = 1, 4 do
        local c = p.cards[i]
        local internal = row.move and row.move[i] or ""
        local mv = internal ~= "" and moveOf(internal) or nil
        if internal == "" then
            c:Hide()
        else
            c:Show()
            c.name:SetText(mv and mv.name or internal)
            local r, g, b = Battlemon.TypeRGB(mv and mv.type)
            c.name:SetTextColor(r, g, b)
            c.pill:SetType(mv and mv.type or "")
            -- PP Ups add a fifth of the base PP each (up to three).
            local ups = math.floor((st and st.ppUps or 0) / (4 ^ (i - 1))) % 4
            local base = tonumber(mv and mv.pp) or 0
            local pp = ups > 0 and string.format("%d |cffe8c46b(+%d PP Up%s)|r", base + math.floor(base * ups / 5), ups,
                ups > 1 and "s" or "") or tostring(mv and mv.pp or "-")
            c.stats:SetText(mv and string.format("%s     Power %s     Accuracy %s     PP %s", mv.category or "",
                tostring(mv.power or "-"), tostring(mv.accuracy or "-"), pp) or "")
            c.desc:SetText(mv and mv.description or "")
        end
    end
end

local function showTab(name)
    local changed = tab ~= name
    tab = name
    if not ui then
        return
    end
    for key, page in pairs(ui.pages) do
        if key == name then page:Show() else page:Hide() end
    end
    if changed then
        ES.FadeIn("bm-summary-tab", ui.pages[name], 0.16)
    end
    for key, btn in pairs(ui.tabs) do
        btn:SetActive(key == name)
    end
end

function Battlemon.RefreshSummary()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local row = Battlemon.state.owned[shownId]
    if not row then
        ui.title:SetText("No Pokémon selected")
        ui.sub:SetText("Pick one in the Party screen and press STATS.")
        for _, page in pairs(ui.pages) do page:Hide() end
        ui.stage.tex:Hide()
        return
    end
    local sp = speciesOf(row)
    local st = info(shownId)
    ui.stage.tex:Show()
    ui.title:SetText(Battlemon.ShinyName(Battlemon.FormName(row.formId, row.name), row.shiny))
    local gender = row.gender == "M" and "|cff7fb4ffMale|r" or (row.gender == "F" and "|cffff9ec7Female|r" or "")
    ui.sub:SetText(string.format("Lv. %d   %s", row.level or 1, gender))
    ui.types[1]:SetType(sp and sp.type1 or "")
    ui.types[2]:SetType(sp and sp.type2 or "")
    ui.stage.scene:SetTexture(Battlemon.HabitatBackground(sp and sp.habitat))
    Battlemon.SetPokemonTexture(ui.stage.tex, "Front", Battlemon.FormSprite(row.formId, row.sprite), row.shiny)

    -- Drag the portrait to turn it; it drifts round on its own otherwise.
    ES.Turntable(ui.stage.tex, 0.25)

    -- Health and experience: the server's numbers once they arrive, the list's until then.
    local maxHp = st.stats and st.stats[1]
    local hp = st.hp
    if maxHp then
        ui.hpBar:SetValue(hp or maxHp, maxHp, hp and hp > 0 and ES.GOOD[1] or ES.BAD[1], hp and hp > 0 and ES.GOOD[2] or ES.BAD[2],
            hp and hp > 0 and ES.GOOD[3] or ES.BAD[3])
        ui.hpText:SetText(string.format("HP  %d / %d", hp or maxHp, maxHp))
    else
        ui.hpBar:SetValue(0, 1)
        ui.hpText:SetText("HP  …")
    end
    if st.expNext and st.expThis then
        local span = math.max(1, st.expNext - st.expThis)
        ui.expBar:SetValue((st.exp or 0) - st.expThis, span, ES.COOL[1], ES.COOL[2], ES.COOL[3])
        ui.expText:SetText(row.level and row.level >= 100 and "EXP  maximum level"
            or string.format("EXP  %d    to next level  %d", st.exp or 0, math.max(0, st.expNext - (st.exp or 0))))
    else
        ui.expBar:SetValue(0, 1)
        ui.expText:SetText("EXP  …")
    end

    local following = Battlemon.state.followerId == shownId
    ui.follow.text:SetText(following and "UNFOLLOW" or "FOLLOW")

    paintInfo(ui.pages.info, row, sp, st)
    paintStats(ui.pages.stats, row, sp, st)
    paintMoves(ui.pages.moves, row, st)
    showTab(tab)
end

-- ------------------------------------------------------------------------------------------------------------
-- build and open
-- ------------------------------------------------------------------------------------------------------------

-- Switch to another Pokémon while the summary is open: ask for its numbers and redraw.
local function select(id)
    shownId = id
    Battlemon.Send("INFO", tostring(id))
    Battlemon.RefreshSummary()
end

local function neighbour(step)
    local list = Battlemon.GetSortedOwnedRows and Battlemon.GetSortedOwnedRows() or {}
    for i, r in ipairs(list) do
        if r.id == shownId then
            local nxt = list[((i - 1 + step) % #list) + 1]
            return nxt and nxt.id
        end
    end
    return list[1] and list[1].id
end

function Battlemon.BuildSummary()
    if ui then
        return ui.frame
    end
    local f = Battlemon.MakeWindow("BattlemonSummaryFrame", 848, 552)

    -- The portrait column.
    local stage = CreateFrame("Frame", nil, f)
    stage:SetSize(310, 524)
    stage:SetPoint("TOPLEFT", 14, -14)
    local stageBg = ES.Solid(stage, "BACKGROUND", ES.PANEL, 0.9)
    stageBg:SetAllPoints()
    ES.Border(stage, ES.GOLD_DIM)
    -- The species' habitat behind the portrait, fading into the card at the foot.
    stage.scene = stage:CreateTexture(nil, "BORDER")
    stage.scene:SetPoint("TOPLEFT", 1, -60)
    stage.scene:SetPoint("TOPRIGHT", -1, -60)
    stage.scene:SetHeight(258)
    stage.scene:SetAlpha(0.55)
    stage.sceneFade = ES.Gradient(stage:CreateTexture(nil, "ARTWORK"), "VERTICAL", ES.PANEL, 1, ES.PANEL, 0)
    stage.sceneFade:SetPoint("BOTTOMLEFT", stage.scene, "BOTTOMLEFT")
    stage.sceneFade:SetPoint("BOTTOMRIGHT", stage.scene, "BOTTOMRIGHT")
    stage.sceneFade:SetHeight(90)
    stage.tex = stage:CreateTexture(nil, "ARTWORK")
    stage.tex:SetPoint("TOPLEFT", 12, -64)
    stage.tex:SetSize(286, 250)

    local title = ES.Text(stage, 20, ES.GOLD)
    title:SetPoint("TOPLEFT", 14, -14)
    title:SetWidth(282)
    title:SetJustifyH("LEFT")
    local sub = ES.Text(stage, 13, ES.TEXT)
    sub:SetPoint("TOPLEFT", 14, -40)
    local types = { ES.TypePill(stage, 70), ES.TypePill(stage, 70) }
    types[1]:SetPoint("TOPRIGHT", -84, -42)
    types[2]:SetPoint("LEFT", types[1], "RIGHT", 6, 0)

    local hpText = ES.Text(stage, 12, ES.TEXT)
    hpText:SetPoint("TOPLEFT", 14, -328)
    local hpBar = ES.Bar(stage, 282, 10)
    hpBar:SetPoint("TOPLEFT", 14, -346)
    local expText = ES.Text(stage, 12, ES.TEXT)
    expText:SetPoint("TOPLEFT", 14, -366)
    local expBar = ES.Bar(stage, 282, 10)
    expBar:SetPoint("TOPLEFT", 14, -384)

    local prev = ES.Button(stage, 40, 28, "<", function()
        local id = neighbour(-1)
        if id then select(id) end
    end)
    prev:SetPoint("BOTTOMLEFT", 14, 14)
    local nextBtn = ES.Button(stage, 40, 28, ">", function()
        local id = neighbour(1)
        if id then select(id) end
    end)
    nextBtn:SetPoint("BOTTOMRIGHT", -14, 14)
    -- One row across the stage: < ITEM FOLLOW >, 4 px apart, edge to edge inside the 14 px margin.
    local item = ES.Button(stage, 88, 28, "ITEM", function()
        if shownId ~= 0 and Battlemon.ShowItemPicker then Battlemon.ShowItemPicker(shownId) end
    end)
    item:SetPoint("LEFT", prev, "RIGHT", 4, 0)
    local follow = ES.Button(stage, 102, 28, "FOLLOW", function()
        if shownId == 0 then return end
        Battlemon.Send("FOLLOW", Battlemon.state.followerId == shownId and "0" or tostring(shownId))
    end)
    follow:SetPoint("LEFT", item, "RIGHT", 4, 0)

    -- The three pages on the right.
    local right = CreateFrame("Frame", nil, f)
    right:SetSize(510, 524)
    right:SetPoint("TOPLEFT", 330, -14)
    local tabsBar = CreateFrame("Frame", nil, right)
    tabsBar:SetSize(510, 30)
    tabsBar:SetPoint("TOPLEFT", 0, 0)
    local body = CreateFrame("Frame", nil, right)
    body:SetSize(510, 486)
    body:SetPoint("TOPLEFT", 0, -38)
    local bodyBg = ES.Solid(body, "BACKGROUND", ES.PANEL, 0.9)
    bodyBg:SetAllPoints()
    ES.Border(body, ES.GOLD_DIM)

    local pages = { info = buildInfoPage(body), stats = buildStatsPage(body), moves = buildMovesPage(body) }
    local tabs = {}
    for i, key in ipairs({ "info", "stats", "moves" }) do
        local b = ES.Button(tabsBar, 164, 30, string.upper(key), function() showTab(key) end)
        b:SetPoint("TOPLEFT", (i - 1) * 172, 0)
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
        tabs[key] = b
    end

    f:SetScript("OnShow", function()
        if not Battlemon.state.owned[shownId] then
            -- Opened from the rail with nothing chosen: start on the party lead, else the first Pokemon owned.
            local lead = Battlemon.state.partySlots and Battlemon.state.partySlots[1]
            local list = Battlemon.GetSortedOwnedRows and Battlemon.GetSortedOwnedRows() or {}
            shownId = (lead and Battlemon.state.owned[lead] and lead) or (list[1] and list[1].id) or 0
        end
        if shownId ~= 0 then
            Battlemon.Send("INFO", tostring(shownId))
        end
        Battlemon.RefreshSummary()
    end)
    f:Hide()
    ui = { frame = f, stage = stage, title = title, sub = sub, types = types, hpText = hpText, hpBar = hpBar,
           expText = expText, expBar = expBar, follow = follow, pages = pages, tabs = tabs }
    showTab("info")
    return f
end

-- Open the summary for one of your Pokémon (the Party screen's STATS button, and the arrows here).
function Battlemon.ShowSummary(ownedId)
    Battlemon.EnsureData()
    if ownedId then
        shownId = ownedId
    end
    -- Opening the page asks for the numbers (its OnShow); an already open page is switched with select().
    if ui and ui.frame:IsShown() and shownId ~= 0 then
        Battlemon.Send("INFO", tostring(shownId))
    end
    Battlemon.OpenPanel("summary")
    Battlemon.RefreshSummary()
end

-- ------------------------------------------------------------------------------------------------------------
-- server messages
-- ------------------------------------------------------------------------------------------------------------

Battlemon.OnNet("INFO", function(a)
    local id = tonumber(a[2]) or 0
    local st = info(id)
    st.level = tonumber(a[3])
    st.exp = tonumber(a[4])
    st.expThis = tonumber(a[5])
    st.expNext = tonumber(a[6])
    st.nature = tonumber(a[7]) or 0
    st.abilitySlot = tonumber(a[8]) or 0
    st.ability = a[9]
    st.ot = a[10]
    st.held = a[11]
    st.hp = tonumber(a[12])
    if id == shownId then
        Battlemon.RefreshSummary()
    end
end)

-- ORIGIN id ball how level at zone: the ball it was caught in and how, where and when it was met.
local MET_HOW = { [1] = "caught", [2] = "hatched", [3] = "a gift", [4] = "from a GM" }
Battlemon.OnNet("ORIGIN", function(a)
    local id = tonumber(a[2]) or 0
    local st = info(id)
    local ball = (Battlemon.Items or {})[a[3] or ""]
    local parts = { (ball and ball.name) or "Poké Ball" }
    local how, level, at = tonumber(a[4]) or 0, tonumber(a[5]) or 0, tonumber(a[6]) or 0
    if MET_HOW[how] then
        table.insert(parts, MET_HOW[how] .. (level > 0 and (" at Lv." .. level) or ""))
    else
        table.insert(parts, "met before records were kept")
    end
    if a[7] and a[7] ~= "-" then
        table.insert(parts, a[7])
    end
    if at > 0 then
        table.insert(parts, date("%Y-%m-%d", at))
    end
    st.met = "|cffd0d0d0" .. table.concat(parts, "  ·  ") .. "|r"
    if id == shownId then
        Battlemon.RefreshSummary()
    end
end)

Battlemon.OnNet("INFOEXTRA", function(a)
    local st = info(tonumber(a[2]) or 0)
    st.friendship = tonumber(a[3])
    st.hyper = tonumber(a[4]) or 0
    st.pokerus = tonumber(a[5]) or 0
    st.ppUps = tonumber(a[6]) or 0 -- two bits per move slot
    if (tonumber(a[2]) or 0) == shownId then
        Battlemon.RefreshSummary()
    end
end)

Battlemon.OnNet("INFOSTAT", function(a)
    local id = tonumber(a[2]) or 0
    local st = info(id)
    st.stats, st.iv, st.ev = {}, {}, {}
    for i = 1, 6 do
        st.stats[i] = tonumber(a[2 + i]) or 0
        st.iv[i] = tonumber(a[8 + i]) or 0
        st.ev[i] = tonumber(a[14 + i]) or 0
    end
    if id == shownId then
        Battlemon.RefreshSummary()
    end
end)

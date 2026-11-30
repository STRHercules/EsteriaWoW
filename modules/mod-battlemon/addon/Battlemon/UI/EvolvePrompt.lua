Battlemon = Battlemon or {}

-- "<Pokémon> is evolving!" The server sends EVOLVEOFFER once a level-up or a trade has made an evolution possible
-- and the battle is over; EVOLVEREPLY answers 1 (evolve) or 0 (not now, the Pokémon stops evolving until its next
-- chance). Closing the window without answering leaves the offer waiting: it is asked again next time.

local ui
local offer -- { ownedId }

local function reply(yes)
    if not offer then
        return
    end
    Battlemon.Send("EVOLVEREPLY", string.format("%d\t%d", offer.ownedId, yes and 1 or 0))
    offer = nil
    ui.frame:Hide()
end

-- The species the offer names, for its model. The offer carries only the name, so look it up in the catalog.
local function spriteForName(name)
    for _, s in ipairs(Battlemon.SpeciesList or {}) do
        if s.name == name then
            return Battlemon.SpeciesSprite and Battlemon.SpeciesSprite(s.id)
        end
    end
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonEvolveFrame", 520, 330)
    local title = ES.Text(f, 18, ES.GOLD)
    title:SetPoint("TOP", 0, -20)
    title:SetWidth(480)

    -- Before and after, each on its own glowing pad, with the arrow between them pulsing.
    local function pad(x)
        local card = ES.Card(f, 200, 180)
        card:SetPoint("TOP", x, -50)
        local glow = ES.Gradient(card:CreateTexture(nil, "BORDER"), "VERTICAL", ES.GOLD, 0.22, ES.GOLD, 0)
        glow:SetPoint("BOTTOMLEFT", 1, 1)
        glow:SetPoint("BOTTOMRIGHT", -1, 1)
        glow:SetHeight(90)
        card.model = card:CreateTexture(nil, "ARTWORK")
        card.model:SetSize(196, 150)
        card.model:SetPoint("TOP", 0, -2)
        card.name = ES.Text(card, 13, ES.TEXT)
        card.name:SetPoint("BOTTOM", 0, 8)
        return card
    end
    local from = pad(-120)
    local to = pad(120)
    local arrow = ES.Text(f, 26, ES.GOLD)
    arrow:SetPoint("TOP", 0, -126)
    arrow:SetText(">")
    local arrowGlow = ES.Solid(f, "ARTWORK", ES.GOLD, 0.1)
    arrowGlow:SetSize(26, 26)
    arrowGlow:SetPoint("CENTER", arrow, "CENTER")
    ES.Breathe(f, arrowGlow, ES.GOLD, 0.02, 0.25, 1.4)

    local detail = ES.Text(f, 12, ES.MUTED)
    detail:SetPoint("TOP", 0, -240)
    detail:SetWidth(480)

    local yes = ES.Button(f, 220, 38, "Evolve!", function()
        reply(true)
    end, true)
    yes:SetPoint("BOTTOMLEFT", 30, 22)
    local no = ES.Button(f, 220, 38, "Not now", function()
        reply(false)
    end)
    no:SetPoint("BOTTOMRIGHT", -30, 22)
    f:Hide()
    ui = { frame = f, title = title, detail = detail, from = from, to = to }
    return ui
end

function Battlemon.ShowEvolveOffer(ownedId, fromName, toName)
    local w = build()
    -- One prompt at a time; the server sends the next after this one is answered.
    if offer and w.frame:IsShown() and offer.ownedId ~= ownedId then
        return
    end
    offer = { ownedId = ownedId }
    w.title:SetText(string.format("What? %s is evolving!", fromName ~= "" and fromName or "Your Pokémon"))
    w.detail:SetText(string.format("%s can evolve into %s.", fromName, toName))

    local ES = Battlemon.ES
    local row = (Battlemon.state.owned or {})[ownedId]
    w.from.name:SetText(fromName)
    w.to.name:SetText(toName)
    local fromSprite = row and Battlemon.FormSprite(row.formId, row.sprite)
    if fromSprite and Battlemon.SetPokemonTexture(w.from.model, "Front", fromSprite, row.shiny) then
        w.from.model:Show()
        ES.Turntable(w.from.model, 0.4)
    else
        w.from.model:Hide()
    end
    local toSprite = spriteForName(toName)
    if toSprite and Battlemon.SetPokemonTexture(w.to.model, "Front", toSprite, row and row.shiny) then
        w.to.model:Show()
        ES.Turntable(w.to.model, 0.4)
    else
        w.to.model:Hide()
    end

    w.frame:Show()
    ES.PopIn("bm-evolve", w.frame)
    ES.FadeIn("bm-evolve-to", w.to, 0.6, 0.25)
end

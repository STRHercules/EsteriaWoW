Battlemon = Battlemon or {}

-- "<Pokémon> wants to learn <move>! Forget which move?" The server sends LEARNOFFER when a Pokémon that already
-- knows four moves reaches a level a fifth is learned at; we answer with LEARNREPLY (a slot 1-4 to forget, 0 to
-- decline). Closing the window without answering leaves the offer waiting: it is asked again next time.

local ui
local offer -- { ownedId, move }

local function moveDef(internal)
    return (Battlemon.MovesByInternal or {})[internal]
end

local function moveName(internal)
    local def = moveDef(internal)
    return (def and def.name) or internal
end

local function moveLine(internal)
    local def = moveDef(internal)
    if not def then
        return ""
    end
    local parts = {}
    for _, part in ipairs({ def.type or "", def.category or "", "Pow " .. tostring(def.power or "-"),
                            "Acc " .. tostring(def.accuracy or "-"), "PP " .. tostring(def.pp or "-") }) do
        if part ~= "" then
            parts[#parts + 1] = part
        end
    end
    return table.concat(parts, "   ·   ")
end

local function reply(slot)
    if not offer then
        return
    end
    Battlemon.Send("LEARNREPLY", string.format("%d\t%s\t%d", offer.ownedId, offer.move, slot))
    offer = nil
    ui.frame:Hide()
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    -- 520 x 380: title, the new move's numbers, the question, four two-line move cards, then Don't learn.
    local f = Battlemon.MakeWindow("BattlemonLearnFrame", 520, 380)
    local title = ES.Text(f, 18, ES.GOLD)
    title:SetPoint("TOP", 0, -18)
    title:SetWidth(480)
    local detail = ES.Text(f, 12, ES.MUTED)
    detail:SetPoint("TOP", 0, -46)
    detail:SetWidth(480)
    local ask = ES.Text(f, 13, ES.TEXT)
    ask:SetPoint("TOP", 0, -70)
    ask:SetWidth(480)
    ask:SetText("It already knows four moves. Forget one to make room?")

    local buttons = {}
    for slot = 1, 4 do
        local b = ES.Button(f, 460, 46, "", function()
            reply(slot)
        end)
        b:SetPoint("TOP", 0, -96 - (slot - 1) * 52)
        b.text:ClearAllPoints()
        b.text:SetPoint("TOPLEFT", 14, -7)
        b.text:SetWidth(432)
        b.text:SetJustifyH("LEFT")
        b.sub = ES.Text(b, 11, ES.MUTED)
        b.sub:SetPoint("BOTTOMLEFT", 14, 7)
        b.sub:SetWidth(432)
        b.sub:SetJustifyH("LEFT")
        buttons[slot] = b
    end
    local decline = ES.Button(f, 460, 34, "", function()
        reply(0)
    end)
    decline:SetPoint("BOTTOM", 0, 16)

    f:Hide()
    ui = { frame = f, title = title, detail = detail, buttons = buttons, decline = decline }
    return ui
end

function Battlemon.ShowLearnOffer(ownedId, move, known, pokemon)
    local w = build()
    -- One prompt at a time; the server sends the next after this one is answered.
    if offer and w.frame:IsShown() and (offer.ownedId ~= ownedId or offer.move ~= move) then
        return
    end
    offer = { ownedId = ownedId, move = move }
    w.title:SetText(string.format("%s wants to learn %s!", pokemon ~= "" and pokemon or "Your Pokémon", moveName(move)))
    w.detail:SetText(moveLine(move))
    for slot = 1, 4 do
        local current = known[slot] or ""
        w.buttons[slot].text:SetText("Forget " .. moveName(current))
        w.buttons[slot].sub:SetText(current ~= "" and moveLine(current) or "")
    end
    w.decline.text:SetText(string.format("Don't learn %s", moveName(move)))
    w.frame:Show()
    Battlemon.ES.PopIn("bm-learn", w.frame)
end

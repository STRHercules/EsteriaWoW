Battlemon = Battlemon or {}

local ui
-- Tall enough for a name plus a two-line description: the item blurbs run past
-- 100 characters, and a shorter row ran them into the name above.
local ROW = 56
local VISIBLE = 8
-- How many of each item the bag held at the last paint, so a purchase that lands can flash its row.
local seen = {}

local function itemName(internal)
    local def = (Battlemon.Items or {})[internal]
    return (def and def.name) or internal
end

local function held(internal)
    return (Battlemon.state.bag or {})[internal] or 0
end

local function buy(internal, qty)
    Battlemon.Send("BUY", internal .. "," .. tostring(qty))
end

function Battlemon.RefreshShop()
    if not ui or not ui.frame:IsShown() then
        return
    end
    local ES = Battlemon.ES
    local list = Battlemon.state.shop or {}
    local points = Battlemon.state.points or 0
    ui.points:SetText(string.format("|cffffd45a%d|r Battlemon Points", points))

    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    for i = 1, VISIBLE do
        local e = list[offset + i]
        local row = ui.rows[i]
        if e then
            row:Show()
            row.internal = e.internal
            local def = (Battlemon.Items or {})[e.internal]
            row.name:SetText(itemName(e.internal))
            row.desc:SetText((def and def.description) or "")
            row.cost:SetText(string.format("%d pts", e.cost))
            local have = held(e.internal)
            row.owned:SetText(string.format("have %d", have))
            if seen[e.internal] and have > seen[e.internal] then
                ES.Flash("bm-shop-buy" .. i, row.flash, ES.GOOD, 0.3)
            end
            seen[e.internal] = have

            local canOne = points >= e.cost
            local canFive = points >= e.cost * 5
            Battlemon.SetButtonEnabled(row.buy1, canOne)
            Battlemon.SetButtonEnabled(row.buy5, canFive)
            if canOne then
                row.name:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
                Battlemon.Fill(row.bg, ES.PANEL[1], ES.PANEL[2], ES.PANEL[3], 1)
                Battlemon.Fill(row.stripe, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 1)
            else
                row.name:SetTextColor(0.55, 0.56, 0.60)
                Battlemon.Fill(row.bg, 0.05, 0.06, 0.08, 1)
                Battlemon.Fill(row.stripe, ES.GOLD_DIM[1], ES.GOLD_DIM[2], ES.GOLD_DIM[3], 0.5)
            end
        else
            row:Hide()
            row.internal = nil
        end
    end

    if #list == 0 then
        ui.empty:Show()
    else
        ui.empty:Hide()
    end
end

local function build()
    if ui then
        return ui
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonShopFrame", 848, 552)

    local _, hint = ES.Header(f, "POKé MART")
    hint:SetText("Points come from winning battles. Use potions from the BAG during a fight.")

    -- The wallet, as a chip in the header.
    local purse = ES.Card(f, 190, 28)
    purse:SetPoint("TOPRIGHT", -16, -16)
    local points = ES.Text(purse, 13, ES.TEXT)
    points:SetPoint("CENTER", 0, 0)

    local listFrame = ES.Card(f, 816, VISIBLE * ROW + 8)
    listFrame:SetPoint("TOPLEFT", 16, -68)

    local empty = ES.Text(listFrame, 13, ES.MUTED)
    empty:SetPoint("CENTER")
    empty:SetText("The shelves are empty. Type /bm to reconnect.")

    local scroll = CreateFrame("ScrollFrame", "BattlemonShopScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -4)
    scroll:SetPoint("BOTTOMRIGHT", -26, 4)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, Battlemon.RefreshShop)
    end)

    local rows = {}
    for i = 1, VISIBLE do
        local row = CreateFrame("Frame", nil, listFrame)
        row:SetSize(782, ROW - 4)
        row:SetPoint("TOPLEFT", 4, -((i - 1) * ROW) - 4)
        row.bg = ES.Solid(row, "BACKGROUND", ES.PANEL, 1)
        row.bg:SetAllPoints()
        row.stripe = ES.Stripe(row)
        row.flash = ES.Solid(row, "BORDER", ES.GOOD, 0)
        row.flash:SetAllPoints()

        row.name = ES.Text(row, 14, ES.TEXT)
        row.name:SetPoint("TOPLEFT", 14, -7)
        row.name:SetJustifyH("LEFT")
        row.name:SetWidth(240)

        -- Anchored below the name and growing down, so a blurb that wraps runs
        -- into the empty half of the row instead of back over the name.
        row.desc = ES.Text(row, 11, ES.MUTED)
        row.desc:SetPoint("TOPLEFT", 14, -27)
        row.desc:SetJustifyH("LEFT")
        row.desc:SetJustifyV("TOP")
        row.desc:SetWidth(456)

        row.cost = ES.Text(row, 14, ES.GOLD)
        row.cost:SetPoint("TOPLEFT", 500, -8)
        row.cost:SetJustifyH("LEFT")

        row.owned = ES.Text(row, 11, ES.MUTED)
        row.owned:SetPoint("TOPLEFT", 500, -30)
        row.owned:SetJustifyH("LEFT")

        row.buy1 = ES.Button(row, 84, 32, "BUY", function()
            if row.internal then
                buy(row.internal, 1)
            end
        end, true)
        row.buy1:SetPoint("RIGHT", -102, 0)

        row.buy5 = ES.Button(row, 84, 32, "BUY x5", function()
            if row.internal then
                buy(row.internal, 5)
            end
        end)
        row.buy5:SetPoint("RIGHT", -10, 0)

        rows[i] = row
    end

    f:SetScript("OnShow", function()
        Battlemon.Send("SHOP")
        Battlemon.RefreshShop()
        ES.Stagger("bm-shop-row", rows, 0.025)
    end)

    ui = { frame = f, scroll = scroll, rows = rows, points = points, empty = empty }
    return ui
end

function Battlemon.BuildShop()
    return build().frame
end

function Battlemon.ShowShop()
    Battlemon.EnsureData()
    Battlemon.OpenPanel("shop")
    Battlemon.RefreshShop()
end

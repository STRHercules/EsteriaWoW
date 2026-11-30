Battlemon = Battlemon or {}

-- The Battlemon Auction House (/bm ah). The server owns every listing, offer and escrowed Pokemon
-- (src/BattlemonAuction.cpp); this window shows what it reports and sends AUCTION requests:
--   LIST, SELL id copper, TRADE id species level shiny form, BOUNTY species level shiny form copper,
--   BUY auction, OFFER auction id, WITHDRAW offer, ACCEPT offer, FULFIL auction id, CANCEL auction.
-- Pokemon arrive straight in storage; gold (sale prices, bounty rewards and refunds) arrives by mail.

local ES = Battlemon.ES
local ui
local ROW, VISIBLE = 40, 9
local PICK_ROW, PICK_VISIBLE = 34, 5
local KIND_SALE, KIND_TRADE, KIND_BOUNTY = 1, 2, 3
local KIND_NAMES = { "For sale", "For trade", "Bounty" }
local SHINY_NAMES = { [0] = "Shiny: any", [1] = "Shiny only", [2] = "Not shiny" }

Battlemon.state.auction = Battlemon.state.auction or { listings = {}, offers = {}, done = {} }

local view = { tab = "browse", kind = 0, selected = nil, picked = nil, sellKind = KIND_SALE, shiny = 0, form = 0 }

local function house()
    return Battlemon.state.auction
end

local function send(verb, ...)
    local parts = { verb }
    for i = 1, select("#", ...) do
        parts[#parts + 1] = tostring((select(i, ...)))
    end
    Battlemon.Send("AUCTION", table.concat(parts, "\t"))
end

-- Helpers shared with the tests ----------------------------------------------------------------------------------

function Battlemon.AuctionMoney(copper)
    copper = tonumber(copper) or 0
    local g, s, c = math.floor(copper / 10000), math.floor(copper % 10000 / 100), copper % 100
    local out = {}
    if g > 0 then out[#out + 1] = g .. "g" end
    if s > 0 then out[#out + 1] = s .. "s" end
    if c > 0 or #out == 0 then out[#out + 1] = c .. "c" end
    return table.concat(out, " ")
end

-- "12.5" gold typed in a box -> copper; nil when it is not a usable price (the server checks again).
function Battlemon.AuctionCopper(text)
    local gold = tonumber(text or "")
    if not gold or gold <= 0 then
        return nil
    end
    local copper = math.floor(gold * 10000 + 0.5)
    if copper < 1 or copper > 1000000000 then
        return nil
    end
    return copper
end

local function speciesOfForm(formId)
    local form = (Battlemon.Forms or {})[formId]
    return form and tonumber(form.species_id) or 0
end

-- A typed species name -> species id: an exact name first, else the only name that starts with it.
function Battlemon.AuctionFindSpecies(text)
    text = string.lower(string.gsub(text or "", "^%s*(.-)%s*$", "%1"))
    if text == "" then
        return nil
    end
    local prefix
    for _, s in ipairs(Battlemon.SpeciesList or {}) do
        local name = string.lower(s.name or "")
        if name == text then
            return tonumber(s.id)
        end
        if string.sub(name, 1, string.len(text)) == text then
            prefix = prefix == nil and tonumber(s.id) or false
        end
    end
    return prefix or nil
end

-- Mirrors BattlemonAuctionRules::Matches. want = { species, minLevel, shiny (0 any, 1 yes, 2 no), form (0 any) }.
function Battlemon.AuctionMatches(want, formId, level, shiny)
    if not want or (want.species or 0) == 0 or speciesOfForm(formId) ~= want.species then
        return false
    end
    if (level or 0) < (want.minLevel or 0) then
        return false
    end
    if (want.shiny == 1 and not shiny) or (want.shiny == 2 and shiny) then
        return false
    end
    return (want.form or 0) == 0 or want.form == formId
end

function Battlemon.AuctionWantText(want)
    if not want or (want.species or 0) == 0 then
        return "?"
    end
    local species = (Battlemon.Species or {})[want.species]
    local text = (want.form or 0) ~= 0 and Battlemon.FormName(want.form) or (species and species.name) or ("#" .. want.species)
    if want.shiny == 1 then
        text = "shiny " .. text
    elseif want.shiny == 2 then
        text = "non-shiny " .. text
    end
    if (want.minLevel or 0) > 1 then
        text = text .. " (Lv." .. want.minLevel .. "+)"
    end
    return text
end

local function timeLeft(seconds)
    if seconds >= 86400 then return math.floor(seconds / 86400) .. "d" end
    if seconds >= 3600 then return math.floor(seconds / 3600) .. "h" end
    return math.max(1, math.ceil(seconds / 60)) .. "m"
end

local function defaultForm(speciesId)
    local form = (Battlemon.DefaultForm or {})[speciesId]
    return form and tonumber(form.id) or 0
end

-- Pokemon in storage (not in the party): the only ones the house will take.
local function boxRows(filter)
    local inParty = {}
    for _, id in ipairs(Battlemon.state.partySlots or {}) do
        inParty[id] = true
    end
    local out = {}
    for _, row in ipairs(Battlemon.GetSortedOwnedRows()) do
        if not inParty[row.id] and (not filter or filter(row)) then
            out[#out + 1] = row
        end
    end
    return out
end

-- What each tab lists -------------------------------------------------------------------------------------------

local function listingTitle(l)
    if l.kind == KIND_BOUNTY then
        return "Wanted: " .. Battlemon.AuctionWantText(l.want)
    end
    return Battlemon.ShinyName(Battlemon.FormName(l.formId, l.name), l.shiny) .. "  |cff8a8f99Lv." .. l.level .. "|r"
end

local function listingRight(l)
    local left = "|cff8a8f99" .. timeLeft(l.secondsLeft) .. "|r"
    if l.kind == KIND_TRADE then
        return l.offers .. (l.offers == 1 and " offer" or " offers") .. "  " .. left
    end
    return "|cffe8c46b" .. Battlemon.AuctionMoney(l.price) .. "|r  " .. left
end

local function listingItem(l)
    local sub = KIND_NAMES[l.kind] .. " by " .. (l.mine and "you" or l.seller)
    if l.kind == KIND_TRADE then
        sub = sub .. ", wants " .. Battlemon.AuctionWantText(l.want)
    end
    return { key = "L" .. l.id, listing = l, formId = l.kind == KIND_BOUNTY and defaultForm(l.want.species) or l.formId,
             shiny = l.kind == KIND_BOUNTY and l.want.shiny == 1 or l.shiny, title = listingTitle(l), sub = sub,
             right = listingRight(l) }
end

local function doneText(d)
    local seller = d.role == "S"
    local what = d.formId ~= 0 and Battlemon.FormName(d.formId) or Battlemon.AuctionWantText({ species = d.wantSpecies })
    local money = Battlemon.AuctionMoney(d.price)
    local mail = d.paid and "mailed" or "on its way by mail"
    if d.state ~= 1 then
        if d.kind == KIND_BOUNTY then
            return "Bounty for " .. what .. (d.state == 2 and " expired" or " cancelled"), money .. " refund " .. mail
        end
        return what .. (d.state == 2 and " expired" or " cancelled"), "Returned to your storage"
    end
    if d.kind == KIND_SALE then
        if seller then return what .. " sold", money .. " " .. mail end
        return "Bought " .. what, "In your storage"
    elseif d.kind == KIND_TRADE then
        if seller then return what .. " traded", "The Pokemon you got is in your storage" end
        return "Your trade offer was accepted", "In your storage"
    end
    if seller then return "Bounty fulfilled: " .. what, "In your storage" end
    return "You fulfilled a bounty for " .. what, money .. " reward " .. mail
end

local function items()
    local h, out = house(), {}
    if view.tab == "browse" then
        local needle = string.lower(ui and ui.search:GetText() or "")
        for _, l in ipairs(h.listings) do
            local item = listingItem(l)
            local hay = string.lower(item.title .. " " .. item.sub)
            if (view.kind == 0 or view.kind == l.kind) and (needle == "" or string.find(hay, needle, 1, true)) then
                out[#out + 1] = item
            end
        end
    elseif view.tab == "mine" then
        for _, l in ipairs(h.listings) do
            if l.mine then
                out[#out + 1] = listingItem(l)
            end
        end
        for _, o in ipairs(h.offers) do
            if o.mine then
                out[#out + 1] = { key = "O" .. o.id, offer = o, formId = o.formId, shiny = o.shiny,
                                  title = "Your offer: " .. Battlemon.ShinyName(Battlemon.FormName(o.formId, o.name), o.shiny),
                                  sub = "Held until the lister answers", right = "Lv." .. o.level }
            end
        end
    elseif view.tab == "sell" then
        for _, row in ipairs(boxRows()) do
            out[#out + 1] = { key = "P" .. row.id, owned = row, formId = row.formId, shiny = row.shiny,
                              title = Battlemon.ShinyName(Battlemon.ShortName(row, 26), row.shiny),
                              sub = "Lv." .. (row.level or 1) .. "  #" .. row.id, right = "" }
        end
    else
        for _, d in ipairs(h.done) do
            local title, sub = doneText(d)
            out[#out + 1] = { key = "D" .. d.id, done = d, formId = d.formId ~= 0 and d.formId or defaultForm(d.wantSpecies),
                              shiny = false, title = title, sub = sub, right = "" }
        end
    end
    return out
end

-- The right-hand card: what the selected row is and what can be done with it.
local function pickerItems(sel)
    local l = sel and sel.listing
    if not l then
        return {}
    end
    local out = {}
    if l.mine and l.kind == KIND_TRADE then
        for _, o in ipairs(house().offers) do
            if o.auctionId == l.id and not o.mine then
                out[#out + 1] = { id = o.id, formId = o.formId, shiny = o.shiny,
                                  text = Battlemon.ShinyName(Battlemon.FormName(o.formId, o.name), o.shiny)
                                      .. "  Lv." .. o.level .. "  |cff8a8f99from " .. o.from .. "|r" }
            end
        end
    elseif not l.mine and l.kind ~= KIND_SALE then
        for _, row in ipairs(boxRows(function(r) return Battlemon.AuctionMatches(l.want, r.formId, r.level or 1, r.shiny) end)) do
            out[#out + 1] = { id = row.id, formId = row.formId, shiny = row.shiny,
                              text = Battlemon.ShinyName(Battlemon.ShortName(row, 22), row.shiny) .. "  Lv." .. (row.level or 1) }
        end
    end
    return out
end

local function detail(sel)
    local d = ui.detail
    local picks = pickerItems(sel)
    d.primary:Hide()
    d.secondary:Hide()
    d.pickLabel:SetText("")
    if not sel or sel.done then
        d.title:SetText(sel and sel.title or "Pick a listing")
        d.info:SetText(sel and sel.sub or "Browse what other trainers offer and want, or open SELL to list your own.")
        d.icon:Hide()
        picks = {}
    else
        d.icon:Show()
        Battlemon.SetPokemonTexture(d.icon, "Front", Battlemon.FormSprite(sel.formId, ""), sel.shiny)
        d.title:SetText(sel.title)
        d.info:SetText(sel.sub .. "\n" .. (sel.right or ""))
        local l = sel.listing
        if sel.offer then
            d.primary.text:SetText("WITHDRAW OFFER")
            d.primary.run = function() send("WITHDRAW", sel.offer.id) end
            d.primary:Show()
        elseif l and l.mine then
            d.secondary.text:SetText("CANCEL LISTING")
            d.secondary.run = function() send("CANCEL", l.id) end
            d.secondary:Show()
            if l.kind == KIND_TRADE then
                d.pickLabel:SetText(#picks > 0 and "Offers: pick one to accept" or "No offers yet.")
                d.primary.text:SetText("ACCEPT OFFER")
                d.primary.run = function() send("ACCEPT", view.picked) end
                d.primary:Show()
            end
        elseif l and l.kind == KIND_SALE then
            d.primary.text:SetText("BUY FOR " .. Battlemon.AuctionMoney(l.price))
            d.primary.run = function() send("BUY", l.id) end
            d.primary:Show()
        elseif l then
            d.pickLabel:SetText(#picks > 0 and "Your Pokemon in storage that match:"
                or "None of your Pokemon in storage match. Move one out of your party first.")
            d.primary.text:SetText(l.kind == KIND_TRADE and "OFFER SELECTED" or "HAND OVER")
            d.primary.run = function()
                send(l.kind == KIND_TRADE and "OFFER" or "FULFIL", l.id, view.picked)
            end
            d.primary:Show()
        end
    end
    local found = false
    for _, p in ipairs(picks) do
        found = found or p.id == view.picked
    end
    if not found then
        view.picked = nil
    end
    if d.primary.text:GetText() == "ACCEPT OFFER" or d.primary.text:GetText() == "OFFER SELECTED"
        or d.primary.text:GetText() == "HAND OVER" then
        Battlemon.SetButtonEnabled(d.primary, view.picked ~= nil)
    else
        Battlemon.SetButtonEnabled(d.primary, true)
    end

    FauxScrollFrame_Update(d.pickScroll, #picks, PICK_VISIBLE, PICK_ROW)
    local offset = FauxScrollFrame_GetOffset(d.pickScroll) or 0
    for i = 1, PICK_VISIBLE do
        local p, btn = picks[offset + i], d.picks[i]
        btn.pickId = p and p.id
        if p then
            btn:Show()
            btn.text:SetText(p.text)
            Battlemon.SetPokemonTexture(btn.icon, "Front", Battlemon.FormSprite(p.formId, ""), p.shiny)
            Battlemon.Fill(btn.bg, p.id == view.picked and 0.20 or 0.075, p.id == view.picked and 0.15 or 0.085,
                p.id == view.picked and 0.06 or 0.115, 1)
        else
            btn:Hide()
        end
    end
end

local function sellForm()
    local s = ui.sell
    local kind = view.sellKind
    s.kind.text:SetText(string.upper(KIND_NAMES[kind]))
    local wants = kind ~= KIND_SALE
    for _, w in ipairs({ s.species, s.level, s.shiny, s.form }) do
        if wants then w:Show() else w:Hide() end
    end
    if kind == KIND_TRADE then s.price:Hide() else s.price:Show() end
    s.shiny.text:SetText(SHINY_NAMES[view.shiny])
    local species = Battlemon.AuctionFindSpecies(s.species:GetText())
    if view.form ~= 0 and speciesOfForm(view.form) ~= species then
        view.form = 0
    end
    s.form.text:SetText(view.form == 0 and "Form: any" or Battlemon.FormName(view.form))
    local picked = view.selected and view.selected.owned
    local ready
    if kind == KIND_BOUNTY then
        s.what:SetText("You post the reward now; it comes back by mail if nobody fulfils the bounty.")
        ready = species and Battlemon.AuctionCopper(s.price:GetText())
    else
        s.what:SetText(picked and ("Listing " .. Battlemon.ShinyName(Battlemon.OwnedName(picked), picked.shiny)
            .. ". It is held by the house until it sells, trades or the listing ends.")
            or "Pick a Pokemon from your storage on the left.")
        ready = picked and (kind == KIND_SALE and Battlemon.AuctionCopper(s.price:GetText()) or (kind == KIND_TRADE and species))
    end
    Battlemon.SetButtonEnabled(s.post, ready and true or false)
end

function Battlemon.RefreshAuction()
    if not ui or not ui.frame:IsShown() then
        return
    end
    for name, b in pairs(ui.tabs) do
        ES.Tint(b.lines, name == view.tab and ES.GOLD or ES.GOLD_DIM, 1)
        b.text:SetTextColor(unpack(name == view.tab and ES.GOLD or ES.TEXT))
    end
    if view.tab == "browse" then
        ui.search:Show()
        ui.kind:Show()
        ui.kind.text:SetText(view.kind == 0 and "ALL KINDS" or string.upper(KIND_NAMES[view.kind]))
    else
        ui.search:Hide()
        ui.kind:Hide()
    end

    local list = items()
    if view.selected then
        local keep
        for _, item in ipairs(list) do
            if item.key == view.selected.key then keep = item end
        end
        view.selected = keep
    end
    FauxScrollFrame_Update(ui.scroll, #list, VISIBLE, ROW)
    local offset = FauxScrollFrame_GetOffset(ui.scroll) or 0
    for i = 1, VISIBLE do
        local item, btn = list[offset + i], ui.rows[i]
        btn.item = item
        if item then
            btn:Show()
            btn.title:SetText(item.title)
            btn.sub:SetText(item.sub)
            btn.right:SetText(item.right)
            Battlemon.SetPokemonTexture(btn.icon, "Front", Battlemon.FormSprite(item.formId, ""), item.shiny)
            local on = view.selected and view.selected.key == item.key
            Battlemon.Fill(btn.bg, on and 0.20 or 0.075, on and 0.15 or 0.085, on and 0.06 or 0.115, 1)
            Battlemon.Fill(btn.stripe, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], on and 1 or 0)
        else
            btn:Hide()
        end
    end
    ui.empty:SetText(#list == 0 and (view.tab == "sell" and "Nothing in storage. Move a Pokemon out of your party first."
        or view.tab == "done" and "Nothing delivered in the last week." or "Nothing here yet.") or "")

    if view.tab == "sell" then
        ui.detail:Hide()
        ui.sell:Show()
        sellForm()
    else
        ui.sell:Hide()
        ui.detail:Show()
        detail(view.selected)
    end
end

-- Building the window --------------------------------------------------------------------------------------------

local function makeRow(parent, height, onClick)
    local btn = CreateFrame("Button", nil, parent)
    btn:SetHeight(height - 2)
    btn.bg = ES.Solid(btn, "BACKGROUND", ES.PANEL, 1)
    btn.bg:SetAllPoints()
    btn.stripe = ES.Stripe(btn, ES.GOLD, 0)
    btn.icon = btn:CreateTexture(nil, "ARTWORK")
    btn.icon:SetSize(height - 6, height - 6)
    btn.icon:SetPoint("LEFT", 8, 0)
    btn:SetScript("OnClick", onClick)
    return btn
end

local function build()
    if ui then
        return ui
    end
    local f = Battlemon.MakeWindow("BattlemonAuctionFrame", 848, 552)
    local _, hint = ES.Header(f, "Battlemon Auction House")
    hint:SetText("Buy, trade and post bounties for Pokemon. Pokemon arrive in storage; gold arrives by mail.")

    local tabs = {}
    local x = 18
    for _, t in ipairs({ { "browse", "BROWSE" }, { "sell", "SELL" }, { "mine", "MY LISTINGS" }, { "done", "DELIVERIES" } }) do
        local b = ES.Button(f, 112, 26, t[2], function()
            view.tab = t[1]
            view.selected = nil
            view.picked = nil
            FauxScrollFrame_SetOffset(ui.scroll, 0)
            Battlemon.RefreshAuction()
        end)
        b:SetPoint("TOPLEFT", x, -66)
        x = x + 118
        tabs[t[1]] = b
    end

    -- The tabs end at x 484; the search box starts at 524 and the kind button at 680, so nothing overlaps at 848 px.
    local search = ES.EditBox(f, 150, 26, "BattlemonAuctionSearch", "Search name or seller")
    search:SetPoint("TOPRIGHT", -174, -66)
    search:SetScript("OnTextChanged", function(self)
        if self.bmSync then self.bmSync(self) end
        Battlemon.RefreshAuction()
    end)
    local kind = ES.Button(f, 150, 26, "ALL KINDS", function()
        view.kind = (view.kind + 1) % 4
        Battlemon.RefreshAuction()
    end)
    kind:SetPoint("TOPRIGHT", -18, -66)

    local listFrame = CreateFrame("Frame", nil, f)
    listFrame:SetPoint("TOPLEFT", 18, -104)
    listFrame:SetSize(460, VISIBLE * ROW + 6)
    local bg = ES.Solid(listFrame, "BACKGROUND", ES.INK, 0.9)
    bg:SetAllPoints()
    local scroll = CreateFrame("ScrollFrame", "BattlemonAuctionScroll", listFrame, "FauxScrollFrameTemplate")
    scroll:SetPoint("TOPLEFT", 2, -3)
    scroll:SetPoint("BOTTOMRIGHT", -26, 3)
    scroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROW, Battlemon.RefreshAuction)
    end)
    local rows = {}
    for i = 1, VISIBLE do
        local btn = makeRow(listFrame, ROW, function(self)
            view.selected = self.item
            view.picked = nil
            Battlemon.RefreshAuction()
        end)
        btn:SetWidth(428)
        btn:SetPoint("TOPLEFT", 4, -((i - 1) * ROW) - 4)
        btn.title = ES.Text(btn, 13, ES.TEXT)
        btn.title:SetPoint("TOPLEFT", 48, -5)
        btn.title:SetWidth(260)
        btn.title:SetJustifyH("LEFT")
        btn.sub = ES.Text(btn, 10, ES.MUTED)
        btn.sub:SetPoint("BOTTOMLEFT", 48, 5)
        btn.sub:SetWidth(370)
        btn.sub:SetJustifyH("LEFT")
        btn.right = ES.Text(btn, 11, ES.TEXT)
        btn.right:SetPoint("TOPRIGHT", -8, -6)
        btn.right:SetJustifyH("RIGHT")
        rows[i] = btn
    end
    local empty = ES.Text(listFrame, 12, ES.MUTED)
    empty:SetPoint("CENTER")
    empty:SetWidth(400)

    -- The detail card (browse, my listings, deliveries).
    local d = ES.Card(f, 340, VISIBLE * ROW + 6)
    d:SetPoint("TOPRIGHT", -18, -104)
    d.icon = d:CreateTexture(nil, "ARTWORK")
    d.icon:SetSize(72, 72)
    d.icon:SetPoint("TOPLEFT", 12, -12)
    d.title = ES.Text(d, 14, ES.GOLD)
    d.title:SetPoint("TOPLEFT", 94, -16)
    d.title:SetWidth(234)
    d.title:SetJustifyH("LEFT")
    d.info = ES.Text(d, 11, ES.TEXT)
    d.info:SetPoint("TOPLEFT", 94, -40)
    d.info:SetWidth(234)
    d.info:SetJustifyH("LEFT")
    d.info:SetJustifyV("TOP")
    d.pickLabel = ES.Text(d, 11, ES.MUTED)
    d.pickLabel:SetPoint("TOPLEFT", 12, -100)
    d.pickLabel:SetWidth(316)
    d.pickLabel:SetJustifyH("LEFT")
    local pickFrame = CreateFrame("Frame", nil, d)
    pickFrame:SetPoint("TOPLEFT", 8, -118)
    pickFrame:SetSize(324, PICK_VISIBLE * PICK_ROW + 4)
    d.pickScroll = CreateFrame("ScrollFrame", "BattlemonAuctionPickScroll", pickFrame, "FauxScrollFrameTemplate")
    d.pickScroll:SetPoint("TOPLEFT", 0, -2)
    d.pickScroll:SetPoint("BOTTOMRIGHT", -24, 2)
    d.pickScroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, PICK_ROW, Battlemon.RefreshAuction)
    end)
    d.picks = {}
    for i = 1, PICK_VISIBLE do
        local btn = makeRow(pickFrame, PICK_ROW, function(self)
            view.picked = self.pickId
            Battlemon.RefreshAuction()
        end)
        btn:SetWidth(296)
        btn:SetPoint("TOPLEFT", 2, -((i - 1) * PICK_ROW) - 2)
        btn.text = ES.Text(btn, 12, ES.TEXT)
        btn.text:SetPoint("LEFT", 44, 0)
        btn.text:SetWidth(244)
        btn.text:SetJustifyH("LEFT")
        d.picks[i] = btn
    end
    local function run(self)
        if self.run then self.run() end
    end
    d.primary = ES.Button(d, 316, 34, "", run, true)
    d.primary:SetPoint("BOTTOM", 0, 52)
    d.secondary = ES.Button(d, 316, 30, "", run)
    d.secondary:SetPoint("BOTTOM", 0, 12)

    -- The sell card.
    local s = ES.Card(f, 340, VISIBLE * ROW + 6, "NEW LISTING")
    s:SetPoint("TOPRIGHT", -18, -104)
    s.kind = ES.Button(s, 316, 30, "FOR SALE", function()
        view.sellKind = view.sellKind % 3 + 1
        Battlemon.RefreshAuction()
    end)
    s.kind:SetPoint("TOP", 0, -28)
    s.price = ES.EditBox(s, 316, 26, "BattlemonAuctionPrice", "Price in gold (sale price or bounty reward)")
    s.price:SetPoint("TOP", 0, -66)
    s.species = ES.EditBox(s, 316, 26, "BattlemonAuctionSpecies", "Wanted species, e.g. Pikachu")
    s.species:SetPoint("TOP", 0, -100)
    s.level = ES.EditBox(s, 316, 26, "BattlemonAuctionLevel", "Lowest level you accept (blank = any)")
    s.level:SetPoint("TOP", 0, -134)
    for _, box in ipairs({ s.price, s.species, s.level }) do
        box:SetScript("OnTextChanged", function(self)
            if self.bmSync then self.bmSync(self) end
            Battlemon.RefreshAuction()
        end)
    end
    s.shiny = ES.Button(s, 154, 28, SHINY_NAMES[0], function()
        view.shiny = (view.shiny + 1) % 3
        Battlemon.RefreshAuction()
    end)
    s.shiny:SetPoint("TOPLEFT", 12, -168)
    -- Cycles "any form" and then each form of the typed species.
    s.form = ES.Button(s, 154, 28, "Form: any", function()
        local species = Battlemon.AuctionFindSpecies(s.species:GetText())
        local forms = { 0 }
        for _, form in ipairs(Battlemon.FormsList or {}) do
            if species and tonumber(form.species_id) == species then
                forms[#forms + 1] = tonumber(form.id)
            end
        end
        local nextForm = 0
        for i, id in ipairs(forms) do
            if id == view.form then nextForm = forms[i % #forms + 1] end
        end
        view.form = nextForm
        Battlemon.RefreshAuction()
    end)
    s.form:SetPoint("TOPRIGHT", -12, -168)
    s.what = ES.Text(s, 11, ES.MUTED)
    s.what:SetPoint("TOPLEFT", 12, -210)
    s.what:SetWidth(316)
    s.what:SetJustifyH("LEFT")
    s.post = ES.Button(s, 316, 36, "POST LISTING", function()
        local kindNow = view.sellKind
        local copper = Battlemon.AuctionCopper(s.price:GetText()) or 0
        local species = Battlemon.AuctionFindSpecies(s.species:GetText()) or 0
        local level = tonumber(s.level:GetText() or "") or 0
        local picked = view.selected and view.selected.owned
        if kindNow == KIND_SALE then
            send("SELL", picked.id, copper)
        elseif kindNow == KIND_TRADE then
            send("TRADE", picked.id, species, level, view.shiny, view.form)
        else
            send("BOUNTY", species, level, view.shiny, view.form, copper)
        end
    end, true)
    s.post:SetPoint("BOTTOM", 0, 12)

    local status = ES.Text(f, 12, ES.TEXT)
    status:SetPoint("BOTTOMLEFT", 20, 18)
    status:SetWidth(820)
    status:SetJustifyH("LEFT")

    f:SetScript("OnShow", function()
        Battlemon.Send("PARTY")
        send("LIST")
        Battlemon.RefreshAuction()
    end)
    f:Hide()
    ui = { frame = f, tabs = tabs, search = search, kind = kind, scroll = scroll, rows = rows, empty = empty,
           detail = d, sell = s, status = status }
    return ui
end

function Battlemon.BuildAuction()
    return build().frame
end

-- A page of the main window (its AUCTION HOUSE row), or its own window in separate-windows mode.
function Battlemon.ShowAuction()
    Battlemon.EnsureData()
    if Battlemon.Unified() then
        Battlemon.OpenPanel("auction")
        return
    end
    local w = build()
    if w.frame:IsShown() then
        w.frame:Hide()
        return
    end
    w.frame:Show()
    ES.PopIn("bm-auction", w.frame)
end

-- Server messages -----------------------------------------------------------------------------------------------

local function want(a, i)
    return { species = tonumber(a[i]) or 0, minLevel = tonumber(a[i + 1]) or 0, shiny = tonumber(a[i + 2]) or 0,
             form = tonumber(a[i + 3]) or 0 }
end

Battlemon.OnNet("AHCLEAR", function()
    Battlemon.state.auction = { listings = {}, offers = {}, done = {} }
end)

-- id kind seller mine price secondsLeft formId level shiny gender wantSpecies wantLevel wantShiny wantForm offers name
Battlemon.OnNet("AH", function(a)
    table.insert(house().listings, {
        id = tonumber(a[2]) or 0, kind = tonumber(a[3]) or 0, seller = a[4] or "?", mine = a[5] == "1",
        price = tonumber(a[6]) or 0, secondsLeft = tonumber(a[7]) or 0, formId = tonumber(a[8]) or 0,
        level = tonumber(a[9]) or 1, shiny = a[10] == "1", gender = a[11] or "N", want = want(a, 12),
        offers = tonumber(a[16]) or 0, name = a[17] or "",
    })
end)

-- offerId auctionId from mine formId level shiny gender name
Battlemon.OnNet("AHOFFER", function(a)
    table.insert(house().offers, {
        id = tonumber(a[2]) or 0, auctionId = tonumber(a[3]) or 0, from = a[4] or "?", mine = a[5] == "1",
        formId = tonumber(a[6]) or 0, level = tonumber(a[7]) or 1, shiny = a[8] == "1", gender = a[9] or "N",
        name = a[10] or "",
    })
end)

-- id kind state role(S seller / B buyer) price paid wantSpecies formId
Battlemon.OnNet("AHDONE", function(a)
    table.insert(house().done, {
        id = tonumber(a[2]) or 0, kind = tonumber(a[3]) or 0, state = tonumber(a[4]) or 0, role = a[5] or "S",
        price = tonumber(a[6]) or 0, paid = a[7] == "1", wantSpecies = tonumber(a[8]) or 0, formId = tonumber(a[9]) or 0,
    })
end)

Battlemon.OnNet("AHEND", function()
    Battlemon.RefreshAuction()
end)

Battlemon.OnNet("AHMSG", function(a)
    local text = a[2] or ""
    Battlemon.Print(text)
    if ui then
        ui.status:SetText(text)
    end
end)

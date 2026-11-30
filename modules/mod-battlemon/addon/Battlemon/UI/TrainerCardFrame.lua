Battlemon = Battlemon or {}

-- TRAINER CARD page: a character's card (badges, Dex seen / caught, shinies, a title it earned, a motto, six Pokémon
-- on show) on a colour theme, with its WoW character model. Your own card is edited here; anyone's card opens from
-- a [Battlemon Card: Name] link in chat or the Battlemon entry of a player's portrait menu (src/BattlemonCard.cpp).

local ui
local THEMES = { -- name, accent colour; the server keeps 0-11 (CardThemes)
    { "Classic", { 0.85, 0.22, 0.20 } }, { "Ocean", { 0.20, 0.52, 0.90 } }, { "Forest", { 0.30, 0.70, 0.32 } },
    { "Midnight", { 0.45, 0.35, 0.80 } }, { "Gold", { 0.91, 0.77, 0.42 } }, { "Rose", { 0.92, 0.45, 0.65 } },
    { "Ember", { 0.95, 0.50, 0.15 } }, { "Teal", { 0.15, 0.66, 0.62 } }, { "Sky", { 0.45, 0.75, 0.95 } },
    { "Violet", { 0.66, 0.30, 0.85 } }, { "Slate", { 0.45, 0.50, 0.58 } }, { "Onyx", { 0.22, 0.22, 0.26 } },
}
local STYLES = { "Solid", "Fade", "Glow" } -- the band behind the name; the server keeps 0-2 (CardStyles)
-- Race id -> model folder, for a card whose character is not in sight (its model is drawn without gear).
local RACES = { "Human", "Orc", "Dwarf", "NightElf", "Scourge", "Tauren", "Gnome", "Troll", "Goblin", "BloodElf",
    "Draenei" }
local CLASSES = { "Warrior", "Paladin", "Hunter", "Rogue", "Priest", "Death Knight", "Shaman", "Mage", "Warlock", "",
    "Druid" }

local card = { mons = {}, titles = {} }   -- the card on show
local edit                                 -- your own card's unsaved choices
local picking                              -- the showcase slot being chosen

local function save()
    if not edit then
        return
    end
    local ids = {}
    for i = 1, 6 do
        if edit.showcase[i] and edit.showcase[i] > 0 then
            ids[#ids + 1] = tostring(edit.showcase[i])
        end
    end
    Battlemon.Send("CARDSET", table.concat({ edit.theme, edit.title, table.concat(ids, ","), edit.motto, edit.style,
        edit.facing, edit.partner or 0 }, "\t"))
end

-- A unit in sight with this name, for a dressed model.
local function unitNamed(name)
    for _, unit in ipairs({ "player", "target", "focus", "mouseover", "party1", "party2", "party3", "party4" }) do
        if UnitExists and UnitExists(unit) and UnitName(unit) == name then
            return unit
        end
    end
    for i = 1, 40 do
        if UnitExists and UnitExists("raid" .. i) and UnitName("raid" .. i) == name then
            return "raid" .. i
        end
    end
end

local function paintModel()
    local unit = unitNamed(card.name)
    ui.model:ClearModel()
    ui.model:SetFacing(((edit and edit.facing or card.facing or 0) % 8) * math.pi / 4)
    if unit then
        ui.model:SetUnit(unit)
    else
        local race = RACES[card.race or 1] or "Human"
        local sex = card.gender == 1 and "Female" or "Male"
        ui.model:SetModel("Character\\" .. race .. "\\" .. sex .. "\\" .. race .. sex .. ".m2")
    end
end

function Battlemon.RefreshCard()
    if not ui or not ui.frame:IsShown() or not card.name then
        return
    end
    local ES = Battlemon.ES
    local theme = THEMES[(edit and edit.theme or card.theme or 0) + 1] or THEMES[1]
    local c = theme[2]
    local style = (edit and edit.style or card.style or 0) + 1
    if STYLES[style] == "Fade" then
        Battlemon.ES.Gradient(ui.band, "HORIZONTAL", c, 0.95, c, 0.05)
    elseif STYLES[style] == "Glow" then
        Battlemon.ES.Gradient(ui.band, "VERTICAL", { c[1] * 0.35, c[2] * 0.35, c[3] * 0.35 }, 0.95, c, 0.95)
    else
        Battlemon.Fill(ui.band, c[1], c[2], c[3], 0.85)
    end
    Battlemon.Fill(ui.edge, c[1], c[2], c[3], 1)
    ui.name:SetText(card.name)
    ui.title:SetText(edit and edit.title or card.title or "")
    ui.motto:SetText((edit and edit.motto or card.motto or "") ~= "" and ("\"" .. (edit and edit.motto or card.motto) .. "\"")
        or "")
    ui.line:SetText(string.format("Level %d %s", card.level or 0, CLASSES[card.class or 0] or ""))
    ui.seen:SetText(tostring(card.seen or 0))
    ui.caught:SetText(tostring(card.caught or 0))
    ui.shinies:SetText(tostring(card.shinies or 0))
    ui.since:SetText((card.since or 0) > 0 and date and date("%d %b %Y", card.since) or "-")
    local list = Battlemon.state.badges and Battlemon.state.badges.list or {}
    for gym = 1, 8 do
        local b = ui.badges[gym]
        if math.floor((card.badges or 0) / (2 ^ (gym - 1))) % 2 == 1 then
            local r, g, bl = Battlemon.TypeRGB(list[gym] and list[gym].type)
            Battlemon.Fill(b.bg, r, g, bl, 1)
            ES.Tint(b.lines, ES.GOLD, 1)
        else
            Battlemon.Fill(b.bg, ES.INK[1], ES.INK[2], ES.INK[3], 1)
            ES.Tint(b.lines, ES.GOLD_DIM, 0.6)
        end
    end
    local hof = (ui.hofAt or 0) > 0 and card.hof and card.hof[ui.hofAt]
    if hof then
        ui.hofCaption:SetText(string.format("HALL OF FAME  #%d  %s", ui.hofAt,
            hof.at > 0 and date and date("%d %b %Y", hof.at) or ""))
    else
        ui.hofCaption:SetText("")
    end
    ui.hofBtn.text:SetText(#(card.hof or {}) == 0 and "Hall of Fame: not yet"
        or hof and "Hall of Fame: back" or ("Hall of Fame (" .. #card.hof .. ")"))
    Battlemon.SetButtonEnabled(ui.hofBtn, #(card.hof or {}) > 0)
    ui.champ:SetText((card.champion or 0) > 0 and ("CHAMPION" .. (card.champion > 1 and (" x" .. card.champion) or ""))
        or "")
    for i = 1, 6 do
        local slot, mon = ui.slots[i], nil
        if hof then
            mon = hof.team[i]
        elseif edit then
            local row = Battlemon.state.owned[edit.showcase[i] or 0]
            mon = row and { formId = row.formId, shiny = row.shiny, level = row.level,
                            name = Battlemon.FormName and Battlemon.FormName(row.formId, row.name) or row.name }
        else
            mon = card.mons[i]
        end
        if mon then
            local sprite = Battlemon.FormSprite and Battlemon.FormSprite(mon.formId)
            if sprite and Battlemon.SetPokemonTexture(slot.model, "Front", sprite, mon.shiny) then slot.model:Show() end
            slot.label:SetText((mon.shiny and "|cffffd200*|r " or "") .. (mon.name or "?") .. "  Lv." .. (mon.level or 1))
        else
            slot.model:Hide()
            slot.label:SetText(edit and "|cff9a978c(choose)|r" or "")
        end
        slot:EnableMouse(edit ~= nil and not hof)
    end
    -- The partner, large beside the trainer.
    local partner
    if edit then
        local row = Battlemon.state.owned[edit.partner or 0]
        partner = row and { formId = row.formId, shiny = row.shiny }
    else
        partner = card.partner
    end
    local sprite = partner and Battlemon.FormSprite and Battlemon.FormSprite(partner.formId)
    if sprite and Battlemon.SetPokemonTexture(ui.partner, "Front", sprite, partner.shiny) then
        ui.partner:Show()
    else
        ui.partner:Hide()
    end
    for _, w in ipairs(ui.editors) do
        if edit then w:Show() else w:Hide() end
    end
    if card.own then ui.mine:Hide() else ui.mine:Show() end
    if edit then
        ui.themeBtn.text:SetText("Theme: " .. theme[1])
        ui.styleBtn.text:SetText("Band: " .. STYLES[style])
        local row = Battlemon.state.owned[edit.partner or 0]
        ui.partnerBtn.text:SetText(row and ("Partner: " .. (Battlemon.FormName and Battlemon.FormName(row.formId,
            row.name) or row.name or "?")) or "Partner: none")
        if not ui.mottoEdit.bmFocus then ui.mottoEdit:SetText(edit.motto or "") end
    end
    paintModel()
end

-- The list a showcase slot is picked from: everything you own, plus Empty.
local function paintPicker()
    local rows = {}
    for id, row in pairs(Battlemon.state.owned or {}) do
        rows[#rows + 1] = row
    end
    table.sort(rows, function(a, b) return (a.level or 0) > (b.level or 0) or (a.level == b.level and a.id < b.id) end)
    ui.pickRows = rows
    local first = (ui.pickPage or 0) * 10
    for i, b in ipairs(ui.pick.rows) do
        local row = rows[first + i - 1]
        if i == 1 then
            b.ownedId = 0
            b.text:SetText("|cff9a978cEmpty|r")
            b:Show()
        elseif row then
            b.ownedId = row.id
            b.text:SetText(string.format("Lv.%d %s%s", row.level or 1, row.shiny and "Shiny " or "",
                Battlemon.FormName and Battlemon.FormName(row.formId, row.name) or row.name or "?"))
            b:Show()
        else
            b:Hide()
        end
    end
end

function Battlemon.BuildCard()
    if ui then
        return ui.frame
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonCardFrame", 848, 552)
    ui = { frame = f, badges = {}, slots = {}, editors = {} }
    ui.band = ES.Solid(f, "BORDER", ES.GOLD, 0.85)
    ui.band:SetPoint("TOPLEFT", 1, -1)
    ui.band:SetPoint("TOPRIGHT", -1, -1)
    ui.band:SetHeight(84)
    ui.edge = ES.Solid(f, "ARTWORK", ES.GOLD, 1)
    ui.edge:SetPoint("TOPLEFT", ui.band, "BOTTOMLEFT", 0, 0)
    ui.edge:SetPoint("TOPRIGHT", ui.band, "BOTTOMRIGHT", 0, 0)
    ui.edge:SetHeight(2)
    local caption = ES.Text(f, 10, { 1, 1, 1 })
    caption:SetPoint("TOPLEFT", 20, -10)
    caption:SetText("TRAINER CARD")
    ui.name = ES.Text(f, 26, { 1, 1, 1 })
    ui.name:SetPoint("TOPLEFT", 20, -26)
    ui.title = ES.Text(f, 13, { 1, 0.95, 0.85 })
    ui.title:SetPoint("TOPLEFT", 22, -60)
    ui.champ = ES.Text(f, 14, { 1, 0.84, 0.3 })
    ui.champ:SetPoint("TOPRIGHT", -20, -14)

    -- The character, dressed when in sight.
    ui.model = CreateFrame("PlayerModel", nil, f)
    ui.model:SetSize(230, 300)
    ui.model:SetPoint("TOPLEFT", 16, -96)
    -- The partner stands at the trainer's feet, in front of the model.
    local front = CreateFrame("Frame", nil, f) -- above the model frame, which draws over its parent's textures
    front:SetAllPoints(ui.model)
    front:SetFrameLevel(ui.model:GetFrameLevel() + 2)
    ui.front = front
    ui.partner = front:CreateTexture(nil, "OVERLAY")
    ui.partner:SetSize(120, 120)
    ui.partner:SetPoint("BOTTOMRIGHT", ui.model, "BOTTOMRIGHT", 14, 0)
    ui.partner:Hide()
    ui.line = ES.Text(f, 11, ES.MUTED)
    ui.line:SetPoint("TOP", ui.model, "BOTTOM", 0, -2)
    ui.motto = ES.Text(f, 12, ES.TEXT)
    ui.motto:SetPoint("TOPLEFT", 260, -100)
    ui.motto:SetWidth(560)
    ui.motto:SetJustifyH("LEFT")

    -- Numbers.
    local stats = ES.Card(f, 270, 150, "POKÉDEX")
    stats:SetPoint("TOPLEFT", 260, -130)
    local function stat(y, label)
        local l = ES.Text(stats, 12, ES.MUTED)
        l:SetPoint("TOPLEFT", 14, y)
        l:SetText(label)
        local v = ES.Text(stats, 14, ES.TEXT)
        v:SetPoint("TOPRIGHT", -14, y)
        return v
    end
    ui.seen = stat(-30, "Seen")
    ui.caught = stat(-58, "Caught")
    ui.shinies = stat(-86, "Shiny Pokémon")
    ui.since = stat(-114, "Trainer since")

    local case = ES.Card(f, 290, 150, "BADGES")
    case:SetPoint("TOPLEFT", 540, -130)
    for gym = 1, 8 do
        local b = CreateFrame("Frame", nil, case)
        b:SetSize(28, 28)
        b:SetPoint("TOPLEFT", 14 + ((gym - 1) % 4) * 66, -34 - math.floor((gym - 1) / 4) * 50)
        b.bg = ES.Solid(b, "BACKGROUND", ES.INK, 1)
        b.bg:SetAllPoints()
        b.lines = ES.Border(b, ES.GOLD_DIM, 0.6)
        local n = ES.Text(b, 11, ES.MUTED)
        n:SetPoint("CENTER")
        n:SetText(tostring(gym))
        ui.badges[gym] = b
    end

    -- The showcase: six Pokémon; on your own card a click picks one.
    for i = 1, 6 do
        local slot = CreateFrame("Button", nil, f)
        slot:SetSize(92, 120)
        slot:SetPoint("TOPLEFT", 260 + (i - 1) * 96, -292)
        slot.bg = ES.Solid(slot, "BACKGROUND", ES.PANEL, 0.9)
        slot.bg:SetAllPoints()
        ES.Border(slot, ES.GOLD_DIM)
        slot.model = slot:CreateTexture(nil, "ARTWORK")
        slot.model:SetSize(84, 84)
        slot.model:SetPoint("TOP", 0, -4)
        slot.label = ES.Text(slot, 9, ES.TEXT)
        slot.label:SetPoint("BOTTOM", 0, 6)
        slot.label:SetWidth(88)
        slot:SetScript("OnClick", function()
            if not edit then return end
            picking = i
            ui.pickPage = 0
            paintPicker()
            ui.pick:Show()
        end)
        ui.slots[i] = slot
    end

    -- Your own card: theme, band, title, partner, which way you face, motto, save.
    ui.themeBtn = ES.Button(f, 150, 26, "Theme", function()
        edit.theme = (edit.theme + 1) % #THEMES
        Battlemon.RefreshCard()
    end)
    ui.themeBtn:SetPoint("TOPLEFT", 260, -424)
    ui.styleBtn = ES.Button(f, 150, 26, "Band", function()
        edit.style = (edit.style + 1) % #STYLES
        Battlemon.RefreshCard()
    end)
    ui.styleBtn:SetPoint("TOPLEFT", 418, -424)
    local titleBtn = ES.Button(f, 254, 26, "Change title", function()
        local list, at = card.titles, 1
        for i, t in ipairs(list) do if t == edit.title then at = i end end
        edit.title = list[at % #list + 1] or edit.title
        Battlemon.RefreshCard()
    end)
    titleBtn:SetPoint("TOPLEFT", 576, -424)
    ui.mottoEdit = ES.EditBox(f, 308, 24, "BattlemonCardMotto", "Motto (60 characters)")
    ui.mottoEdit:SetPoint("TOPLEFT", 260, -458)
    ui.mottoEdit:SetMaxLetters(60)
    ui.mottoEdit:SetScript("OnTextChanged", function(self)
        if edit then edit.motto = self:GetText() or "" end
    end)
    ui.partnerBtn = ES.Button(f, 254, 26, "Partner", function()
        picking = 0
        ui.pickPage = 0
        paintPicker()
        ui.pick:Show()
    end)
    ui.partnerBtn:SetPoint("TOPLEFT", 576, -457)
    local saveBtn = ES.Button(f, 254, 26, "Save card", function() save() end, true)
    saveBtn:SetPoint("TOPLEFT", 576, -492)
    local function turn(step)
        edit.facing = ((edit.facing or 0) + step) % 8
        Battlemon.RefreshCard()
    end
    local left = ES.Button(f, 30, 22, "<", function() turn(-1) end)
    left:SetPoint("TOPLEFT", ui.model, "BOTTOMLEFT", 0, -2) -- either side of the level line
    local right = ES.Button(f, 30, 22, ">", function() turn(1) end)
    right:SetPoint("TOPRIGHT", ui.model, "BOTTOMRIGHT", 0, -2)
    left:SetFrameLevel(ui.front:GetFrameLevel() + 1)
    right:SetFrameLevel(ui.front:GetFrameLevel() + 1)
    ui.editors = { ui.themeBtn, ui.styleBtn, titleBtn, ui.mottoEdit, ui.partnerBtn, saveBtn, left, right }

    -- For everyone: put the card in chat, or go back to your own.
    local link = ES.Button(f, 150, 26, "Link in chat", function() Battlemon.LinkCard(card.name) end)
    link:SetPoint("BOTTOMLEFT", 16, 16)
    ui.mine = ES.Button(f, 150, 26, "My card", function() Battlemon.ShowCard(UnitName("player")) end)
    ui.mine:SetPoint("BOTTOMLEFT", 172, 16)
    -- The showcase row shows a Hall of Fame team instead; each press goes back one entry, then to the showcase.
    ui.hofBtn = ES.Button(f, 230, 26, "Hall of Fame", function()
        local n = #(card.hof or {})
        if n == 0 then return end
        ui.hofAt = ((ui.hofAt or 0) + 1) % (n + 1)
        Battlemon.RefreshCard()
    end)
    ui.hofBtn:SetPoint("BOTTOMLEFT", 328, 16)
    ui.hofCaption = ES.Text(f, 10, ES.GOLD)
    ui.hofCaption:SetPoint("BOTTOMLEFT", f, "TOPLEFT", 260, -290)

    -- Showcase picker.
    ui.pick = CreateFrame("Frame", nil, f)
    ui.pick:SetSize(300, 330)
    ui.pick:SetPoint("CENTER", 120, -20)
    ui.pick:SetFrameLevel(f:GetFrameLevel() + 20)
    ui.pick:EnableMouse(true)
    ES.Solid(ui.pick, "BACKGROUND", ES.INK, 0.98):SetAllPoints()
    ES.Border(ui.pick, ES.GOLD)
    ui.pick.rows = {}
    for i = 1, 11 do
        local b = ES.Button(ui.pick, 276, 24, "", function(self)
            if picking == 0 then
                edit.partner = self.ownedId
            else
                edit.showcase[picking] = self.ownedId
            end
            ui.pick:Hide()
            Battlemon.RefreshCard()
        end)
        b:SetPoint("TOP", 0, -10 - (i - 1) * 26)
        b.text:ClearAllPoints()
        b.text:SetPoint("LEFT", 10, 0)
        ui.pick.rows[i] = b
    end
    local more = ES.Button(ui.pick, 130, 22, "More", function()
        ui.pickPage = ((ui.pickPage or 0) + 1) % math.max(1, math.ceil(#(ui.pickRows or {}) / 10))
        paintPicker()
    end)
    more:SetPoint("BOTTOMLEFT", 12, 8)
    local close = ES.Button(ui.pick, 130, 22, "Close", function() ui.pick:Hide() end)
    close:SetPoint("BOTTOMRIGHT", -12, 8)
    ui.pick:Hide()

    f:SetScript("OnShow", function()
        if not card.name then Battlemon.ShowCard(UnitName("player")) end
        Battlemon.RefreshCard()
    end)
    f:Hide()
    return f
end

function Battlemon.ShowCard(name)
    if name and name ~= "" then
        Battlemon.Send("CARD", name)
    end
end

-- Chat carries the card as plain text; every Battlemon client turns it into a link (below), so the server's link
-- checks never see a custom hyperlink.
function Battlemon.LinkCard(name)
    local text = "[Battlemon Card: " .. (name or UnitName("player")) .. "]"
    if ChatEdit_GetActiveWindow and ChatEdit_GetActiveWindow() then
        ChatEdit_GetActiveWindow():Insert(text)
    elseif ChatFrame_OpenChat then
        ChatFrame_OpenChat(text)
    end
end

Battlemon.OnNet("CARD", function(a)
    card = { name = a[2] or "?", race = tonumber(a[3]) or 1, gender = tonumber(a[4]) or 0, class = tonumber(a[5]) or 0,
             level = tonumber(a[6]) or 0, badges = tonumber(a[7]) or 0, seen = tonumber(a[8]) or 0,
             caught = tonumber(a[9]) or 0, shinies = tonumber(a[10]) or 0, since = tonumber(a[11]) or 0,
             theme = tonumber(a[12]) or 0, title = a[13] or "", motto = a[14] or "", style = tonumber(a[15]) or 0,
             facing = tonumber(a[16]) or 0, mons = {}, titles = {}, hof = {}, champion = 0 }
    if ui then ui.hofAt = 0 end
end)

Battlemon.OnNet("CARDMON", function(a)
    card.mons[tonumber(a[2]) or (#card.mons + 1)] = { formId = tonumber(a[3]) or 0, shiny = a[4] == "1",
        level = tonumber(a[5]) or 1, name = a[6] or "?", ownedId = tonumber(a[7]) or 0 }
end)

-- BM CARDCHAMP <times Champion>; CARDHOF <unix time> <formId@level,...> per Hall of Fame entry, newest first.
Battlemon.OnNet("CARDCHAMP", function(a)
    card.champion = tonumber(a[2]) or 0
end)

Battlemon.OnNet("CARDHOF", function(a)
    local entry = { at = tonumber(a[2]) or 0, team = {} }
    for formId, level in string.gmatch(a[3] or "", "(%d+)@(%d+)") do
        local id = tonumber(formId)
        entry.team[#entry.team + 1] = { formId = id, level = tonumber(level),
            name = Battlemon.FormName and Battlemon.FormName(id) or "?" }
    end
    card.hof = card.hof or {}
    card.hof[#card.hof + 1] = entry
end)

-- BM CARDPARTNER <form> <shiny> <level> <name> <owned id>
Battlemon.OnNet("CARDPARTNER", function(a)
    card.partner = { formId = tonumber(a[2]) or 0, shiny = a[3] == "1", level = tonumber(a[4]) or 1, name = a[5] or "?",
                     ownedId = tonumber(a[6]) or 0 }
end)

Battlemon.OnNet("CARDTITLES", function(a)
    card.titles = {}
    for i = 2, #a do card.titles[#card.titles + 1] = a[i] end
end)

Battlemon.OnNet("CARDEND", function(a)
    card.own = a[2] == "1"
    edit = nil
    if card.own then
        edit = { theme = card.theme, title = card.title, motto = card.motto, style = card.style or 0,
                 facing = card.facing or 0, partner = card.partner and card.partner.ownedId or 0, showcase = {} }
        for i = 1, 6 do edit.showcase[i] = card.mons[i] and card.mons[i].ownedId or 0 end
    end
    if Battlemon.OpenPanel then
        Battlemon.OpenPanel("card")
    end
    Battlemon.RefreshCard()
end)

-- [Battlemon Card: Name] in any chat line becomes a link that opens that card.
local CHAT_EVENTS = { "CHAT_MSG_SAY", "CHAT_MSG_YELL", "CHAT_MSG_PARTY", "CHAT_MSG_PARTY_LEADER", "CHAT_MSG_RAID",
    "CHAT_MSG_RAID_LEADER", "CHAT_MSG_GUILD", "CHAT_MSG_OFFICER", "CHAT_MSG_WHISPER", "CHAT_MSG_WHISPER_INFORM",
    "CHAT_MSG_CHANNEL", "CHAT_MSG_BATTLEGROUND", "CHAT_MSG_BATTLEGROUND_LEADER" }
local function linkify(_, _, message, ...)
    if type(message) == "string" and string.find(message, "[Battlemon Card: ", 1, true) then
        message = string.gsub(message, "%[Battlemon Card: ([^%]|]+)%]",
            "|cffe8c46b|Hbmcard:%1|h[Battlemon Card: %1]|h|r")
        return false, message, ...
    end
    return false
end
Battlemon.CardChatFilter = linkify
-- A bmcard: link opens that card; true when it was one.
function Battlemon.HandleCardLink(link)
    if type(link) == "string" and string.sub(link, 1, 7) == "bmcard:" then
        Battlemon.ShowCard(string.sub(link, 8))
        return true
    end
    return false
end
if ChatFrame_AddMessageEventFilter then
    for _, event in ipairs(CHAT_EVENTS) do
        ChatFrame_AddMessageEventFilter(event, linkify)
    end
end
if SetItemRef then
    local original = SetItemRef
    SetItemRef = function(link, text, button, ...)
        if Battlemon.HandleCardLink(link) then
            return
        end
        return original(link, text, button, ...)
    end
end

-- A player's portrait menu (target, party, raid, chat names): Battlemon > Trainer Card / Trade / Battle.
if UnitPopupButtons and UnitPopupMenus then
    UnitPopupButtons["BATTLEMON"] = { text = "Battlemon", dist = 0, nested = 1 }
    UnitPopupButtons["BATTLEMON_CARD"] = { text = "Trainer Card", dist = 0 }
    UnitPopupButtons["BATTLEMON_TRADE"] = { text = "Trade", dist = 0 }
    UnitPopupButtons["BATTLEMON_BATTLE"] = { text = "Battle", dist = 0 }
    UnitPopupMenus["BATTLEMON"] = { "BATTLEMON_CARD", "BATTLEMON_TRADE", "BATTLEMON_BATTLE" }
    UnitPopupButtons["BATTLEMON_SELF"] = { text = "Battlemon", dist = 0, nested = 1 }
    UnitPopupMenus["BATTLEMON_SELF"] = { "BATTLEMON_CARD" }
    local function add(menu, entry)
        local list = UnitPopupMenus[menu]
        if not list then return end
        for i, v in ipairs(list) do
            if v == entry then return end
            if v == "CANCEL" then table.insert(list, i, entry); return end
        end
        table.insert(list, entry)
    end
    for _, menu in ipairs({ "PLAYER", "PARTY", "RAID_PLAYER", "FRIEND", "TARGET" }) do
        add(menu, "BATTLEMON")
    end
    add("SELF", "BATTLEMON_SELF")
    if hooksecurefunc then
        hooksecurefunc("UnitPopup_OnClick", function(self)
            local value = self and self.value
            if value ~= "BATTLEMON_CARD" and value ~= "BATTLEMON_TRADE" and value ~= "BATTLEMON_BATTLE" then return end
            local menu = UIDROPDOWNMENU_INIT_MENU or {}
            local name = menu.name or (menu.unit and UnitName(menu.unit))
            if not name then return end
            if value == "BATTLEMON_CARD" then
                Battlemon.ShowCard(name)
            elseif value == "BATTLEMON_TRADE" and Battlemon.StartTrade then
                Battlemon.StartTrade(name)
            elseif value == "BATTLEMON_BATTLE" and BattlemonBattles and BattlemonBattles.Send then
                BattlemonBattles.Send("CHALLENGETO\t" .. name)
            end
        end)
    end
end

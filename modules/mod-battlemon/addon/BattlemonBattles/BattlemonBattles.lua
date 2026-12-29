BattlemonBattles = BattlemonBattles or {}
local PB = BattlemonBattles
local BM = Battlemon
local UI_FONT = "Fonts\\ARIALN.TTF"
local art = "Interface\\AddOns\\BattlemonBattles\\Textures\\"
local mode = "classic" -- Wait for server capability negotiation; old servers stay usable.
local enabled = false
local state = { active = false, kind = "WILD", team = {}, phase = "CHOOSE", revision = 0,
    doubles = false, need = 0, cur = 1, chosen = {}, mtgt = {}, field = "" }
PB.state = state
local ui
local lobby
local invite
local hidden = {}
local owned = {} -- this addon's own anonymous frames on UIParent: the battle UI sweep leaves them alone
local busy = false
local busyAt = 0
local playback = false

local function send(command)
    if BM.Off() then return end
    local me = UnitName("player")
    if me then SendAddonMessage("BMB", command, "WHISPER", me) end
end
PB.Send = send

local function printMessage(text)
    BM.Print(text)
end

local function split(text)
    local parts = {}
    for value in string.gmatch((text or "") .. "\t", "([^\t]*)\t") do
        parts[#parts + 1] = value
    end
    return parts
end

local function text(parent, size, x, y, anchor)
    local label = parent:CreateFontString(nil, "OVERLAY", size or "GameFontNormal")
    label:SetFont(UI_FONT, size == "GameFontNormalLarge" and 17 or size == "GameFontHighlightSmall" and 12 or 14)
    label:SetTextColor(0.88, 0.86, 0.80); label:SetShadowOffset(1, -1); label:SetShadowColor(0, 0, 0, 0.8)
    label:SetPoint(anchor or "TOPLEFT", parent, anchor or "TOPLEFT", x or 0, y or 0)
    return label
end

local moveSkins = {}
for name in string.gmatch("NORMAL FIGHTING FLYING POISON GROUND ROCK BUG GHOST STEEL FIRE WATER GRASS ELECTRIC PSYCHIC ICE DRAGON DARK FAIRY", "%S+") do
    moveSkins[name] = true
end

-- The Esteria house palette (Battlemon's Core/Style.lua), copied so this addon draws the same without loading it.
local GOLD, GOLD_DIM, INK = {0.91, 0.77, 0.42}, {0.54, 0.43, 0.18}, {0.03, 0.04, 0.055}

local commands = {
    action = {0.88, 0.86, 0.80},
    pokemon = {0.46, 0.80, 0.50},
    bag = {0.95, 0.74, 0.32},
    run = {0.50, 0.68, 0.98},
}

local function hoverButton(b, hover)
    if commands[b.pbSkin] then
        local c = commands[b.pbSkin]
        local lift = hover and b.pbEnabled ~= false and 0.08 or 0
        b:SetBackdropColor(math.min(1, c[1] + lift), math.min(1, c[2] + lift), math.min(1, c[3] + lift), 1)
        local edge = hover and b.pbEnabled ~= false and GOLD or GOLD_DIM
        b:SetBackdropBorderColor(edge[1], edge[2], edge[3], 1)
    else
        local variant = hover and b.pbEnabled ~= false and "_hover.tga" or "_normal.tga"
        b:SetNormalTexture(art .. "Buttons\\" .. b.pbSkin .. variant)
    end
end

local function skinButton(b, kind)
    kind = kind or "action"
    if b.pbSkin == kind then return end
    b.pbSkin = kind
    -- Opaque highlight textures paint over labels; swap the underlying art instead.
    b:SetHighlightTexture("")
    if commands[kind] then
        b:SetNormalTexture(""); b:SetPushedTexture(""); b:SetDisabledTexture("")
        b:SetBackdrop({bgFile = "Interface\\Buttons\\WHITE8X8",
            edgeFile = "Interface\\Buttons\\WHITE8X8", edgeSize = 2,
            insets = {left = 2, right = 2, top = 2, bottom = 2}})
    else
        b:SetBackdrop(nil)
        local path = art .. "Buttons\\" .. kind
        b:SetPushedTexture(path .. "_hover.tga")
        b:SetDisabledTexture(path .. "_normal.tga")
        local disabled = b:GetDisabledTexture()
        if disabled then disabled:SetDesaturated(true); disabled:SetVertexColor(0.85, 0.85, 0.85, 1) end
    end
    hoverButton(b, false)
end

local function button(parent, caption, width, height, x, y, callback, anchor)
    local b = CreateFrame("Button", nil, parent)
    b:EnableMouse(true); b:RegisterForClicks("LeftButtonUp")
    b:SetFrameLevel(parent:GetFrameLevel() + 1)
    b:SetNormalFontObject(GameFontHighlight); b:SetHighlightFontObject(GameFontHighlight)
    b:SetDisabledFontObject(GameFontDisable)
    skinButton(b)
    b:SetWidth(width); b:SetHeight(height)
    b:SetPoint(anchor or "TOPLEFT", parent, anchor or "TOPLEFT", x, y)
    b:SetText(caption); b:SetScript("OnClick", callback)
    local native = b:GetFontString()
    if native then native:SetText(""); native:Hide() end
    local label = b:CreateFontString(nil, "OVERLAY")
    label:SetFont(UI_FONT, height >= 42 and 16 or 13)
    label:SetTextColor(0.07, 0.11, 0.17)
    label:SetText(caption)
    -- Never refill the native caption: WoW's state transitions restore its alpha.
    -- Only the custom label owns visible text, including disabled/hover states.
    b.pbCaption = caption
    b.SetText = function(self, value) self.pbCaption = value; label:SetText(value) end
    b.GetText = function(self) return self.pbCaption end
    b.GetFontString = function() return label end
    b:SetScript("OnEnter", function(self) hoverButton(self, true) end)
    b:SetScript("OnLeave", function(self) hoverButton(self, false) end)
    if label then
        label:SetDrawLayer("OVERLAY")
        label:SetShadowOffset(0, 0)
        -- A non-wrapping button FontString truncates at the explicit newline too.
        -- Reserve the full inner height for move name + type/PP (and party name + HP).
        label:ClearAllPoints(); label:SetPoint("CENTER", b, "CENTER", 0, 0)
        label:SetWidth(width - (width >= 160 and 52 or 16)); label:SetHeight(height - 10)
        label:SetWordWrap(true); label:SetJustifyH("CENTER"); label:SetJustifyV("MIDDLE")
    end
    return b
end

local function setEnabled(b, value)
    -- Calling Enable on every render tick can reset a button while it is pressed.
    if b.pbEnabled == value then return end
    b.pbEnabled = value
    if value then b:Enable() else b:Disable() end
    hoverButton(b, false)
    local label = b:GetFontString()
    if label then label:SetTextColor(value and 0.07 or 0.30, value and 0.11 or 0.34, value and 0.17 or 0.39) end
end

-- Ink with a 1px dim-gold edge and a gold rule across the top, the look of every Battlemon page.
local function panel(parent, width, height)
    local f = CreateFrame("Frame", nil, parent)
    f:SetWidth(width); f:SetHeight(height)
    f:SetBackdrop({bgFile = "Interface\\Buttons\\WHITE8X8", edgeFile = "Interface\\Buttons\\WHITE8X8",
        edgeSize = 1, insets = {left = 1, right = 1, top = 1, bottom = 1}})
    f:SetBackdropColor(INK[1], INK[2], INK[3], 0.94)
    f:SetBackdropBorderColor(GOLD_DIM[1], GOLD_DIM[2], GOLD_DIM[3], 1)
    local rule = f:CreateTexture(nil, "ARTWORK")
    rule:SetTexture(GOLD[1], GOLD[2], GOLD[3], 0.8)
    rule:SetPoint("TOPLEFT", f, "TOPLEFT", 1, -1); rule:SetPoint("TOPRIGHT", f, "TOPRIGHT", -1, -1)
    rule:SetHeight(2)
    return f
end

local function hpColor(ratio)
    if ratio > 0.5 then return 0.28, 0.82, 0.41 end
    if ratio > 0.2 then return 0.91, 0.78, 0.19 end
    return 0.91, 0.28, 0.25
end

-- Eases a top-bar health meter toward the battler's real HP and flashes it pale for a moment when it drops,
-- so a hit reads even when the world creatures are off screen. Refresh runs every frame, so this is cheap.
local function paintHealth(bar, hp, maxhp)
    local now = GetTime()
    local dt = math.min(0.1, now - (bar.at or now))
    bar.at = now
    if bar.max ~= maxhp or not bar.shown then bar.shown = hp; bar.max = maxhp end
    if hp < (bar.target or hp) then bar.flashUntil = now + 0.35 end
    bar.target = hp
    bar.shown = bar.shown + (hp - bar.shown) * math.min(1, dt * 6)
    if math.abs(hp - bar.shown) < 0.5 then bar.shown = hp end
    bar.health:SetMinMaxValues(0, maxhp); bar.health:SetValue(bar.shown)
    if bar.flashUntil and now < bar.flashUntil then
        bar.health:SetStatusBarColor(1, 0.95, 0.85)
    else
        bar.health:SetStatusBarColor(hpColor(bar.shown / maxhp))
    end
end

-- The battler's model beside its name, when the Battlemon addon can draw one; set only when the battler changes.
local RAID_ACCENT = {0.45, 0.85, 1.00}

local function titleCase(name)
    name = tostring(name or "")
    return name:sub(1, 1):upper() .. name:sub(2):lower()
end

-- The form's catalog row, its species and its model sprite (the client's own data; the server sends the form id).
local function formInfo(formId)
    local form = BM.Forms and BM.Forms[formId]
    local species = form and BM.Species and BM.Species[form.species_id]
    local sprite = BM.FormSprite and BM.FormSprite(formId) or ""
    return form, species, sprite
end

local function setPill(pill, typeName)
    pill:SetType(typeName)
    if typeName and typeName ~= "" then pill.text:SetText(titleCase(typeName)) end
end

-- A name in its width: a step smaller at a time instead of cut off with dots.
local function fitText(fs, value, size, minimum)
    fs:SetText(value)
    for s = size, minimum, -1 do
        fs:SetFont(BM.ES.FONT, s, "")
        local width = fs:GetStringWidth()
        if type(width) ~= "number" or width <= (fs:GetWidth() or 0) then break end
    end
end

local function setModel(texture, formId, shiny)
    local _, _, sprite = formInfo(formId)
    if texture.bmKey == (sprite .. (shiny and "*" or "")) then return end
    texture.bmKey = sprite .. (shiny and "*" or "")
    if sprite ~= "" and BM.SetPokemonTexture and BM.SetPokemonTexture(texture, "Front", sprite, shiny) then
        texture:Show()
    else
        texture:Hide()
    end
end

-- What a party member's best attack does to the boss (x100 from the server): words and a colour.
local function matchup(eff)
    local ES = BM.ES
    if not eff or eff <= 0 then return "No attack", ES.BAD end
    if eff >= 400 then return "Super x4", ES.GOOD end
    if eff >= 200 then return "Super x2", ES.GOOD end
    if eff < 100 then return "Resisted", ES.BAD end
    return "Neutral", ES.MUTED
end

local function paintPortrait(bar, battler)
    if not bar.portrait or not BM.SetPokemonTexture then return end
    local key = battler.sprite and (battler.sprite .. (battler.shiny and "*" or "")) or nil
    if key == bar.portraitKey then return end
    bar.portraitKey = key
    if key and BM.SetPokemonTexture(bar.portrait, "Front", battler.sprite, battler.shiny) then
        bar.portrait:Show()
    else
        bar.portrait:Hide()
    end
end

-- The catch toast: a small card that slides down under the top of the screen and follows a throw from the ball
-- leaving your hand, through each wobble (three pips), to the catch or the escape; encounters announce on it too.
-- Independent of the battle HUD, so a result survives END. Replaces a 650px text banner.
local toast
local TOAST_ACCENT = {throw = GOLD, caught = {0.42, 0.92, 0.52}, free = {1, 0.56, 0.32}, appear = {0.50, 0.68, 0.98}}
-- The Pixelmon item art of a ball, by its display name.
local function ballIcon(ballName)
    local icon = BM.ItemIcon or function(internal) return "Interface\\Icons\\BM_" .. internal end
    for internal, def in pairs(BM.Items or {}) do
        if def.name == ballName then return icon(internal) end
    end
    return icon("POKEBALL")
end

-- A Pokemon's model by the name a message gives ("SHINY Pikachu", "Wooper (01)"): one in this battle first, else
-- the first form of that name in the catalog. Returns sprite, shiny.
local spriteByName
local function pokemonSprite(name)
    if not name then return nil end
    local shiny = string.sub(name, 1, 6) == "SHINY "
    if shiny then name = string.sub(name, 7) end
    for _, b in ipairs({state.enemy or false, state.enemy2 or false, state.player or false, state.player2 or false}) do
        if b and b.name == name and b.sprite then return b.sprite, shiny or b.shiny end
    end
    if not spriteByName and BM.Forms and BM.FormName and BM.FormSprite then
        spriteByName = {}
        for id in pairs(BM.Forms) do
            local formName = BM.FormName(id)
            if formName and not spriteByName[formName] then spriteByName[formName] = BM.FormSprite(id) end
        end
    end
    local sprite = spriteByName and spriteByName[name]
    return sprite ~= "" and sprite or nil, shiny
end

local function buildToast()
    local t = CreateFrame("Frame", nil, UIParent)
    t:SetWidth(300); t:SetHeight(56)
    t:SetFrameStrata("FULLSCREEN_DIALOG"); t:EnableMouse(false)
    t:SetBackdrop({bgFile = "Interface\\Buttons\\WHITE8X8", edgeFile = "Interface\\Buttons\\WHITE8X8",
        edgeSize = 1, insets = {left = 1, right = 1, top = 1, bottom = 1}})
    t:SetBackdropColor(INK[1], INK[2], INK[3], 0.92)
    t.glow = t:CreateTexture(nil, "BORDER")
    t.glow:SetPoint("TOPLEFT", 1, -1); t.glow:SetPoint("BOTTOMRIGHT", -1, 1)
    t.glow:SetTexture("Interface\\Buttons\\WHITE8X8")
    t.stripe = t:CreateTexture(nil, "ARTWORK")
    t.stripe:SetPoint("TOPLEFT", 1, -1); t.stripe:SetPoint("BOTTOMLEFT", 1, 1); t.stripe:SetWidth(3)
    -- The Pokemon's model (or, with none known, the ball's art), and the ball as a badge on its corner.
    t.icon = t:CreateTexture(nil, "ARTWORK")
    t.icon:SetWidth(40); t.icon:SetHeight(40); t.icon:SetPoint("LEFT", 10, 0)
    t.badge = t:CreateTexture(nil, "OVERLAY")
    t.badge:SetWidth(18); t.badge:SetHeight(18); t.badge:SetPoint("BOTTOMRIGHT", t.icon, "BOTTOMRIGHT", 4, -4)
    t.title = t:CreateFontString(nil, "OVERLAY")
    t.title:SetFont(UI_FONT, 16, ""); t.title:SetShadowOffset(1, -1)
    t.title:SetPoint("TOPLEFT", t.icon, "TOPRIGHT", 12, 1); t.title:SetWidth(190); t.title:SetJustifyH("LEFT")
    t.sub = t:CreateFontString(nil, "OVERLAY")
    t.sub:SetFont(UI_FONT, 12, ""); t.sub:SetTextColor(0.72, 0.74, 0.78)
    t.sub:SetPoint("BOTTOMLEFT", t.icon, "BOTTOMRIGHT", 12, 0); t.sub:SetWidth(190); t.sub:SetJustifyH("LEFT")
    t.pips = {}
    for i = 1, 3 do
        local pip = t:CreateTexture(nil, "OVERLAY")
        pip:SetTexture("Interface\\Buttons\\WHITE8X8")
        pip:SetWidth(8); pip:SetHeight(8)
        pip:SetPoint("RIGHT", t, "RIGHT", -14 - (3 - i) * 13, 0)
        t.pips[i] = pip
    end
    -- Slides 14px down and fades in over 0.2s, holds, fades out over 0.4s.
    t:SetScript("OnUpdate", function(self)
        local now = GetTime()
        local into = math.min(1, (now - self.shownAt) / 0.2)
        local out = self.expires and math.max(0, math.min(1, (self.expires - now) / 0.4)) or 1
        if self.expires and now >= self.expires then self:Hide(); return end
        local ease = 1 - (1 - into) * (1 - into)
        self:ClearAllPoints(); self:SetPoint("TOP", UIParent, "TOP", 0, -136 - 14 * ease)
        self:SetAlpha(ease * out)
    end)
    t:Hide()
    PB.toast = t; owned[t] = true
    return t
end

local function setToastArt(pokemon, ball)
    local sprite, shiny = pokemonSprite(pokemon)
    if sprite and BM.SetPokemonTexture and BM.SetPokemonTexture(toast.icon, "Front", sprite, shiny) then
        if ball then toast.badge:SetTexture(ball); toast.badge:Show() else toast.badge:Hide() end
        return
    end
    if toast.icon.battlemonModel then toast.icon.battlemonModel:Hide() end
    toast.icon.battlemonModelPath = nil
    toast.icon:SetTexture(ball or ballIcon(""))
    toast.badge:Hide()
end

-- kind: throw | caught | free | appear. pokemon: whose model to show (by name). ball: the thrown ball's art.
-- pips: how many wobbles to light (nil hides them). hold: seconds on screen (nil: until the next line, at most 8).
local function showToast(kind, title, sub, pokemon, ball, pips, hold)
    if BM.GetOption and not BM.GetOption("toasts") then return end
    toast = toast or buildToast()
    local c = TOAST_ACCENT[kind] or GOLD
    if not toast:IsShown() then toast.shownAt = GetTime() end
    toast.stripe:SetTexture(c[1], c[2], c[3], 1)
    toast.glow:SetGradientAlpha("HORIZONTAL", c[1], c[2], c[3], 0.22, c[1], c[2], c[3], 0)
    toast:SetBackdropBorderColor(c[1] * 0.6, c[2] * 0.6, c[3] * 0.6, 1)
    toast.title:SetTextColor(c[1], c[2], c[3])
    toast.title:SetText(title); toast.sub:SetText(sub or "")
    setToastArt(pokemon, ball)
    for i, pip in ipairs(toast.pips) do
        if pips then
            pip:Show()
            if i <= pips then pip:SetVertexColor(c[1], c[2], c[3], 1) else pip:SetVertexColor(0.25, 0.27, 0.32, 1) end
        else
            pip:Hide()
        end
    end
    toast.expires = hold and (GetTime() + hold) or (GetTime() + 8) -- a stalled throw still clears itself
    toast:Show()
end

local throwing = {wobbles = 0, critical = false}
local function captureResult(message)
    local ball = string.match(message, "^You threw an? (.+)!$")
    if ball then
        -- Out in the world the target is the Pokemon; in a battle, the foe.
        local target = UnitExists and UnitExists("target") and UnitName("target") or nil
        throwing.wobbles, throwing.critical, throwing.icon = 0, false, ballIcon(ball)
        throwing.pokemon = state.active and state.enemy and state.enemy.name or target
        showToast("throw", "Throwing " .. ball .. "...", "Come on...", throwing.pokemon, throwing.icon, 0)
        return
    end
    if message == "Critical capture!" then
        throwing.critical = true
        showToast("throw", "Critical capture!", "The ball snaps shut...", throwing.pokemon, throwing.icon, 0)
        return
    end
    if string.match(message, "^Wobble") then
        local _, n = string.gsub(string.lower(message), "wobble", "")
        throwing.wobbles = math.min(3, n)
        showToast("throw", throwing.critical and "Critical capture!" or "Wobble...", "Hold on...", throwing.pokemon,
            throwing.icon, throwing.wobbles)
        return
    end
    if message == "Aww! It appeared to be caught!" or message == "Aargh! Almost had it!"
            or message == "Gah! It was so close, too!" then
        showToast("free", "So close!", message, throwing.pokemon, throwing.icon, throwing.wobbles)
        return
    end
    local caught = string.match(message, "^Gotcha! (.+) was caught!$")
    if caught then
        showToast("caught", "Gotcha!", caught .. " was caught!", caught, throwing.icon, 3, 3.5)
        return
    end
    local escaped = string.match(message, "^Oh no! The wild (.+) broke free!$")
    if escaped then
        showToast("free", escaped .. " broke free!", "It's ready to fight.", escaped, throwing.icon, throwing.wobbles,
            2.6)
        return
    end
    local shiny = string.match(message, "^A wild SHINY (.+) appeared!$")
    local wild = shiny or string.match(message, "^A wild (.+) appeared!$")
    if wild then
        throwing.icon = nil
        -- "A wild X and a wild Y appeared!" shows X.
        local first = string.match(wild, "^(.-) and a wild ") or wild
        showToast("appear", shiny and "A shiny appeared!" or "Wild encounter!",
            shiny and ("* " .. wild) or ("A wild " .. wild), (shiny and "SHINY " or "") .. first, nil, nil, 2.6)
    end
end

local function log(message)
    if ui and ui.log then ui.log:AddMessage(message, 0.88, 0.92, 0.97) end
end

-- The last Battlemon lines said outside a battle (a throw, its wobbles, "it noticed you"), so the battle log opens
-- with how the fight began instead of starting at "A wild X appeared!".
local recent = {}
local RECENT_SECONDS, RECENT_MAX = 30, 12
local function remember(line)
    recent[#recent + 1] = {at = GetTime(), text = line}
    if #recent > RECENT_MAX then table.remove(recent, 1) end
end

-- What stays on screen during a battle: the minimap, the quest tracker, tooltips, popups, error text, menus and
-- Battlemon's own frames. The chat is moved beside the command deck rather than hidden. Everything else showing
-- straight off UIParent (unit frames, action bars, micro menu, bag button, XP and Dream Path bars, whichever addon
-- drew them) is hidden for the fight and shown again after it.
local KEEP = {MinimapCluster = true, Minimap = true, WatchFrame = true, UIErrorsFrame = true, WorldMapFrame = true,
    GeneralDockManager = true, RaidWarningFrame = true, RaidBossEmoteFrame = true, UIParent = true}
local function keep(frame)
    if owned[frame] then return true end
    local name = frame.GetName and frame:GetName()
    if not name then return false end
    return KEEP[name] or string.find(name, "^ChatFrame") or string.find(name, "^StaticPopup")
        or string.find(name, "Tooltip") or string.find(name, "^DropDownList") or string.find(name, "^Battlemon") ~= nil
end

-- Protected frames cannot be shown or hidden in combat, so there they only fade; the rest wait for combat to end.
local pendingShow = {}
local function hideFrame(frame)
    if frame:IsProtected() and InCombatLockdown() then
        hidden[frame] = {alpha = frame:GetAlpha()}; frame:SetAlpha(0)
    else
        hidden[frame] = true; frame:Hide()
    end
end

local function hideWorldUI()
    for _, frame in ipairs({UIParent:GetChildren()}) do
        if frame:IsShown() and not keep(frame) and not hidden[frame] then hideFrame(frame) end
    end
end

-- The real chat (every docked tab, the edit box, scrolling, links) moves into a slot beside the deck; floating
-- windows hide. All of it goes back afterwards, and before a logout, so the client never saves the battle layout.
local chatSaved
local function moveChat()
    local chat = ChatFrame1
    if chatSaved or not chat or not ui then return end
    chatSaved = {points = {}, width = chat:GetWidth(), height = chat:GetHeight(), floats = {}}
    for i = 1, chat:GetNumPoints() do chatSaved.points[i] = {chat:GetPoint(i)} end
    for i = 2, (NUM_CHAT_WINDOWS or 10) do
        local frame, tab = _G["ChatFrame" .. i], _G["ChatFrame" .. i .. "Tab"]
        if frame and frame:IsShown() and not frame.isDocked then
            chatSaved.floats[#chatSaved.floats + 1] = {frame, tab}
            frame:Hide(); if tab then tab:Hide() end
        end
    end
    -- The scroll and menu buttons hang off the chat's left edge, where they showed behind the deck. The mouse wheel
    -- still scrolls, and clicking a tab still opens its menu.
    -- Every one is held hidden for the battle (the chat re-shows its jump-to-bottom button when you scroll up), then
    -- put back as it was.
    chatSaved.buttons = {}
    local function hideButton(name)
        local b = _G[name]
        if b then chatSaved.buttons[#chatSaved.buttons + 1] = {b, b:IsShown()}; b:Hide() end
    end
    for i = 1, (NUM_CHAT_WINDOWS or 10) do
        for _, part in ipairs({"UpButton", "DownButton", "BottomButton", "ButtonFrame"}) do
            hideButton("ChatFrame" .. i .. part)
        end
    end
    hideButton("ChatFrameMenuButton"); hideButton("FriendsMicroButton"); hideButton("ChatFrameChannelButton")
    -- The slot: right of the deck, its bottom high enough for the edit box under it, the tabs above its top.
    local deckHeight = ui.bottom:GetHeight() * ui.scale
    chat:ClearAllPoints()
    chat:SetPoint("BOTTOMLEFT", ui.bottom, "BOTTOMRIGHT", 12, 34)
    chat:SetWidth(330); chat:SetHeight(math.max(60, deckHeight - 34 - 26))
    ui.chatBack:Show()
end

local function restoreChat()
    local chat = ChatFrame1
    if not chatSaved or not chat then return end
    chat:ClearAllPoints()
    for _, point in ipairs(chatSaved.points) do chat:SetPoint(unpack(point)) end
    chat:SetWidth(chatSaved.width); chat:SetHeight(chatSaved.height)
    for _, pair in ipairs(chatSaved.floats) do
        pair[1]:Show(); if pair[2] then pair[2]:Show() end
    end
    for _, pair in ipairs(chatSaved.buttons or {}) do
        if pair[2] then pair[1]:Show() end
    end
    chatSaved = nil
    if ui then ui.chatBack:Hide() end
end

local function restoreWorldUI()
    restoreChat()
    for frame, how in pairs(hidden) do
        if type(how) == "table" then
            frame:SetAlpha(how.alpha or 1)
        elseif frame:IsProtected() and InCombatLockdown() then
            pendingShow[frame] = true
        else
            frame:Show()
        end
    end
    hidden = {}
end

local uiEvents = CreateFrame("Frame")
uiEvents:RegisterEvent("PLAYER_REGEN_ENABLED"); uiEvents:RegisterEvent("PLAYER_LEAVING_WORLD")
uiEvents:SetScript("OnEvent", function(_, event)
    if event == "PLAYER_LEAVING_WORLD" then
        restoreChat()
        return
    end
    for frame in pairs(pendingShow) do frame:Show() end
    pendingShow = {}
end)

local function blocked()
    return not state.active or busy or playback or state.phase == "WAIT"
end

-- Double battles: which of the player's two positions (1 or 2) still owe an action, and whose moves are on show.
local function needs(pos)
    return math.floor((state.need or 0) / (2 ^ (pos - 1))) % 2 == 1
end

local function actor()
    return (state.doubles and state.kind == "DUEL" and state.cur == 2) and state.player2 or state.player
end

-- MEGA: the Pokemon choosing holds a Mega Stone, the trainer carries a Mega Ring (the Key Stone) and this side has
-- not Mega Evolved yet. The server checks it all again (the stone must be that species' own).
local function megaReady()
    local b = actor()
    local owned = b and (b.ownedId or 0) > 0 and BM.state and BM.state.owned and BM.state.owned[b.ownedId]
    local item = owned and owned.held and BM.Items and BM.Items[owned.held]
    return item ~= nil and string.find(item.flags or "", "MegaStone", 1, true) ~= nil and not state.megaUsed
        and ((BM.state.bag or {}).MEGARING or 0) > 0
end
PB.MegaReady = megaReady

local function sendChosen(pos, choice)
    send("DACTION\t" .. state.revision .. "\t" .. pos .. "\t" .. choice.kind .. "\t" .. tostring(choice.index)
        .. "\t" .. tostring(choice.target) .. (choice.item and ("\t" .. choice.item) or ""))
end

-- item: the bag item of an ITEM or BALL choice.
local function act(kind, index, target, item)
    if blocked() then return end
    if state.phase == "SHIFT" and kind ~= "SWITCH" then return end -- a Shift offer takes a switch or Keep only
    if kind == "STRUGGLE" then index = 0 end
    local mega = kind == "MOVE" and state.mega and megaReady()
    if mega then state.megaUsed = true end
    state.mega = false
    if mega and state.kind == "DUEL" then kind = "MEGAMOVE" end
    if state.doubles and state.kind == "DUEL" then
        local choice = {kind = kind, index = index or 0, target = target or -1, item = item}
        if state.phase == "SWITCH" then
            sendChosen(state.cur or 1, choice) -- a replacement is answered one position at a time
        else
            state.chosen[state.cur] = choice
            for p = state.cur + 1, 2 do
                if needs(p) and not state.chosen[p] then state.cur = p; PB.Refresh(); return end
            end
            for p = 1, 2 do
                if state.chosen[p] then sendChosen(p, state.chosen[p]) end
            end
        end
    elseif state.kind == "DUEL" then
        send("ACTION\t" .. state.revision .. "\t" .. kind .. "\t" .. tostring(index or 0)
            .. (item and ("\t" .. item) or ""))
    else
        BM.Send(kind, tostring(index or "") .. (mega and " MEGA" or ""))
    end
    -- A replacement is on its way: the switch list stays shut until the server asks again (a refused pick, another
    -- faint). Without this, the "Go, X!" line cleared busy while the phase still read SWITCH and reopened it.
    if kind == "SWITCH" and state.phase == "SWITCH" then state.switchSent = true end
    busy = true; busyAt = GetTime()
    PB.Refresh()
end

-- The cut into and out of a battle: the screen dims while two black bars with gold edges close in from the top and
-- bottom and open again, over about half a second. Click-through; it never blocks the HUD.
local curtain
local function playCurtain()
    if BM.GetOption and not BM.GetOption("transition") then return end
    if not curtain then
        curtain = CreateFrame("Frame", nil, UIParent)
        curtain:SetAllPoints(UIParent); curtain:SetFrameStrata("FULLSCREEN"); curtain:EnableMouse(false)
        curtain.dim = curtain:CreateTexture(nil, "BACKGROUND")
        curtain.dim:SetAllPoints(); curtain.dim:SetTexture(0, 0, 0, 1)
        local function bar(edge)
            local b = curtain:CreateTexture(nil, "ARTWORK")
            b:SetTexture(0, 0, 0, 1); b:SetPoint(edge .. "LEFT"); b:SetPoint(edge .. "RIGHT")
            local line = curtain:CreateTexture(nil, "OVERLAY")
            line:SetTexture(GOLD[1], GOLD[2], GOLD[3], 0.85); line:SetHeight(2)
            local inner = edge == "TOP" and "BOTTOM" or "TOP"
            line:SetPoint(edge .. "LEFT", b, inner .. "LEFT"); line:SetPoint(edge .. "RIGHT", b, inner .. "RIGHT")
            return b
        end
        curtain.top, curtain.bottom = bar("TOP"), bar("BOTTOM")
        curtain:SetScript("OnUpdate", function(self)
            local p = (GetTime() - self.startAt) / 0.55
            if p >= 1 then self:Hide(); return end
            local swell = math.sin(math.pi * p)
            local h = math.max(1, (UIParent:GetHeight() or 768) * 0.17 * swell)
            self.top:SetHeight(h); self.bottom:SetHeight(h)
            self.dim:SetAlpha(0.5 * swell)
        end)
        PB.curtain = curtain; owned[curtain] = true
    end
    curtain.startAt = GetTime()
    curtain:Show()
end

local function finish(result)
    if state.active then playCurtain() end
    state.active = false; BM.battleActive = nil; busy = false
    state.phase = "DONE"; playback = false
    if BM.BattleMusic then BM.BattleMusic.Stop() end
    restoreWorldUI()
    if ui then ui.root:Hide() end
    log(result == "WIN" and "Victory!" or result == "LOSE" and "Defeat." or result == "RUN" and "Battle ended." or "Draw.")
    PB.Refresh()
end

-- As in the games: you may run from wild Pokemon (the server rolls the escape), never from a trainer or a player.
-- A raid may be left (the others fight on).
local function canRun()
    return state.kind ~= "DUEL" or state.opponent == "Wild Pokemon" or state.raid
end

local function standingShiny()
    for _, b in ipairs({state.enemy or false, state.enemy2 or false}) do
        if b and b.shiny and (b.hp or 0) > 0 then return b end
    end
end

local function endBattle()
    if not state.active then
        if ui then ui.root:Hide() end
        return
    end
    if not canRun() then
        printMessage("There's no running from this battle!"); log("There's no running from this battle!")
        return
    end
    local shiny = standingShiny()
    if state.raid then
        StaticPopup_Show("BATTLEMON_BATTLES_LEAVE_RAID")
    elseif shiny then
        StaticPopup_Show("BATTLEMON_BATTLES_RUN_SHINY", shiny.name or "Pokemon")
    else
        StaticPopup_Show("BATTLEMON_BATTLES_FORFEIT")
    end
end

local function run()
    if state.kind == "DUEL" then send("FORFEIT") else BM.Send("RUN") end
end

StaticPopupDialogs["BATTLEMON_BATTLES_FORFEIT"] = {
    text = "Run from this battle?", button1 = "Run", button2 = "Stay",
    timeout = 0, whileDead = true, hideOnEscape = true, OnAccept = run,
}

StaticPopupDialogs["BATTLEMON_BATTLES_LEAVE_RAID"] = {
    text = "Leave the raid? You can't rejoin this battle.", button1 = "Leave", button2 = "Stay",
    timeout = 0, whileDead = true, hideOnEscape = true, OnAccept = run,
}

StaticPopupDialogs["BATTLEMON_BATTLES_RUN_SHINY"] = {
    text = "About to run from a shiny %s, are you sure?", button1 = "Run", button2 = "Stay",
    timeout = 0, whileDead = true, hideOnEscape = true, showAlert = true, OnAccept = run,
}

local function drawChoices()
    local d = ui.choices
    d.title:SetText(d.caption)
    local pages = math.max(1, math.ceil(#d.entries / d.pageSize))
    d.page = math.min(d.page, pages)
    for i, b in ipairs(d.rows) do
        local entry = i <= d.pageSize and d.entries[(d.page - 1) * d.pageSize + i] or nil
        b.entry = entry
        if entry then b:SetText(entry.text); b:Show() else b:Hide() end
        if entry and entry.icon then
            b.icon:SetTexture(art .. "Buttons\\" .. entry.icon .. ".tga"); b.icon:Show()
        else b.icon:Hide() end
    end
    d.pageText:SetText(d.page .. " / " .. pages)
    setEnabled(d.prev, d.page > 1); setEnabled(d.next, d.page < pages)
    d.empty:SetText(#d.entries == 0 and "No usable items available." or "")
end

local function showChoices(menu, kind)
    ui.party:Hide()
    local d = ui.choices
    d.caption = menu[1].text; d.kind = kind; d.entries = {}; d.page = 1
    for i = 2, #menu do d.entries[#d.entries + 1] = menu[i] end
    local capture = kind == "CAPTURE"
    d.pageSize = capture and 5 or 4
    -- Above the deck's right side: the chat has the space beside it.
    local width = 430
    d:ClearAllPoints(); d:SetWidth(width); d:SetHeight(216)
    d:SetPoint("BOTTOMRIGHT", ui.bottom, "TOPRIGHT", 0, 8)
    for i, b in ipairs(d.rows) do
        b:ClearAllPoints(); b:SetWidth(width - 36); b:SetHeight(28)
        b:SetPoint("TOPLEFT", d, "TOPLEFT", 18, (-42 - (i - 1) * 32))
    end
    for _, b in ipairs(d.rows) do
        local label = b:GetFontString()
        if label then
            label:SetWidth(width - 86); label:SetHeight(24)
            label:SetFont(UI_FONT, 11)
        end
    end
    d.next:ClearAllPoints(); d.next:SetPoint("BOTTOMRIGHT", d, "BOTTOMRIGHT", -18, 12)
    d.prev:ClearAllPoints(); d.prev:SetPoint("BOTTOMLEFT", d, "BOTTOMLEFT", 18, 12)
    d.prev:SetWidth(math.min(108, (width - 48) / 2)); d.next:SetWidth(math.min(108, (width - 48) / 2))
    d.pageText:ClearAllPoints(); d.pageText:SetPoint("BOTTOM", d, "BOTTOM", 0, 4)
    d.title:SetWidth(width - 36); d.title:SetFont(UI_FONT, 13)
    d.close:ClearAllPoints(); d.close:SetPoint("TOPRIGHT", d, "TOPRIGHT", -10, -4)
    d.close:SetWidth(48); d.close:SetHeight(22)
    local closeLabel = d.close:GetFontString()
    if closeLabel then closeLabel:SetWidth(40); closeLabel:SetFont(UI_FONT, 10) end
    drawChoices()
    if capture and #d.entries <= d.pageSize then
        d.close:Hide(); d.prev:Hide(); d.next:Hide(); d.pageText:Hide()
    elseif capture then
        d.close:Hide(); d.prev:Show(); d.next:Show(); d.pageText:Show() -- many kinds of ball: page them
    else
        d.title:SetWidth(width - 82)
        d.close:Show(); d.prev:Show(); d.next:Show(); d.pageText:Show()
    end
    d:Show(); d:Raise()
end

local BALL_LABELS = {POKEBALL = "Poke Ball", GREATBALL = "Great Ball", ULTRABALL = "Ultra Ball",
    MASTERBALL = "Master Ball"}

-- Every throwable ball in the catalog (battle_use OnFoe in the Poke Balls pocket), special balls too. The four with
-- button art keep their icon.
local function ballLabel(internal)
    if BALL_LABELS[internal] then return BALL_LABELS[internal] end
    local item = BM.Items and BM.Items[internal]
    if item and item.battle_use == "OnFoe" and tostring(item.pocket) == "3" then return item.name or internal end
end

-- The bag is open in wild battles and against trainers, never against another player (as in the games).
local function wildDuel()
    return state.kind == "DUEL" and state.opponent == "Wild Pokemon"
end

local function bagOpen()
    return state.kind == "WILD" or state.trainer or wildDuel()
end

-- slot: the team member it is used on (nil = the Pokemon out; X items and PP restorers ignore it).
local function useItem(id, slot)
    if state.kind == "DUEL" then
        if not slot then
            for i, member in pairs(state.team) do
                if member.active and not slot then slot = i end
            end
        end
        act("ITEM", slot or 1, -1, id)
        return
    end
    BM.Send("USEITEM", slot and (id .. "," .. slot) or id)
    busy = true; busyAt = GetTime()
end

local function showItems()
    if not bagOpen() or blocked() or state.catch or state.phase == "SWITCH" then return end
    local menu = {{text = "Battle items", isTitle = true, notCheckable = true}}
    for internal, count in pairs(BM.state.bag or {}) do
        local item = BM.Items and BM.Items[internal]
        local id = internal
        local title = (item and item.name or internal) .. " x" .. count
        local revive = string.find(internal, "REVIVE") or internal == "REVIVALHERB"
        if count > 0 and ballLabel(internal) then
            -- Thrown at a wild Pokemon still standing, as in the games: the throw is your turn.
            if state.kind == "WILD" then
                menu[#menu + 1] = {text = ballLabel(internal) .. " x" .. count,
                    icon = BALL_LABELS[internal] and internal or nil, notCheckable = true,
                    func = function() BM.Send("BALL", id); busy = true; busyAt = GetTime() end}
            elseif wildDuel() then
                -- A wild double battle: aim the ball at one of the two.
                for rel, foe in pairs({[2] = state.enemy, [3] = state.enemy2}) do
                    if foe and (foe.hp or 0) > 0 then
                        local target = rel
                        menu[#menu + 1] = {text = ballLabel(internal) .. " x" .. count .. " - " .. (foe.name or "?"),
                            icon = BALL_LABELS[internal] and internal or nil, notCheckable = true, func = function() act("BALL", 0, target, id) end}
                    end
                end
            end
        elseif count > 0 and not string.find(internal, "BALL") then
            -- Medicine names its target: a revive a fainted member, the rest anyone standing, benched or out.
            if revive or (item and item.battle_use == "OnPokemon") then
                for slot, member in pairs(state.team) do
                    if (member.hp <= 0) == (revive and true or false) then
                        local target = slot
                        menu[#menu + 1] = {text = title .. " - " .. member.name, notCheckable = true,
                            func = function() useItem(id, target) end}
                    end
                end
            else
                menu[#menu + 1] = {text = title, notCheckable = true, func = function() useItem(id) end}
            end
        end
    end
    table.sort(menu, function(a, b)
        if a.isTitle then return not b.isTitle end
        if b.isTitle then return false end
        return a.text < b.text
    end)
    showChoices(menu, "BAG")
end

local function showBalls()
    if state.kind ~= "WILD" or not state.catch or blocked() then return end
    local menu = {{text = "Choose a Poke Ball", isTitle = true, notCheckable = true}}
    -- Skip first, so it is on the first page however many kinds of ball the bag holds.
    menu[#menu + 1] = {text = "Skip capture", notCheckable = true,
        func = function() BM.Send("SKIPCATCH"); busy = true; busyAt = GetTime() end}
    local names = {"POKEBALL", "GREATBALL", "ULTRABALL", "MASTERBALL"}
    local special = {}
    for internal in pairs(BM.state.bag or {}) do
        if not BALL_LABELS[internal] and ballLabel(internal) then special[#special + 1] = internal end
    end
    table.sort(special, function(a, b) return ballLabel(a) < ballLabel(b) end)
    for _, name in ipairs(special) do names[#names + 1] = name end
    for _, name in ipairs(names) do
        local count = BM.state.bag[name] or (name == "POKEBALL" and BM.state.balls) or 0
        local ball = name
        if count > 0 then
            menu[#menu + 1] = {text = ballLabel(name) .. " x" .. count, icon = BALL_LABELS[name] and name or nil,
                notCheckable = true, func = function() BM.Send("BALL", ball); busy = true; busyAt = GetTime() end}
        end
    end
    showChoices(menu, "CAPTURE")
end

-- A Pokemon in a double battle names the target of a single-target move: the foes, then its partner.
local function targetLabel(rel)
    local b = rel == 0 and state.player or rel == 1 and state.player2 or rel == 2 and state.enemy or state.enemy2
    if not b or (b.hp or 0) <= 0 then return nil end
    return (b.name or "?") .. "  " .. b.hp .. "/" .. b.maxhp
end

function PB.OnMove(slot)
    if not (state.doubles and state.kind == "DUEL") then act("MOVE", slot); return end
    local aim = state.mtgt and state.mtgt[state.cur] and state.mtgt[state.cur][slot] or "N"
    if aim == "N" then act("MOVE", slot, -1); return end
    local own = state.cur - 1
    local menu = {{text = "Choose a target", isTitle = true, notCheckable = true}}
    local function add(rel)
        local label = targetLabel(rel)
        if label then menu[#menu + 1] = {text = label, notCheckable = true, func = function() act("MOVE", slot, rel) end} end
    end
    if aim == "T" then add(2); add(3); add(1 - own)
    elseif aim == "S" then add(own); add(1 - own)
    else add(1 - own) end
    if #menu == 1 then act("MOVE", slot, -1); return end
    showChoices(menu, "TARGET")
end

local function build()
    if ui then return end
    local root = CreateFrame("Frame", "BattlemonPetBattleHUD", UIParent)
    root:SetAllPoints(UIParent); root:SetFrameStrata("DIALOG"); root:SetFrameLevel(100); root:EnableMouse(false)
    -- Compact: a nameplate card at the top and a command deck at the bottom, both centred and only as big as their
    -- contents; the world stays visible (and clickable) everywhere else. The deck and log take clicks; the rest
    -- of the root lets them through.
    local top = panel(root, 660, 74); top:SetPoint("TOP", root, "TOP", 0, -12)
    local bottom = panel(root, 600, 140); bottom:SetPoint("BOTTOM", root, "BOTTOM", 0, 14)
    bottom:EnableMouse(true)
    -- Room for the log (268) left of the deck and the chat (342) right of it.
    local scale = math.min(1, (UIParent:GetWidth() - 24) / (268 + 600 + 342))
    bottom:SetScale(scale); top:SetScale(scale)
    ui = {root = root, top = top, bottom = bottom, scale = scale, bars = {}, moves = {}, team = {}}
    owned[root] = true
    -- The panel behind the chat while it sits beside the deck: around the tabs above it and the edit box below.
    local chatBack = panel(UIParent, 10, 10)
    chatBack:SetFrameStrata("BACKGROUND"); chatBack:SetFrameLevel(0)
    if ChatFrame1 then
        chatBack:SetPoint("TOPLEFT", ChatFrame1, "TOPLEFT", -8, 30)
        chatBack:SetPoint("BOTTOMRIGHT", ChatFrame1, "BOTTOMRIGHT", 8, -34)
    end
    chatBack:Hide()
    ui.chatBack = chatBack; owned[chatBack] = true
    ui.title = text(top, "GameFontHighlightSmall", 0, -6, "TOP")
    ui.title:SetTextColor(GOLD[1], GOLD[2], GOLD[3])
    ui.phase = text(bottom, "GameFontNormal", 0, -9, "TOP")
    ui.phase:SetTextColor(GOLD[1], GOLD[2], GOLD[3])
    ui.weather = text(top, "GameFontHighlightSmall", -12, -6, "TOPRIGHT")
    -- One health block: the battler's model, its name, a slim meter and the HP line. bars[1] and bars[2] are the
    -- leads (player, foe); bars[3] is the player's second Pokemon in a double battle, bars[4] the foe's second.
    local function healthBlock(side, y, height, art, gap)
        local holder = CreateFrame("Frame", nil, top); holder:SetWidth(292); holder:SetHeight(height)
        holder:SetPoint(side == 1 and "TOPLEFT" or "TOPRIGHT", top, side == 1 and "TOPLEFT" or "TOPRIGHT",
            side == 1 and 22 or -22, y)
        local portrait = holder:CreateTexture(nil, "ARTWORK")
        portrait:SetWidth(art); portrait:SetHeight(art)
        portrait:SetPoint("TOPLEFT", holder, "TOPLEFT", 0, 0)
        portrait:Hide()
        local x = art + 8
        local name = text(holder, "GameFontNormal", x, 0)
        local health = CreateFrame("StatusBar", nil, holder)
        health:ClearAllPoints()
        health:SetPoint("TOPLEFT", holder, "TOPLEFT", x, -gap)
        health:SetPoint("BOTTOMRIGHT", holder, "TOPRIGHT", 0, -(gap + 7))
        local hpBack = holder:CreateTexture(nil, "BACKGROUND")
        hpBack:SetAllPoints(health); hpBack:SetTexture(0.10, 0.11, 0.15, 1)
        health:SetStatusBarTexture("Interface\\Buttons\\WHITE8X8")
        local hpText = text(holder, "GameFontHighlightSmall", x, -(gap + 10))
        -- Types on the HP number's row, right-aligned; the ball after the name marks a foe already in the Pokedex.
        local types = {}
        for i = 1, 2 do
            local pill = BM.ES.TypePill(holder, 58); pill:SetHeight(14)
            pill:SetPoint("TOPRIGHT", (i - 2) * 62, -(gap + 11))
            types[i] = pill
        end
        local caught = holder:CreateTexture(nil, "OVERLAY"); caught:SetSize(16, 16)
        caught:SetPoint("LEFT", name, "RIGHT", 5, 0); caught:SetTexture(BM.ItemIcon("POKEBALL")); caught:Hide()
        return {holder = holder, name = name, health = health, label = hpText, portrait = portrait, types = types,
            caught = caught}
    end
    for side = 1, 2 do
        ui.bars[side] = healthBlock(side, -22, 46, 40, 19)
    end
    -- Legendary raids: under the two health blocks, the time left and the faints (left) and the boss's shield as pips
    -- (right); below the card, the four raiders as cards with their Pokemon, HP and a RECOVERING mark.
    local ES = BM.ES
    local raidRow = CreateFrame("Frame", nil, top); raidRow:SetSize(628, 18); raidRow:SetPoint("TOPLEFT", 16, -72)
    raidRow.timer = ES.Bar(raidRow, 180, 4); raidRow.timer:SetPoint("LEFT", 0, 0)
    raidRow.clock = ES.Text(raidRow, 11, ES.TEXT); raidRow.clock:SetPoint("LEFT", raidRow.timer, "RIGHT", 10, 0)
    raidRow.shieldLabel = ES.Text(raidRow, 10, RAID_ACCENT)
    raidRow.pips = {}
    for i = 1, 12 do
        local pip = ES.Solid(raidRow, "ARTWORK", RAID_ACCENT, 1)
        pip:SetSize(10, 10); pip:SetPoint("RIGHT", raidRow, "RIGHT", -(12 - i) * 14, 0)
        raidRow.pips[i] = pip
    end
    raidRow:Hide(); ui.raidRow = raidRow
    local rally = CreateFrame("Frame", nil, root); rally:SetSize(660, 58)
    rally:SetPoint("TOP", top, "BOTTOM", 0, -6); rally:SetScale(scale)
    rally.cards = {}
    for i = 1, 4 do
        local c = ES.Card(rally, 159, 58); c:SetPoint("TOPLEFT", (i - 1) * 167, 0)
        c.veil = ES.Solid(c, "ARTWORK", ES.BAD, 0); c.veil:SetPoint("TOPLEFT", 1, -1); c.veil:SetPoint("BOTTOMRIGHT", -1, 1)
        c.icon = c:CreateTexture(nil, "OVERLAY"); c.icon:SetSize(44, 44); c.icon:SetPoint("LEFT", 6, 0)
        c.trainer = ES.Text(c, 10, ES.MUTED); c.trainer:SetPoint("TOPLEFT", 56, -7)
        c.trainer:SetWidth(96); c.trainer:SetJustifyH("LEFT")
        c.mon = ES.Text(c, 12, ES.TEXT); c.mon:SetPoint("TOPLEFT", 56, -20); c.mon:SetWidth(96); c.mon:SetJustifyH("LEFT")
        c.hp = ES.Bar(c, 96, 5); c.hp:SetPoint("TOPLEFT", 56, -38)
        c.hpText = ES.Text(c, 10, ES.MUTED); c.hpText:SetPoint("TOPLEFT", 56, -45)
        rally.cards[i] = c
    end
    rally:Hide(); ui.rally = rally
    for side = 1, 2 do
        ui.bars[side + 2] = healthBlock(side, -72, 46, 40, 19)
        ui.bars[side + 2].holder:Hide()
    end
    -- The moves, 2 x 2, with POKEMON / BAG / RUN stacked to their right.
    for i = 1, 4 do
        local slot = i
        local b = button(bottom, "-", 200, 44, 14 + ((i - 1) % 2) * 206, -32 - math.floor((i - 1) / 2) * 50,
            function() PB.OnMove(slot) end)
        -- Independent labels keep the name larger than PP, including on hover.
        b:SetText("")
        b.moveName = b:CreateFontString(nil, "OVERLAY")
        b.moveName:SetPoint("TOP", b, "TOP", 0, -4)
        b.moveName:SetWidth(156); b.moveName:SetHeight(24)
        b.moveName:SetFont(UI_FONT, 15, "")
        b.moveName:SetWordWrap(true); b.moveName:SetJustifyH("CENTER"); b.moveName:SetJustifyV("MIDDLE")
        b.movePP = b:CreateFontString(nil, "OVERLAY")
        b.movePP:SetPoint("BOTTOM", b, "BOTTOM", 0, 4)
        b.movePP:SetFont(UI_FONT, 11, "")
        b:SetScript("OnEnter", function(self)
            hoverButton(self, true)
            local current = actor()
            local move = current and current.moves[slot]
            if not move then return end
            local data = move.data
            GameTooltip:SetOwner(self, "ANCHOR_TOP"); GameTooltip:SetText(data.name or "Move")
            GameTooltip:AddLine((data.type or "") .. " / " .. (data.category or ""), 1, 1, 1)
            GameTooltip:AddLine("Power: " .. tostring(data.power or "-") .. "   Accuracy: " .. tostring(data.accuracy or "-"))
            if data.description then GameTooltip:AddLine(data.description, 0.9, 0.9, 0.9, true) end
            GameTooltip:Show()
        end)
        b:SetScript("OnLeave", function(self) hoverButton(self, false); GameTooltip:Hide() end)
        ui.moves[i] = b
    end
    ui.party = panel(bottom, 430, 280); ui.party:SetPoint("BOTTOMRIGHT", bottom, "TOPRIGHT", 0, 8)
    ui.party:SetFrameStrata("FULLSCREEN_DIALOG"); ui.party:SetToplevel(true)
    ui.party:SetBackdropColor(0.015, 0.025, 0.045, 1)
    ui.party:SetFrameLevel(130); ui.party:EnableMouse(true); ui.party:Hide()
    text(ui.party, "GameFontNormalLarge", 20, -18):SetText("Change Pokemon")
    button(ui.party, "Close", 80, 26, -16, -12, function() ui.party:Hide() end, "TOPRIGHT")
    for i = 1, 6 do
        local slot = i
        ui.team[i] = button(ui.party, "Empty", 192, 58, 18 + ((i - 1) % 2) * 204,
            -56 - math.floor((i - 1) / 2) * 66, function() act("SWITCH", slot); ui.party:Hide() end)
    end
    local choices = panel(bottom, 430, 376)
    choices:SetPoint("BOTTOMRIGHT", bottom, "TOPRIGHT", 0, 8)
    choices:SetFrameStrata("FULLSCREEN_DIALOG"); choices:SetFrameLevel(150)
    choices:SetToplevel(true); choices:EnableMouse(true)
    choices:SetBackdropColor(0.015, 0.025, 0.045, 1)
    choices.title = text(choices, "GameFontNormalLarge", 18, -18)
    choices.empty = text(choices, "GameFontHighlight", 18, -58)
    choices.close = button(choices, "Close", 80, 26, -16, -12, function() choices:Hide() end, "TOPRIGHT")
    choices.rows = {}
    for i = 1, 6 do
        local b = button(choices, "", 394, 42, 18, -52 - (i - 1) * 46, function(self)
            if blocked() or not self.entry then return end
            if choices.kind == "CAPTURE" and not state.catch then choices:Hide(); return end
            if choices.kind == "BAG" and (state.catch or state.phase == "SWITCH" or state.phase == "SHIFT") then choices:Hide(); return end
            self.entry.func(); choices:Hide(); PB.Refresh()
        end)
        b.icon = b:CreateTexture(nil, "OVERLAY")
        b.icon:SetSize(28, 28); b.icon:SetPoint("LEFT", b, "LEFT", 8, 0); b.icon:Hide()
        choices.rows[i] = b
    end
    choices.prev = button(choices, "Previous", 108, 28, 18, -336,
        function() choices.page = choices.page - 1; drawChoices() end)
    choices.next = button(choices, "Next", 108, 28, 304, -336,
        function() choices.page = choices.page + 1; drawChoices() end)
    choices.pageText = text(choices, "GameFontHighlightSmall", 190, -344)
    choices:Hide(); ui.choices = choices
    ui.change = button(bottom, "Pokemon", 152, 30, 434, -32, function() ui.choices:Hide(); ui.party:Show(); ui.party:Raise() end)
    ui.items = button(bottom, "Bag", 152, 30, 434, -64, showItems)
    ui.leave = button(bottom, "Run away", 152, 30, 434, -96, endBattle)
    skinButton(ui.change, "pokemon"); skinButton(ui.items, "bag"); skinButton(ui.leave, "run")
    -- Shift style: the trainer's next Pokemon is announced; switch in someone (the party list) or keep this one.
    ui.keep = button(bottom, "Keep this Pokemon", 406, 44, 14, -32, function()
        if state.phase ~= "SHIFT" or blocked() then return end
        send("ACTION\t" .. state.revision .. "\tSHIFTKEEP\t0")
        state.phase = "WAIT"; ui.party:Hide(); PB.Refresh()
    end)
    ui.keep:Hide()
    -- Along the top of the command deck while a Mega Evolution is possible: on, the next move Mega Evolves first.
    ui.mega = button(bottom, "Mega Evolve", 160, 24, 14, 28, function()
        state.mega = not state.mega; PB.Refresh()
    end)
    ui.mega:Hide()
    ui.struggle = button(bottom, "Struggle (no PP left)", 406, 44, 14, -32,
        function() act(state.kind == "DUEL" and "STRUGGLE" or "MOVE", 1) end)
    ui.struggle:SetScript("OnEnter", function(self)
        hoverButton(self, true)
        GameTooltip:SetOwner(self, "ANCHOR_TOP"); GameTooltip:SetText("Struggle")
        GameTooltip:AddLine("Fallback attack when all moves have no PP. It also hurts your Pokemon.", 1, 1, 1, true)
        GameTooltip:Show()
    end)
    ui.struggle:SetScript("OnLeave", function(self) hoverButton(self, false); GameTooltip:Hide() end)
    -- The log sits beside the deck, the same height; on a narrow screen it goes on top of it instead.
    local logPanel = panel(bottom, 260, 140)
    logPanel:EnableMouse(true)
    if (UIParent:GetWidth() - 600 * scale) / 2 >= 280 * scale then
        logPanel:SetPoint("BOTTOMRIGHT", bottom, "BOTTOMLEFT", -8, 0)
    else
        logPanel:SetWidth(600); logPanel:SetHeight(64)
        logPanel:SetPoint("BOTTOMLEFT", bottom, "TOPLEFT", 0, 8)
    end
    local battleLog = CreateFrame("ScrollingMessageFrame", nil, logPanel)
    battleLog:SetPoint("TOPLEFT", logPanel, "TOPLEFT", 10, -8)
    battleLog:SetPoint("BOTTOMRIGHT", logPanel, "BOTTOMRIGHT", -10, 8)
    battleLog:SetFont(UI_FONT, 12); battleLog:SetJustifyH("LEFT")
    battleLog:SetMaxLines(80); battleLog:SetFading(false); battleLog:EnableMouseWheel(true)
    battleLog:SetScript("OnMouseWheel", function(self, delta) if delta > 0 then self:ScrollUp() else self:ScrollDown() end end)
    ui.log = battleLog
    root:SetScript("OnUpdate", function()
        -- The HUD eases in when a battle starts: the health bars drop in from above while the command deck fades up.
        if ui.openedAt then
            local p = math.min(1, (GetTime() - ui.openedAt) / 0.35)
            local e = 1 - (1 - p) ^ 3
            ui.top:SetAlpha(e); ui.bottom:SetAlpha(e)
            ui.top:ClearAllPoints(); ui.top:SetPoint("TOP", root, "TOP", 0, -12 + (1 - e) * 40)
            if p >= 1 then ui.openedAt = nil end
        end
        if busy and not playback and GetTime() - busyAt > 8 then
            busy = false
            if state.kind == "DUEL" then send("HELLO") else BM.Send("STATUS") end
        end
        PB.Refresh()
    end)
    root:Hide()
    PB.ui = ui
end

function PB.Refresh()
    if not ui then return end
    if chatSaved then
        for _, pair in ipairs(chatSaved.buttons) do
            if pair[1]:IsShown() then pair[1]:Hide() end
        end
    end
    local phase = state.phase
    local remaining = math.max(0, math.ceil((state.deadline or 0) - GetTime()))
    local wildDuel = state.kind == "DUEL" and state.opponent == "Wild Pokemon"
    ui.title:SetText(state.raid and ("Raid: " .. (state.opponent or "Legendary"))
        or (state.kind == "DUEL" and not wildDuel) and ("Duel: " .. (state.opponent or "Trainer")) or "Wild Pokemon")
    if state.raid and state.active then
        local ES = BM.ES
        local info = state.raidInfo or {}
        local left = math.max(0, math.floor((info.left or 0) - (GetTime() - (info.at or GetTime()))))
        local tc = left < 60 and ES.BAD or ES.GOLD
        ui.raidRow.timer:SetValue(left, math.max(1, state.raidTotal or info.left or 1), tc[1], tc[2], tc[3])
        ui.raidRow.clock:SetText(string.format("%d:%02d left   |   Faints %d/%d", math.floor(left / 60), left % 60,
            info.faints or 0, info.max or 0))
        local shield, shieldMax = info.shield or 0, info.shieldMax or 0
        local n = math.min(12, shieldMax)
        local lit = shieldMax > 0 and math.ceil(shield * n / shieldMax) or 0
        for i, pip in ipairs(ui.raidRow.pips) do
            local index = i - (12 - n) -- the pips fill from the right edge
            if shield > 0 and index >= 1 then
                if index <= lit then
                    Battlemon.Fill(pip, RAID_ACCENT[1], RAID_ACCENT[2], RAID_ACCENT[3], 1)
                else
                    Battlemon.Fill(pip, 0.16, 0.22, 0.28, 1)
                end
                pip:Show()
            else
                pip:Hide()
            end
        end
        local label = ui.raidRow.shieldLabel
        if shield > 0 then
            label:ClearAllPoints(); label:SetPoint("RIGHT", ui.raidRow, "RIGHT", -(n * 14 + 2), 0)
            label:SetText(string.format("SHIELD %d/%d", shield, shieldMax)); label:Show()
        else
            label:Hide()
        end
        ui.raidRow:Show()
        for i, c in ipairs(ui.rally.cards) do
            local r = state.rally[i]
            if r then
                c:Show()
                c.trainer:SetText(r.trainer)
                fitText(c.mon, r.pokemon .. "  Lv." .. r.level, 12, 9)
                setModel(c.icon, r.formId, r.shiny)
                local frac = r.hp / math.max(1, r.maxhp)
                local hc = frac > 0.5 and ES.GOOD or frac > 0.2 and {0.95, 0.80, 0.30} or ES.BAD
                c.hp:SetValue(r.down and 0 or r.hp, r.maxhp, hc[1], hc[2], hc[3])
                c.hpText:SetText(r.down and "RECOVERING" or (r.hp .. " / " .. r.maxhp))
                c.hpText:SetTextColor(unpack(r.down and ES.BAD or ES.MUTED))
                Battlemon.Fill(c.veil, ES.BAD[1], ES.BAD[2], ES.BAD[3], r.down and 0.16 or 0)
                c.icon:SetAlpha(r.down and 0.4 or 1)
                ES.Tint(c.lines, r.self and ES.GOLD or ES.GOLD_DIM, 1)
            else
                c:Hide()
            end
        end
        ui.rally:Show()
    else
        ui.raidRow:Hide()
        ui.rally:Hide()
    end
    local doubles = state.doubles and state.kind == "DUEL"
    local choosingMon = phase == "SWITCH" or phase == "SHIFT"
    if state.active and not choosingMon and not state.catch and phase == "CHOOSE" and megaReady() then
        ui.mega:SetText(state.mega and "Mega Evolve: ON" or "Mega Evolve")
        ui.mega:Show()
    else
        ui.mega:Hide()
    end
    local prompt = not state.active and "Battle finished" or state.catch and "Throw a ball or skip capture"
        or phase == "SHIFT" and ((state.opponent or "The trainer") .. " is about to send in " .. (state.shiftNext or "a Pokemon")
            .. ". Will you switch?")
        or phase == "SWITCH" and "Choose your next Pokemon" or (phase == "WAIT" or busy or playback) and "Playing the turn..."
        or (state.raid and "Choose a move" or "Choose a move or switch Pokemon")
    if state.active and state.kind == "DUEL" then prompt = prompt .. "  |  " .. remaining .. "s" end
    if state.active and doubles and phase ~= "WAIT" and not busy and not playback and not state.catch then
        local current = actor()
        prompt = (phase == "SWITCH" and "Choose a replacement for " or "Choose for ") .. (current and current.name or "your Pokemon")
    end
    ui.phase:SetText(prompt)
    ui.weather:SetText(((state.weather or "") ~= "" and (state.weather .. "  ") or "") .. (state.field or ""))
    ui.top:SetHeight(doubles and 124 or (state.raid and state.active) and 96 or 74)
    for index = 1, 4 do
        local bar = ui.bars[index]
        local left = index % 2 == 1
        local row = index <= 2 and 0 or 1
        bar.holder:ClearAllPoints()
        bar.holder:SetPoint(left and "TOPLEFT" or "TOPRIGHT", ui.top, left and "TOPLEFT" or "TOPRIGHT",
            left and 16 or -16, -22 - row * 50)
        if index <= 2 or doubles then bar.holder:Show() else bar.holder:Hide() end
    end
    local seen = {state.player, state.enemy, state.player2, state.enemy2}
    for index = 1, 4 do
        local battler = seen[index] or {}
        if index > 2 and not doubles then break end
        local bar = ui.bars[index]
        local hp = math.max(0, battler.hp or 0); local maxhp = math.max(1, battler.maxhp or 1)
        bar.name:SetText((battler.shiny and "|cffffd200*|r " or "") .. (battler.name or "...")
            .. "  |cffe8c46bLv." .. (battler.level or 1) .. "|r")
        paintHealth(bar, hp, maxhp)
        paintPortrait(bar, battler)
        bar.label:SetText(hp .. " / " .. maxhp .. "  " .. (battler.status or ""))
        setPill(bar.types[1], battler.type1); setPill(bar.types[2], battler.type2)
        if battler.caught == nil then battler.caught = BM.HasCaught(battler.formId) end
        if index % 2 == 0 and battler.caught and (state.kind == "WILD" or wildDuel) then bar.caught:Show()
        else bar.caught:Hide() end
    end
    local usable = false
    for i = 1, 4 do
        local move = actor() and actor().moves[i]
        local b = ui.moves[i]
        local moveType = move and string.upper(move.data.type or "UNKNOWN") or "UNKNOWN"
        skinButton(b, moveSkins[moveType] and moveType or "UNKNOWN")
        local name = move and (move.data.name or "Move") or "-"
        if b.pbMoveName ~= name then
            b.pbMoveName = name
            b.moveName:SetText(name); b.moveName:SetHeight(0)
            -- Keep long authored names complete rather than replacing them with ellipses.
            for size = 15, 9, -1 do
                b.moveName:SetFont(UI_FONT, size, "")
                local height = b.moveName:GetStringHeight()
                if type(height) ~= "number" or height <= 24 then break end
            end
            b.moveName:SetHeight(24)
        end
        b.movePP:SetText(move and (move.pp .. "/" .. move.maxpp .. " PP") or "")
        if move and move.pp > 0 then usable = true end
        if move and move.pp > 0 and not blocked() and not choosingMon and not state.catch then setEnabled(b, true) else setEnabled(b, false) end
        local darkSurface = moveType == "GHOST" or moveType == "DRAGON" or moveType == "DARK"
        local ink = darkSurface and 1 or 0.06
        b.moveName:SetTextColor(ink, ink, ink)
        b.movePP:SetTextColor(ink, ink, ink)
    end
    for i = 1, 6 do
        local member = state.team[i]; local b = ui.team[i]
        b:SetText(member and ((member.active and "> " or "") .. member.name .. "\n" .. member.hp .. "/" .. member.maxhp) or "Empty")
        local taken = false -- the other Pokemon already chose to switch this one in
        for _, choice in pairs(state.chosen or {}) do
            if choice.kind == "SWITCH" and choice.index == i then taken = true end
        end
        if member and member.hp > 0 and not member.active and not taken and not blocked() and not state.catch then setEnabled(b, true) else setEnabled(b, false) end
    end
    if bagOpen() and not blocked() and not state.catch and not choosingMon then setEnabled(ui.items, true) else setEnabled(ui.items, false) end
    if state.kind == "WILD" and state.catch and not blocked() then
        if not ui.choices:IsShown() or ui.choices.kind ~= "CAPTURE" then showBalls() end
    elseif ui.choices.kind == "CAPTURE" then
        ui.choices:Hide()
    end
    local fallback = actor() and not usable and phase == "CHOOSE" and not state.catch and state.active
    if fallback then ui.struggle:Show() else ui.struggle:Hide() end
    if fallback and not blocked() then setEnabled(ui.struggle, true) else setEnabled(ui.struggle, false) end
    if blocked() or state.catch or state.raid then setEnabled(ui.change, false) else setEnabled(ui.change, true) end
    if phase == "SWITCH" and state.active and not state.switchSent then ui.party:Show() end
    local shifting = phase == "SHIFT" and state.active and not blocked()
    if shifting then ui.keep:Show(); ui.keep:SetText("Keep " .. ((actor() or {}).name or "this Pokemon")) else ui.keep:Hide() end
    if shifting and not state.shiftShown then state.shiftShown = true; ui.party:Show(); ui.party:Raise() end
    if not state.active then ui.party:Hide(); ui.choices:Hide() end
    -- A pick waiting on the server closes the switch list; it only reopens if the server still wants a switch.
    if busy or playback or phase == "WAIT" then ui.choices:Hide(); ui.party:Hide() end
    ui.leave:SetText(state.active and (state.raid and "Leave raid" or canRun() and "Run away" or "Can't run") or "Close")
    setEnabled(ui.leave, not state.active or canRun())
end

-- Cries: a Pokémon arriving on the field (a wild one appearing, a send-out) and one fainting, from the battler
-- updates themselves, so wild battles and duels (whose log has no faint line) work the same.
local onField = {}
local function cryFor(key, b)
    if not b or not BM.PlayCry then return end
    local before = onField[key]
    local hp = b.hp or 0
    if hp <= 0 then
        if before and before.hp > 0 and before.speciesId == b.speciesId then BM.PlayCry(b.speciesId, true) end
    elseif not before or before.speciesId ~= b.speciesId or before.ownedId ~= b.ownedId or before.hp <= 0 then
        BM.PlayCry(b.speciesId)
    end
    onField[key] = { hp = hp, speciesId = b.speciesId, ownedId = b.ownedId }
end

-- The raid lobby: the legendary on its own stage at the left (turning over its habitat, its types, what it is weak to,
-- the shield warning) and on the right the countdown, the four places and your party as cards, each with its best
-- matchup against the boss. Pick a card, press Ready; the raid starts when everyone is ready or the countdown ends.
local raidLobby
local function buildRaidLobby()
    local ES = BM.ES
    local f = CreateFrame("Frame", "BattlemonRaidLobby", UIParent)
    f:SetSize(744, 470); f:SetPoint("CENTER", UIParent, "CENTER", 0, 40)
    f:SetFrameStrata("DIALOG"); f:SetToplevel(true); f:EnableMouse(true)
    f:SetMovable(true); f:RegisterForDrag("LeftButton")
    f:SetScript("OnDragStart", function(self) self:StartMoving() end)
    f:SetScript("OnDragStop", function(self) self:StopMovingOrSizing() end)
    owned[f] = true
    BM.AddScaleGrip(f)
    f.bg = ES.Solid(f, "BACKGROUND", ES.INK, 0.97); f.bg:SetAllPoints()
    f.lines = ES.Border(f, ES.GOLD)

    -- The stage: the boss turning over its habitat under an ink wash.
    local stage = ES.Card(f, 272, 446); stage:SetPoint("TOPLEFT", 12, -12)
    stage.scene = stage:CreateTexture(nil, "BORDER")
    stage.scene:SetPoint("TOPLEFT", 1, -1); stage.scene:SetPoint("BOTTOMRIGHT", -1, 1)
    stage.wash = ES.Gradient(stage:CreateTexture(nil, "ARTWORK"), "VERTICAL", ES.INK, 0.97, ES.INK, 0.30)
    stage.wash:SetPoint("TOPLEFT", 1, -1); stage.wash:SetPoint("BOTTOMRIGHT", -1, 1)
    stage.glow = ES.Solid(stage, "ARTWORK", ES.GOLD, 0.06)
    stage.glow:SetSize(210, 210); stage.glow:SetPoint("TOP", 0, -92)
    ES.Breathe(stage, stage.glow, ES.GOLD, 0.02, 0.10, 3.2)
    stage.eyebrow = ES.Text(stage, 10, ES.GOLD); stage.eyebrow:SetPoint("TOPLEFT", 16, -14)
    stage.eyebrow:SetText("LEGENDARY RAID")
    stage.name = ES.Text(stage, 22, ES.TEXT); stage.name:SetPoint("TOPLEFT", 16, -30)
    stage.name:SetWidth(240); stage.name:SetJustifyH("LEFT")
    stage.level = ES.Text(stage, 12, ES.MUTED); stage.level:SetPoint("TOPLEFT", 16, -62)
    stage.pills = {ES.TypePill(stage, 66), ES.TypePill(stage, 66)}
    stage.pills[1]:SetPoint("TOPLEFT", 64, -60); stage.pills[2]:SetPoint("LEFT", stage.pills[1], "RIGHT", 6, 0)
    stage.model = stage:CreateTexture(nil, "OVERLAY"); stage.model:SetSize(240, 212); stage.model:SetPoint("TOP", 0, -88)
    stage.weakCaption = ES.Text(stage, 10, ES.GOLD); stage.weakCaption:SetPoint("TOPLEFT", 16, -312)
    stage.weakCaption:SetText("WEAK TO")
    stage.weak = {}
    for i = 1, 6 do
        local pill = ES.TypePill(stage, 76)
        pill:SetPoint("TOPLEFT", 16 + ((i - 1) % 3) * 82, -328 - math.floor((i - 1) / 3) * 24)
        stage.weak[i] = pill
    end
    stage.note = ES.Text(stage, 11, RAID_ACCENT); stage.note:SetPoint("BOTTOMLEFT", 16, 40)
    stage.note:SetWidth(240); stage.note:SetJustifyH("LEFT")
    stage.note:SetText("Raises a shield at 60% and 30% HP. Super-effective hits break it faster.")
    stage.rules = ES.Text(stage, 10, ES.MUTED); stage.rules:SetPoint("BOTTOMLEFT", 16, 14)
    stage.rules:SetWidth(240); stage.rules:SetJustifyH("LEFT")
    stage.rules:SetText("Moves only. A fainted Pokemon sits out a round.")
    f.stage = stage

    -- The right-hand side: title, countdown, the four places, the party, the buttons.
    local x0 = 298
    f.title = ES.Text(f, 18, ES.GOLD); f.title:SetPoint("TOPLEFT", x0, -18); f.title:SetText("Choose your Pokemon")
    f.hint = ES.Text(f, 11, ES.MUTED); f.hint:SetPoint("TOPLEFT", x0, -44); f.hint:SetJustifyH("LEFT")
    f.timerText = ES.Text(f, 12, ES.TEXT); f.timerText:SetPoint("TOPRIGHT", -14, -20)
    f.timer = ES.Bar(f, 434, 5); f.timer:SetPoint("TOPLEFT", x0, -64)

    f.seatCaption = ES.Text(f, 10, ES.GOLD); f.seatCaption:SetPoint("TOPLEFT", x0, -80); f.seatCaption:SetText("RAIDERS")
    f.seats = {}
    for i = 1, 4 do
        local c = ES.Card(f, 102, 54); c:SetPoint("TOPLEFT", x0 + (i - 1) * 111, -94)
        c.icon = c:CreateTexture(nil, "OVERLAY"); c.icon:SetSize(36, 36); c.icon:SetPoint("LEFT", 6, 0)
        c.trainer = ES.Text(c, 10, ES.MUTED); c.trainer:SetPoint("TOPLEFT", 46, -8)
        c.trainer:SetWidth(52); c.trainer:SetJustifyH("LEFT")
        c.mon = ES.Text(c, 11, ES.TEXT); c.mon:SetPoint("TOPLEFT", 46, -21); c.mon:SetWidth(52); c.mon:SetJustifyH("LEFT")
        c.status = ES.Text(c, 10, ES.MUTED); c.status:SetPoint("TOPLEFT", 46, -36)
        f.seats[i] = c
    end

    f.partyCaption = ES.Text(f, 10, ES.GOLD); f.partyCaption:SetPoint("TOPLEFT", x0, -160)
    f.partyCaption:SetText("YOUR PARTY")
    f.cards = {}
    for i = 1, 6 do
        local slot = i
        local c = CreateFrame("Button", nil, f); c:SetSize(213, 70)
        c:SetPoint("TOPLEFT", x0 + ((i - 1) % 2) * 221, -174 - math.floor((i - 1) / 2) * 78)
        c.bg = ES.Solid(c, "BACKGROUND", ES.PANEL, 0.95); c.bg:SetAllPoints()
        c.glow = ES.Solid(c, "ARTWORK", ES.GOLD, 0); c.glow:SetAllPoints()
        c.lines = ES.Border(c, ES.GOLD_DIM)
        c.stripe = ES.Stripe(c, ES.GOLD_DIM)
        c.icon = c:CreateTexture(nil, "OVERLAY"); c.icon:SetSize(56, 56); c.icon:SetPoint("LEFT", 8, 0)
        c.name = ES.Text(c, 13, ES.TEXT); c.name:SetPoint("TOPLEFT", 70, -9); c.name:SetWidth(100)
        c.name:SetJustifyH("LEFT")
        c.level = ES.Text(c, 11, ES.MUTED); c.level:SetPoint("TOPLEFT", 70, -27)
        c.badge = ES.Text(c, 10, ES.MUTED); c.badge:SetPoint("TOPRIGHT", -8, -10); c.badge:SetJustifyH("RIGHT")
        c.hp = ES.Bar(c, 133, 5); c.hp:SetPoint("TOPLEFT", 70, -45)
        c.hpText = ES.Text(c, 10, ES.MUTED); c.hpText:SetPoint("TOPLEFT", 70, -54)
        c.tag = ES.Text(c, 9, ES.GOLD); c.tag:SetPoint("BOTTOMRIGHT", -8, 7)
        c:SetScript("OnClick", function(self)
            if not self.pickable then return end
            if BM.ClickSound then BM.ClickSound() end
            send("RAIDPICK\t" .. slot)
        end)
        c:SetScript("OnEnter", function(self)
            if self.pickable then Battlemon.Fill(self.glow, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0.08) end
            local m = raidLobby.team[slot]
            if not m or not GameTooltip then return end
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT"); GameTooltip:SetText(m.name, 1, 0.82, 0)
            local words = matchup(m.eff)
            GameTooltip:AddLine("Best attack against the boss: " .. words, 1, 1, 1)
            if not m.allowed then
                GameTooltip:AddLine("Needs level " .. (raidLobby.minLevel or 1) .. " to join the raid.", 0.95, 0.42, 0.36)
            end
            GameTooltip:Show()
        end)
        c:SetScript("OnLeave", function(self)
            if not self.chosen then Battlemon.Fill(self.glow, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0) end
            if GameTooltip then GameTooltip:Hide() end
        end)
        f.cards[i] = c
    end

    f.leave = ES.Button(f, 150, 34, "Leave", function() send("FORFEIT"); f:Hide() end)
    f.leave:SetPoint("BOTTOMLEFT", x0, 12)
    f.ready = ES.Button(f, 270, 34, "Ready", function()
        if not raidLobby.meReady then send("RAIDREADY") end
    end, true)
    f.ready:SetPoint("BOTTOMRIGHT", -12, 12)
    f.team, f.roster = {}, {}
    f:SetScript("OnUpdate", function(self)
        local left = math.max(0, (self.endsAt or 0) - GetTime())
        local total = math.max(1, self.total or 20)
        local c = left < 6 and ES.BAD or ES.GOLD
        self.timer:SetValue(left, total, c[1], c[2], c[3])
        self.timerText:SetText(string.format("Starts in %ds", math.ceil(left)))
    end)
    f:Hide()
    return f
end

local function drawRaidLobby()
    local f, ES = raidLobby, BM.ES
    local stage = f.stage
    -- The boss.
    local _, species = formInfo(f.formId)
    stage.scene:SetTexture(BM.HabitatBackground and BM.HabitatBackground(species and species.habitat) or nil)
    stage.name:SetText((f.shiny and "|cffffd200*|r " or "") .. (f.boss or "Legendary"))
    stage.level:SetText("Lv." .. (f.level or "?"))
    setPill(stage.pills[1], species and species.type1)
    setPill(stage.pills[2], species and species.type2)
    setModel(stage.model, f.formId, f.shiny)
    ES.Turntable(stage.model, 0.3)
    local weak = {}
    if species and BM.Types and BM.Effectiveness then
        for internal in pairs(BM.Types) do
            local m = BM.Effectiveness(internal, species.type1, species.type2)
            if m >= 2 then weak[#weak + 1] = {internal, m} end
        end
        table.sort(weak, function(a, b) return a[2] > b[2] or (a[2] == b[2] and a[1] < b[1]) end)
    end
    for i, pill in ipairs(stage.weak) do
        if weak[i] then
            setPill(pill, weak[i][1])
            if weak[i][2] >= 4 then pill.text:SetText(titleCase(weak[i][1]) .. " x4") end
        else
            pill:Hide()
        end
    end
    stage.weakCaption:SetText(#weak > 0 and "WEAK TO" or "NO WEAKNESSES")

    -- Who is in.
    f.hint:SetText(string.format("%d of 4 trainers, %d ready. Open places go to NPC partners. Level %d or higher.",
        f.humans or 1, f.readyCount or 0, f.minLevel or 1))
    for i, c in ipairs(f.seats) do
        local r = f.roster[i]
        if r and not r.open then
            c.trainer:SetText(r.trainer); fitText(c.mon, r.pokemon, 11, 8)
            c.status:SetText(r.ready and "READY" or "Choosing...")
            c.status:SetTextColor(unpack(r.ready and ES.GOOD or ES.MUTED))
            ES.Tint(c.lines, r.you and ES.GOLD or (r.ready and ES.GOOD or ES.GOLD_DIM), 1)
            setModel(c.icon, r.formId, r.shiny)
        else
            c.trainer:SetText("Open"); c.mon:SetText("NPC partner"); c.status:SetText("")
            ES.Tint(c.lines, ES.GOLD_DIM, 0.5)
            c.icon:Hide(); c.icon.bmKey = nil
        end
    end

    -- Your party.
    for i, c in ipairs(f.cards) do
        local m = f.team[i]
        if not m then
            c:Hide()
        else
            c:Show()
            local _, sp = formInfo(m.formId)
            local tr, tg, tb = BM.TypeRGB(sp and sp.type1)
            c.chosen = m.chosen
            c.pickable = m.allowed and not m.chosen and not f.meReady
            fitText(c.name, m.name, 13, 9)
            c.level:SetText("Lv." .. m.level)
            local frac = m.hp / math.max(1, m.maxhp)
            local hc = frac > 0.5 and ES.GOOD or frac > 0.2 and {0.95, 0.80, 0.30} or ES.BAD
            c.hp:SetValue(m.hp, m.maxhp, hc[1], hc[2], hc[3])
            c.hpText:SetText(m.hp .. " / " .. m.maxhp)
            setModel(c.icon, m.formId, m.shiny)
            if m.allowed then
                local words, color = matchup(m.eff)
                c.badge:SetText(words); c.badge:SetTextColor(color[1], color[2], color[3])
            else
                c.badge:SetText("Lv." .. (f.minLevel or 1) .. "+"); c.badge:SetTextColor(ES.BAD[1], ES.BAD[2], ES.BAD[3])
            end
            c:SetAlpha(m.allowed and 1 or 0.45)
            if m.chosen then
                ES.Tint(c.lines, ES.GOLD, 1)
                Battlemon.Fill(c.stripe, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 1)
                Battlemon.Fill(c.glow, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0.10)
                c.tag:SetText("BRINGING")
            else
                ES.Tint(c.lines, ES.GOLD_DIM, 1)
                Battlemon.Fill(c.stripe, tr, tg, tb, 1)
                Battlemon.Fill(c.glow, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0)
                c.tag:SetText("")
            end
        end
    end
    f.ready.text:SetText(f.meReady and "Ready - waiting for the others" or "Ready")
    if f.meReady then f.ready:Disable() else f.ready:Enable() end
end

local function showRaidLobby()
    local first = not raidLobby or not raidLobby:IsShown()
    raidLobby = raidLobby or buildRaidLobby()
    PB.RaidLobby = raidLobby
    drawRaidLobby()
    raidLobby:Show()
    if first then BM.ES.PopIn("bm-raidlobby", raidLobby) end
end
PB.ShowRaidLobby = showRaidLobby

local hidingClassic = false
local function start(kind, opponent, trainer)
    onField = {}
    build()
    if BM.HideMain then
        hidingClassic = true
        BM.HideMain()
        hidingClassic = false
    end
    state.active = true; state.kind = kind; state.opponent = opponent; state.trainer = trainer == "TRAINER"
    state.raid = trainer == "RAID"; state.rally = {}; state.raidInfo = nil; state.raidTotal = nil
    if raidLobby then raidLobby:Hide() end
    state.phase = "CHOOSE"; state.team = {}; state.catch = false; state.weather = ""; state.switchSent = false
    state.player = nil; state.enemy = nil; busy = false; playback = false
    state.doubles = false; state.player2 = nil; state.enemy2 = nil; state.need = 0; state.cur = 1
    state.chosen = {}; state.mtgt = {}; state.field = ""; state.mega = false; state.megaUsed = false
    BM.battleActive = true; BM.battle = {party = {}}
    if lobby then lobby:Hide() end
    if BM.BattleMusic then BM.BattleMusic.Start() end
    ui.openedAt = GetTime()
    hideWorldUI(); ui.log:Clear(); ui.root:Show(); moveChat()
    for _, line in ipairs(recent) do
        if GetTime() - line.at <= RECENT_SECONDS then ui.log:AddMessage(line.text, 0.62, 0.66, 0.72) end
    end
    recent = {}
    PB.Refresh()
    -- The cut in: the curtain closes over the world and the HUD fades up as it opens.
    playCurtain()
    if UIFrameFadeIn then UIFrameFadeIn(ui.root, 0.45, 0, 1) end
end

local handled = {WILD = true, P = true, E = true, MSG = true, CATCH = true, END = true,
    SWITCHNEED = true, AIL = true, WEATHER = true, BPARTY = true}
local previousRoute = BM.RouteBattlePacket
BM.RouteBattlePacket = function(command, parts)
    -- Catch and encounter lines drive the toast in every mode, in battle or out in the world.
    if command == "MSG" then
        local line = table.concat(parts, "\t", 2)
        captureResult(line)
        if not state.active then remember(line) end
    end
    if mode ~= "pet" or state.kind == "DUEL" and state.active or not handled[command] then
        return previousRoute and previousRoute(command, parts) or false
    end
    if not state.active and command ~= "WILD" then
        if command == "MSG" then printMessage(table.concat(parts, "\t", 2)); return true end
        return previousRoute and previousRoute(command, parts) or false
    end
    if command == "WILD" then start("WILD")
    elseif command == "P" or command == "E" then
        local battler = BM.ParseBattler(parts)
        local key = command == "P" and "player" or "enemy"
        cryFor(key, battler)
        battler.status = state[key] and state[key].status or ""
        state[key] = battler; BM.battle = BM.battle or {}; BM.battle[key] = battler
        if command == "P" and battler.hp > 0 and state.phase == "SWITCH" then
            state.phase = "CHOOSE"; state.switchSent = false; ui.party:Hide()
        end
        busy = false
    elseif command == "MSG" then
        local message = table.concat(parts, "\t", 2)
        log(message); busy = false
    elseif command == "CATCH" then state.catch = parts[2] == "1"; busy = false
    elseif command == "END" then finish(parts[2])
    elseif command == "SWITCHNEED" then state.phase = "SWITCH"; state.switchSent = false; busy = false
    elseif command == "BPARTY" then state.team = BM.battle and BM.battle.party or {}
    elseif command == "AIL" then
        local battler = parts[2] == "P" and state.player or state.enemy
        if battler then battler.status = parts[3] end
    elseif command == "WEATHER" then state.weather = parts[2] end
    PB.Refresh()
    return true
end

-- Wagers on player duels: gold, bag items (both sides put up the same) or a pink slip (each side a boxed Pokemon).
-- The winner takes both stakes; the server holds them until the duel ends.
local WAGERS = {"NONE", "GOLD", "ITEM", "PINK"}
local WAGER_LABEL = {NONE = "No wager", GOLD = "Gold", ITEM = "Items", PINK = "Pink slip"}
local wagerKind, stakePick = 1, 1

-- Pokemon in the boxes (not the party, which is what fights), lowest id first.
local function boxedPokemon()
    local inParty, list = {}, {}
    for _, id in pairs(BM.state.partySlots or {}) do inParty[id] = true end
    for id, row in pairs(BM.state.owned or {}) do
        if not inParty[id] then
            list[#list + 1] = {key = tostring(id), text = (row.shiny and "* " or "") .. ((row.nick or "") ~= "" and row.nick
                or (BM.FormName and BM.FormName(row.formId, row.name) or row.name or "?")) .. " Lv." .. (row.level or 1)}
        end
    end
    table.sort(list, function(a, b) return tonumber(a.key) < tonumber(b.key) end)
    return list
end

local function bagItems()
    local list = {}
    for internal, count in pairs(BM.state.bag or {}) do
        if count > 0 then
            local item = BM.Items and BM.Items[internal]
            list[#list + 1] = {key = internal, text = (item and item.name or internal) .. " (x" .. count .. ")"}
        end
    end
    table.sort(list, function(a, b) return a.text < b.text end)
    return list
end

local function stakeChoices()
    local kind = WAGERS[wagerKind]
    return kind == "ITEM" and bagItems() or kind == "PINK" and boxedPokemon() or {}
end

-- The tail of a CHALLENGE for the wager set in the lobby; nil (with a message) when it is not complete.
local function wagerSuffix()
    local kind = WAGERS[wagerKind]
    if kind == "NONE" then return "" end
    local amount = tonumber(lobby and lobby.amount and lobby.amount:GetText() or "") or 0
    local pick = stakeChoices()[stakePick]
    if kind == "GOLD" and amount >= 1 then return "\tGOLD\t" .. math.floor(amount) end
    if kind == "ITEM" and pick and amount >= 1 then return "\tITEM\t" .. pick.key .. "\t" .. math.floor(amount) end
    if kind == "PINK" and pick then return "\tPINK\t" .. pick.key end
    printMessage(kind == "PINK" and "Pick a boxed Pokemon to put up." or "Set what you put up first.")
end

local function challenge(doubles)
    local suffix = wagerSuffix()
    if suffix then send("CHALLENGE\t" .. (doubles and "DOUBLES" or "SINGLES") .. suffix) end
end

local function refreshWager()
    if not lobby then return end
    local kind = WAGERS[wagerKind]
    local choices = stakeChoices()
    stakePick = math.max(1, math.min(stakePick, #choices))
    lobby.wager:SetText("Wager: " .. WAGER_LABEL[kind])
    if kind == "ITEM" or kind == "PINK" then
        lobby.stake:SetText(choices[stakePick] and choices[stakePick].text or "(nothing to put up)"); lobby.stake:Show()
    else
        lobby.stake:Hide()
    end
    if kind == "GOLD" or kind == "ITEM" then lobby.amount:Show() else lobby.amount:Hide() end
    lobby.amountLabel:SetText(kind == "GOLD" and "Gold:" or kind == "ITEM" and "Count:" or "")
end

-- kind / what: the challenger's wager (INVITE <name> <SINGLES|DOUBLES> [<GOLD|PINK|ITEM> <what>]).
local function invitation(name, doubles, kind, what)
    if not invite then
        invite = panel(UIParent, 380, 172); invite:SetPoint("CENTER"); invite:SetFrameStrata("DIALOG")
        owned[invite] = true
        invite.label = text(invite, "GameFontNormalLarge", 0, -20, "TOP")
        invite.wager = text(invite, "GameFontHighlight", 0, -48, "TOP")
        -- A pink slip asks which of your boxed Pokemon you put up.
        invite.stake = button(invite, "", 320, 26, 30, -72, function()
            invite.pick = invite.pick % math.max(1, #boxedPokemon()) + 1; invitation(invite.name, invite.doubles,
                invite.kind, invite.what)
        end)
        button(invite, "Accept", 145, 28, 30, -114, function()
            if invite.kind == "PINK" then
                local pick = boxedPokemon()[invite.pick]
                if not pick then printMessage("You need a boxed Pokemon to accept a pink slip."); return end
                send("ACCEPT\t" .. pick.key)
            else
                send("ACCEPT")
            end
            invite:Hide()
        end)
        button(invite, "Decline", 145, 28, 205, -114, function() send("DECLINE"); invite:Hide() end)
    end
    if invite.name ~= name or invite.kind ~= kind then invite.pick = 1 end
    invite.name, invite.doubles, invite.kind, invite.what = name, doubles, kind, what
    invite.label:SetText(name .. (doubles and " challenges you to a double battle!" or " challenges you!"))
    if kind == "RANKED" then
        invite.wager:SetText("Ranked ladder battle: both teams at Lv. 50, one of each species. Ratings change.")
    else
        invite.wager:SetText(kind and ("Wager (" .. (WAGER_LABEL[kind] or kind) .. "): they put up " .. (what or "?")
            .. (kind == "PINK" and "" or ", you match it") .. ". Winner takes both.") or "")
    end
    if kind == "PINK" then
        local pick = boxedPokemon()[invite.pick]
        invite.stake:SetText("You put up: " .. (pick and pick.text or "(no boxed Pokemon)") .. "  >"); invite.stake:Show()
    else
        invite.stake:Hide()
    end
    invite:Show()
end

local function refreshLobby()
    if not lobby then return end
    lobby.mode:SetText("Wild battle UI: " .. (mode == "classic" and "Classic" or "Pet battle"))
    lobby.classic:SetChecked(mode == "classic")
    if PB.allowClassic then lobby.classic:Enable() else lobby.classic:Disable() end
end

function PB.Receive(message)
    local a = split(message); local command = a[1]
    if command == "PLAYBACK" then
        playback = a[2] == "1" and state.active
        if not playback then busy = false end
    elseif command == "MODE" then
        mode = a[2]; enabled = a[4] == "1" or mode == "pet"
        PB.allowClassic = a[3] == "1"; PB.mode = mode
        BattlemonBattlesDB = BattlemonBattlesDB or {}; BattlemonBattlesDB.mode = mode
        refreshLobby()
    elseif command == "START" then start(a[2], a[3], a[4])
    elseif command == "P" or command == "E" then
        local battler = BM.ParseBattler(a)
        cryFor(command == "P" and "player" or "enemy", battler)
        state[command == "P" and "player" or "enemy"] = battler
    elseif command == "TEAMCLEAR" then state.team = {}
    elseif command == "TEAM" then
        state.team[tonumber(a[2])] = {name = a[3], level = tonumber(a[4]), hp = tonumber(a[5]),
            maxhp = tonumber(a[6]), active = (tonumber(a[7]) or 0) > 0}
    elseif command == "DOUBLES" then state.doubles = true
    elseif command == "RAID" then
        -- RAID <seconds left> <faints left> <faints allowed> <shield left> <shield max>
        state.raidInfo = {left = tonumber(a[2]) or 0, faints = tonumber(a[3]) or 0, max = tonumber(a[4]) or 0,
            shield = tonumber(a[5]) or 0, shieldMax = tonumber(a[6]) or 0, at = GetTime()}
        state.raidTotal = state.raidTotal or state.raidInfo.left
    elseif command == "RAIDLOBBY" then
        -- RAIDLOBBY <boss> <seconds> <trainers> <ready> <min level> <you ready> <form> <level> <shiny> | RAIDLOBBY CLOSE
        if a[2] == "CLOSE" then
            if raidLobby then raidLobby:Hide() end
        else
            raidLobby = raidLobby or buildRaidLobby()
            local r = raidLobby
            local seconds = tonumber(a[3]) or 0
            if not r:IsShown() or seconds > (r.total or 0) then r.total = math.max(1, seconds) end
            r.boss, r.endsAt = a[2], GetTime() + seconds
            r.humans, r.readyCount, r.minLevel = tonumber(a[4]) or 1, tonumber(a[5]) or 0, tonumber(a[6]) or 1
            r.meReady = a[7] == "1"
            r.formId, r.level, r.shiny = tonumber(a[8]) or 0, tonumber(a[9]), a[10] == "1"
            showRaidLobby()
        end
    elseif command == "RAIDSEAT" then
        -- RAIDSEAT <seat> <trainer> <pokemon> <level> <ready> <you> <form> <shiny>; "-" for an open place
        if raidLobby then
            local seat = tonumber(a[2]) or 1
            raidLobby.roster[seat] = a[3] == "-" and {open = true} or {trainer = a[3] or "?", pokemon = a[4] or "?",
                level = tonumber(a[5]) or 1, ready = a[6] == "1", you = a[7] == "1", formId = tonumber(a[8]) or 0,
                shiny = a[9] == "1"}
            drawRaidLobby()
        end
    elseif command == "RAIDTEAMCLEAR" then
        if raidLobby then raidLobby.team = {} end
    elseif command == "RAIDTEAM" then
        -- RAIDTEAM <slot> <name> <level> <hp> <maxhp> <chosen> <allowed> <form> <shiny> <best effectiveness x100>
        if raidLobby then
            raidLobby.team[tonumber(a[2]) or 1] = {name = a[3] or "?", level = tonumber(a[4]) or 1,
                hp = tonumber(a[5]) or 0, maxhp = tonumber(a[6]) or 1, chosen = a[7] == "1", allowed = a[8] == "1",
                formId = tonumber(a[9]) or 0, shiny = a[10] == "1", eff = tonumber(a[11])}
            drawRaidLobby()
        end
    elseif command == "RALLY" then
        -- RALLY <seat> <trainer> <pokemon> <level> <hp> <maxhp> <recovering 0/1> <you 0/1>
        state.rally = state.rally or {}
        state.rally[tonumber(a[2]) or 1] = {trainer = a[3] or "?", pokemon = a[4] or "?", level = tonumber(a[5]) or 1,
            hp = tonumber(a[6]) or 0, maxhp = tonumber(a[7]) or 1, down = a[8] == "1", self = a[9] == "1",
            formId = tonumber(a[10]) or 0, shiny = a[11] == "1"}
    elseif command == "P2" or command == "E2" then
        state[command == "P2" and "player2" or "enemy2"] = BM.ParseBattler(a)
        cryFor(command == "P2" and "player2" or "enemy2", state[command == "P2" and "player2" or "enemy2"])
    elseif command == "EMPTY" then
        local key = ({P = "player", E = "enemy", P2 = "player2", E2 = "enemy2"})[a[2]]
        if key then state[key] = nil end
    elseif command == "MTGT" then
        state.mtgt = state.mtgt or {}
        state.mtgt[tonumber(a[2]) or 1] = {a[3], a[4], a[5], a[6]}
    elseif command == "NEED" then
        state.need = tonumber(a[2]) or 0; state.chosen = {}
        state.cur = needs(1) and 1 or (needs(2) and 2 or 1)
    elseif command == "FIELD" then state.field = a[2] or ""
    elseif command == "TURN" then
        state.revision = tonumber(a[2]); state.phase = a[3]; state.deadline = GetTime() + (tonumber(a[4]) or 0)
        state.switchSent = false
        busy = false
    elseif command == "SHIFT" then
        -- SHIFT <revision> <trainer> <its next Pokemon>: Shift style's free switch before it comes in.
        state.revision = tonumber(a[2]) or state.revision; state.phase = "SHIFT"; state.shiftNext = a[4]
        state.shiftShown = false; busy = false
    elseif command == "WAIT" then state.phase = "WAIT"; busy = false
    elseif command == "END" then finish(a[2])
    elseif command == "LOG" then
        local line = table.concat(a, "\t", 2)
        log(line); captureResult(line)
    elseif command == "AIL" then
        local key = ({P = "player", E = "enemy", P2 = "player2", E2 = "enemy2"})[a[2]] or "enemy"
        if state[key] then state[key].status = a[3] end
    elseif command == "WEATHER" then state.weather = a[2]
    elseif command == "INVITE" then invitation(a[2], a[3] == "DOUBLES", (a[4] or "") ~= "" and a[4] or nil, a[5])
    elseif command == "INVITECLOSE" then if invite then invite:Hide() end
    elseif command == "ERROR" or command == "NOTICE" then
        busy = false; state.switchSent = false; printMessage(a[2] or ""); log(a[2] or "")
    end
    PB.Refresh()
end

function PB.Open()
    if state.active then if ui then ui.root:Show() end; return end
    if not lobby then
        lobby = panel(UIParent, 440, 410); lobby:SetPoint("CENTER"); lobby:SetFrameStrata("DIALOG")
        owned[lobby] = true
        text(lobby, "GameFontNormalLarge", 0, -20, "TOP"):SetText("BATTLEMON  |  Pet battles")
        lobby.mode = text(lobby, "GameFontHighlight", 0, -54, "TOP")
        button(lobby, "Wild Pokemon", 180, 30, 25, -90, function() lobby:Hide(); BM.StartWildBattle() end)
        button(lobby, "Duel selected player / bot", 195, 30, 220, -90, function() challenge(false) end)
        button(lobby, "My Pokemon / moves", 180, 30, 25, -137, function() BM.Send("PARTY"); BM.ShowParty() end)
        button(lobby, "Double duel selected player / bot", 195, 30, 220, -137, function() challenge(true) end)
        local classic = CreateFrame("CheckButton", "BattlemonBattlesClassicWild", lobby, "UICheckButtonTemplate")
        classic:SetWidth(26); classic:SetHeight(26); classic:SetPoint("TOPLEFT", lobby, "TOPLEFT", 25, -181)
        text(lobby, "GameFontHighlight", 55, -188):SetText("Use classic UI for wild battles")
        classic:SetScript("OnClick", function(self)
            local requested = self:GetChecked() and "classic" or "pet"
            self:SetChecked(mode == "classic") -- Confirm only after the server accepts the setting.
            if not PB.allowClassic then printMessage("Classic mode is disabled by the realm."); return end
            send("MODE\t" .. requested)
        end)
        lobby.classic = classic; PB.classicCheckbox = classic
        text(lobby, "GameFontHighlightSmall", 0, -224, "TOP"):SetText("Player and playerbot duels always use the new team UI.\nDuels use your party and equipped moves.\nFriendly duels do not spend items or award captures / XP.")
        -- Wager for the next player duel (not playerbots).
        lobby.wager = button(lobby, "Wager: No wager", 180, 26, 25, -282, function()
            wagerKind = wagerKind % #WAGERS + 1; stakePick = 1; refreshWager()
        end)
        lobby.amountLabel = text(lobby, "GameFontHighlight", 220, -288)
        lobby.amount = CreateFrame("EditBox", nil, lobby, "InputBoxTemplate")
        lobby.amount:SetWidth(120); lobby.amount:SetHeight(24); lobby.amount:SetPoint("TOPLEFT", lobby, "TOPLEFT", 280, -283)
        lobby.amount:SetAutoFocus(false); lobby.amount:SetNumeric(true); lobby.amount:SetMaxLetters(6); lobby.amount:SetText("100")
        lobby.stake = button(lobby, "", 390, 26, 25, -316, function()
            stakePick = stakePick % math.max(1, #stakeChoices()) + 1; refreshWager()
        end)
        button(lobby, "Close", 150, 26, 145, -366, function() lobby:Hide() end)
    end
    refreshLobby(); refreshWager(); lobby:Show()
end

-- Battlemon switched off (Battlemon.SetEnabled).
function PB.HideAll()
    for _, f in pairs({ lobby or false, invite or false, raidLobby or false, toast or false }) do
        if f then f:Hide() end
    end
end

SLASH_BATTLEMONBATTLES1 = "/bmb"
SlashCmdList.BATTLEMONBATTLES = function(message)
    if BM.Off() then BM.ShowHub(); return end
    local command = string.lower(string.match(message or "", "^%s*(%S*)") or "")
    if command == "duel" then send("CHALLENGE")
    elseif command == "doubles" then send("CHALLENGE\tDOUBLES")
    elseif command == "accept" then send("ACCEPT")
    elseif command == "decline" then send("DECLINE")
    elseif command == "forfeit" then endBattle()
    elseif command == "pet" or command == "classic" then send("MODE\t" .. command)
    else PB.Open() end
end

local oldForfeit = BM.ForfeitBattle
BM.ForfeitBattle = function()
    if hidingClassic then return false end
    if state.active then endBattle(); return true end
    return oldForfeit and oldForfeit() or false
end

local events = CreateFrame("Frame")
events:RegisterEvent("PLAYER_LOGIN"); events:RegisterEvent("CHAT_MSG_ADDON")
events:RegisterEvent("PLAYER_ENTERING_WORLD"); events:RegisterEvent("PLAYER_REGEN_DISABLED")
events:SetScript("OnEvent", function(_, event, ...)
    if event == "PLAYER_LOGIN" then
        BattlemonBattlesDB = BattlemonBattlesDB or {}
        local savedMode = BattlemonBattlesDB.mode
        BM.After(.2, function() send("HELLO") end)
        BM.After(.7, function() if savedMode then send("MODE\t" .. savedMode) end end)
    elseif event == "CHAT_MSG_ADDON" then
        local prefix, message, _, sender = ...
        if prefix ~= "BMB" or sender ~= UnitName("player") or BM.Off() then return end
        PB.Receive(message)
    elseif event == "PLAYER_REGEN_DISABLED" then
        if state.active then send("FORFEIT") end
        restoreWorldUI()
    elseif event == "PLAYER_ENTERING_WORLD" then
        if state.active then finish("RUN"); if ui then ui.root:Hide() end end
        BM.After(.5, function() send("HELLO") end)
    end
end)

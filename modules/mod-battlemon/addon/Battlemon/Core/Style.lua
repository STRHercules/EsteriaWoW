Battlemon = Battlemon or {}

-- Battlemon's copy of the Esteria house style (the palette and flat solid/border helpers EsteriaStyle gives the
-- Incarnations, Classless and creator screens). Kept as its own table so the addon never depends on another
-- addon's load order: same gold-on-ink look, same 1px borders, same eased tweens.
local ES = {}
Battlemon.ES = ES

ES.GOLD = { 0.91, 0.77, 0.42 }
ES.GOLD_DIM = { 0.54, 0.43, 0.18 }
ES.INK = { 0.03, 0.04, 0.055 }
ES.PANEL = { 0.07, 0.08, 0.11 }   -- a card or row a step lighter than the ink behind it
ES.TEXT = { 0.88, 0.86, 0.80 }
ES.MUTED = { 0.60, 0.59, 0.55 }
ES.GOOD = { 0.55, 0.85, 0.50 }
ES.BAD = { 0.95, 0.42, 0.36 }
ES.COOL = { 0.45, 0.65, 1.00 }
ES.FONT = "Fonts\\FRIZQT__.TTF"

function ES.Solid(parent, layer, color, a)
    local tex = parent:CreateTexture(nil, layer or "ARTWORK")
    Battlemon.Fill(tex, color[1], color[2], color[3], a or 1)
    return tex
end

function ES.Text(parent, size, color, layer)
    local fs = parent:CreateFontString(nil, layer or "OVERLAY")
    fs:SetFont(ES.FONT, size or 12, "")
    color = color or ES.TEXT
    fs:SetTextColor(color[1], color[2], color[3])
    fs:SetShadowOffset(1, -1)
    fs:SetShadowColor(0, 0, 0, 0.8)
    return fs
end

-- A 1px line on each side of the frame; returns the four lines for Tint.
function ES.Border(frame, color, a)
    local lines = {}
    for _, side in ipairs({ { "TOPLEFT", "TOPRIGHT", false }, { "BOTTOMLEFT", "BOTTOMRIGHT", false },
                            { "TOPLEFT", "BOTTOMLEFT", true }, { "TOPRIGHT", "BOTTOMRIGHT", true } }) do
        local line = ES.Solid(frame, "BORDER", color, a)
        line:SetPoint(side[1], frame, side[1], 0, 0)
        line:SetPoint(side[2], frame, side[2], 0, 0)
        if side[3] then line:SetWidth(1) else line:SetHeight(1) end
        lines[#lines + 1] = line
    end
    return lines
end

function ES.Tint(lines, color, a)
    for _, line in ipairs(lines) do
        Battlemon.Fill(line, color[1], color[2], color[3], a or 1)
    end
end

-- Cubic ease-out: a fast start and a soft landing.
function ES.Ease(t)
    return 1 - (1 - t) ^ 3
end

-- Tweens: apply(p) runs with p eased from 0 to 1 over `duration` seconds after `delay`. A tween started under a key
-- that is still running replaces it. apply(0) runs at once so the start state shows during the delay.
local tweens, driver = {}, nil
function ES.Tween(key, duration, delay, apply)
    if ES.reduceMotion or not CreateFrame then
        tweens[key] = nil
        apply(1)
        return
    end
    tweens[key] = { t = -(delay or 0), d = math.max(duration, 0.001), apply = apply }
    apply(0)
    if not driver then
        driver = CreateFrame("Frame")
        driver:SetScript("OnUpdate", function(_, elapsed)
            for k, tween in pairs(tweens) do
                tween.t = tween.t + elapsed
                if tween.t >= 0 then
                    local p = math.min(1, tween.t / tween.d)
                    -- A failing tween is dropped rather than erroring every frame.
                    if not pcall(tween.apply, ES.Ease(p)) or p >= 1 then
                        if tweens[k] == tween then tweens[k] = nil end
                    end
                end
            end
        end)
    end
end

-- A flat button: ink fill, dim-gold border that lights on hover, a soft glow. `primary` is the gold-filled call to
-- action. The text field is `.text` (and `.label`) so code that reads or sets button text keeps working.
function ES.Button(parent, width, height, text, onClick, primary)
    local b = CreateFrame("Button", nil, parent)
    b:SetSize(width, height)
    b.bg = ES.Solid(b, "BACKGROUND", primary and { 0.36, 0.25, 0.06 } or ES.PANEL, primary and 0.95 or 0.92)
    b.bg:SetAllPoints()
    b.glow = ES.Solid(b, "ARTWORK", ES.GOLD, 0)
    b.glow:SetAllPoints()
    b.lines = ES.Border(b, primary and ES.GOLD or ES.GOLD_DIM)
    b.text = ES.Text(b, primary and 13 or 12, primary and { 1, 0.92, 0.7 } or ES.TEXT)
    b.text:SetPoint("CENTER", 0, 1)
    b.text:SetText(text or "")
    b.label = b.text
    b:RegisterForClicks("LeftButtonUp", "RightButtonUp")
    b:SetScript("OnEnter", function(self)
        if self:IsEnabled() == 1 or self:IsEnabled() == true then
            Battlemon.Fill(self.glow, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0.12)
            ES.Tint(self.lines, ES.GOLD, 1)
        end
    end)
    b:SetScript("OnLeave", function(self)
        Battlemon.Fill(self.glow, ES.GOLD[1], ES.GOLD[2], ES.GOLD[3], 0)
        ES.Tint(self.lines, primary and ES.GOLD or ES.GOLD_DIM, 1)
    end)
    b:SetScript("OnClick", function(self, mouseButton)
        Battlemon.ClickSound()
        if onClick then
            onClick(self, mouseButton)
        end
    end)
    return b
end

-- A type chip: the type name on its own colour. Returns the frame; call :SetType(name) to change it.
function ES.TypePill(parent, width)
    local pill = CreateFrame("Frame", nil, parent)
    pill:SetSize(width or 64, 18)
    pill.bg = ES.Solid(pill, "BACKGROUND", ES.INK, 1)
    pill.bg:SetAllPoints()
    pill.text = ES.Text(pill, 11, { 0.05, 0.05, 0.07 })
    pill.text:SetPoint("CENTER", 0, 0)
    -- Flat lettering on a flat chip: a drop shadow under dark text on a light colour reads as a smudge.
    pill.text:SetShadowOffset(0, 0)
    pill.text:SetShadowColor(0, 0, 0, 0)
    pill.SetType = function(self, name)
        if not name or name == "" then
            self:Hide()
            return
        end
        local r, g, b = Battlemon.TypeRGB(name)
        Battlemon.Fill(self.bg, r, g, b, 1)
        -- Dark text on light types (Electric, Ice...), white on dark ones (Dragon, Ghost, Dark...).
        if 0.299 * r + 0.587 * g + 0.114 * b > 0.55 then
            self.text:SetTextColor(0.06, 0.06, 0.08)
        else
            self.text:SetTextColor(1, 1, 1)
        end
        self.text:SetText(name)
        self:Show()
    end
    return pill
end

-- A horizontal meter: a dark trough and a coloured fill that glides to each new value (a sheen on top keeps it
-- from reading flat). :SetValue(value, max, r, g, b)
local barId = 0
function ES.Bar(parent, width, height)
    barId = barId + 1
    local bar = CreateFrame("Frame", nil, parent)
    bar:SetSize(width, height)
    bar.trough = ES.Solid(bar, "BACKGROUND", { 0.10, 0.11, 0.15 }, 1)
    bar.trough:SetAllPoints()
    bar.fill = ES.Solid(bar, "ARTWORK", ES.GOLD, 1)
    bar.fill:SetPoint("TOPLEFT", 0, 0)
    bar.fill:SetPoint("BOTTOMLEFT", 0, 0)
    bar.fill:SetWidth(1)
    bar.sheen = ES.Solid(bar, "OVERLAY", { 1, 1, 1 }, 0.14)
    bar.sheen:SetPoint("TOPLEFT", bar.fill, "TOPLEFT", 0, 0)
    bar.sheen:SetPoint("TOPRIGHT", bar.fill, "TOPRIGHT", 0, 0)
    bar.sheen:SetHeight(math.max(1, math.floor(height / 2)))
    bar.frac = 0
    local key = "bm-bar" .. barId
    bar.SetValue = function(self, value, max, r, g, b)
        local frac = (max and max > 0) and math.min(1, math.max(0, (value or 0) / max)) or 0
        Battlemon.Fill(self.fill, r or ES.GOLD[1], g or ES.GOLD[2], b or ES.GOLD[3], 1)
        local from = self.frac
        self.frac = frac
        local function paint(f)
            local w = math.floor(width * f + 0.5)
            self.fill:SetWidth(math.max(1, w))
            if w > 0 then self.fill:Show(); self.sheen:Show() else self.fill:Hide(); self.sheen:Hide() end
        end
        if math.abs(from - frac) < 0.002 then
            paint(frac)
            return
        end
        ES.Tween(key, 0.35, 0, function(p) paint(from + (frac - from) * p) end)
    end
    return bar
end

-- A two-stop fade on a texture. 3.3.5 has SetGradientAlpha; colours are { r, g, b }.
function ES.Gradient(tex, orientation, c1, a1, c2, a2)
    tex:SetTexture(Battlemon.Media("white"))
    tex:SetVertexColor(1, 1, 1, 1)
    tex:SetGradientAlpha(orientation or "VERTICAL", c1[1], c1[2], c1[3], a1 or 1, c2[1], c2[2], c2[3], a2 or 1)
    return tex
end

-- A card: a panel a step lighter than the ink behind it, a 1px dim-gold edge and an optional small gold caption.
function ES.Card(parent, width, height, caption)
    local c = CreateFrame("Frame", nil, parent)
    c:SetSize(width, height)
    c.bg = ES.Solid(c, "BACKGROUND", ES.PANEL, 0.92)
    c.bg:SetAllPoints()
    c.lines = ES.Border(c, ES.GOLD_DIM)
    if caption then
        c.caption = ES.Text(c, 10, ES.GOLD)
        c.caption:SetPoint("TOPLEFT", 10, -8)
        c.caption:SetText(caption)
    end
    return c
end

-- A page header: the gold title, a muted hint under it and a rule across. Returns title, hint.
function ES.Header(frame, titleText)
    local title = ES.Text(frame, 18, ES.GOLD)
    title:SetPoint("TOPLEFT", 18, -14)
    title:SetJustifyH("LEFT")
    title:SetText(titleText or "")
    local hint = ES.Text(frame, 11, ES.MUTED)
    hint:SetPoint("TOPLEFT", 18, -38)
    hint:SetWidth(560)
    hint:SetJustifyH("LEFT")
    local rule = ES.Solid(frame, "ARTWORK", ES.GOLD_DIM, 1)
    rule:SetPoint("TOPLEFT", 16, -56)
    rule:SetPoint("TOPRIGHT", -16, -56)
    rule:SetHeight(1)
    return title, hint
end

-- A 3px accent along the left edge of a row or card (type colour, selection gold). :SetColor via Battlemon.Fill.
function ES.Stripe(frame, color, a)
    local s = ES.Solid(frame, "ARTWORK", color or ES.GOLD, a or 1)
    s:SetPoint("TOPLEFT", 0, 0)
    s:SetPoint("BOTTOMLEFT", 0, 0)
    s:SetWidth(3)
    return s
end

-- A flat text field in the house style. The global name is kept so code that looks the box up still finds it.
function ES.EditBox(parent, width, height, globalName, placeholder)
    local box = CreateFrame("EditBox", globalName, parent)
    box:SetSize(width, height)
    box:SetAutoFocus(false)
    box:SetFont(ES.FONT, 12, "")
    box:SetTextColor(ES.TEXT[1], ES.TEXT[2], ES.TEXT[3])
    box:SetTextInsets(8, 8, 2, 2)
    box.bg = ES.Solid(box, "BACKGROUND", ES.INK, 1)
    box.bg:SetAllPoints()
    box.lines = ES.Border(box, ES.GOLD_DIM)
    if placeholder then
        box.placeholder = ES.Text(box, 11, ES.MUTED)
        box.placeholder:SetPoint("LEFT", 8, 0)
        box.placeholder:SetText(placeholder)
    end
    local function sync(self)
        if self.placeholder then
            if (self:GetText() or "") == "" and not self.bmFocus then
                self.placeholder:Show()
            else
                self.placeholder:Hide()
            end
        end
    end
    box.bmSync = sync
    box:SetScript("OnEditFocusGained", function(self)
        self.bmFocus = true
        ES.Tint(self.lines, ES.GOLD, 1)
        sync(self)
    end)
    box:SetScript("OnEditFocusLost", function(self)
        self.bmFocus = nil
        ES.Tint(self.lines, ES.GOLD_DIM, 1)
        sync(self)
    end)
    box:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    box:SetScript("OnEnterPressed", function(self) self:ClearFocus() end)
    return box
end

-- Fades a frame in. Rows in a list pass a growing delay so they arrive one after another.
function ES.FadeIn(key, frame, duration, delay)
    ES.Tween(key, duration or 0.22, delay or 0, function(p) frame:SetAlpha(p) end)
end

function ES.Stagger(key, frames, step)
    for i, f in ipairs(frames) do
        if f:IsShown() then
            ES.FadeIn(key .. i, f, 0.18, (i - 1) * (step or 0.02))
        end
    end
end

-- A short flash of gold over a region (a purchase landing, a slot filled). `tex` is an overlay the caller owns.
function ES.Flash(key, tex, color, peak)
    color = color or ES.GOLD
    ES.Tween(key, 0.6, 0, function(p)
        Battlemon.Fill(tex, color[1], color[2], color[3], (peak or 0.28) * (1 - p))
    end)
end

-- A slow breathing glow: `tex` swings between lo and hi alpha every `period` seconds while `owner` is shown.
function ES.Breathe(owner, tex, color, lo, hi, period)
    color = color or ES.GOLD
    local t = 0
    owner:HookScript("OnUpdate", function(_, elapsed)
        if ES.reduceMotion then return end
        t = t + (elapsed or 0)
        local s = (math.sin(t * 2 * math.pi / (period or 2.4)) + 1) / 2
        Battlemon.Fill(tex, color[1], color[2], color[3], (lo or 0.04) + ((hi or 0.16) - (lo or 0.04)) * s)
    end)
end

-- Turns the 3D model behind a SetPokemonTexture texture into a turntable: drag to rotate, and it drifts slowly on
-- its own while nobody is holding it. Safe to call on every refresh (it wires the model once) and when the model
-- does not exist (a 2D fallback, or the headless tests).
function ES.Turntable(texture, idle)
    local model = texture and texture.battlemonModel
    if not model or model.bmSpin then
        return model
    end
    model.bmSpin = true
    model.facing = 0.4
    model:EnableMouse(true)
    model:SetScript("OnMouseDown", function(self) self.dragX = GetCursorPosition() end)
    model:SetScript("OnMouseUp", function(self) self.dragX = nil end)
    model:SetScript("OnUpdate", function(self, elapsed)
        if self.dragX then
            local x = GetCursorPosition()
            self.facing = (self.facing or 0.4) + (x - self.dragX) * 0.012
            self.dragX = x
            self:SetFacing(self.facing)
        elseif idle ~= false and not ES.reduceMotion then
            self.facing = (self.facing or 0.4) + (elapsed or 0) * (idle or 0.35)
            self:SetFacing(self.facing)
        end
    end)
    return model
end

-- Hit feedback for a battler: the sprite blinks and its model shakes sideways for half a second.
function ES.Hit(key, texture)
    ES.Tween(key, 0.5, 0, function(p)
        texture:SetAlpha(0.35 + 0.65 * math.abs(math.cos(p * 3 * math.pi)))
        local model = texture.battlemonModel
        if model then
            model:SetPosition(0, math.sin(p * 6 * math.pi) * 0.12 * (1 - p), texture.battlemonPreviewZ or 0)
        end
    end)
end

-- Opens a dialog with a short scale-and-fade, so prompts arrive rather than blink in.
function ES.PopIn(key, frame)
    ES.Tween(key, 0.2, 0, function(p)
        frame:SetAlpha(p)
        frame:SetScale(0.94 + 0.06 * p)
    end)
end

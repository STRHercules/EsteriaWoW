Battlemon = Battlemon or {}

-- Ride Fitter (/bm ridefit): moves the rider on the Pokemon you are riding, live, like the Backpack Fitter. The client
-- exe applies an offset per mount display on top of the model's seat. A player's save is their own seat, which
-- everyone sees them in (EsteriaRideSetPlayerSeat); a GM's save is the default for everyone without one of their own
-- (EsteriaRideSetSeat). The server keeps both and sends them out (src/BattlemonRide.cpp RideSeatCommand);
-- tools/stage_ride_mounts.py later bakes saved defaults into the models themselves.
-- The rider also hangs from a bone of the Pokemon: automatic (-1) takes the bone of the body right under the seat, so
-- moving the seat moves the anchor with it; < and > pick one by hand.

local ES = Battlemon.ES
local frame, title, status, saveButton, clearButton, boneText
local controls = {}
local current, loading
local bone = -1    -- the anchor bone being edited; -1 automatic
local seats = {}   -- display -> { x, y, z, bone }: the defaults, as the server has them
local mine = {}    -- the same for this player's own seats
local editor = false   -- a GM, who saves the defaults
local FIELDS = {
    { "x", "Forward / back" },
    { "y", "Left / right" },
    { "z", "Up / down" },
}
local RANGE, STEP = 1.5, 0.005

local function native()
    return EsteriaRideSeatInfo and EsteriaRideSetSeat and EsteriaRideSetPlayerSeat
end

local function values()
    local v = {}
    for _, f in ipairs(FIELDS) do
        v[f[1]] = controls[f[1]].slider:GetValue()
    end
    return v
end

local function show(v)
    loading = true
    for _, f in ipairs(FIELDS) do
        controls[f[1]].slider:SetValue(v[f[1]])
        controls[f[1]].edit:SetText(("%.3f"):format(v[f[1]]))
    end
    loading = nil
end

local function savedValues(display)
    local s = mine[display] or seats[display]
    return s and { x = s[1], y = s[2], z = s[3], bone = s[4] } or { x = 0, y = 0, z = 0, bone = -1 }
end

-- What the client hangs the rider from right now (the automatic pick follows the seat).
local function showBone()
    if not boneText then
        return
    end
    local _, _, _, _, _, _, using, count = EsteriaRideSeatInfo()
    local inUse = using and using >= 0 and (" (bone " .. using .. " of " .. (count or 0) .. ")") or " (mount loading)"
    boneText:SetText((bone < 0 and "Automatic: the body under the seat" or ("Bone " .. bone .. " (chosen)")) .. inUse)
end

-- Edits show on this player alone. This puts their saved seat (or none: the default) back, for when the panel closes or
-- edits are dropped.
local function applySaved(display)
    if not native() or not display then
        return
    end
    local s = mine[display]
    if s then
        EsteriaRideSetPlayerSeat(UnitGUID("player"), display, s[1], s[2], s[3], s[4])
    else
        EsteriaRideSetPlayerSeat(UnitGUID("player"), display)
    end
end

local function refresh()
    if not frame then
        return
    end
    Battlemon.SetButtonEnabled(saveButton, false)
    Battlemon.SetButtonEnabled(clearButton, false)
    if not native() then
        title:SetText("Client update needed")
        status:SetText("This client cannot move riders. Install the updated Wow.exe.")
        current = nil
        return
    end
    local display = EsteriaRideSeatInfo()
    if not display or display < 400000 then
        current = nil
        title:SetText("Not riding a Pokemon")
        status:SetText("Ride a Pokemon (Party > MORE > RIDE or /bm ride), then adjust your seat here.")
        return
    end
    current = display
    title:SetText("Mount display " .. display)
    local saved = savedValues(display)
    bone = saved.bone
    show(saved)
    showBone()
    Battlemon.SetButtonEnabled(saveButton, true)
    Battlemon.SetButtonEnabled(clearButton, mine[display] ~= nil or (editor and seats[display] ~= nil))
    status:SetText(mine[display] and "Your own seat, as everyone sees it."
        or seats[display] and "The default seat for everyone." or "Default seat (from the model).")
end

local function changed()
    if loading or not current or not native() then
        return
    end
    local v = values()
    for _, f in ipairs(FIELDS) do
        controls[f[1]].edit:SetText(("%.3f"):format(v[f[1]]))
    end
    EsteriaRideSetPlayerSeat(UnitGUID("player"), current, v.x, v.y, v.z, bone)
    showBone()
    status:SetText(editor and "Live preview: unsaved. Save makes it the default for everyone."
        or "Live preview: unsaved. Save to keep this seat and show it to everyone.")
end

local function build()
    frame = CreateFrame("Frame", "BattlemonRideFitter", UIParent)
    frame:SetSize(460, 400)
    frame:SetPoint("RIGHT", -60, 0)
    frame:SetFrameStrata("DIALOG")
    frame:EnableMouse(true)
    frame:SetMovable(true)
    frame:SetClampedToScreen(true)
    frame:RegisterForDrag("LeftButton")
    frame:SetScript("OnDragStart", frame.StartMoving)
    frame:SetScript("OnDragStop", frame.StopMovingOrSizing)
    tinsert(UISpecialFrames, "BattlemonRideFitter")
    ES.Solid(frame, "BACKGROUND", ES.INK, 0.96):SetAllPoints()
    ES.Border(frame, ES.GOLD)
    local heading = ES.Text(frame, 18, ES.GOLD)
    heading:SetPoint("TOPLEFT", 18, -14)
    heading:SetText("Ride Fitter")
    local close = CreateFrame("Button", nil, frame, "UIPanelCloseButton")
    close:SetPoint("TOPRIGHT", 2, 2)
    title = ES.Text(frame, 12, ES.TEXT)
    title:SetPoint("TOPLEFT", 18, -42)
    for i, f in ipairs(FIELDS) do
        local y = -72 - (i - 1) * 54
        local label = ES.Text(frame, 12, ES.TEXT)
        label:SetPoint("TOPLEFT", 18, y)
        label:SetText(f[2])
        local s = CreateFrame("Slider", "BattlemonRideFit_" .. f[1], frame, "OptionsSliderTemplate")
        s:SetSize(250, 16)
        s:SetPoint("TOPLEFT", 20, y - 20)
        s:SetMinMaxValues(-RANGE, RANGE)
        s:SetValueStep(STEP)
        _G[s:GetName() .. "Low"]:SetText(-RANGE)
        _G[s:GetName() .. "High"]:SetText(RANGE)
        _G[s:GetName() .. "Text"]:SetText("")
        local e = CreateFrame("EditBox", nil, frame, "InputBoxTemplate")
        e:SetSize(70, 22)
        e:SetAutoFocus(false)
        e:SetPoint("LEFT", s, "RIGHT", 16, 0)
        e:SetScript("OnEnterPressed", function(self)
            local v = tonumber(self:GetText())
            if v and v == v and v >= -RANGE and v <= RANGE then
                s:SetValue(v)
            else
                self:SetText(("%.3f"):format(s:GetValue()))
            end
            self:ClearFocus()
        end)
        e:SetScript("OnEscapePressed", function(self)
            self:ClearFocus()
            self:SetText(("%.3f"):format(s:GetValue()))
        end)
        -- Fine steps for the last bit of placement.
        for j, d in ipairs({ -1, 1 }) do
            local b = ES.Button(frame, 22, 22, d < 0 and "-" or "+", function()
                s:SetValue(math.max(-RANGE, math.min(RANGE, s:GetValue() + d * STEP * 2)))
            end)
            b:SetPoint("LEFT", e, "RIGHT", 6 + (j - 1) * 26, 0)
        end
        s:SetScript("OnValueChanged", changed)
        controls[f[1]] = { slider = s, edit = e }
    end
    local anchor = ES.Text(frame, 12, ES.TEXT)
    anchor:SetPoint("TOPLEFT", 18, -236)
    anchor:SetText("Anchor bone (what you move with)")
    boneText = ES.Text(frame, 11, ES.GOLD)
    boneText:SetPoint("TOPLEFT", 18, -256)
    boneText:SetWidth(300)
    boneText:SetJustifyH("LEFT")
    -- -1 (automatic), then each bone of the mount in turn.
    local function stepBone(d)
        if not current then
            return
        end
        local _, _, _, _, _, _, _, count = EsteriaRideSeatInfo()
        count = count or 0
        if count <= 0 then
            return
        end
        bone = ((bone + 1 + d) % (count + 1)) - 1
        changed()
    end
    local prevBone = ES.Button(frame, 26, 22, "<", function() stepBone(-1) end)
    prevBone:SetPoint("TOPLEFT", 326, -250)
    local nextBone = ES.Button(frame, 26, 22, ">", function() stepBone(1) end)
    nextBone:SetPoint("LEFT", prevBone, "RIGHT", 4, 0)
    local autoBone = ES.Button(frame, 50, 22, "Auto", function()
        bone = -1
        changed()
    end)
    autoBone:SetPoint("LEFT", nextBone, "RIGHT", 4, 0)
    status = ES.Text(frame, 11, ES.MUTED)
    status:SetPoint("TOPLEFT", 18, -290)
    status:SetWidth(424)
    status:SetJustifyH("LEFT")
    saveButton = ES.Button(frame, 100, 26, "Save", function()
        if not current then
            return
        end
        local v = values()
        Battlemon.Send("RIDESEATSET", ("%d\t%.4f\t%.4f\t%.4f\t%d"):format(current, v.x, v.y, v.z, bone))
        status:SetText("Saving...")
    end, true)
    saveButton:SetPoint("BOTTOMLEFT", 18, 16)
    local revert = ES.Button(frame, 100, 26, "Revert", function()
        if current then
            applySaved(current)
        end
        refresh()
    end)
    revert:SetPoint("LEFT", saveButton, "RIGHT", 8, 0)
    local zero = ES.Button(frame, 100, 26, "Zero", function()
        bone = -1
        show({ x = 0, y = 0, z = 0 })
        loading = nil
        changed()
    end)
    zero:SetPoint("LEFT", revert, "RIGHT", 8, 0)
    clearButton = ES.Button(frame, 100, 26, "Delete saved", function()
        if current then
            Battlemon.Send("RIDESEATCLEAR", tostring(current))
        end
    end)
    clearButton:SetPoint("LEFT", zero, "RIGHT", 8, 0)
    frame:SetScript("OnShow", function()
        Battlemon.Send("RIDESEATS")
        refresh()
    end)
    -- Unsaved edits are only a preview: closing puts the saved seat back.
    frame:SetScript("OnHide", function()
        applySaved(current)
    end)
    local watched, elapsed = nil, 0
    frame:SetScript("OnUpdate", function(_, dt)
        elapsed = elapsed + dt
        if elapsed < 0.5 then
            return
        end
        elapsed = 0
        local display = native() and EsteriaRideSeatInfo() or nil
        if display ~= watched then
            watched = display
            refresh()
        elseif display then
            showBone()   -- the mount finishing its load fills in the bone
        end
    end)
    frame:Hide()
end

function Battlemon.ToggleRideFitter()
    if not frame then
        build()
    end
    if frame:IsShown() then
        frame:Hide()
    else
        frame:Show()
    end
end

-- BM RIDESEAT <display> <x> <y> <z> <bone>; BM RIDESEATCLR <display>; BM RIDESEATEND <may edit>.
Battlemon.OnNet("RIDESEAT", function(a)
    local display = tonumber(a[2])
    local x, y, z, b = tonumber(a[3]), tonumber(a[4]), tonumber(a[5]), tonumber(a[6]) or -1
    if not display or not x or not y or not z then
        return
    end
    local saving = frame and frame:IsShown() and current == display and status:GetText() == "Saving..."
    seats[display] = { x, y, z, b }
    if native() then
        EsteriaRideSetSeat(display, x, y, z, b)
    end
    if saving then
        refresh()
        status:SetText("Saved: this is now the default seat for everyone.")
    end
end)

Battlemon.OnNet("RIDESEATCLR", function(a)
    local display = tonumber(a[2])
    if not display then
        return
    end
    seats[display] = nil
    if native() then
        EsteriaRideSetSeat(display)
    end
    if frame and frame:IsShown() and current == display then
        refresh()
        status:SetText("Saved seat deleted: back to the model's own seat.")
    end
end)

-- BM RIDESEATP <player guid> <display> <x> <y> <z> <bone>; BM RIDESEATPCLR <player guid> <display>.
Battlemon.OnNet("RIDESEATP", function(a)
    local guid, display = a[2], tonumber(a[3])
    local x, y, z, b = tonumber(a[4]), tonumber(a[5]), tonumber(a[6]), tonumber(a[7]) or -1
    if not guid or not display or not x or not y or not z then
        return
    end
    if native() then
        EsteriaRideSetPlayerSeat(guid, display, x, y, z, b)
    end
    if guid ~= UnitGUID("player") then
        return
    end
    mine[display] = { x, y, z, b }
    if frame and frame:IsShown() and current == display then
        refresh()
        status:SetText("Saved: everyone sees you in this seat.")
    end
end)

Battlemon.OnNet("RIDESEATPCLR", function(a)
    local guid, display = a[2], tonumber(a[3])
    if not guid or not display then
        return
    end
    if native() then
        EsteriaRideSetPlayerSeat(guid, display)
    end
    if guid ~= UnitGUID("player") then
        return
    end
    local saving = frame and status:GetText() == "Saving..."
    mine[display] = nil
    if frame and frame:IsShown() and current == display then
        refresh()
        -- For a GM the new default, which follows, finishes the save.
        status:SetText(saving and "Saving..." or "Your seat was deleted: back to the default.")
    end
end)

Battlemon.OnNet("RIDESEATEND", function(a)
    editor = a[2] == "1"
    if frame and frame:IsShown() then
        refresh()
    end
end)

-- Every client takes the saved seats once it is in the world.
local loader = CreateFrame("Frame")
loader:RegisterEvent("PLAYER_ENTERING_WORLD")
loader:SetScript("OnEvent", function(self)
    self:UnregisterAllEvents()
    Battlemon.Send("RIDESEATS")
end)

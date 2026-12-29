Battlemon = Battlemon or {}

-- The OPTIONS page: two columns of setting rows (name, one-line hint, a button on the right that shows the value and
-- steps it). Client settings live in BattlemonDB.options (Profile.lua); EXP Share and battle speed are stored by the
-- server (OPTION lines) so they apply wherever this character battles.

local ui
local ROW_H, COL_W = 40, 400 -- one line of hint each; longer ones are cut, so keep them short

local SPEEDS = { [0] = "Normal", [1] = "Fast", [2] = "Fastest" }
local SCALES = { 0.8, 0.9, 1.0, 1.1, 1.2 }
local EVOLVE = { ask = "Ask", always = "Always", never = "Never" }
local EVOLVE_NEXT = { ask = "always", always = "never", never = "ask" }

local function onOff(v)
    return v and "|cff8cd980ON|r" or "|cff9a978cOFF|r"
end

local function toggle(key)
    return {
        value = function() return onOff(Battlemon.GetOption(key)) end,
        click = function() Battlemon.SetOption(key, not Battlemon.GetOption(key)) end,
    }
end

local function leadId()
    local slots = Battlemon.state.partySlots or {}
    return slots[1] or 0
end

local SECTIONS = {
    { column = 1, title = "BATTLEMON", rows = {
        { label = "Battlemon", hint = "OFF hides all of it. /bm brings this page back.",
          value = function() return onOff(not Battlemon.Off()) end,
          click = function()
              if not Battlemon.SetEnabled(Battlemon.Off()) then Battlemon.Print("Finish your battle first.") end
          end },
    } },
    { column = 1, title = "BATTLE", rows = {
        { label = "Exp. Share", hint = "The whole party earns EXP; the bench gets half.",
          value = function() return onOff(Battlemon.GetServerOption("expshare", 1) == 1) end,
          click = function()
              Battlemon.SetServerOption("expshare", Battlemon.GetServerOption("expshare", 1) == 1 and 0 or 1)
          end },
        { label = "Battle speed", hint = "Time given to each attack and ball wobble.",
          value = function() return SPEEDS[Battlemon.GetServerOption("battlespeed", 0)] or "Normal" end,
          click = function()
              Battlemon.SetServerOption("battlespeed", (Battlemon.GetServerOption("battlespeed", 0) + 1) % 3)
          end },
        { label = "Battle style", hint = "Shift: switch when a trainer's Pokémon faints.",
          value = function() return Battlemon.GetServerOption("battlestyle", 0) == 1 and "Shift" or "Set" end,
          click = function()
              Battlemon.SetServerOption("battlestyle", Battlemon.GetServerOption("battlestyle", 0) == 1 and 0 or 1)
          end },
        { label = "Battle transition", hint = "The curtain cut into and out of a battle.", toggle = "transition" },
        { label = "Level-up window", hint = "Stat gains and new totals on a level up.",
          toggle = "levelUpWindow" },
        { label = "Catch toasts", hint = "Cards for throws, wobbles and catches.", toggle = "toasts" },
        { label = "Challenge mode", hint = "Nuzlocke and more: start before your 2nd catch.",
          value = function() return Battlemon.ChallengeLabel and Battlemon.ChallengeLabel() or "Off" end,
          click = function() if Battlemon.ShowChallenge then Battlemon.ShowChallenge() end end },
    } },
    { column = 2, title = "OVERWORLD", rows = {
        { label = "Follower", hint = "Your lead Pokémon walks behind you.",
          value = function() return onOff((Battlemon.state.followerId or 0) ~= 0) end,
          click = function()
              Battlemon.Send("FOLLOW", tostring((Battlemon.state.followerId or 0) ~= 0 and 0 or leadId()))
          end },
        { label = "World announcements", hint = "Outbreaks and other [Battlemon] chat lines.",
          toggle = "announcements" },
    } },
    { column = 1, title = "SOUND", rows = {
        { label = "Battle music", hint = "The wild battle theme while a fight lasts.", toggle = "music" },
        { label = "UI sounds", hint = "The click on Battlemon buttons.", toggle = "uiSounds" },
        { label = "Pokémon cries", hint = "On send-out, fainting, and in the Pokédex.",
          toggle = "cries" },
    } },
    { column = 2, title = "PROMPTS", rows = {
        { label = "Nickname after catch", hint = "Offer a nickname right after a catch.",
          toggle = "nickname" },
        { label = "New moves", hint = "With four moves: ask what to forget, or skip.",
          value = function() return Battlemon.GetOption("learnMoves") == "skip" and "Never learn" or "Ask" end,
          click = function()
              Battlemon.SetOption("learnMoves", Battlemon.GetOption("learnMoves") == "skip" and "ask" or "skip")
          end },
        { label = "Evolution", hint = "Ask each time, always evolve, or never.",
          value = function() return EVOLVE[Battlemon.GetOption("evolve")] or "Ask" end,
          click = function() Battlemon.SetOption("evolve", EVOLVE_NEXT[Battlemon.GetOption("evolve")] or "ask") end },
    } },

    { column = 2, title = "WINDOW", rows = {
        { label = "Window scale", hint = "Size of the Battlemon window.",
          value = function() return string.format("%d%%", math.floor(Battlemon.GetOption("uiScale") * 100 + 0.5)) end,
          click = function()
              local now, nextScale = Battlemon.GetOption("uiScale"), SCALES[1]
              for i, s in ipairs(SCALES) do
                  if math.abs(s - now) < 0.01 then nextScale = SCALES[i % #SCALES + 1] end
              end
              Battlemon.SetOption("uiScale", nextScale)
          end },
        { label = "Reduce motion", hint = "Skip slides, fades and pop-ins.", toggle = "reduceMotion" },
        { label = "Separate windows", hint = "Each page in its own window.",
          value = function() return onOff(not Battlemon.Unified()) end,
          click = function() Battlemon.SetSplitMode(Battlemon.Unified()) end },
        { label = "Window positions", hint = "Move every window back to the centre.",
          value = function() return "Reset" end,
          click = function() if Battlemon.ResetWindows then Battlemon.ResetWindows() end end },
    } },
}

function Battlemon.RefreshOptions()
    if not ui or not ui.frame:IsShown() then
        return
    end
    for _, row in ipairs(ui.rows) do
        row.button.text:SetText(row.def.value())
    end
end

function Battlemon.BuildOptions()
    if ui then
        return ui.frame
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonOptionsFrame", 848, 552)
    local title = ES.Text(f, 18, ES.GOLD)
    title:SetPoint("TOPLEFT", 20, -16)
    title:SetText("OPTIONS")
    local note = ES.Text(f, 11, ES.MUTED)
    note:SetPoint("TOPLEFT", 20, -40)
    note:SetText("Exp. Share, battle speed and battle style are saved on the server; the rest on this computer.")

    local rows = {}
    local y = { -70, -70 }
    for _, section in ipairs(SECTIONS) do
        local col = section.column
        local x = col == 1 and 20 or (40 + COL_W)
        local head = ES.Text(f, 12, ES.GOLD)
        head:SetPoint("TOPLEFT", x, y[col])
        head:SetText(section.title)
        local rule = ES.Solid(f, "ARTWORK", ES.GOLD_DIM, 0.8)
        rule:SetPoint("TOPLEFT", x, y[col] - 16)
        rule:SetWidth(COL_W)
        rule:SetHeight(1)
        y[col] = y[col] - 24
        for i, def in ipairs(section.rows) do
            if def.toggle then
                local t = toggle(def.toggle)
                def.value, def.click = t.value, t.click
            end
            local bg = ES.Solid(f, "BORDER", ES.PANEL, i % 2 == 0 and 0.9 or 0.45)
            bg:SetPoint("TOPLEFT", x, y[col])
            bg:SetWidth(COL_W)
            bg:SetHeight(ROW_H - 4)
            local label = ES.Text(f, 13, ES.TEXT)
            label:SetPoint("TOPLEFT", x + 10, y[col] - 4)
            label:SetText(def.label)
            local hint = ES.Text(f, 10, ES.MUTED)
            hint:SetPoint("TOPLEFT", x + 10, y[col] - 20)
            hint:SetWidth(COL_W - 130)
            hint:SetHeight(12) -- one line: a longer hint is cut off instead of running into the next row
            hint:SetJustifyH("LEFT")
            hint:SetText(def.hint)
            local button = ES.Button(f, 104, 24, "", function()
                def.click()
                Battlemon.RefreshOptions()
            end)
            button:SetPoint("TOPRIGHT", f, "TOPLEFT", x + COL_W - 8, y[col] - 6)
            rows[#rows + 1] = { def = def, button = button }
            if def.label == "Battlemon" then f.offButton = button end
            y[col] = y[col] - ROW_H
        end
        y[col] = y[col] - 12
    end
    ui = { frame = f, rows = rows }
    f:SetScript("OnShow", function()
        Battlemon.Send("CHALLENGE")
        Battlemon.RefreshOptions()
    end)
    return f
end

-- After a catch, offer a nickname for the new Pokémon: the catch line names it, and the owned list that follows
-- carries its id (the highest id that was not there before the catch).
local nick = {}

local function maxOwnedId()
    local best = 0
    for id in pairs(Battlemon.state.owned or {}) do
        if id > best then best = id end
    end
    return best
end

local function buildNickPrompt()
    if nick.frame then
        return nick.frame
    end
    local ES = Battlemon.ES
    local f = Battlemon.MakeWindow("BattlemonNicknameFrame", 380, 150)
    nick.title = ES.Text(f, 15, ES.GOLD)
    nick.title:SetPoint("TOP", 0, -18)
    nick.title:SetWidth(340)
    nick.edit = ES.EditBox(f, 260, 24, "BattlemonNicknameEdit", "Nickname")
    nick.edit:SetPoint("TOP", 0, -52)
    nick.edit:SetMaxLetters(12)
    local function save()
        local name = nick.edit:GetText() or ""
        if name ~= "" and nick.id then
            Battlemon.Send("NICK", nick.id .. "," .. name)
        end
        f:Hide()
    end
    nick.edit:SetScript("OnEnterPressed", save)
    nick.edit:SetScript("OnEscapePressed", function() f:Hide() end)
    local ok = ES.Button(f, 120, 28, "Nickname", save, true)
    ok:SetPoint("BOTTOMRIGHT", f, "BOTTOM", -6, 16)
    local no = ES.Button(f, 120, 28, "No thanks", function() f:Hide() end)
    no:SetPoint("BOTTOMLEFT", f, "BOTTOM", 6, 16)
    f:Hide()
    nick.frame = f
    return f
end

local watcher = CreateFrame("Frame")
watcher:Hide()
watcher:SetScript("OnUpdate", function(self)
    if not nick.at or GetTime() - nick.at > 6 then
        self:Hide()
        return
    end
    local id = maxOwnedId()
    if id <= nick.before then
        return
    end
    self:Hide()
    nick.id = id
    local f = buildNickPrompt()
    nick.title:SetText(string.format("Give a nickname to %s?", nick.name))
    nick.edit:SetText("")
    f:Show()
    nick.edit:SetFocus()
end)

Battlemon.PacketTap = function(cmd, a)
    if cmd ~= "MSG" or not Battlemon.GetOption("nickname") then
        return
    end
    local caught = string.match(table.concat(a, "\t", 2), "^Gotcha! (.+) was caught!$")
    if caught then
        caught = string.gsub(caught, "^SHINY ", "")
        nick.name, nick.at, nick.before = caught, GetTime(), maxOwnedId()
        watcher:Show()
    end
end

-- World announcements off: drop the server's gold [Battlemon] system lines (outbreaks) from every chat frame.
-- Battlemon off: drop every Battlemon line; the server starts each with this colour (BattlemonChat.h).
if ChatFrame_AddMessageEventFilter then
    ChatFrame_AddMessageEventFilter("CHAT_MSG_SYSTEM", function(_, _, message)
        if type(message) ~= "string" then
            return false
        end
        if Battlemon.Off() and string.find(message, "|cffe8c46b", 1, true) then
            return true
        end
        if not Battlemon.GetOption("announcements") and string.find(message, "[Battlemon]", 1, true) then
            return true
        end
        return false
    end)
end

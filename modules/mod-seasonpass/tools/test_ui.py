"""Loads the Dream Path window with UI mocks and checks the bars and the Renown tab. Needs lupa."""
from pathlib import Path
from lupa.lua51 import LuaRuntime

UI = Path(__file__).resolve().parent.parent / "SeasonPassUI"
MOCKS = r'''
tinsert, tremove, strsplit = table.insert, table.remove, function(_, s) return s end
UISpecialFrames, StaticPopupDialogs, SlashCmdList, frames, regions, level = {}, {}, {}, {}, {}, 80
YES, NO, NUM_CHAT_WINDOWS, RAID_CLASS_COLORS = "Yes", "No", 0, {}
local methods = {}
function methods:SetScript(k, f) self.scripts[k] = f end
function methods:GetScript(k) return self.scripts[k] end
function methods:HookScript(k, f) self.scripts[k] = f end
function methods:RegisterEvent(e) self.events[e] = true end
function methods:Show() self.shown = true end
function methods:Hide() self.shown = false end
function methods:IsShown() return self.shown end
function methods:SetText(t) self.text = t end
function methods:GetText() return self.text end
function methods:SetWidth(w) self.w = w end
function methods:SetHeight(h) self.h = h end
function methods:SetHitRectInsets(l, r, t, b) self.insetBottom = b end
function methods:GetWidth() return self.w or 100 end
function methods:GetHeight() return self.h or 20 end
function methods:SetValue(v) self.value = v end
function methods:GetFrameLevel() return 1 end
function methods:GetEffectiveScale() return 1 end
function methods:GetFont() return "font", 12 end
function methods:GetTextColor() return 1, 1, 1 end
function methods:GetRegions() end
function methods:GetChildren() end
function methods:GetObjectType() return "Frame" end
local meta = { __index = function(_, k)
    if methods[k] then return methods[k] end
    if k:match("^Create") then return function() return newObject() end end
    if k:match("^Get") then return function() end end
    if k:match("^%u") then return function() end end
end }
function newObject()
    local o = setmetatable({ scripts = {}, events = {}, shown = true }, meta)
    regions[#regions + 1] = o
    return o
end
function CreateFrame(_, name) local f = newObject(); if name then _G[name] = f end; frames[#frames + 1] = f; return f end
function CreateFont() return newObject() end
UIParent, Minimap, GameTooltip, DEFAULT_CHAT_FRAME = newObject(), newObject(), newObject(), newObject()
function UnitLevel() return level end
function UnitXP() return 30 end
function UnitXPMax() return 100 end
function UnitName() return "Tester" end
function UnitClass() return "Mage", "MAGE" end
function UnitStat() return 1, 1 end
function UnitAttackPower() return 1, 1, 1 end
function GetCritChance() return 1 end
function GetMoney() return 1 end
function GetItemCount() return 7 end
function GetItemInfo() end
function GetItemIcon() end
function GetTime() return 0 end
function GetCoinTextureString(c) return tostring(c) end
for _, f in ipairs({ "PlaySound", "PlaySoundFile", "SendChatMessage", "RequestTimePlayed", "hooksecurefunc",
    "ChatFrame_AddMessageEventFilter" }) do _G[f] = function() end end
setmetatable(_G, { __index = function(_, k) -- a template's named children
    if type(k) == "string" and k:match("^SeasonPass.*(%u%l+)$") or tostring(k):match("IconTexture$") then return newObject() end
end })
function system(msg)
    for _, f in ipairs(frames) do
        if f.events.CHAT_MSG_SYSTEM then f.scripts.OnEvent(f, "CHAT_MSG_SYSTEM", msg) end
    end
end
function find(text)
    for _, o in ipairs(regions) do if tostring(rawget(o, "text")):find(text, 1, true) then return true end end
    return false
end
'''


def main():
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.execute(MOCKS)
    for name in (UI / "SeasonPassUI.toc").read_text(encoding="utf-8").split():
        if name.endswith(".lua"):
            lua.execute((UI / name).read_text(encoding="utf-8"))
    find = lua.globals().find
    lua.execute("SeasonPass_ApplyTexts(); SeasonPassFrame.shown = true")

    lua.execute('level = 42; system("BPSYNC:1250:12:0:0:100:100:0:0:1:0:1"); system("BPRENOWN:0:0:100:0:25")')
    assert find("Dream Path 12  —  50 / 100") and find("Character level 42  —  30%")
    assert find("Opens at Dream Path tier 100 (you are at tier 12)") and lua.eval("SeasonPassHUDFrame.h") == 33

    lua.execute('level = 80; system("BPSYNC:10000:100:0:0:100:100:0:0:1:0:1"); system("BPRENOWN:72:35:100:75:25")')
    assert lua.eval('(function() for _, o in ipairs(regions) do if rawget(o, "text") == "Renown 72 - 35/100" then '
                    'return true end end end)()'), "the bar shows only the Renown level"
    assert find("35 / 100 to Renown 73") and find("Dreamshards earned from Renown")
    assert lua.eval('(function() for _, o in ipairs(regions) do if rawget(o, "text") == 75 then return true end end end)()')
    assert lua.eval("SeasonPassHUDFrame.h") == 33, "the bar stays where it was, clear of the action bar"
    assert lua.eval("SeasonPassHUDFrame.insetBottom") == 15, "the empty level row takes no clicks at 80"
    assert not find("restige"), "nothing in the window mentions prestige"
    print("SeasonPassUI: all checks passed")


if __name__ == "__main__":
    main()

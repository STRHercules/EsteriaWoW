"""Drive the DexNav page (addon/Battlemon/UI/DexNavFrame.lua) in Lua 5.1 with the real catalog: the item's list opens
the window, species show as caught / seen / not seen, SEARCH sends the request, a find starts the radar and the
PING ticker, and the find going away after a battle reports the chain.

    python tests/test_dexnav_addon.py ["<client>/Interface/AddOns/Battlemon"]

Source files come from this repository; the generated data files (not in the repository) from the installed copy.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import addon_harness  # noqa: E402

REPO = Path(__file__).resolve().parents[1] / 'addon' / 'Battlemon'
INSTALLED = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('G:/3.3.5a - Dev/Interface/AddOns/Battlemon')


# The harness reads every .toc file from one folder; overlay the repository's source on the installed data.
def pick(name):
    return REPO / name if (REPO / name).exists() else INSTALLED / name


class Root:
    def __truediv__(self, name):
        return pick(name)


lua = addon_harness.load(Root())
for name in ('Wild.lua', 'Habitat.lua'):
    lua.execute(pick('Data/' + name).read_text(encoding='utf-8'))
lua.execute(r"""
function texts()
  local out = {}
  for _, f in ipairs(BM_FRAMES) do
    local t = f.GetText and f:GetText()
    if t and t ~= "" then out[#out + 1] = t end
  end
  return table.concat(out, "\n")
end
local function has(want) return string.find(texts(), want, 1, true) end

-- Pikachu caught (any of its forms), Pidgey searched before, Rattata never seen.
local pikachuForm
for fid, form in pairs(Battlemon.Forms) do
  if tonumber(form.species_id) == 25 then pikachuForm = fid break end
end
assert(pikachuForm, 'no Pikachu form in the catalog')
receive('DEX\t' .. pikachuForm .. '\t0')

receive('DNLIST\t1\t12\t10\t0\t0')
receive('DNSP\t16:400:3\t19:350:0\t25:5:0')
receive('DNEND')
assert(_G.BattlemonDexNavFrame:IsShown(), 'using the item opens the DexNav')
assert(has('Pikachu') and has('Pidgey') and has('???'), texts())
assert(not has('Rattata'), 'an unseen species shows as ???')
assert(has('40%') and has('0.5%') and has('Search Lv.3'), texts())

local nav = Battlemon.state.dexnav
assert(Battlemon.DexNavStatus(nav.list[3]) == 'caught')
assert(Battlemon.DexNavStatus(nav.list[1]) == 'seen')
assert(Battlemon.DexNavStatus(nav.list[2]) == 'unseen')
assert(Battlemon.DexNavDirection(0) == 'ahead' and Battlemon.DexNavDirection(90) == 'left'
       and Battlemon.DexNavDirection(270) == 'right' and Battlemon.DexNavDirection(350) == 'ahead'
       and Battlemon.DexNavDirection(200) == 'behind')

-- Pick Rattata and search.
for _, f in ipairs(BM_FRAMES) do
  if f.speciesId == 19 and f.bmScripts.OnClick then click(f) break end
end
for i = #sent, 1, -1 do sent[i] = nil end
click(button('SEARCH'))
assert(sent[#sent] == 'DEXNAV\tSEARCH\t19', tostring(sent[#sent]))

receive('DNFOUND\t19\t30\t7\t1\t2\t1\t38\t90')
assert(has('Rattata Lv.7: 38 yd left'), texts())
-- A find folds the page away into the mini radar, which keeps the text and offers DEXNAV / STOP.
assert(not _G.BattlemonDexNavFrame:IsShown(), 'the window folds away once something is found')
assert(_G.BattlemonDexNavMini and _G.BattlemonDexNavMini:IsShown(), 'the mini radar shows while a find is out')
assert(nav.chain == 2 and nav.list[2].searches == 1)
assert(Battlemon.DexNavStatus(nav.list[2]) == 'seen', 'a search marks the species seen')
local found = false
for _, line in ipairs(printed) do if string.find(line, "shiny", 1, true) then found = true end end
assert(found, 'a shiny find says so')

-- The ticker pings while a find is out, even with the window closed.
_G.BattlemonDexNavFrame:Hide()
for i = #sent, 1, -1 do sent[i] = nil end
for _, f in ipairs(BM_FRAMES) do
  if f.bmScripts.OnUpdate and not f.bmParent then f.bmScripts.OnUpdate(f, 1.1) end
end
assert(sent[1] == 'DEXNAV\tPING', tostring(sent[1]))
receive('DNPOS\t3\t0')
assert(nav.target.yards == 3)
Battlemon.ShowDexNav()
assert(has('right here'), texts())

receive('DNGONE\t1\t2')
assert(nav.target == nil and has('grow the chain'), texts())
for i = #sent, 1, -1 do sent[i] = nil end
for _, f in ipairs(BM_FRAMES) do
  if f.bmScripts.OnUpdate and not f.bmParent then f.bmScripts.OnUpdate(f, 5) end
end
for _, s in ipairs(sent) do assert(s ~= 'DEXNAV\tPING', 'no pings once the find is gone') end

receive('DNFAIL\tThat Pokemon does not live here right now.')
assert(has('does not live here'), texts())
assert(not _G.BattlemonDexNavMini:IsShown(), 'no mini radar without a find')

-- /bm dexnav opens its own window (not a page of the main window) and asks for the list.
_G.BattlemonDexNavFrame:Hide()
for i = #sent, 1, -1 do sent[i] = nil end
SlashCmdList.BATTLEMON('dexnav')
assert(_G.BattlemonDexNavFrame:IsShown(), '/bm dexnav opens the DexNav window')
assert(_G.BattlemonDexNavFrame.bmParent ~= _G.BattlemonMainFrame, 'never a page of the main window')
assert(sent[#sent] == 'DEXNAV\tLIST', tostring(sent[#sent]))
-- The - button folds it into the radar even with no find out; DEXNAV unfolds it; the radar's X puts it away.
nav.status = nil -- (the last failure's text would show on the radar instead)
click(button('-'))
assert(not _G.BattlemonDexNavFrame:IsShown() and _G.BattlemonDexNavMini:IsShown(), 'folds into the radar')
assert(has('No search'), texts())
click(button('DEXNAV'))
assert(_G.BattlemonDexNavFrame:IsShown() and not _G.BattlemonDexNavMini:IsShown(), 'DEXNAV unfolds it')
click(button('-'))
for _, f in ipairs(BM_FRAMES) do
  if f.bmParent == _G.BattlemonDexNavMini and f.bmKind == 'Button' and not f.text and f.bmScripts.OnClick then
    f.bmScripts.OnClick(f) break
  end
end
assert(not _G.BattlemonDexNavMini:IsShown(), 'the X puts the radar away')

-- Wonder Trade and the Auction House are rows of the main window.
Battlemon.ShowHub()
click(button('WONDER TRADE'))
assert(_G.BattlemonWonderFrame:IsShown(), 'WONDER TRADE row')
click(button('AUCTION HOUSE'))
assert(_G.BattlemonAuctionFrame:IsShown() and not _G.BattlemonWonderFrame:IsShown(), 'AUCTION HOUSE row')
print('PASS: DexNav list (caught / seen / ???), chances and search levels, SEARCH, the find, radar text, the '
  .. 'PING ticker with the window closed, the chain after a battle, failures, the own window, folding to the radar, the main window rows')
""")

"""Run the real addon in Lua 5.1: hovering a sealed Pokemon's ball asks MONINFO once and shows what the server sends.

    python tests/test_ball_tooltip_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
date = date or os.date -- WoW's global; the mocks lack it
local lines = {}
local tip = GameTooltip
tip.link = nil
function tip:GetItem() return 'Ball', self.link end
function tip:AddLine(text) lines[#lines + 1] = text end
function tip:AddDoubleLine(left, right) lines[#lines + 1] = left .. ' | ' .. right end
function tip:IsShown() return true end
function tip:Show() end
Battlemon.Abilities = { BLAZE = { name = 'Blaze' } }
Battlemon.DataLoaded = true
Battlemon.Forms = { [8] = { name = 'Charizard' } }
Battlemon.Items = { ULTRABALL = { name = 'Ultra Ball' }, LEFTOVERS = { name = 'Leftovers' } }
Battlemon.MovesByInternal = { FLAMETHROWER = { name = 'Flamethrower' } }
local hover = tip.bmScripts.OnTooltipSetItem

-- Not a sealed ball (a Potion, or a ball without the tag): nothing is asked.
tip.link = '|cffffffff|Hitem:965017:0:0:0:0:0:0:0:80|h[Potion]|h|r'
hover(tip)
tip.link = '|cff1eff00|Hitem:4936106:0:0:0:0:0:0:0:80|h[Ultra Ball: Charizard]|h|r'
hover(tip)
assert(#sent == 0, 'only tagged balls ask: ' .. tostring(sent[1]))

-- A tagged Ultra Ball holding Pokemon 77.
tip.link = '|cff1eff00|Hitem:4936106:1000000077:0:0:0:0:0:0:80|h[Ultra Ball: Charizard]|h|r'
hover(tip)
assert(sent[#sent] == 'MONINFO\t77', tostring(sent[#sent]))
hover(tip)
assert(#sent == 1, 'a second hover while waiting does not ask again')

receive('MON1\t77\t8\t1\t36\tM\t3\tBLAZE\tLEFTOVERS\tZach\tSparky')
receive('MON2\t77\t120\t90\t80\t110\t85\t100\t31\t20\t31\t0\t15\t31\t252\t0\t0\t252\t0\t4')
assert(#lines == 0, 'nothing is shown until all three parts are in')
receive('MON3\t77\tULTRABALL\t1\t12\t1764158400\tFLAMETHROWER\t-\t-\t-\t70')
local all = table.concat(lines, '\n')
for _, want in ipairs({ '"Sparky"  (Charizard)', 'Shiny', 'Lv. 36', 'Ability: Blaze', 'Leftovers', 'HP       120',
                        '31|r  /  252', 'Moves: Flamethrower', 'OT: Zach', 'Caught in Ultra Ball at Lv. 12' }) do
  assert(string.find(all, want, 1, true), 'missing ' .. want .. ' in:\n' .. all)
end

-- Cached: hovering again shows it at once without asking.
lines = {}
hover(tip)
assert(#sent == 1 and #lines > 5, 'cached hover')
print('PASS: tagged balls ask MONINFO once, untagged items do not, the tooltip shows stats, IVs/EVs, moves and OT')
""")

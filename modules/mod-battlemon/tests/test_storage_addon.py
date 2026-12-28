"""Storage on the Party page: nicknames, boxes with names, search, and the Pokerus tag, through the real callbacks.

    python tests/test_storage_addon.py "<Battlemon addon dir with the generated Data/>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local function shownIds()
 local out = {}
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='Button' and f.ownedId and f.bmShown and f.star then out[#out+1]=f.ownedId end
 end
 table.sort(out)
 return table.concat(out, ',')
end
local function text(needle)
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='FontString' and f:GetText() and string.find(f:GetText(), needle, 1, true) then return f:GetText() end
 end
end

-- Three Pokemon: a nicknamed Raichu in box 2 with Pokerus, a cured Pecharunt, an unboxed one.
receive('OWNEDBEGIN')
receive('OWNED\t9001\t2065\t20\t0\tM\t40\tTHUNDERSHOCK\t\t\t\tRaichu\tBM3D_2065\t0\t0\t\tSparky\t2\t1')
receive('OWNED\t9002\t2971\t20\t0\tN\t40\tTACKLE\t\t\t\tPecharunt\tBM3D_2971\t0\t0\t\t\t0\t2')
receive('OWNED\t9003\t2065\t5\t0\tF\t40\tTACKLE\t\t\t\tRaichu\tBM3D_2065\t0\t0\t\t\t0\t0')
receive('OWNEDEND')
receive('BOXES\t\tElectric\t\t\t\t\t\t')
receive('PARTYSLOTS\t9001\t0\t0\t0\t0\t0')
local o = Battlemon.state.owned
assert(Battlemon.HasCaught(2065) and not Battlemon.HasCaught(1), 'a fresh catch counts before the Pokedex list is resent')
assert(o[9001].nick=='Sparky' and o[9001].box==2 and o[9001].pokerus==1, 'storage fields parsed')
assert(o[9002].pokerus==2 and o[9003].box==0 and o[9003].nick=='')
assert(Battlemon.BoxName(2)=='Electric' and Battlemon.BoxName(3)=='Box 3', 'named and default boxes')
assert(Battlemon.OwnedName(o[9001])=='Sparky' and Battlemon.OwnedName(o[9003])=='Raichu', 'nickname wins')

Battlemon.ShowParty()
assert(shownIds()=='9001,9002,9003', 'ALL shows everyone: '..shownIds())
assert(text('Sparky'), 'the nickname is shown in the list')
assert(text('PKRS'), 'an infected Pokemon carries the Pokerus tag')
assert(text(':)'), 'a cured one carries the smiley')

-- Search by nickname, species and type.
BattlemonPartySearch:SetText('spark'); BattlemonPartySearch.bmScripts.OnTextChanged(BattlemonPartySearch)
assert(shownIds()=='9001', 'search by nickname: '..shownIds())
BattlemonPartySearch:SetText('raichu'); BattlemonPartySearch.bmScripts.OnTextChanged(BattlemonPartySearch)
assert(shownIds()=='9001,9003', 'search by species: '..shownIds())
BattlemonPartySearch:SetText(''); BattlemonPartySearch.bmScripts.OnTextChanged(BattlemonPartySearch)

-- The box browser: > twice reaches box 2, which holds only Sparky.
click(button('>')); click(button('>'))
assert(shownIds()=='9001', 'box 2 holds Sparky: '..shownIds())
assert(text('ELECTRIC'), 'the box name heads the list')

-- TO BOX stores the selected Pokemon in the box being viewed.
click(button('<'))
assert(shownIds()=='', 'box 1 is empty: '..shownIds())
click(button('<'))
local r = row(9003); r.bmScripts.OnClick(r)
click(button('>'))
-- The rarer actions sit behind MORE; TO BOX names the box being viewed.
click(button('MORE  ^'))
click(button('TO BOX 1'))
assert(sent[#sent]=='BOX\t9003,1', sent[#sent])

-- NICKNAME opens the field; Enter sends the cleaned name.
click(button('MORE  ^'))
click(button('NICKNAME'))
assert(BattlemonPartyNameEdit.bmShown, 'the name field opens')
BattlemonPartyNameEdit:SetText('Zap|cff|r,,y')
BattlemonPartyNameEdit.bmScripts.OnEnterPressed(BattlemonPartyNameEdit)
assert(sent[#sent]=='NICK\t9003,Zapcffry', sent[#sent])
assert(not BattlemonPartyNameEdit.bmShown, 'and closes')
""")
print('PASS: storage fields, nicknames, box names, Pokerus tags, search, box browser, TO BOX, NICKNAME.')

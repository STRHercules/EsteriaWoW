"""Drive a Wonder Trade in the real addon through the real protocol callbacks.

    python tests/test_wonder_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local function textOf(needle)
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='FontString' and f:GetText() and string.find(f:GetText(), needle, 1, true) then return f:GetText() end
 end
end
local function last() return sent[#sent] end
-- The main window's rail has a WONDER TRADE row too: take the button inside the Wonder Trade window.
local function wonderButton(text)
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='Button' and f.bmParent==BattlemonWonderFrame and f.text and f.text:GetText()==text then return f end
 end
 error('Missing button '..text)
end

receive('OWNEDBEGIN')
receive('OWNED\t9001\t2065\t20\t0\tM\t40\tTHUNDERSHOCK\tGROWL\t\t\tRaichu\tBM3D_2065\t0\t0')
receive('OWNED\t9002\t2971\t20\t0\tN\t40\tTACKLE\t\t\t\tPecharunt\tBM3D_2971\t1\t0')
receive('OWNEDEND')
receive('PARTYSLOTS\t9001\t0\t0\t0\t0\t0')

-- /bm wonder opens the window; nothing can be sent until a Pokemon is picked.
SlashCmdList.BATTLEMON('wonder')
assert(BattlemonWonderFrame.bmShown, 'the Wonder Trade window opens')
assert(last()=='PARTY', 'it asks for a fresh collection')
assert(wonderButton('WONDER TRADE').bmEnabled==false and button('STOP WAITING').bmEnabled==false)
assert(textOf('Pick a Pok'), 'it explains what to do')

-- Pick one and put it up.
local r=row(9002); r.bmScripts.OnClick(r)
assert(wonderButton('WONDER TRADE').bmEnabled==true)
assert(textOf('Pecharunt'), 'the offered Pokemon is shown')
click(wonderButton('WONDER TRADE')); assert(last()=='TRADE\tWONDER\t9002', last())

-- Waiting for a partner: the offer is locked and only cancelling is possible.
receive('WONDER\tWAIT\t9002')
assert(Battlemon.state.wonder.phase=='wait' and Battlemon.state.wonder.offered==9002)
assert(wonderButton('WONDER TRADE').bmEnabled==false and button('STOP WAITING').bmEnabled==true)
assert(textOf('Looking for another trainer'))
local other=row(9001); other.bmScripts.OnClick(other)
assert(textOf('Pecharunt') and wonderButton('WONDER TRADE').bmEnabled==false,
       'picking another row while waiting changes nothing')
click(button('STOP WAITING')); assert(last()=='TRADE\tWONDERCANCEL')
receive('WONDER\tEND\tWonder Trade cancelled.')
assert(Battlemon.state.wonder.phase=='idle' and string.find(printed[#printed],'cancelled',1,true))

-- Again, and the reserve answers: the result screen names what came back, its OT and where it came from.
r.bmScripts.OnClick(r)
click(wonderButton('WONDER TRADE'))
receive('WONDER\tWAIT\t9002')
receive('WONDER\tDONE\t\t2065\t33\t1\tF\tTHUNDERSHOCK\tQUICKATTACK\t\t\tRaichu\tWonder Trade')
local w=Battlemon.state.wonder
assert(w.phase=='done' and w.got.formId==2065 and w.got.level==33 and w.got.shiny and w.got.ot=='Wonder Trade')
assert(textOf('You received'), 'result heading')
assert(textOf('Lv.33'), 'its level')
assert(textOf('OT: Wonder Trade'), 'its original trainer')
assert(textOf('From: the Wonder Trade reserve'), 'the reserve when no trainer sent it')
assert(textOf('Wonder Trade complete'))
assert(wonderButton('WONDER TRADE').bmEnabled==false, 'nothing is picked after a trade')

-- From another trainer: their name is shown, and the window opens by itself if it was closed.
BattlemonWonderFrame:Hide()
receive('WONDER\tDONE\tBob\t2971\t12\t0\tN\tTACKLE\t\t\t\tPecharunt\tBob')
assert(BattlemonWonderFrame.bmShown and textOf('From: Bob') and textOf('OT: Bob'))

-- Picking a Pokemon after a result goes back to offering.
other.bmScripts.OnClick(other)
assert(Battlemon.state.wonder.phase=='idle' and textOf('You offer') and wonderButton('WONDER TRADE').bmEnabled==true)
""")
print('PASS: Wonder Trade window: pick, offer, wait/cancel, reserve and trainer results with OT and sender.')

"""Drive the BREEDING PEN page in the real addon: remote status, changes only at a pen.

    python tests/test_pen_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local function texts(frame)
 local out={}
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='FontString' and f:GetText() then out[#out+1]=f:GetText() end
 end
 return table.concat(out,' | ')
end
local function has(s) return string.find(texts(), s, 1, true) ~= nil end

receive('OWNED\t501\t37\t20\t0\tM\t50\tTHUNDERSHOCK\t\t\t\tPikachu\t\t0\t0\t\t\t0\t0\t128\t128')
-- Away from a pen: status only.
Battlemon.OpenPanel('pen')
assert(BattlemonPenFrame.bmShown, 'the page opens')
assert(sent[#sent]=='PEN', 'it asks for the status: '..tostring(sent[#sent]))
receive('PEN\t0\t2\t3600\tget along very well\t')
receive('PENMON\t1\t601\t214\t0\t30\tM\tMagikarp')
receive('PENMON\t2\t602\t214\t1\t28\tF\tMagikarp')
receive('PENEND')
assert(has('They get along very well.') and has('2 eggs waiting') and has('Viewing from afar'), texts())
assert(button('Collect 2 eggs').bmEnabled==false, 'no collecting away from the pen')
-- At the pen (PENOPEN after using it): everything is live, and a full pen offers no list.
receive('PEN\t1\t2\t3600\tget along very well\t')
receive('PENMON\t1\t601\t214\t0\t30\tM\tMagikarp')
receive('PENMON\t2\t602\t214\t1\t28\tF\tMagikarp')
receive('PENEND'); receive('PENOPEN')
click(button('Collect 2 eggs')); assert(sent[#sent]=='PENCOLLECT', sent[#sent])
-- One taken back: the stored Pikachu can go in.
receive('PEN\t1\t0\t0\t\tLeave a second Pokémon to keep it company.')
receive('PENMON\t1\t601\t214\t0\t30\tM\tMagikarp')
receive('PENEND')
assert(has('LEAVE A POK'), texts())
click(button('Lv.20 Pikachu')); assert(sent[#sent]=='PENPUT\t501', sent[#sent])
click(button('Take back')); assert(sent[#sent]=='PENTAKE\t601', sent[#sent])
""")
print('PASS: pen page: remote status read-only, live at a pen (collect, put, take), PENOPEN brings it up.')

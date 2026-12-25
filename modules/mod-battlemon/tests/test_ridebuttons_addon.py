"""The Party page's ride buttons: click to ride, drag to an action bar as a macro that is made once.

    python tests/test_ridebuttons_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local macros, held, combat = {}, nil, false
local icons = { 'INTERFACE\\ICONS\\INV_Misc_QuestionMark', 'Interface\\Icons\\Ability_Mount_RidingHorse',
                'Interface\\Icons\\ability_mount_gryphon_01', 'Interface\\Icons\\INV_Misc_Dice_01' }
local tip = {}
GameTooltip = { SetOwner=function() tip={} end, SetText=function(_,t) tip[1]=t end,
                AddLine=function(_,t) tip[#tip+1]=t end, Show=function() end, Hide=function() end }
function strtrim(s) return (string.gsub(s, '^%s*(.-)%s*$', '%1')) end
function InCombatLockdown() return combat end
function GetNumMacroIcons() return #icons end
function GetMacroIconInfo(i) return icons[i] end
function GetNumMacros()
 local a, c = 0, 0
 for i in pairs(macros) do if i<=36 then a=a+1 else c=c+1 end end
 return a, c
end
function GetMacroBody(i) return macros[i] and macros[i].body end
function CreateMacro(name, icon, body, perChar)
 assert(type(icon)=='number' and #name<=16, name)
 local a, c = GetNumMacros()
 local i = perChar and 36+c+1 or a+1
 macros[i] = { name=name, icon=icon, body=body..'\n' }  -- the client adds its own whitespace
 return i
end
function PickupMacro(i) held=macros[i] end

receive('OWNEDBEGIN')
receive('OWNED\t9001\t2065\t20\t0\tM\t40\tTHUNDERSHOCK\tGROWL\t\t\tRaichu\tBM3D_2065\t0\t0')
receive('OWNEDEND')
Battlemon.ShowParty()
local by = {}
for _,f in ipairs(BM_FRAMES) do if f.ride then by[f.ride.word]=f end end
local function drag(word) held=nil; by[word].bmScripts.OnDragStart(by[word]) end

for word, payload in pairs({ land='LAND', water='SURF', air='FLY', random='RANDOM' }) do
 click(by[word]); assert(sent[#sent]=='RIDE\t'..payload, sent[#sent])
 drag(word); assert(strtrim(held.body)=='/bm ride '..word)
 -- what the macro runs asks the server for the same thing as the click
 local before=#sent; SlashCmdList.BATTLEMON('ride '..word)
 assert(#sent==before+1 and sent[#sent]=='RIDE\t'..payload, sent[#sent])
end
SlashCmdList.BATTLEMON('ride'); assert(sent[#sent]=='RIDE\t0')
assert(GetNumMacros()==4)
drag('air'); assert(GetNumMacros()==4, 'dragging again reuses the macro')
assert(held.icon==3 and held.name=='Ride Air')

combat=true; drag('land'); assert(held==nil); combat=false

-- General macros full: a character macro is used, and found again. Both full: a message, no error.
macros={}; for i=1,36 do macros[i]={ body='/say '..i } end
drag('land'); assert(macros[37] and held==macros[37])
drag('land'); assert(held==macros[37] and macros[38]==nil)
for i=38,54 do macros[i]={ body='/say '..i } end
local n=#printed; drag('random'); assert(held==nil and #printed==n+1)

local r=row(9001); r.bmScripts.OnClick(r)
click(button('SET RIDE')); assert(sent[#sent]=='RIDESET\t9001', sent[#sent])
by.land.bmScripts.OnEnter(by.land); assert(string.find(tip[2],'random',1,true), tip[2])
receive('OPTION\trideland\t9001')
by.land.bmScripts.OnEnter(by.land); assert(string.find(tip[2],'Raichu',1,true), tip[2])
""")
print('PASS: ride buttons ride on click, drag as macros made once, and show the Pokemon set for them.')

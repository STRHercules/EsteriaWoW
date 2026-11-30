"""The classic battle screen plays a turn one action at a time: HP waits behind the message before it."""
import sys, importlib.util
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'generated/test-deps'))
from lupa.lua51 import LuaRuntime
spec=importlib.util.spec_from_file_location('smoke',ROOT/'tools/smoke_ui.py')
smoke=importlib.util.module_from_spec(spec);spec.loader.exec_module(smoke)
L=LuaRuntime(unpack_returned_tuples=True)
L.execute(smoke.PRELUDE)
L.execute(r"""
after={}; handlers={}; StaticPopupDialogs={}
local stub=setmetatable({}, {__index=function() return function() end end})
Battlemon={state={bag={},owned={}}, Items={}, Types={}, Species={}, ES=stub, BattleMusic=stub}
setmetatable(Battlemon,{__index=function() return function() return CreateFrame("Frame") end end})
function Battlemon.MakeTextButton(p) local b=CreateFrame("Button",nil,p); b.text=b:CreateFontString(); return b end
Battlemon.battle=false; Battlemon.battleActive=false
function Battlemon.After(d,fn) after[#after+1]={d=d,fn=fn} end
function Battlemon.OnNet(c,fn) handlers[c]=fn end
function Battlemon.Send() end
function Battlemon.Print(t) print(t) end
function Battlemon.OpenPanel() BattleShown=true end
function Battlemon.SetButtonEnabled() end
function Battlemon.SetBattlerTextures() end
function Battlemon.HabitatBackground() return '' end
function Battlemon.SplitFormName(n) return nil,n end
function Battlemon.ShinyName(n) return n end
function Battlemon.ParseBattler(a) return {name=a[2], hp=tonumber(a[3]), maxhp=50, ownedId=1, moves={}} end
""")
L.execute('Battlemon.ES=nil'); L.execute((ROOT/'addon/Battlemon/Core/Style.lua').read_text(encoding='utf-8'))
src=(ROOT/'addon/Battlemon/UI/BattleFrame.lua').read_text(encoding='utf-8')
L.execute(src)
r=L.execute(r"""
Battlemon.BuildBattle()
handlers.WILD({'WILD'}); Battlemon.BuildBattle():Show()
local f=Battlemon.battle
handlers.P({'P','Pika',50}); handlers.E({'E','Rat',50})
assert(Battlemon.battle.player.hp==50 and Battlemon.battle.enemy.hp==50, 'initial state applies at once')
-- one turn: player hits first, then the foe
handlers.MSG({'MSG','Pika used Tackle!'}); handlers.P({'P','Pika',50}); handlers.E({'E','Rat',30})
handlers.MSG({'MSG','Rat used Bite!'}); handlers.P({'P','Pika',35}); handlers.E({'E','Rat',30})
assert(Battlemon.battle.enemy.hp==50 and Battlemon.battle.player.hp==50, 'HP landed before its message played')
local seen={}
while #after>0 do
  local a=table.remove(after,1); a.fn()
  seen[#seen+1]=Battlemon.battle.enemy.hp..'/'..Battlemon.battle.player.hp
end
assert(Battlemon.battle.enemy.hp==30 and Battlemon.battle.player.hp==35)
return table.concat(seen,' ')
""")
print('ok playback order:', r)

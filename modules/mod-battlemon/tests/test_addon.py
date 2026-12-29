"""Execute the actual companion addon and base Net.lua in Lua 5.1 API mocks."""
import sys,importlib.util
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'generated/test-deps'))
from lupa.lua51 import LuaRuntime
from luaparser import ast
spec=importlib.util.spec_from_file_location('smoke',ROOT/'tools/smoke_ui.py')
smoke=importlib.util.module_from_spec(spec);spec.loader.exec_module(smoke)
spec=importlib.util.spec_from_file_location('installer',ROOT/'tools/install_addon.py')
installer=importlib.util.module_from_spec(spec);spec.loader.exec_module(installer)
CLIENT=Path(sys.argv[1])
net=(CLIENT/'Core/Net.lua').read_text(encoding='utf-8')
if installer.NEW not in net:net=net.replace(installer.OLD,installer.NEW)
addon=(ROOT/'addon/BattlemonBattles/BattlemonBattles.lua').read_text(encoding='utf-8')
ast.parse(net);ast.parse(addon)
lua=LuaRuntime(unpack_returned_tuples=True)
lua.execute(smoke.PRELUDE)
lua.execute(r"""
StaticPopupDialogs={};SlashCmdList={};sent={};after={};clock=100
function BM_FIND(caption)
 for i=#BM_FRAMES,1,-1 do
  local f=BM_FRAMES[i]
  if f.bmKind=='Button' and f:GetText()==caption then return f end
 end
end
MainMenuBar=CreateFrame('Frame','MainMenuBar',UIParent);MainMenuBar:Show()
MultiBarBottomLeft=CreateFrame('Frame','MultiBarBottomLeft',UIParent);MultiBarBottomLeft:Hide()
MultiBarBottomRight=CreateFrame('Frame','MultiBarBottomRight',UIParent);MultiBarBottomRight:Show()
PlayerFrame=CreateFrame('Frame','PlayerFrame',UIParent);PlayerFrame:Show()
DreamBar=CreateFrame('Frame',nil,UIParent);DreamBar:Show() -- an addon's unnamed bar
Minimap:Show()
ChatFrame1=CreateFrame('Frame','ChatFrame1',UIParent);ChatFrame1:Show();ChatFrame1:SetPoint('BOTTOMLEFT')
ChatFrame1:SetWidth(400);ChatFrame1:SetHeight(180)
ChatFrame1UpButton=CreateFrame('Button','ChatFrame1UpButton',ChatFrame1);ChatFrame1UpButton:Show()
function GetTime() return clock end
function UnitName() return 'Tester' end
function SendAddonMessage(prefix,message) sent[#sent+1]={prefix,message} end
function EasyMenu(menu) lastMenu=menu end
function StaticPopup_Show(id) popup=id end
Battlemon={state={bag={POKEBALL=3,POTION=2},balls=3},battle={},MovesByInternal={},ItemsById={}}
function Battlemon.Print(text) lastPrint=text end
function Battlemon.Off() return false end
function Battlemon.Media(name) return 'Interface/AddOns/Battlemon/Media/'..name end
function Battlemon.ClickSound() end
function Battlemon.Copy(t) local c={} for k,v in pairs(t) do c[k]=v end return c end
function Battlemon.After(delay,fn) after[#after+1]=fn end
Battlemon.BattleMusic={Start=function() end,Stop=function() end}
function Battlemon.ShowParty() partyOpened=true end
function Battlemon.ShowShop() shopOpened=true end
function Battlemon.ItemIcon(name) return 'Interface/Icons/BM_'..name end
function Battlemon.HasCaught(formId) return formId==1 end
function Battlemon.HideMain() assert(not Battlemon.ForfeitBattle(),'Hiding old panel forfeited battle') end
function Battlemon.StartWildBattle() Battlemon.Send('WILD') end
function fire(event,...)
 for _,f in ipairs(BM_FRAMES) do
  local handler=f.bmScripts.OnEvent
  if handler then handler(f,event,...) end
 end
end
classic=0
""")
lua.execute(net)
# The house style the raid screens are drawn with (the real client loads these with the Battlemon addon).
for core in ('esteria_style.lua', 'Core/UI.lua', 'Core/Style.lua', 'Core/Sprites.lua'):
    lua.execute((CLIENT/core).read_text(encoding='utf-8'))
lua.execute("Battlemon.OnNet('WILD',function() classic=classic+1 end)")
lua.execute(addon)
result=lua.execute(r"""
local PB=BattlemonBattles
PB.Open()
fire('CHAT_MSG_ADDON','BMB','MODE\tpet\t1\t1','WHISPER','SomeoneElse')
assert(PB.mode==nil,'spoofed messages accepted')
fire('CHAT_MSG_ADDON','BMB','MODE\tpet\t1\t1','WHISPER','Tester')
assert(PB.mode=='pet')
fire('CHAT_MSG_ADDON','BM','MSG\tNot ready yet','WHISPER','Tester')
assert(lastPrint=='Not ready yet','Wild start error was hidden')
fire('CHAT_MSG_ADDON','BM','MSG\tYou threw a Poke Ball!','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
assert(PB.state.active and PB.state.kind=='WILD' and classic==0)
assert(not MainMenuBar:IsShown() and not MultiBarBottomLeft:IsShown())
-- In battle: unit frames, bars and other addons' frames hide, the minimap stays, the chat moves beside the deck.
assert(not PlayerFrame:IsShown(), 'PlayerFrame not hidden'); assert(not DreamBar:IsShown(), 'unnamed bar not hidden'); assert(Minimap:IsShown(), 'minimap hidden')
assert(ChatFrame1:IsShown() and ChatFrame1:GetWidth()==330 and PB.ui.chatBack:IsShown(), 'chat not moved')
assert(not ChatFrame1UpButton:IsShown(), 'chat scroll buttons show behind the deck')
-- The battle log opens with the lines said just before the fight.
local threw=false; for _,m in ipairs(PB.ui.log.bmLines or {}) do threw=threw or m=='You threw a Poke Ball!' end
assert(threw, 'the throw before the fight is missing from the battle log')
local player='P\t1\t37\t25\tPikachu\t8\t1\tM\t40\t50\t0025_Pikachu\t0025_Pikachu\t1\t0\tTACKLE\tTackle\t12\t35'
local enemy='E\t0\t1\t1\tBulbasaur\t8\t1\tM\t35\t45\t0001_Bulbasaur\t0001_Bulbasaur\t1\t0\tTACKLE\tTackle\t12\t35'
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',enemy,'WHISPER','Tester')
assert(not PB.ui.party:IsShown(), 'party selector should start closed')
-- Types and the caught ball: nothing from a server that sends no types, then both kinds from one that does.
local foe,own=PB.ui.bars[2],PB.ui.bars[1]
assert(not foe.types[1]:IsShown() and foe.caught:IsShown() and not own.caught:IsShown(), 'caught mark')
fire('CHAT_MSG_ADDON','BM',(enemy:gsub('E\t0\t1\t','E\t0\t2\t'))..'\t\tGRASS\tPOISON','WHISPER','Tester')
assert(foe.types[1].text:GetText()=='Grass' and foe.types[2].text:GetText()=='Poison' and not foe.caught:IsShown(), 'foe types')
assert(#PB.state.enemy.moves==1, 'the types were read as a move')
fire('CHAT_MSG_ADDON','BM',player..'\t\tELECTRIC\t','WHISPER','Tester')
assert(own.types[1].text:GetText()=='Electric' and own.types[1]:IsShown() and not own.types[2]:IsShown(), 'own types')
fire('CHAT_MSG_ADDON','BM',enemy,'WHISPER','Tester'); fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
assert(not PB.ui.struggle:IsShown(), 'Struggle should be hidden while PP remains')
PB.ui.change:Click(); assert(PB.ui.party:IsShown(), 'Change Pokemon must open party selector')
fire('CHAT_MSG_ADDON','BM','BPARTY\t1\t1\t40\t50\t8\t0\t1\tPikachu','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','BPARTY\t3\t9\t27\t27\t3\t0\t0\tVenusaur','WHISPER','Tester')
assert(PB.ui.team[3].bmEnabled, 'healthy wild bench slot must be enabled')
local enables=0
local originalEnable=PB.ui.team[3].Enable
PB.ui.team[3].Enable=function(self) enables=enables+1; originalEnable(self) end
PB.Refresh(); PB.Refresh()
assert(enables==0, 'render refresh must not reset a pressed, already-enabled party button')
PB.ui.team[3]:Click()
assert(sent[#sent][1]=='BM' and sent[#sent][2]=='SWITCH\t3', 'wild switching lost its server slot')
assert(not PB.ui.party:IsShown(), 'selection must close party drawer')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
-- A forced switch: the pick closes the list, and the "Go, X!" line that clears busy must not reopen it.
fire('CHAT_MSG_ADDON','BM','SWITCHNEED','WHISPER','Tester')
assert(PB.ui.party:IsShown(), 'a faint must open the switch list')
PB.ui.team[3]:Click()
fire('CHAT_MSG_ADDON','BM','MSG\tGo, Venusaur!','WHISPER','Tester')
assert(not PB.ui.party:IsShown(), 'the switch list reopened after the pick')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
assert(not PB.ui.party:IsShown() and PB.state.phase=='CHOOSE', 'the switch list stayed after the new Pokemon came in')
PB.ui.items:Click(); assert(PB.ui.choices:IsShown(), 'bag must open right drawer')
PB.ui.choices.rows[1]:Click(); assert(sent[#sent][2]=='USEITEM\tPOTION')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
PB.state.player.moves[1].pp=0; PB.Refresh()
assert(PB.ui.struggle:IsShown(), 'all moves exhausted should reveal fallback')
PB.ui.struggle:Click(); assert(sent[#sent][2]=='MOVE\t1', 'wild fallback must use server-validated move path')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
assert(not PB.ui.struggle:IsShown(), 'refreshed PP should hide fallback')
PB.ui.moves[1]:Click()
assert(sent[#sent][1]=='BM' and sent[#sent][2]=='MOVE\t1','wild moves must use existing engine')
fire('CHAT_MSG_ADDON','BM','CATCH\t1\t3\t3','WHISPER','Tester')
assert(PB.state.catch and PB.ui.capture == nil)
assert(PB.ui.choices:IsShown() and #PB.ui.choices.entries==2, 'capture choices must open automatically')
assert(not PB.ui.choices.close:IsShown(), 'capture is resolved by a ball or skip, not closing')
PB.ui.choices.rows[2]:Click();assert(sent[#sent][2]=='BALL\tPOKEBALL')
assert(not PB.ui.choices:IsShown(), 'ball drawer should close after selection')
fire('CHAT_MSG_ADDON','BM','END\tWIN','WHISPER','Tester')
assert(not PB.state.active and MainMenuBar:IsShown() and not MultiBarBottomLeft:IsShown())
-- After the battle everything hidden comes back (what was already hidden stays so), and the chat goes home.
assert(PlayerFrame:IsShown() and DreamBar:IsShown() and Minimap:IsShown(), 'world UI not restored')
assert(ChatFrame1:GetWidth()==400 and ChatFrame1:GetHeight()==180 and not PB.ui.chatBack:IsShown(), 'chat not restored')
assert(ChatFrame1UpButton:IsShown(), 'chat scroll buttons not restored')
PB.classicCheckbox:SetChecked(true);PB.classicCheckbox:Click()
assert(sent[#sent][2]=='MODE\tclassic','checkbox did not request classic wild UI')
assert(not PB.classicCheckbox:GetChecked(),'preference changed before server acknowledgement')
PB.Receive('MODE\tclassic\t1\t1')
assert(PB.classicCheckbox:GetChecked(),'acknowledged classic choice not checked')
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
assert(classic==1,'classic mode must still route original handler')
PB.Receive('START\tDUEL\tPlayerbot')
assert(PB.state.active and PB.state.kind=='DUEL' and PB.mode=='classic' and PB.ui.root:IsShown(), 'classic wild preference blocked automatic duel UI')
PB.Receive(player);PB.Receive(enemy)
PB.Receive('TEAM\t1\tPikachu\t8\t40\t50\t1')
PB.Receive('TEAM\t2\tCharmander\t8\t30\t40\t0')
PB.Receive('TURN\t17\tCHOOSE\t45')
PB.ui.moves[1]:Click()
assert(sent[#sent][1]=='BMB' and sent[#sent][2]=='ACTION\t17\tMOVE\t1')
local count=#sent;PB.ui.moves[1]:Click();assert(#sent==count,'duplicate action not blocked')
PB.Receive('WAIT');PB.ui.team[2]:Click();assert(#sent==count,'waiting side submitted')
PB.Receive('TURN\t18\tSWITCH\t45');PB.ui.team[2]:Click()
assert(sent[#sent][2]=='ACTION\t18\tSWITCH\t2')
PB.Receive('ERROR\tCannot switch');PB.Receive('TURN\t19\tCHOOSE\t45')
-- Shift style: the trainer announces its next Pokemon; switching in answers with a SWITCH, Keep with SHIFTKEEP.
PB.Receive('SHIFT\t20\tPlayerbot\tOnix');PB.Refresh()
assert(PB.state.phase=='SHIFT' and PB.ui.keep:IsShown() and PB.ui.party:IsShown(), 'shift offer shows party and keep')
assert(string.find(PB.ui.phase:GetText(),'about to send in Onix',1,true), PB.ui.phase:GetText())
PB.ui.moves[1]:Click();assert(sent[#sent][2]~='ACTION\t20\tMOVE\t1','moves are not offered during a shift')
PB.ui.team[2]:Click();assert(sent[#sent][2]=='ACTION\t20\tSWITCH\t2', sent[#sent][2])
PB.Receive('SHIFT\t21\tPlayerbot\tGeodude');PB.Refresh();PB.ui.keep:Click()
assert(sent[#sent][2]=='ACTION\t21\tSHIFTKEEP\t0', sent[#sent][2])
PB.Receive('TURN\t22\tCHOOSE\t45')
popup=nil;local before=#sent;PB.ui.leave:Click()
assert(popup==nil and #sent==before,'ran from a duel against a player')
PB.Receive('END\tLOSE');assert(not PB.state.active and MainMenuBar:IsShown())
PB.Receive('INVITE\tOtherPlayer');BM_FIND('Accept'):Click();assert(sent[#sent][2]=='ACCEPT')
PB.Receive('INVITE\tOtherPlayer');BM_FIND('Decline'):Click();assert(sent[#sent][2]=='DECLINE')
-- Wagers: a gold duel from the lobby; a pink slip is accepted by naming one of your boxed Pokemon.
PB.Open(); BM_FIND('Wager: No wager'):Click(); assert(BM_FIND('Wager: Gold'), 'wager kind did not cycle')
BM_FIND('Duel selected player / bot'):Click(); assert(sent[#sent][2]=='CHALLENGE\tSINGLES\tGOLD\t100', sent[#sent][2])
BM_FIND('Wager: Gold'):Click(); BM_FIND('Wager: Items'):Click(); BM_FIND('Wager: Pink slip'):Click()
BM_FIND('Close'):Click()
Battlemon.state.owned={[7]={id=7,name='Pikachu',level=8},[9]={id=9,name='Eevee',level=5}}
Battlemon.state.partySlots={7}
PB.Receive('INVITE\tOtherPlayer\tSINGLES\tPINK\tshiny Ditto Lv.30')
assert(BM_FIND('You put up: Eevee Lv.5  >'), 'pink slip stake not offered')
BM_FIND('Accept'):Click(); assert(sent[#sent][2]=='ACCEPT\t9', sent[#sent][2])
PB.Receive('INVITE\tOtherPlayer\tDOUBLES\tGOLD\t50 gold'); BM_FIND('Accept'):Click(); assert(sent[#sent][2]=='ACCEPT')
PB.classicCheckbox:SetChecked(false);PB.classicCheckbox:Click()
assert(sent[#sent][2]=='MODE\tpet','unchecking did not request new wild UI')
PB.Receive('MODE\tpet\t0\t1')
assert(not PB.classicCheckbox:GetChecked() and not PB.classicCheckbox.bmEnabled, 'realm policy not reflected')
PB.Receive('MODE\tpet\t1\t1')
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('PLAYER_REGEN_DISABLED');assert(sent[#sent][2]=='FORFEIT' and MainMenuBar:IsShown())
PB.Receive('END\tRUN')
BattlemonBattlesDB.mode='classic';after={};fire('PLAYER_LOGIN')
after[#after-1]();PB.Receive('MODE\tpet\t1\t1');after[#after]()
assert(sent[#sent][2]=='MODE\tclassic','HELLO overwrote saved preference')

-- Supplied type artwork follows the move, including refreshed/empty slots.
PB.Receive('START\tDUEL\tPlayerbot'); PB.Receive(player); PB.Receive(enemy)
for kind in string.gmatch('NORMAL FIGHTING FLYING POISON GROUND ROCK BUG GHOST STEEL FIRE WATER GRASS ELECTRIC PSYCHIC ICE DRAGON DARK FAIRY', '%S+') do
 PB.state.player.moves[1].data.type=kind; PB.Refresh()
 assert(PB.ui.moves[1].pbSkin==kind, 'Wrong artwork for '..kind)
end
PB.state.player.moves[1].data.type='UNRECOGNIZED'; PB.Refresh()
assert(PB.ui.moves[1].pbSkin=='UNKNOWN')
PB.Receive('END\tRUN')
-- The raid lobby: pick a Pokemon (only those at the level floor), Ready, and the window closes when the raid starts.
PB.Receive('RAIDLOBBY\tMewtwo\t20\t2\t0\t40\t0\t150\t70\t0')
PB.Receive('RAIDSEAT\t1\tTester\tLapras\t55\t0\t1\t131\t0'); PB.Receive('RAIDSEAT\t2\tFriend\tGyarados\t60\t1\t0\t130\t0')
PB.Receive('RAIDSEAT\t3\t-'); PB.Receive('RAIDSEAT\t4\t-'); PB.Receive('RAIDTEAMCLEAR')
PB.Receive('RAIDTEAM\t1\tLapras\t55\t200\t200\t1\t1\t131\t0\t100')
PB.Receive('RAIDTEAM\t2\tPichu\t8\t20\t20\t0\t0\t172\t0\t200')
PB.Receive('RAIDTEAM\t3\tGyarados\t60\t210\t210\t0\t1\t130\t0\t200')
local lobbyFrame = PB.RaidLobby
assert(lobbyFrame and lobbyFrame:IsShown(), 'raid lobby not shown')
assert(lobbyFrame.stage.name:GetText()=='Mewtwo' and lobbyFrame.stage.level:GetText()=='Lv.70', 'boss stage not drawn')
assert(lobbyFrame.seats[2].status:GetText()=='READY' and lobbyFrame.seats[3].mon:GetText()=='NPC partner',
  'roster not drawn')
local cards = lobbyFrame.cards
assert(cards[1].tag:GetText()=='BRINGING' and not cards[1].pickable, 'the chosen Pokemon is offered again')
assert(not cards[2].pickable and cards[2].badge:GetText()=='Lv.40+', 'a Pokemon under the level floor is offered')
assert(cards[3].badge:GetText()=='Super x2' and not cards[4]:IsShown(), cards[3].badge:GetText())
cards[2]:Click(); assert(sent[#sent][2]~='RAIDPICK\t2', 'an under-level Pokemon was picked')
cards[3]:Click(); assert(sent[#sent][2]=='RAIDPICK\t3', sent[#sent][2])
lobbyFrame.ready:Click(); assert(sent[#sent][2]=='RAIDREADY', sent[#sent][2])
PB.Receive('RAIDLOBBY\tMewtwo\t15\t2\t1\t40\t1\t150\t70\t0')
assert(string.find(lobbyFrame.ready.text:GetText(),'waiting',1,true), 'ready state not shown')
-- A legendary raid: a singles duel against the boss with the partner strip, timer and faints; moves only; Leave asks.
PB.Receive('START\tDUEL\tMewtwo\tRAID'); PB.Receive(player); PB.Receive(enemy)
assert(not lobbyFrame:IsShown(), 'raid lobby left up after the start')
PB.Receive('TEAMCLEAR'); PB.Receive('TEAM\t1\tPikachu\t8\t40\t50\t1')
PB.Receive('RAID\t540\t3\t4\t5\t8')
PB.Receive('RALLY\t1\tTester\tPikachu\t8\t40\t50\t0\t1\t37\t0')
PB.Receive('RALLY\t2\tRanger Mira\tLapras\t65\t0\t230\t1\t0\t131\t0')
PB.Receive('TURN\t30\tCHOOSE\t45'); PB.Refresh()
assert(PB.state.raid and PB.ui.rally:IsShown() and PB.ui.raidRow:IsShown(), 'raid cards not shown')
assert(string.find(PB.ui.title:GetText(),'Raid: Mewtwo',1,true), PB.ui.title:GetText())
assert(PB.ui.rally.cards[2].hpText:GetText()=='RECOVERING', PB.ui.rally.cards[2].hpText:GetText())
assert(PB.ui.rally.cards[1].trainer:GetText()=='Tester' and not PB.ui.rally.cards[3]:IsShown(), 'cards wrong')
assert(string.find(PB.ui.raidRow.clock:GetText(),'Faints 3/4',1,true), PB.ui.raidRow.clock:GetText())
assert(PB.ui.raidRow.shieldLabel:GetText()=='SHIELD 5/8' and PB.ui.raidRow.pips[12]:IsShown()
  and not PB.ui.raidRow.pips[4]:IsShown(), 'shield pips wrong')
PB.Receive('RAID\t530\t3\t4\t0\t8'); PB.Refresh()
assert(not PB.ui.raidRow.shieldLabel:IsShown() and not PB.ui.raidRow.pips[12]:IsShown(), 'broken shield still shown')
assert(not PB.ui.change.bmEnabled and not PB.ui.items.bmEnabled, 'raid offers switching or the bag')
PB.ui.moves[1]:Click(); assert(sent[#sent][2]=='ACTION\t30\tMOVE\t1', sent[#sent][2])
assert(PB.ui.leave:GetText()=='Leave raid' and PB.ui.leave.bmEnabled, 'raid cannot be left')
popup=nil; PB.ui.leave:Click(); assert(popup=='BATTLEMON_BATTLES_LEAVE_RAID', tostring(popup))
PB.Receive('END\tWIN'); assert(not PB.state.active and not PB.ui.rally:IsShown(), 'raid strip left up after the end')
-- MEGA: only with the Mega Stone held and a Mega Ring in the bag; on, the next move goes as MEGAMOVE, once a battle.
Battlemon.Items = Battlemon.Items or {}; Battlemon.Items.VENUSAURITE = {name='Venusaurite', flags='MegaStone,Fling_80'}
Battlemon.state.owned = Battlemon.state.owned or {}; Battlemon.state.owned[1] = {id=1, held='VENUSAURITE'}
Battlemon.state.bag = {}
PB.Receive('START\tDUEL\tPlayerbot'); PB.Receive(player); PB.Receive(enemy); PB.Receive('TURN\t5\tCHOOSE\t45')
assert(not PB.ui.mega:IsShown(), 'no MEGA button without a Mega Ring')
Battlemon.state.bag = {MEGARING=1}; PB.Refresh()
assert(PB.ui.mega:IsShown(), 'MEGA button with a stone and a ring')
PB.ui.mega:GetScript('OnClick')(PB.ui.mega); PB.OnMove(1)
assert(string.find(sent[#sent][2], 'ACTION\t5\tMEGAMOVE\t1', 1, true), tostring(sent[#sent][2]))
PB.Receive('TURN\t6\tCHOOSE\t45')
assert(not PB.ui.mega:IsShown(), 'one Mega Evolution a battle')
PB.Receive('END\tRUN')
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
Battlemon.state.bag={POKEBALL=3,GREATBALL=2,ULTRABALL=1,MASTERBALL=1}
fire('CHAT_MSG_ADDON','BM','CATCH\t1\t3\t3','WHISPER','Tester')
assert(#PB.ui.choices.entries==5 and PB.ui.choices.pageSize==5)
for i,kind in ipairs({'POKEBALL','GREATBALL','ULTRABALL','MASTERBALL'}) do
 assert(PB.ui.choices.rows[i+1].entry.icon==kind, 'Ball icon does not match item') -- row 1 is Skip capture
end
PB.ui.choices.rows[5]:Click(); assert(sent[#sent][2]=='BALL\tMASTERBALL')
PB.Receive('END\tWIN')
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
Battlemon.state.bag={POTION=1,ITEMA=1,ITEMB=1,ITEMC=1,ITEMD=1,ITEME=1}
PB.ui.items:Click()
assert(PB.ui.choices.pageSize==4 and not PB.ui.choices.rows[5]:IsShown())
assert(not PB.ui.choices.rows[1].icon:IsShown(), 'Stale ball icon in bag')
PB.ui.choices.next:Click()
assert(PB.ui.choices.page==2 and PB.ui.choices.rows[2].entry.text=='POTION x1')
PB.ui.choices.rows[2]:Click(); assert(sent[#sent][2]=='USEITEM\tPOTION')
PB.Receive('END\tRUN')

-- A ball can be thrown from the bag while the foe still stands, as in the games.
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
Battlemon.state.bag={GREATBALL=2}
PB.ui.items:Click()
assert(PB.ui.choices.rows[1].entry.icon=='GREATBALL', 'ball missing from the battle bag')
PB.ui.choices.rows[1]:Click(); assert(sent[#sent][2]=='BALL\tGREATBALL', 'mid-fight throw not sent')
PB.Receive('END\tRUN')

-- Items against a trainer (on the Pokemon out by default), no balls; never against another player.
PB.Receive('START\tDUEL\tYoungster\tTRAINER'); PB.Receive(player); PB.Receive(enemy)
PB.Receive('TEAM\t1\tPikachu\t8\t40\t50\t1')
PB.Receive('TURN\t30\tCHOOSE\t45')
Battlemon.state.bag={POTION=1,POKEBALL=3}
PB.ui.items:Click()
assert(#PB.ui.choices.entries==1, 'a ball was offered against a trainer')
PB.ui.choices.rows[1]:Click(); assert(sent[#sent][2]=='ACTION\t30\tITEM\t1\tPOTION', 'trainer item not sent')
PB.Receive('END\tWIN')
PB.Receive('START\tDUEL\tOtherPlayer'); PB.Receive('TURN\t31\tCHOOSE\t45')
local count=#sent; PB.ui.items:Click()
assert(#sent==count and not PB.ui.choices:IsShown(), 'bag opened against a player')
PB.Receive('END\tLOSE')

-- Running from a shiny asks first.
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',(string.gsub(enemy,'\t1\t0\tTACKLE','\t1\t1\tTACKLE')),'WHISPER','Tester')
assert(PB.state.enemy.shiny, 'test enemy is not shiny')
popup=nil;PB.ui.leave:Click();assert(popup=='BATTLEMON_BATTLES_RUN_SHINY', 'no shiny warning')
StaticPopupDialogs[popup].OnAccept();assert(sent[#sent][2]=='RUN')
PB.Receive('END\tRUN')

-- A wild double battle: the ball is aimed at one of the two foes and goes out as that position's pick.
PB.Receive('START\tDUEL\tWild Pokemon'); PB.Receive('DOUBLES'); PB.Receive(player); PB.Receive(enemy)
PB.Receive((string.gsub(string.gsub(enemy,'^E','E2'),'Bulbasaur','Oddish')))
PB.Receive('NEED\t1'); PB.Receive('TURN\t40\tCHOOSE\t45')
Battlemon.state.bag={POKEBALL=1}
PB.ui.items:Click()
assert(#PB.ui.choices.entries==2 and PB.ui.choices.rows[2].entry.text=='Poke Ball x1 - Oddish', 'no aimed balls')
PB.ui.choices.rows[2]:Click(); assert(sent[#sent][2]=='DACTION\t40\t1\tBALL\t0\t3\tPOKEBALL', sent[#sent][2])
PB.Receive('END\tWIN')

-- Ordinary result packets and the network watchdog must not unlock a playing turn.
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',enemy,'WHISPER','Tester')
PB.ui.moves[1]:Click()
PB.Receive('PLAYBACK\t1')
local sentBefore=#sent
fire('CHAT_MSG_ADDON','BM','MSG\tPikachu used Tackle!','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM',player,'WHISPER','Tester')
clock=clock+20
PB.ui.root.bmScripts.OnUpdate()
PB.ui.moves[1]:Click(); PB.ui.items:Click()
assert(#sent==sentBefore, 'Animation barrier was bypassed by a packet or watchdog')
assert(not PB.ui.moves[1].bmEnabled and not PB.ui.choices:IsShown())
fire('CHAT_MSG_ADDON','BM','CATCH\t1\t3\t3','WHISPER','Tester')
assert(not PB.ui.choices:IsShown(), 'Capture menu opened before the finishing attack')
PB.Receive('PLAYBACK\t0')
assert(PB.ui.choices:IsShown(), 'Capture menu did not open when playback finished')
fire('CHAT_MSG_ADDON','BM','END\tWIN','WHISPER','Tester')
assert(not PB.ui.root:IsShown(), 'Battle HUD lingered after the final result')
PB.Receive('START\tDUEL\tPlayerbot'); PB.Receive(player); PB.Receive(enemy)
PB.Receive('PLAYBACK\t1'); PB.Receive('TURN\t99\tCHOOSE\t45')
sentBefore=#sent; PB.ui.moves[1]:Click()
assert(#sent==sentBefore, 'Duel TURN bypassed animation playback')
PB.Receive('PLAYBACK\t0'); PB.ui.moves[1]:Click()
assert(sent[#sent][2]=='ACTION\t99\tMOVE\t1')
PB.Receive('END\tLOSE')
assert(not PB.ui.root:IsShown(), 'Duel HUD lingered after the final result')
-- Center services open the existing full-featured panels only on authenticated packets.
shopOpened=false; partyOpened=false
fire('CHAT_MSG_ADDON','BM','CENTER\tSHOP','WHISPER','SomeoneElse')
assert(not shopOpened)
fire('CHAT_MSG_ADDON','BM','CENTER\tSHOP','WHISPER','Tester')
assert(shopOpened)
fire('CHAT_MSG_ADDON','BM','CENTER\tPARTY','WHISPER','Tester')
assert(partyOpened)
-- Capture result survives immediate battle dismissal, but expires and resets.
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','CATCH\t1\t1\t3','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','MSG\tOh no! The wild Pikachu broke free!','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','MSG\tIt got away!','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','END\tWIN','WHISPER','Tester')
assert(not PB.ui.root:IsShown() and PB.toast:IsShown())
assert(PB.toast.title:GetText()=='Pikachu broke free!')
clock=clock+2; PB.toast.bmScripts.OnUpdate(PB.toast)
assert(PB.toast:IsShown())
clock=clock+1; PB.toast.bmScripts.OnUpdate(PB.toast)
assert(not PB.toast:IsShown())
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','MSG\tGotcha! SHINY Pikachu was caught!','WHISPER','Tester')
fire('CHAT_MSG_ADDON','BM','END\tWIN','WHISPER','Tester')
assert(PB.toast:IsShown() and PB.toast.sub:GetText()=='SHINY Pikachu was caught!')
-- A throw out in the world, with no battle open: the toast follows it to the catch.
fire('CHAT_MSG_ADDON','BM','MSG\tYou threw a Great Ball!','WHISPER','Tester')
assert(PB.toast.title:GetText()=='Throwing Great Ball...')
fire('CHAT_MSG_ADDON','BM','MSG\tWobble... wobble...','WHISPER','Tester')
assert(PB.toast.title:GetText()=='Wobble...')
fire('CHAT_MSG_ADDON','BM','MSG\tGotcha! Caterpie was caught!','WHISPER','Tester')
assert(PB.toast.title:GetText()=='Gotcha!' and PB.toast.sub:GetText()=='Caterpie was caught!')
fire('CHAT_MSG_ADDON','BM','WILD','WHISPER','Tester')
PB.Receive('END\tRUN')

-- Double battle: four battlers, a target for single-target moves, both positions answered in one go.
local function tagged(tag, line) return tag .. string.sub(line, 2) end
PB.Receive('START\tDUEL\tTrainer'); PB.Receive('DOUBLES\t1')
PB.Receive(player); PB.Receive(tagged('P2', player)); PB.Receive(enemy); PB.Receive(tagged('E2', enemy))
PB.Receive('MTGT\t1\tT\tN\tN\tN'); PB.Receive('MTGT\t2\tN\tN\tN\tN')
PB.Receive('TEAM\t1\tPikachu\t8\t40\t50\t1'); PB.Receive('TEAM\t2\tPikachu\t8\t40\t50\t2'); PB.Receive('TEAM\t3\tVenusaur\t9\t27\t27\t0')
PB.Receive('NEED\t3'); PB.Receive('TURN\t5\tCHOOSE\t45')
assert(PB.state.doubles and PB.state.player2 and PB.state.enemy2 and PB.ui.bars[4].holder:IsShown(), 'double battle HUD not shown')
sentBefore=#sent
PB.ui.moves[1]:Click()
assert(#sent==sentBefore and PB.ui.choices:IsShown(), 'a targeted move must ask for a target first')
assert(#PB.ui.choices.entries==3, 'target list should hold both foes and the partner')
PB.ui.choices.rows[1]:Click()
assert(#sent==sentBefore and PB.state.cur==2, 'second Pokemon should be asked next')
PB.ui.moves[1]:Click()
assert(sent[#sent-1][2]=='DACTION\t5\t1\tMOVE\t1\t2', 'first action wrong: '..tostring(sent[#sent-1][2]))
assert(sent[#sent][2]=='DACTION\t5\t2\tMOVE\t1\t-1', 'second action wrong: '..tostring(sent[#sent][2]))
PB.Receive('NEED\t2'); PB.Receive('TURN\t6\tSWITCH\t45')
assert(PB.state.cur==2 and PB.state.phase=='SWITCH')
PB.ui.team[3]:Click()
assert(sent[#sent][2]=='DACTION\t6\t2\tSWITCH\t3\t-1', 'replacement action wrong: '..tostring(sent[#sent][2]))
PB.Receive('EMPTY\tE2'); assert(PB.state.enemy2==nil)
PB.Receive('END\tWIN'); assert(not PB.state.active)
return 'PASS: Lua5.1 loading, actual Net.lua routing, spoof rejection, classic preservation, wild moves/catch, duel actions/revisions, duplicate suppression, forced switching, invitations, forfeit, UI restoration'
""")
print(result)

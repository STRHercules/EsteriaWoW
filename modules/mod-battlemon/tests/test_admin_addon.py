"""Drive the spawn admin panel in the real addon through the real protocol callbacks.

    python tests/test_admin_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
-- What the server sends for GET: every knob, this zone's rule, then END.
receive('ADMIN\tSET\tenable\t1')
receive('ADMIN\tSET\tlevel_mode\t0')
receive('ADMIN\tSET\trarity_exponent\t1')
receive('ADMIN\tSET\tstage_step\t16')
receive('ADMIN\tSET\tleak\t0.15')
receive('ADMIN\tSET\tweight_normal\t94')
receive('ADMIN\tSET\tweight_starter\t5')
receive('ADMIN\tSET\tweight_legendary\t1')
receive('ADMIN\tZONE\t12\t1\t10\tNORMAL:3,GRASS:3')
receive('ADMIN\tEND')

-- Not a GM: the panel does not exist. /bm admin does nothing, the rail row stays hidden, nothing is sent.
local before = #sent
assert(Battlemon.ShowAdmin() == false and #sent == before, 'a player cannot open the GM panel')
Battlemon.ShowHub()
local gmRow = BM_BUTTON(BattlemonMainFrame, 'GM PANEL', 2)
assert(gmRow and not gmRow.bmShown, 'the GM rail row is hidden for a player')

-- The server flags a GM account right after HELLO; only then does the panel open.
receive('HELLO\tOK')
receive('GM\t3')
Battlemon.RefreshMain()
assert(gmRow.bmShown, 'the GM rail row shows for a GM')
assert(Battlemon.ShowAdmin() == true and BattlemonAdminFrame.bmShown, 'a GM opens the panel')
local asked = {}
for i = before + 1, #sent do asked[sent[i]] = true end
assert(asked['ADMIN\tGET'] and asked['ADMIN\tGET\tOPTS'], 'opening asks for the spawn state and the tuning tab')
receive('ADMIN\tEND')

-- Tuning: options arrive with live value, .conf value, kind, range and whether a GM override is in force.
receive('ADMIN\tOPT\tBattlemon.WinPoints\t25\t10\tu\t0\t100000\t1')
receive('ADMIN\tOPT\tBattlemon.Trade.Enable\t1\t1\tb\t0\t1\t0')
receive('ADMIN\tEND')
local opts = Battlemon.state.admin.opts
assert(#opts.list == 2 and opts.byName['Battlemon.WinPoints'].live and opts.byName['Battlemon.WinPoints'].value == '25')
click(button('RESET'))
assert(sent[#sent] == 'ADMIN\tOPTRESET\tBattlemon.WinPoints', sent[#sent])
click(button('ON'))
assert(sent[#sent] == 'ADMIN\tOPT\tBattlemon.Trade.Enable\t0', 'a bool option toggles: ' .. sent[#sent])

-- Player tools name their trainer; '.' means yourself.
click(button('PLAYERS'))
click(button('HEAL ALL'))
assert(sent[#sent] == 'ADMIN\tHEAL\t', sent[#sent])
_G['BattlemonAdmin_player']:SetText('Ash')
_G['BattlemonAdmin_points']:SetText('-50')
click(button('GIVE POINTS'))
assert(sent[#sent] == 'ADMIN\tPOINTS\tAsh\t-50', sent[#sent])
_G['BattlemonAdmin_item']:SetText('rarecandy')
click(button('GIVE ITEM'))
assert(sent[#sent] == 'ADMIN\tITEM\tAsh\tRARECANDY\t1', 'items are upper-cased, quantity defaults to 1')
_G['BattlemonAdmin_species']:SetText('Pikachu'); _G['BattlemonAdmin_monLevel']:SetText('30')
click(button('SHINY')); click(button('GIVE POKéMON'))
assert(sent[#sent] == 'ADMIN\tMON\tAsh\tPikachu\t30\t1', sent[#sent])
receive('ADMIN\tPLAYER\tAsh\t80\t0\t450\t12\t37\tPikachu Lv.30\t1\t0\tElwynn Forest')
receive('ADMIN\tEND')
assert(Battlemon.state.admin.player.points == 450 and Battlemon.state.admin.player.fighting)

-- World and log.
receive('ADMIN\tLIVE\t3\t40\t1\t1025\t2422')
receive('ADMIN\tWHO\tAsh\t80\tElwynn Forest\t1')
receive('ADMIN\tLOG\t1764000000\tGmName\tBattlemon.WinPoints = 25 (live)')
receive('ADMIN\tEND')
assert(Battlemon.state.admin.live.online == 3 and #Battlemon.state.admin.who == 1)
-- Badges: a GM grants one, and the trainer card shows the count and cap.
_G['BattlemonAdmin_badge']:SetText('3')
click(button('GRANT BADGE'))
assert(sent[#sent] == 'ADMIN\tBADGE\tAsh\t3\t1', sent[#sent])
click(button('CLEAR BADGES'))
assert(sent[#sent] == 'ADMIN\tBADGE\tAsh\t0\t0', sent[#sent])
receive('ADMIN\tPLAYER\tAsh\t80\t0\t450\t12\t37\tPikachu Lv.30\t0\t0\tElwynn Forest\t7\t40')
receive('ADMIN\tEND')
assert(Battlemon.state.admin.player.badges == 7 and Battlemon.state.admin.player.cap == 40)

-- The badge case on Home: the server's gym list and the player's badges.
receive('BADGE\t1\tHearthstone Badge\tNORMAL\t25\tMarshal Corwin Hale - Goldshire\tBrakka the Unbroken - Razor Hill')
receive('BADGE\t2\tVerdant Badge\tGRASS\t33\tSylvara Moonbrook - Darnassus\tHama Mistwalker - Thunder Bluff')
receive('BADGES\t1\t25')
local b = Battlemon.state.badges
assert(b.mask == 1 and b.cap == 25 and b.list[2].name == 'Verdant Badge' and b.list[1].horde:find('Razor Hill'))
Battlemon.ShowHub()
receive('BADGEWON\t1')
-- A League run in progress, then a Champion win.
receive('BADGES\t255\t100\t0\t3')
assert(Battlemon.state.badges.league == 3 and Battlemon.state.badges.champion == 0)
receive('CHAMPION\t1')
assert(Battlemon.state.badges.champion == 1)
Battlemon.ShowAdmin()
click(button('PLAYERS'))
click(button('SUMMON RIVAL'))
assert(sent[#sent] == 'ADMIN\tRIVAL\tAsh', sent[#sent])

click(button('SPAWNS'))
receive('ADMIN\tEND')
local function box(name) return _G['BattlemonAdmin_'..name] end
assert(box('level_mode'):GetText()=='0' and box('weight_normal'):GetText()=='94')
assert(box('zoneMin'):GetText()=='1' and box('zoneMax'):GetText()=='10')
assert(box('zoneTypes'):GetText()=='NORMAL:3,GRASS:3')

-- Enter in a box saves that one knob.
box('level_mode'):SetText('2')
box('level_mode').bmScripts.OnEnterPressed(box('level_mode'))
assert(sent[#sent]=='ADMIN\tSET\tlevel_mode\t2', sent[#sent])
receive('ADMIN\tSET\tlevel_mode\t2')   -- the server applies it and sends the state back

-- APPLY ALL sends only what differs from the server, and never a tab or newline from the text box.
local before=#sent
box('leak'):SetText('0.5\tx\n')
box('weight_legendary'):SetText('0')
click(button('APPLY ALL'))
assert(#sent==before+2, 'only the two changed knobs are sent, got '..(#sent-before))
local got={}
for i=before+1,#sent do got[sent[i]]=true end
assert(got['ADMIN\tSET\tleak\t0.5x'] and got['ADMIN\tSET\tweight_legendary\t0'])

-- Saving the zone sends levels and types for the zone the server reports.
box('zoneMin'):SetText('5'); box('zoneMax'):SetText('15'); box('zoneTypes'):SetText('FIRE:3,ROCK:2')
click(button('SAVE ZONE'))
assert(sent[#sent]=='ADMIN\tZONE\t5\t15\tFIRE:3,ROCK:2', sent[#sent])

-- Preview asks, and the answer is listed with its level.
click(button('PREVIEW'))
assert(sent[#sent]=='ADMIN\tPREVIEW')
receive('ADMIN\tODDS\t8\tPidgey~12.5\tMr. Mime~3.0\tType: Null~0.4')
receive('ADMIN\tEND')
local shown=Battlemon.state.admin.odds
assert(shown.level==8 and #shown.list==3 and shown.list[2].name=='Mr. Mime' and shown.list[3].name=='Type: Null')

-- A zone with no rule is shown as such and leaves the boxes empty.
receive('ADMIN\tZONE\t1519\t0\t0\t')
receive('ADMIN\tEND')
assert(box('zoneMin'):GetText()=='' and box('zoneTypes'):GetText()=='')

-- Not an administrator: the server only says so; the panel must not crash on an empty state.
Battlemon.state.admin = { settings = {} }
Battlemon.RefreshAdmin()
""")
print('PASS: GM panel hidden for players and shown for GMs; tuning, player tools, live and log; spawn page.')

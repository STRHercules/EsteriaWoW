"""Battlemon off: no packets either way, no windows, no chat; /bm still opens Options and turns it back on.

    python tests/test_off_switch_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

addon = Path(sys.argv[1])
util = (addon / 'Core/Util.lua').read_text(encoding='utf-8')
real_print = util[util.index('function Battlemon.Print'):util.index('function Battlemon.Clamp')]
PRELUDE = "filters={}; function ChatFrame_AddMessageEventFilter(_,f) filters[#filters+1]=f end\n"
lua = load(addon, PRELUDE)
lua.execute(real_print)  # the harness replaces Print; this test is about the real one
lua.execute(r"""
local calls={}
function EsteriaBattlemon_SetOff(off) calls[#calls+1]=off end
local chat=0
DEFAULT_CHAT_FRAME={AddMessage=function() chat=chat+1 end}
local function dropped(text)
 for _,f in ipairs(filters) do if f(nil,'CHAT_MSG_SYSTEM',text) then return true end end
 return false
end
assert(not dropped('|cffe8c46b|rYour egg hatched!'), 'on: nothing is dropped')

Battlemon.battleActive=true
assert(Battlemon.SetEnabled(false)==false and not Battlemon.Off(), 'not during a battle')
Battlemon.battleActive=false

Battlemon.CreateMinimapButton()
Battlemon.OpenPanel('party')
Battlemon.OpenPanel('options')
click(BattlemonOptionsFrame.offButton)
assert(Battlemon.Off() and calls[#calls]==true, 'the client is told to hide')
assert(not Battlemon.minimapButton.bmShown, 'no minimap button')
sent={}; chat=0
Battlemon.Send('PARTY')
receive('LEVELUP\t37\tPikachu\t12\t13\t35,24,18,21,22,38\t37,26,19,23,23,41')
Battlemon.Print('hello')
assert(#sent==0 and chat==0, 'silent')
assert(not (BattlemonLevelUpToast and BattlemonLevelUpToast.bmShown), 'no popups')
assert(dropped('|cffe8c46b|rYour egg hatched!') and dropped('|cffe8c46b[Battlemon]|r An outbreak!'))
assert(not dropped('You have learned a new spell.'), 'other system lines stay')
BattlemonOptionsFrame:Hide()
SlashCmdList.BATTLEMON('party')
assert(BattlemonOptionsFrame.bmShown and not BattlemonPartyFrame.bmShown, '/bm opens Options only')

click(BattlemonOptionsFrame.offButton)
assert(not Battlemon.Off() and calls[#calls]==false and Battlemon.minimapButton.bmShown, 'back on')
assert(sent[1]=='HELLO', 'asks the server for the current state')
""")
print('PASS: Battlemon off switch.')

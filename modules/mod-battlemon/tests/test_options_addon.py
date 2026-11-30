"""Drive the level-up window, the Options page and the nickname prompt in the real addon through the real protocol.

    python tests/test_options_addon.py "<Battlemon addon dir>"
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
  if f.bmKind=='FontString' and (not frame or f.bmParent==frame) and f:GetText() then out[#out+1]=f:GetText() end
 end
 return table.concat(out,' | ')
end
local function has(frame, s) return string.find(texts(frame), s, 1, true) ~= nil end

-- Level up: the gains first, then the totals.
receive('LEVELUP\t37\tPikachu\t12\t13\t35,24,18,21,22,38\t37,26,19,23,23,41')
assert(BattlemonLevelUpToast.bmShown, 'the level-up window opens')
assert(has(BattlemonLevelUpToast, 'Pikachu grew to Lv. 13!'), texts(BattlemonLevelUpToast))
assert(has(BattlemonLevelUpToast, '+2') and has(BattlemonLevelUpToast, '+3'), texts(BattlemonLevelUpToast))
BattlemonLevelUpToast.bmScripts.OnClick(BattlemonLevelUpToast)
assert(has(BattlemonLevelUpToast, '41') and has(BattlemonLevelUpToast, '37'), 'then the new totals')
BattlemonLevelUpToast.bmScripts.OnClick(BattlemonLevelUpToast)
assert(not BattlemonLevelUpToast.bmShown, 'a second click closes it')

-- Options: server settings arrive as OPTION lines and change through OPTION.
receive('OPTION\texpshare\t1')
receive('OPTION\tbattlespeed\t0')
Battlemon.OpenPanel('options')
assert(BattlemonOptionsFrame.bmShown, 'the options page opens')
assert(has(BattlemonOptionsFrame, 'Exp. Share') and has(BattlemonOptionsFrame, 'Battle speed'), texts(BattlemonOptionsFrame))
click(button('Normal'))
assert(sent[#sent]=='OPTION\tbattlespeed\t1', sent[#sent])
receive('OPTION\tbattlespeed\t1')
button('Fast')

-- A client option: the level-up window can be switched off, and then a LEVELUP shows nothing.
assert(Battlemon.GetOption('levelUpWindow') == true)
Battlemon.SetOption('levelUpWindow', false)
receive('LEVELUP\t37\tPikachu\t13\t14\t37,26,19,23,23,41\t39,27,20,24,24,43')
assert(not BattlemonLevelUpToast.bmShown, 'switched off')

-- New moves: never learn answers the offer with 0 without opening the prompt.
Battlemon.SetOption('learnMoves', 'skip')
receive('LEARNOFFER\t9001\tVINEWHIP\tTACKLE\tGROWL\tLEECHSEED\tGROWTH\tBulbasaur')
assert(sent[#sent]=='LEARNREPLY\t9001\tVINEWHIP\t0', sent[#sent])
assert(not (BattlemonLearnFrame and BattlemonLearnFrame.bmShown))
Battlemon.SetOption('evolve', 'always')
receive('EVOLVEOFFER\t9001\tIvysaur\tBulbasaur')
assert(sent[#sent]=='EVOLVEREPLY\t9001\t1', sent[#sent])

-- After a catch the new Pokemon (the highest new id) is offered a nickname.
receive('MSG\tGotcha! Pikachu was caught!')
receive('OWNED\t777\t37\t5\t0\tM\t20\tTHUNDERSHOCK\t\t\t\tPikachu\t\t0\t0\t\t\t0\t0\t200\t40')
for _,f in ipairs(BM_FRAMES) do if f.bmScripts.OnUpdate and f.bmShown ~= false then pcall(f.bmScripts.OnUpdate, f, 0.1) end end
assert(BattlemonNicknameFrame and BattlemonNicknameFrame.bmShown, 'the nickname prompt opens')
BattlemonNicknameEdit:SetText('Sparky')
click(button('Nickname'))
assert(sent[#sent]=='NICK\t777,Sparky', sent[#sent])

-- The size scalars reach the owned row.
assert(Battlemon.state.owned[777].heightScalar == 200 and Battlemon.state.owned[777].weightScalar == 40)
""")
print('PASS: level-up window (gains, totals, off), Options (server speed, client toggles, move and evolve answers), '
      'nickname after a catch, size scalars.')

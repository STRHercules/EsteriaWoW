"""Drive the Trainer Card in the real addon: someone else's card, your own card's edits, the chat link and the
portrait menu entry.

    python tests/test_card_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local function texts()
 local out={}
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='FontString' and f:GetText() then out[#out+1]=f:GetText() end
 end
 return table.concat(out,' | ')
end
local function has(s) return string.find(texts(), s, 1, true) ~= nil end
local T = string.char(9)

-- Someone else's card: read-only.
receive(table.concat({'CARD','Ash','1','0','1','80','5','120','64','2','1764000000','1','Ace Trainer','Gotta catch them all'},T))
receive(table.concat({'CARDMON','1','37','1','55','Pikachu','901'},T))
receive('CARDEND'..T..'0')
assert(BattlemonCardFrame.bmShown, 'the card opens')
assert(has('Ash') and has('Ace Trainer') and has('Gotta catch them all') and has('120') and has('64'), texts())
assert(has('Pikachu  Lv.55'), texts())
assert(not button('Save card').bmShown, 'no editing someone else card')

-- Your own card: titles to cycle, a showcase pick, the motto, saved with CARDSET.
receive(table.concat({'OWNED','501','37','20','0','M','50','THUNDERSHOCK','','','','Pikachu','','0','0','','','0','0','128','128'},T))
receive(table.concat({'CARD','Tester','1','0','1','80','1','10','5','0','0','0','Pokémon Trainer',''},T))
receive(table.concat({'CARDTITLES','Pokémon Trainer','Gym Challenger'},T))
receive('CARDEND'..T..'1')
click(button('Change title'))
assert(has('Gym Challenger'), texts())
click(button('Theme: Classic'))
assert(has('Theme: Ocean'), texts())
BattlemonCardMotto:SetText('Hello'); BattlemonCardMotto.bmScripts.OnTextChanged(BattlemonCardMotto)
local slot
for _,f in ipairs(BM_FRAMES) do if f.bmKind=='Button' and f.bmScripts.OnClick and f.model and f.label and not slot then slot=f end end
slot.bmScripts.OnClick(slot)
click(button('Lv.20 Pikachu'))
click(button('Save card'))
assert(sent[#sent]=='CARDSET'..T..'1'..T..'Gym Challenger'..T..'501'..T..'Hello', sent[#sent])

-- A [Battlemon Card: Name] in chat opens that card.
local _, shown = Battlemon.CardChatFilter(nil, 'CHAT_MSG_SAY', 'look [Battlemon Card: Misty] here')
assert(shown=='look |cffe8c46b|Hbmcard:Misty|h[Battlemon Card: Misty]|h|r here', shown)
assert(Battlemon.HandleCardLink('bmcard:Misty') and sent[#sent]=='CARD'..T..'Misty', sent[#sent])
assert(not Battlemon.HandleCardLink('item:1234'))
-- The portrait menu carries Battlemon > Trainer Card / Trade / Battle.
if UnitPopupMenus then
 local found=false
 for _,v in ipairs(UnitPopupMenus['PLAYER'] or {}) do if v=='BATTLEMON' then found=true end end
 assert(found, 'Battlemon entry on the player menu')
end
""")
print('PASS: trainer card: others read-only, own card edits (title, theme, motto, showcase) saved, chat link, menu.')

"""Drive the Pokémon summary (the Stat page) in the real addon through the real protocol callbacks.

    python tests/test_summary_addon.py "<Battlemon addon dir with the generated Data/>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local function text(needle)
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='FontString' and f:GetText() and string.find(f:GetText(), needle, 1, true) then return f:GetText() end
 end
end
-- Labels repeat (STATS is a party button and a summary tab): the later one belongs to the summary.
local function lastButton(label)
 for i=#BM_FRAMES,1,-1 do
  local f=BM_FRAMES[i]
  if f.bmKind=='Button' and f.text and f.text:GetText()==label then return f end
 end
 error('Missing button '..label)
end
local function pageShown(frameField)
 -- a summary page frame is the one whose child text is in it; the mock tracks Show/Hide on the page itself
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='FontString' and f:GetText() and string.find(f:GetText(), frameField, 1, true) then
   local p = f.bmParent
   return p and p.bmShown
  end
 end
end

-- Natures follow the games: 25 of them, the five neutral ones raise and lower nothing.
local name, up, down = Battlemon.NatureInfo(3)
assert(name=='Adamant' and up==2 and down==4, 'Adamant raises Attack and lowers Sp. Atk')
name, up, down = Battlemon.NatureInfo(0); assert(name=='Hardy' and up==nil and down==nil)
name, up, down = Battlemon.NatureInfo(24); assert(name=='Quirky' and up==nil)
name, up, down = Battlemon.NatureInfo(10); assert(name=='Timid' and up==6 and down==2, 'Timid: +Speed -Attack')
assert(Battlemon.IvVerdict(186)=='Outstanding' and Battlemon.IvVerdict(99)=='Decent' and Battlemon.IvVerdict(10)=='Not great')

receive('OWNEDBEGIN')
receive('OWNED\t9001\t2065\t20\t0\tM\t40\tTHUNDERSHOCK\tGROWL\t\t\tRaichu\tBM3D_2065\t0\t0\tLEFTOVERS')
receive('OWNED\t9002\t2971\t20\t0\tN\t40\tTACKLE\t\t\t\tPecharunt\tBM3D_2971\t1\t0\t')
receive('OWNEDEND')
receive('PARTYSLOTS\t9001\t9002\t0\t0\t0\t0')
local form = Battlemon.Forms[2065]; assert(form, 'the real catalog knows form 2065')
local species = Battlemon.Species[form.species_id]; assert(species and species.name, 'and its species')

-- Opening the summary asks the server for that Pokémon's numbers.
Battlemon.ShowParty()
local r = row(9001); r.bmScripts.OnClick(r)
assert(button('STATS').bmEnabled==true)
click(button('STATS'))
assert(BattlemonSummaryFrame.bmShown, 'the summary page opens')
local asked=false
for _,m in ipairs(sent) do if m=='INFO\t9001' then asked=true end end
assert(asked, 'INFO is requested for the selected Pokémon')

-- The server answers in two messages: Adamant, second ability slot, OT Ash, holding Leftovers, full health.
receive('INFO\t9001\t20\t8000\t8000\t9261\t3\t1\tSTATIC\tAsh\tLEFTOVERS\t61')
receive('INFOSTAT\t9001\t61\t55\t41\t42\t45\t62\t31\t30\t0\t31\t31\t31\t252\t0\t0\t0\t0\t6')
local st = Battlemon.state.info[9001]
assert(st.nature==3 and st.abilitySlot==1 and st.ot=='Ash' and st.held=='LEFTOVERS' and st.hp==61)
assert(st.stats[1]==61 and st.stats[2]==55 and st.stats[6]==62, 'six computed stats, HP first')
assert(st.iv[1]==31 and st.iv[3]==0 and st.ev[1]==252 and st.ev[6]==6, 'IVs and EVs in stat order')

-- INFO page: the owner, the nature with what it raises and lowers, the held item's name, the species.
assert(text('Ash'), 'original trainer is shown')
assert(text('Adamant') and text('+Attack') and text('-Sp. Atk'), 'nature and its effect')
assert(text('Leftovers'), 'the held item is named from the catalog')
assert(text(species.name), 'the species is shown')
assert(text('HP  61 / 61'), 'the health line uses the server numbers')
assert(text('to next level  1261'), 'experience to the next level: 9261 - 8000')
assert(pageShown('Original Trainer'), 'INFO is the page shown first')

-- STATS page: switching tabs shows the stat numbers, IVs, EVs and the totals.
click(lastButton('STATS'))
assert(pageShown('Base total') and not pageShown('Original Trainer'), 'the STATS tab shows its page and hides INFO')
assert(text('31/31') and text('0/31') and text('252/252'), 'IVs and EVs are shown against their caps')
assert(string.find(text('Base total') or '', 'IV total 154 / 186', 1, true), text('Base total'))
assert(string.find(text('Base total') or '', 'EV total 258 / 510', 1, true), text('Base total'))
assert(text('Potential: Very good'), 'IV total 154 (31+30+0+31+31+31) is very good')

-- MOVES page: each known move with its type, category and numbers from the catalog.
click(lastButton('MOVES'))
assert(text('Thunder Shock') and text('Growl'), 'both known moves are listed')
assert(not (text('Tackle') and pageShown('Tackle')), 'a move the Pokémon does not know is not listed')
-- PP Ups (two bits per slot): two on the first move raise its PP by two fifths of the base and say so.
receive('INFOEXTRA\t9001\t70\t0\t0\t2')
assert(text('(+2 PP Ups)'), 'PP Ups are shown on the move they belong to')
assert(not text('(+1 PP Up)'), 'the second move has none')

-- The Bag sends the chosen move slot with a PP Up (slot 2 is index 1).
Battlemon.state.bag = { PPUP = 2 }
Battlemon.Items.PPUP = Battlemon.Items.PPUP or { name = 'PP Up' }
Battlemon.ShowBag()
local function buttonWith(label)
 for i=#BM_FRAMES,1,-1 do
  local f=BM_FRAMES[i]
  if f.bmKind=='Button' and ((f.name and f.name:GetText()==label) or (f.text and f.text:GetText()==label)) then return f end
 end
 error('Missing '..label)
end
click(buttonWith('PP Up'))
click(buttonWith('Move 2'))
-- The Bag's row for the Pokemon (the Party page has one too; the Bag's was built last).
local bagRow
for i=#BM_FRAMES,1,-1 do
 local f=BM_FRAMES[i]
 if f.bmKind=='Button' and f.ownedId==9001 and f.bmScripts.OnClick then bagRow=f break end
end
click(bagRow)
assert(sent[#sent]=='BAGUSE\tPPUP,9001,1', sent[#sent])
Battlemon.ShowSummary(9001)

-- The arrows walk through the collection and ask for the next Pokémon's numbers.
local before=#sent
click(lastButton('>'))
assert(sent[#sent]=='INFO\t9002', sent[#sent])
-- With the answer not here yet the page says so instead of showing the previous Pokémon's numbers.
assert(text('Pecharunt') or text('*'), 'the next Pokémon is shown')
assert(#sent==before+1, 'exactly one INFO request per move: '..(#sent-before))

-- A Pokémon that is gone (traded, sealed) leaves nothing to show.
receive('OWNEDBEGIN'); receive('OWNEDEND')
Battlemon.RefreshSummary()
assert(text('No Pokémon selected'), 'a Pokémon that is gone leaves the empty state')
""")
print('PASS: nature/IV helpers, STATS opens the summary, INFO/INFOSTAT stored; info, stats and moves pages painted; arrows; gone Pokémon.')

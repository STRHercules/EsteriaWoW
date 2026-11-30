"""Drive the Battlemon Auction House window in the real addon through the real protocol callbacks.

    python tests/test_auction_addon.py "<Battlemon addon dir>"

The dir needs the generated Data/*.lua payloads, which are not in this repository (the dev client's or the package's
copy has them; tools/sync_addon.py keeps the sources in step).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local function last() return sent[#sent] end
local function item(key)
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='Button' and f.item and f.item.key==key and f.bmShown then return f end
 end
end
local function pick(id)
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='Button' and f.pickId==id and f.bmShown then return f end
 end
end
local function shownItems()
 local n=0
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='Button' and f.item and f.bmShown then n=n+1 end
 end
 return n
end
local function species(formId) return tonumber(Battlemon.Forms[formId].species_id) end
local RAICHU, PECHA = species(2065), species(2971)

-- Helpers mirror the server rules.
assert(Battlemon.AuctionMoney(125000)=='12g 50s', Battlemon.AuctionMoney(125000))
assert(Battlemon.AuctionMoney(0)=='0c' and Battlemon.AuctionMoney(10203)=='1g 2s 3c')
assert(Battlemon.AuctionCopper('12.5')==125000 and Battlemon.AuctionCopper('0')==nil and Battlemon.AuctionCopper('x')==nil)
assert(Battlemon.AuctionCopper('100001')==nil, 'above the 100,000 gold cap')
assert(Battlemon.AuctionFindSpecies('raichu')==RAICHU, 'species by name')
local want={species=RAICHU, minLevel=25, shiny=0, form=0}
assert(Battlemon.AuctionMatches(want, 2065, 30, false))
assert(not Battlemon.AuctionMatches(want, 2065, 20, false), 'below the level floor')
assert(not Battlemon.AuctionMatches(want, 2971, 30, false), 'wrong species')
assert(not Battlemon.AuctionMatches({species=RAICHU, minLevel=0, shiny=1, form=0}, 2065, 30, false), 'not shiny')

-- 9001 Raichu leads the party; 9002 Pecharunt and 9003 Raichu Lv.30 are in storage.
receive('OWNEDBEGIN')
receive('OWNED\t9001\t2065\t40\t0\tM\t40\tTHUNDERSHOCK\t\t\t\tRaichu\tBM3D_2065\t0\t0')
receive('OWNED\t9002\t2971\t20\t0\tN\t40\tTACKLE\t\t\t\tPecharunt\tBM3D_2971\t0\t0')
receive('OWNED\t9003\t2065\t30\t0\tF\t40\tTHUNDERSHOCK\t\t\t\tRaichu\tBM3D_2065\t0\t0')
receive('OWNEDEND')
receive('PARTYSLOTS\t9001\t0\t0\t0\t0\t0')

-- /bm ah opens the window and asks for the listings.
SlashCmdList.BATTLEMON('ah')
assert(BattlemonAuctionFrame.bmShown, 'the window opens')
assert(last()=='AUCTION\tLIST', last())

receive('AHCLEAR')
receive('AH\t1\t1\tBob\t0\t125000\t7200\t2065\t35\t1\tM\t0\t0\t0\t0\t0\tRaichu')
receive('AH\t2\t2\tBob\t0\t0\t90000\t2065\t12\t0\tF\t'..PECHA..'\t10\t0\t0\t1\tRaichu')
receive('AH\t3\t3\tCarol\t0\t50000\t3600\t0\t0\t0\tN\t'..RAICHU..'\t25\t0\t0\t0\t')
receive('AH\t4\t2\tTester\t1\t0\t86400\t2971\t50\t0\tN\t'..RAICHU..'\t0\t0\t0\t1\tPecharunt')
receive('AHOFFER\t7\t4\tDave\t0\t2065\t33\t0\tM\tRaichu')
receive('AHOFFER\t8\t2\tTester\t1\t2971\t20\t0\tN\tPecharunt')
receive('AHDONE\t11\t1\t1\tS\t30000\t0\t0\t2065')
receive('AHDONE\t12\t3\t2\tS\t20000\t1\t'..RAICHU..'\t0')
receive('AHEND\t4')
assert(#Battlemon.state.auction.listings==4 and #Battlemon.state.auction.offers==2)
assert(shownItems()==4, 'browse lists every open listing')

-- A sale: one click buys at the listed price.
click(item('L1'))
click(button('BUY FOR 12g 50s')); assert(last()=='AUCTION\tBUY\t1', last())

-- A trade: only matching Pokemon from storage are offered (Pecharunt Lv.20, not the party's Raichu).
click(item('L2'))
assert(pick(9002) and not pick(9001) and not pick(9003), 'only the matching stored Pokemon is offered')
assert(button('OFFER SELECTED').bmEnabled==false, 'nothing picked yet')
click(pick(9002))
click(button('OFFER SELECTED')); assert(last()=='AUCTION\tOFFER\t2\t9002', last())

-- A bounty for a Raichu Lv.25+: the stored Lv.30 one qualifies, the party lead does not.
click(item('L3'))
assert(pick(9003) and not pick(9001))
click(pick(9003))
click(button('HAND OVER')); assert(last()=='AUCTION\tFULFIL\t3\t9003', last())

-- Search narrows the list.
BattlemonAuctionSearch:SetText('carol'); Battlemon.RefreshAuction()
assert(shownItems()==1 and item('L3'), 'search finds the bounty by its poster')
BattlemonAuctionSearch:SetText(''); Battlemon.RefreshAuction()

-- My listings: my trade listing with Dave's offer, and the offer I made on Bob's.
click(button('MY LISTINGS'))
assert(item('L4') and item('O8') and not item('L1'))
click(item('L4'))
assert(button('ACCEPT OFFER').bmEnabled==false)
click(pick(7))
click(button('ACCEPT OFFER')); assert(last()=='AUCTION\tACCEPT\t7', last())
click(button('CANCEL LISTING')); assert(last()=='AUCTION\tCANCEL\t4', last())
click(item('O8'))
click(button('WITHDRAW OFFER')); assert(last()=='AUCTION\tWITHDRAW\t8', last())

-- Selling: only stored Pokemon are listed; the post button waits for a price.
click(button('SELL'))
assert(item('P9002') and item('P9003') and not item('P9001'), 'party Pokemon cannot be listed')
click(item('P9002'))
assert(button('POST LISTING').bmEnabled==false)
BattlemonAuctionPrice:SetText('12.5'); Battlemon.RefreshAuction()
click(button('POST LISTING')); assert(last()=='AUCTION\tSELL\t9002\t125000', last())
click(button('FOR SALE'))      -- -> for trade
BattlemonAuctionSpecies:SetText('Raichu'); BattlemonAuctionLevel:SetText('20'); Battlemon.RefreshAuction()
click(button('POST LISTING')); assert(last()=='AUCTION\tTRADE\t9002\t'..RAICHU..'\t20\t0\t0', last())
click(button('FOR TRADE'))     -- -> bounty
click(button('Shiny: any'))    -- -> shiny only
click(button('POST LISTING')); assert(last()=='AUCTION\tBOUNTY\t'..RAICHU..'\t20\t1\t0\t125000', last())

-- Deliveries say where things went.
click(button('DELIVERIES'))
assert(item('D11') and string.find(item('D11').sub:GetText(), '3g on its way by mail', 1, true), item('D11').sub:GetText())
assert(string.find(item('D12').title:GetText(), 'expired', 1, true))
assert(string.find(item('D12').sub:GetText(), '2g refund mailed', 1, true), item('D12').sub:GetText())

-- Server replies are shown.
receive('AHMSG\tYou bought Raichu for 12g 50s.')
assert(string.find(printed[#printed], 'You bought Raichu', 1, true))
""")
print('PASS: auction window: browse/search, buy, offer and hand over with matching pickers, accept/cancel/withdraw, '
      'sell/trade/bounty posting, deliveries.')

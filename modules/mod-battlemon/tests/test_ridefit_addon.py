"""Ride Fitter: a player saves their own seat, a GM the default, and other riders' seats are applied.

    python tests/test_ridefit_addon.py "<Battlemon addon dir>"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

lua = load(Path(sys.argv[1]))
lua.execute(r"""
local ME, BOB, D = '0x0000000000000001', '0x0000000000000002', 400025
function UnitGUID() return ME end
local own, default = {}, {}
-- The slider template's parts, which the mocks do not make.
local create = CreateFrame
function CreateFrame(kind, name, parent, template)
 local f = create(kind, name, parent, template)
 if name then _G[name] = f end
 if template=='OptionsSliderTemplate' then
  for _,part in ipairs({'Low','High','Text'}) do _G[name..part]=f:CreateFontString() end
  function f:GetName() return name end
  function f:SetValue(v) self.value=v end
  function f:GetValue() return self.value or 0 end
 end
 return f
end
function EsteriaRideSetPlayerSeat(guid, display, x) own[guid]=x or false; return true end
function EsteriaRideSetSeat(display, x) default[display]=x or false; return true end
function EsteriaRideSeatInfo() return D, 0, 0, 0, false, -1, 3, 40 end
local function status(text)
 for _,f in ipairs(BM_FRAMES) do
  if f.bmKind=='FontString' and f:GetText() and string.find(f:GetText(), text, 1, true) then return true end
 end
end

Battlemon.ToggleRideFitter()
receive('RIDESEAT\t400025\t0.1\t0\t0\t-1')
receive('RIDESEATEND\t0')
assert(default[D]==0.1 and status('The default seat for everyone.'))

-- A player: the edit shows on them alone, Save sends it, the server's answer makes it theirs.
BattlemonRideFit_x:SetValue(0.5); BattlemonRideFit_x.bmScripts.OnValueChanged(BattlemonRideFit_x)
assert(own[ME]==0.5 and default[D]==0.1, 'the preview leaves the default alone')
click(button('Save')); assert(string.find(sent[#sent],'^RIDESEATSET\t400025\t0.5000'), sent[#sent])
receive('RIDESEATP\t'..ME..'\t400025\t0.5\t0\t0\t-1')
assert(status('Saved: everyone sees you in this seat.'))

-- Somebody else's seat goes on them and changes nothing here.
receive('RIDESEATP\t'..BOB..'\t400025\t-0.3\t0\t0\t-1')
assert(own[BOB]==-0.3 and own[ME]==0.5 and status('Saved: everyone sees you in this seat.'))
receive('RIDESEATPCLR\t'..BOB..'\t400025'); assert(own[BOB]==false)

-- Deleting it goes back to the default.
click(button('Delete saved')); assert(sent[#sent]=='RIDESEATCLEAR\t400025')
receive('RIDESEATPCLR\t'..ME..'\t400025')
assert(own[ME]==false and status('back to the default'))

-- A GM's save: their own seat is dropped, then the new default arrives.
receive('RIDESEATEND\t1')
click(button('Save'))
receive('RIDESEATPCLR\t'..ME..'\t400025'); receive('RIDESEAT\t400025\t0.7\t0\t0\t-1')
assert(default[D]==0.7 and status('the default seat for everyone.'))
""")
print("PASS: ride fitter: own seat saved, shown and deleted; other riders' seats applied; GM default.")

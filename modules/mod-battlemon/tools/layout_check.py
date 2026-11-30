#!/usr/bin/env python3
"""Headless layout check for the Battlemon UI: overlaps, spill-outs and truncated text on every page.

    python tools/layout_check.py "<Battlemon addon dir with Data/>" [--page party] [--verbose]

Loads the real addon against the smoke-test mocks, records every SetPoint / SetAllPoints / SetSize / SetFont, opens each
page with sample data, resolves each visible widget to a screen rectangle and reports:
  OVERLAP   two controls or texts that cover each other (neither inside the other)
  OUTSIDE   a control or text that sticks out of the window it lives in
  TRUNC     a text longer than the box it was given (the client would cut it with "...")
Text extents are estimated from the font size (about 0.55 em per character for the house fonts), so a report is a
strong hint, not a pixel-perfect measure. Exit code 1 when anything is reported.
"""
import importlib.util
import sys
from pathlib import Path

from lupa.lua51 import LuaRuntime

M = Path(__file__).resolve().parents[1]

RECORDER = r"""
local mt = getmetatable(CreateFrame('Frame'))
local function norm(p) return p and string.upper(p) or nil end
function mt:SetPoint(p, a, b, c, d)
  self.bmAnchors = self.bmAnchors or {}
  local rel, rp, x, y
  if type(a) == 'number' then x, y = a, b
  elseif a ~= nil then
    rel = a
    if type(b) == 'string' then rp, x, y = b, c, d elseif type(b) == 'number' then x, y = b, c end
  end
  if type(rel) == 'string' then rel = _G[rel] end
  p = norm(p)
  for i = #self.bmAnchors, 1, -1 do if self.bmAnchors[i].p == p then table.remove(self.bmAnchors, i) end end
  table.insert(self.bmAnchors, { p = p, rel = rel, rp = norm(rp) or p, x = x or 0, y = y or 0 })
  self.bmPoints = #self.bmAnchors
end
function mt:ClearAllPoints() self.bmAnchors = {}; self.bmPoints = 0 end
function mt:SetAllPoints(rel)
  self.bmAnchors = { { p = 'TOPLEFT', rel = rel, rp = 'TOPLEFT', x = 0, y = 0 },
                     { p = 'BOTTOMRIGHT', rel = rel, rp = 'BOTTOMRIGHT', x = 0, y = 0 } }
  self.bmPoints = 2
end
function mt:SetFont(font, size) self.bmFontSize = size end
function mt:SetJustifyH(j) self.bmJustH = string.upper(j or 'CENTER') end
function mt:SetJustifyV(j) self.bmJustV = string.upper(j or 'MIDDLE') end
function mt:SetFontObject() self.bmFontSize = self.bmFontSize or 12 end
function mt:GetStringWidth()
  local t = string.gsub(string.gsub(self.bmText or '', '|c%x%x%x%x%x%x%x%x', ''), '|r', '')
  local n = 0
  for _ in string.gmatch(t, '[^\128-\191]') do n = n + 1 end
  return n * (self.bmFontSize or 12) * 0.5
end
function mt:IsEnabled() return self.bmEnabled ~= false end
-- In the client a new frame, texture or font string is shown until something hides it; the mocks start hidden.
local realCreate, realTex, realFs = CreateFrame, mt.CreateTexture, mt.CreateFontString
function CreateFrame(...) local f = realCreate(...); f.bmShown = true; return f end
function mt:CreateTexture(...) local f = realTex(self, ...); f.bmShown = true; return f end
function mt:CreateFontString(...) local f = realFs(self, ...); f.bmShown = true; return f end
"""

RESOLVE = r"""
local W, H = 1920, 1080
local cache
local function px(r, p)
  local x = (string.find(p, 'LEFT') and r.l) or (string.find(p, 'RIGHT') and r.r) or (r.l + r.r) / 2
  local y = (string.find(p, 'TOP') and r.t) or (string.find(p, 'BOTTOM') and r.b) or (r.t + r.b) / 2
  return x, y
end
local function textSize(f)
  local size = f.bmFontSize or 12
  return f:GetStringWidth(), size * 1.25
end
function bmRect(f, depth)
  if f == UIParent or f == nil then return { l = 0, r = W, b = 0, t = H } end
  if cache[f] then return cache[f] end
  depth = (depth or 0) + 1
  if depth > 60 then return nil end
  local anchors = f.bmAnchors or {}
  local w, h = f.bmW or 0, f.bmH or 0
  if f.bmKind == 'FontString' then
    local tw, th = textSize(f)
    if w == 0 then w = tw end
    if h == 0 then
      local lines = (f.bmW or 0) > 0 and math.max(1, math.ceil(tw / f.bmW)) or 1
      h = th * lines
    end
  end
  if #anchors == 0 then return nil end
  local L, R, T, B, CX, CY
  for _, a in ipairs(anchors) do
    local rr = bmRect(a.rel or f.bmParent, depth)
    if not rr then return nil end
    local x, y = px(rr, a.rp)
    x, y = x + a.x, y + a.y
    if string.find(a.p, 'LEFT') then L = x elseif string.find(a.p, 'RIGHT') then R = x else CX = x end
    if string.find(a.p, 'TOP') then T = y elseif string.find(a.p, 'BOTTOM') then B = y else CY = y end
  end
  if L and not R then R = L + w elseif R and not L then L = R - w elseif not L then L = (CX or 0) - w / 2; R = L + w end
  if T and not B then B = T - h elseif B and not T then T = B + h elseif not T then T = (CY or 0) + h / 2; B = T - h end
  local r = { l = L, r = R, t = T, b = B }
  cache[f] = r
  return r
end

-- The part of a text box the letters actually cover, by its justification.
local function inkRect(f, r)
  if f.bmKind ~= 'FontString' then return r end
  local tw, th = f:GetStringWidth(), (f.bmFontSize or 12) * 1.25
  local bw = r.r - r.l
  if tw < bw then
    local j = f.bmJustH or 'CENTER'
    if j == 'LEFT' then r = { l = r.l, r = r.l + tw, t = r.t, b = r.b }
    elseif j == 'RIGHT' then r = { l = r.r - tw, r = r.r, t = r.t, b = r.b }
    else local c = (r.l + r.r) / 2; r = { l = c - tw / 2, r = c + tw / 2, t = r.t, b = r.b } end
  end
  local lines = math.max(1, math.ceil(tw / math.max(1, bw)))
  local ih = math.min(r.t - r.b, th * lines)
  if ih < r.t - r.b then
    local j = f.bmJustV or 'MIDDLE'
    if j == 'TOP' then r = { l = r.l, r = r.r, t = r.t, b = r.t - ih }
    elseif j == 'BOTTOM' then r = { l = r.l, r = r.r, t = r.b + ih, b = r.b }
    else local c = (r.t + r.b) / 2; r = { l = r.l, r = r.r, t = c + ih / 2, b = c - ih / 2 } end
  end
  return r
end

local function label(f)
  if f.bmKind == 'FontString' then return 'text "' .. string.sub(string.gsub(f.bmText or '', '|c%x%x%x%x%x%x%x%x', ''), 1, 28) .. '"' end
  local t = f.text and f.text.bmText
  if t and t ~= '' then return f.bmKind .. ' "' .. t .. '"' end
  return f.bmKind .. (f.bmGlobal and (' ' .. f.bmGlobal) or '') .. ' #' .. f.bmId
end

local function isAncestor(a, b)
  local p = b.bmParent
  while p do if p == a then return true end p = p.bmParent end
  return false
end

local function windowOf(f)
  local p, last = f, nil
  while p do
    if p.bmName then last = p end
    p = p.bmParent
  end
  return last
end

local CONTROL = { Button = true, EditBox = true, CheckButton = true, Slider = true }
-- 3D model boxes must not cover text or controls either (they are drawn above the page).
local MODEL = { PlayerModel = true, DressUpModel = true }
function bmCheck(pageName)
  cache = {}
  local items = {}
  for _, f in ipairs(BM_FRAMES) do
    if f:IsVisible() and (f.alpha or 1) > 0.05 then
      local text = f.bmKind == 'FontString' and (f.bmText or '') ~= ''
      if ((CONTROL[f.bmKind] or MODEL[f.bmKind]) and (f.bmW or 0) > 0) or text then
        local r = bmRect(f)
        if r and r.r - r.l > 1 and r.t - r.b > 1 then items[#items + 1] = { f = f, r = r, ink = inkRect(f, r) } end
      end
    end
  end
  local lines = {}
  for _, f in ipairs(BM_FRAMES) do
    if f.bmKind == 'Texture' and f:IsVisible() and (f.alpha or 1) > 0.05 then
      local r = bmRect(f)
      if r and ((r.t - r.b) <= 2 and (r.r - r.l) > 20 or (r.r - r.l) <= 2 and (r.t - r.b) > 20) then
        lines[#lines + 1] = { f = f, r = r }
      end
    end
  end
  local out = {}
  local seen = {}
  local function add(s) if not seen[s] then seen[s] = true; out[#out + 1] = s end end
  for i = 1, #items do
    local a = items[i]
    -- Truncated text: wider than its box with no room for more lines.
    if a.f.bmKind == 'FontString' and (a.f.bmW or 0) > 0 then
      local tw = a.f:GetStringWidth()
      local lh = (a.f.bmFontSize or 12) * 1.25
      local lines = (a.f.bmH or 0) > 0 and math.max(1, math.floor(a.f.bmH / lh + 0.2)) or 99
      if tw > a.f.bmW * lines + 2 then add(string.format('TRUNC    %s (needs %d px, has %d)', label(a.f), tw, a.f.bmW * lines)) end
    elseif a.f.bmKind == 'FontString' and a.f.bmParent and CONTROL[a.f.bmParent.bmKind] then
      local pr = bmRect(a.f.bmParent)
      if pr and a.ink.r - a.ink.l > pr.r - pr.l - 4 then
        add(string.format('TRUNC    %s overflows %s', label(a.f), label(a.f.bmParent)))
      end
    end
    local win = windowOf(a.f)
    local wr = win and bmRect(win)
    if wr then
      local k = a.ink
      if k.l < wr.l - 1 or k.r > wr.r + 1 or k.t > wr.t + 1 or k.b < wr.b - 1 then
        add(string.format('OUTSIDE  %s sticks out of %s', label(a.f), win.bmName))
      end
    end
    -- A divider or border line running through the middle of a control or text.
    for _, ln in ipairs(lines) do
      local k, r = a.ink, ln.r
      local inside = r.l < k.r - 2 and r.r > k.l + 2 and r.b < k.t - 2 and r.t > k.b + 2
      local crosses = ((r.t - r.b) <= 2 and r.b > k.b + 2 and r.t < k.t - 2)
          or ((r.r - r.l) <= 2 and r.l > k.l + 2 and r.r < k.r - 2)
      if inside and crosses and windowOf(ln.f) == win and ln.f.bmParent ~= a.f and not isAncestor(a.f, ln.f) then
        add(string.format('CROSSES  a line of %s runs through %s', label(ln.f.bmParent), label(a.f)))
      end
    end
    for j = i + 1, #items do
      local b = items[j]
      if windowOf(b.f) == win and not isAncestor(a.f, b.f) and not isAncestor(b.f, a.f) and a.f.bmParent ~= nil then
        local x = math.min(a.ink.r, b.ink.r) - math.max(a.ink.l, b.ink.l)
        local y = math.min(a.ink.t, b.ink.t) - math.max(a.ink.b, b.ink.b)
        local sameButtonText = a.f.bmKind == 'FontString' and b.f.bmKind == 'FontString' and a.f.bmParent == b.f.bmParent
            and CONTROL[a.f.bmParent.bmKind or '']
        local bothModels = MODEL[a.f.bmKind] and MODEL[b.f.bmKind]
        if x > 0.5 and y > 0.5 and not sameButtonText and not bothModels then
          add(string.format('OVERLAP  %s  x  %s  (%dx%d)', label(a.f), label(b.f), x, y))
        elseif CONTROL[a.f.bmKind] and CONTROL[b.f.bmKind] and ((x > 0 and y > -2) or (y > 0 and x > -2))
            and not (math.abs(a.f.bmW - b.f.bmW) < 1 and math.abs(a.f.bmH - b.f.bmH) < 1) then
          -- Two different controls with less than 2 px between them read as one cramped block. Repeated rows and tabs of
          -- the same size touch on purpose and are left alone.
          add(string.format('CRAMPED  %s  and  %s  (%d px apart)', label(a.f), label(b.f), math.max(0, -math.min(x, y))))
        end
      end
    end
  end
  out[#out + 1] = '#checked ' .. #items .. ' widgets, ' .. #lines .. ' lines'
  return out
end
"""

SAMPLE = r"""
receive('POINTS\t1250'); receive('BALLS\t99')
receive('OWNEDBEGIN')
receive('OWNED\t9001\t2065\t54\t0\tM\t140\tTHUNDERBOLT\tQUICKATTACK\tIRONTAIL\tVOLTTACKLE\tRaichu\tBM3D_2065\t1\t0\tLEFTOVERS\tSparky the Great\t2\t1')
receive('OWNED\t9002\t2971\t88\t0\tN\t240\tTACKLE\tTOXIC\t\t\tPecharunt\tBM3D_2971\t0\t0\t\t\t0\t2')
receive('OWNED\t9003\t2065\t5\t0\tF\t0\tTACKLE\t\t\t\tCharizard (Zombie, Statue form)\tBM3D_2065\t0\t300\t\t\t0\t0')
for i = 1, 12 do receive('OWNED\t'..(9100+i)..'\t2065\t'..(10+i)..'\t0\tM\t40\tTACKLE\t\t\t\tDragonite (Creator)\tBM3D_2065\t0\t0\t\t\t0\t0') end
receive('OWNEDEND')
receive('BOXES\tStarters\tElectric Friends\t\t\t\t\t\t')
receive('PARTYSLOTS\t9001\t9002\t9003\t9101\t9102\t9103')
receive('BAG\t0\tPOTION:5\tREVIVE:3\tRARECANDY:12\tTM26:1\tPPUP:2\tLEFTOVERS:1\tPOKEBALL:40\tSITRUSBERRY:4')
receive('SHOP\t0\tPOKEBALL:5\tGREATBALL:12\tULTRABALL:25\tPOTION:4\tSUPERPOTION:9\tREVIVE:10\tRARECANDY:400\tTM26:400\tLEFTOVERS:300\tCHOICEBAND:500\tFLAMEPLATE:400')
"""

CLICK = r"""
function bmClickVisible(label)
  for i = #BM_FRAMES, 1, -1 do
    local f = BM_FRAMES[i]
    if f.bmKind == 'Button' and f.text and f.text.bmText == label and f:IsVisible() then
      f.bmScripts.OnClick(f, 'LeftButton')
      return
    end
  end
  error('no visible button ' .. label)
end
"""

PAGES = [
    ('home', 'Battlemon.ShowHub()'),
    ('party', 'Battlemon.ShowParty()'),
    ('summary', 'Battlemon.ShowSummary(9001)'),
    ('summary-stats', "bmClickVisible('STATS')"),
    ('summary-moves', "bmClickVisible('MOVES')"),
    ('teams', 'Battlemon.ShowTeams()'),
    ('moves', 'Battlemon.ShowMoves(9001)'),
    ('dex', 'Battlemon.ShowDex()'),
    ('bag', 'Battlemon.ShowBag()'),
    ('shop', 'Battlemon.ShowShop()'),
    ('admin', "receive('GM\\t1'); Battlemon.ShowAdmin()"),
    ('admin-spawns', "bmClickVisible('SPAWNS')"),
    ('admin-players', "bmClickVisible('PLAYERS')"),
    ('admin-world', "bmClickVisible('WORLD')"),
    ('admin-log', "bmClickVisible('LOG')"),
    ('battle', "Battlemon.battleActive = true; Battlemon.battle = { player = { name = 'Sparky the Great', hp = 90, "
               "maxhp = 140, level = 54, sprite = 'BM3D_2065', moves = {} }, enemy = { name = 'Charizard (Zombie, "
               "Statue form)', hp = 12, maxhp = 80, level = 61 } }; Battlemon.OpenPanel('battle')"),
    ('items', 'Battlemon.ShowItemPicker(9001)'),
    ('learn', "Battlemon.ShowLearnOffer(9001, 'THUNDER', {'THUNDERBOLT','QUICKATTACK','IRONTAIL','VOLTTACKLE'}, 'Sparky')"),
    ('evolve', "Battlemon.ShowEvolveOffer(9003, 'Charmander', 'Charmeleon')"),
    ('options', "Battlemon.OpenPanel('options')"),
    ('eggs', "Battlemon.OpenPanel('eggs')"),
    ('card', "Battlemon.OpenPanel('card')"),
    ('frontier', "Battlemon.OpenPanel('frontier')"),
    ('challenge', 'Battlemon.ShowChallenge()'),
]


def load(addon):
    spec = importlib.util.spec_from_file_location('smoke', M / 'tools/smoke_ui.py')
    smoke = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(smoke)
    # Same order as tests/addon_harness.py, with the recorder between the mocks and the addon.
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.execute(smoke.PRELUDE)
    lua.execute(RECORDER)
    src = (M / 'tests/addon_harness.py').read_text(encoding='utf-8')
    helpers = src.split('lua.execute(r"""', 2)[1].split('""")', 1)[0]
    lua.execute(helpers)
    for line in (addon / 'Battlemon.toc').read_text(encoding='utf-8').splitlines():
        if line.endswith('.lua'):
            lua.execute((addon / line.replace('\\', '/')).read_text(encoding='utf-8-sig'))
    lua.execute("Battlemon.Print=function(text) printed[#printed+1]=text end\nBattlemon.LoadData()\n"
                "Battlemon.EnsureProfileDB()")
    lua.execute(RESOLVE)
    lua.execute(CLICK)
    lua.execute(SAMPLE)
    return lua


def main():
    addon = Path(sys.argv[1])
    only = sys.argv[sys.argv.index('--page') + 1] if '--page' in sys.argv else None
    lua = load(addon)
    total = 0
    for name, show in PAGES:
        if only and name != only:
            continue
        try:
            lua.execute(show)
        except Exception as exc:  # a page that cannot open is a finding too
            print(f'[{name}] ERROR opening: {exc}')
            total += 1
            continue
        found = list(lua.eval(f'bmCheck("{name}")').values())
        stats = found.pop()
        total += len(found)
        print(f'[{name}] {len(found)} issue(s)  ({stats[1:]})')
        for line in found:
            print('   ', line)
    print(f'{total} issue(s) in all')
    sys.exit(1 if total else 0)


if __name__ == '__main__':
    main()

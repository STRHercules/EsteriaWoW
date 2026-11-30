"""Run the real addon with its real data in Lua 5.1: the Pokedex's ENTRY / DATA / WILD pages show the catalog and the
wild rules (Data/Wild.lua), Mega forms are left out of the totals, and the Shiny Charm count shows in the header.

    python tests/test_dex_addon.py "<client>/Interface/AddOns/Battlemon"
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from addon_harness import load

addon = Path(sys.argv[1])
lua = load(addon)
# The harness loads the source; the generated data comes from the installed copy.
for name in ('Wild.lua', 'Habitat.lua'):
    lua.execute((addon / 'Data' / name).read_text(encoding='utf-8'))
lua.execute(r"""
bit = bit or { band = function(a, b)
  local r, p = 0, 1
  while a > 0 and b > 0 do
    if a % 2 == 1 and b % 2 == 1 then r = r + p end
    a, b, p = math.floor(a / 2), math.floor(b / 2), p * 2
  end
  return r
end }
assert(Battlemon.Wild[361] and Battlemon.Wild[361].t == 4, 'Snorunt: nights in the Gen 4 games')
assert(Battlemon.Wild[163].t == 5, 'Hoothoot: mornings and nights')

local function page(name, speciesName)
  Battlemon.ShowDex()
  local search = _G.BattlemonDexSearch
  search:SetText(speciesName)
  search.bmScripts.OnTextChanged(search)
  for _, f in ipairs(BM_FRAMES) do
    if f.formId and f:IsShown() then click(f) break end
  end
  click(button(string.upper(name)))
  for _, f in ipairs(BM_FRAMES) do
    if f.GetText and f:GetText() and string.find(f:GetText(), "Abilities:", 1, true) and name == "data" then
      return f:GetText()
    end
    if f.GetText and f:GetText() and string.find(f:GetText(), "Time:", 1, true) and name == "wild" then
      return f:GetText()
    end
  end
  error('no ' .. name .. ' page text for ' .. speciesName)
end

local hoothoot = page("wild", "Hoothoot")
assert(string.find(hoothoot, "only mornings", 1, true) and string.find(hoothoot, "nights", 1, true), hoothoot)
local snorunt = page("wild", "Snorunt")
assert(string.find(snorunt, "snow", 1, true) and string.find(snorunt, "Snowball", 1, true), snorunt)
local mewtwo = page("wild", "Mewtwo")
assert(string.find(mewtwo, "not needed for the Shiny Charm", 1, true), mewtwo)
local bulbasaur = page("data", "Bulbasaur")
for _, want in ipairs({ "Overgrow", "87.5% male", "Catch rate:|r 45", "Monster, Grass", "5120", "1 Sp. Atk",
                        "Evolves into Ivysaur at Lv. 16" }) do
  assert(string.find(bulbasaur, want, 1, true), 'missing ' .. want .. ' in ' .. bulbasaur)
end
local eevee = page("data", "Eevee")
assert(string.find(eevee, "Vaporeon with a Water Stone", 1, true), eevee)
local ivysaur = page("data", "Ivysaur")
assert(string.find(ivysaur, "Evolves from Bulbasaur", 1, true), ivysaur)

receive('DEXCHARM\t12\t880\t0')
local header
for _, f in ipairs(BM_FRAMES) do
  local t = f.GetText and f:GetText()
  if t and string.find(t, "Shiny Charm", 1, true) and string.find(t, "species", 1, true) then header = t end
end
assert(header and string.find(header, "12|r / |cffffffff880", 1, true), tostring(header))
print('PASS: Dex DATA (abilities, gender, catch rate, egg groups and steps, EV yield, evolutions both ways), WILD '
  .. '(times, weather, held items, legendary), the Shiny Charm count')
""")

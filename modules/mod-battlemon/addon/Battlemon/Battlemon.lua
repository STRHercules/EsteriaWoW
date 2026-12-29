Battlemon = Battlemon or {}

local function slash(msg)
    msg = string.lower(string.gsub(msg or "", "^%s*(.-)%s*$", "%1"))
    local cmd = string.match(msg, "^(%S*)") or ""

    if cmd == "" or cmd == "open" or Battlemon.Off() then
        Battlemon.ShowHub()
        return
    end
    if cmd == "wild" or cmd == "fight" then
        Battlemon.Send("WILD")
        return
    end
    -- /bm throw [great|ultra|master]: a ball at the targeted wild Pokemon, outside battle (macro or keybind it).
    if cmd == "throw" then
        local kind = string.match(msg, "^%S+%s+(%a+)") or ""
        local balls = { great = "GREATBALL", ultra = "ULTRABALL", master = "MASTERBALL" }
        Battlemon.Send("OWTHROW", balls[kind] or "POKEBALL")
        return
    end
    -- /bm fish [old|good|super]: cast a Pokemon rod at the water in front of you (macro or keybind it).
    if cmd == "fish" then
        local kind = string.match(msg, "^%S+%s+(%a+)") or ""
        local rods = { old = "OLDROD", good = "GOODROD", super = "SUPERROD" }
        Battlemon.Send("FISH", rods[kind] or "")
        return
    end
    if cmd == "party" then
        Battlemon.Send("PARTY")
        Battlemon.ShowParty()
        return
    end
    if cmd == "teams" then
        Battlemon.Send("PARTY")
        Battlemon.ShowTeams()
        return
    end
    if cmd == "dex" then
        Battlemon.ShowDex()
        return
    end
    if cmd == "bag" then
        Battlemon.Send("PARTY")
        Battlemon.ShowBag()
        return
    end
    if cmd == "music" then
        local arg = string.match(msg, "^%S+%s+(.-)%s*$") or ""
        if arg == "" then
            local choices = "|cffffff00random|r"
            for _, t in ipairs(Battlemon.BattleMusic.tracks) do
                choices = choices .. ", |cffffff00" .. t.key .. "|r (" .. t.name .. ")"
            end
            Battlemon.Print("Battle music: |cffffff00" .. Battlemon.BattleMusic.GetTheme() .. "|r. Choices: " .. choices)
            return
        end
        if Battlemon.BattleMusic.SetTheme(arg) then
            Battlemon.Print("Battle music set to |cffffff00" .. arg .. "|r.")
        else
            Battlemon.Print("|cffff4040Unknown theme:|r " .. arg .. ". Type |cffffff00/bm music|r to see choices.")
        end
        return
    end
    if cmd == "trade" then
        Battlemon.StartTrade(string.match(msg, "^%S+%s+(.-)%s*$"))
        return
    end
    if cmd == "ah" or cmd == "auction" then
        Battlemon.ShowAuction()
        return
    end
    if cmd == "wonder" then
        Battlemon.ShowWonderTrade()
        return
    end
    if cmd == "dexnav" or cmd == "nav" then
        Battlemon.OpenDexNav()
        return
    end
    -- /bm ride: the first party Pokemon big enough to carry you (again: get off).
    -- /bm ride land|water|air|random: the Party page's action bar buttons (their macros run this).
    if cmd == "ride" then
        local kinds = { land = "LAND", water = "SURF", air = "FLY", random = "RANDOM" }
        Battlemon.Send("RIDE", kinds[string.match(msg, "^%S+%s+(%a+)") or ""] or "0")
        return
    end
    -- /bm ridefit: move the rider on the Pokemon you ride (everyone sees it; GMs save the default seat).
    if cmd == "ridefit" or cmd == "seat" then
        Battlemon.ToggleRideFitter()
        return
    end
    if cmd == "tower" then
        Battlemon.OpenPanel("frontier")
        return
    end
    -- Only a GM account is told the panel exists; for anyone else /bm admin falls through to the help.
    if cmd == "admin" and Battlemon.state.gm then
        Battlemon.ShowAdmin()
        return
    end
    if cmd == "status" then
        Battlemon.Send("STATUS")
        Battlemon.Print("Asked the server for status. Open /bm to see it.")
        return
    end
    if cmd == "debug" then
        Battlemon.PrintDataReport()
        return
    end
    if cmd == "reload" then
        Battlemon.LoadData()
        Battlemon.PrintDataReport()
        return
    end

    Battlemon.Print("Commands: /bm  |  /bm fight  |  /bm party  |  /bm bag  |  /bm dex  |  /bm trade [player]  |  /bm wonder  |  /bm ah  |  /bm dexnav  |  /bm throw  |  /bm fish  |  /bm music [theme]  |  /bm status  |  /bm debug")
end

-- Each init step is isolated. Previously one failing step (the minimap button)
-- aborted the whole handler and the catalog never loaded.
local function step(label, fn)
    local ok, err = pcall(fn)
    if not ok then
        Battlemon.Print("|cffff4040" .. label .. " failed:|r " .. tostring(err))
    end
    return ok
end

local eventFrame = CreateFrame("Frame")
eventFrame:RegisterEvent("ADDON_LOADED")
eventFrame:RegisterEvent("PLAYER_LOGIN")
eventFrame:SetScript("OnEvent", function(_, event, name)
    if event == "ADDON_LOADED" and name == "Battlemon" then
        BattlemonDB = BattlemonDB or {}
        if Battlemon.EnsureProfileDB then
            Battlemon.EnsureProfileDB()
            Battlemon.ES.reduceMotion = Battlemon.GetOption("reduceMotion") and true or false
        end
        -- Not every 3.3.5 client exposes math.randomseed, and nothing on this
        -- side needs a particular sequence: the server rolls everything that
        -- decides a battle. Seed when the client allows it, skip it when not.
        if type(math.randomseed) == "function" then
            math.randomseed(math.floor((GetTime() or 1) * 1000))
        end
        step("data load", Battlemon.LoadData)

        local species = #(Battlemon.SpeciesList or {})
        if species == 0 then
            Battlemon.Print("|cffff4040No species data loaded.|r Run |cffffff00/bm debug|r for details.")
        else
            Battlemon.Print(string.format("Loaded %d Pokémon. Click the Pikachu on the minimap, or type |cffffff00/bm|r.", species))
        end
        step("minimap button", Battlemon.CreateMinimapButton)
        Battlemon.ApplyEnabled()
    elseif event == "PLAYER_LOGIN" then
        -- Retry: some UI replacements create the Minimap after ADDON_LOADED.
        if not Battlemon.minimapButton then
            step("minimap button", Battlemon.CreateMinimapButton)
            Battlemon.ApplyEnabled()
        end
        if #(Battlemon.SpeciesList or {}) == 0 then
            step("data load", Battlemon.LoadData)
        end
    end
end)

-- The Battlemon button on the client's micro menu (wowdecomp Addons/EsteriaShell/esteria_microbuttons.lua calls it by
-- name, so it works whichever add-on loads first).
function Battlemon_MicroClick()
    Battlemon.ClickSound()
    Battlemon.ToggleHub()
end

SLASH_BATTLEMON1 = "/battlemon"
SLASH_BATTLEMON2 = "/bm"
SlashCmdList["BATTLEMON"] = slash

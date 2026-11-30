#ifndef BATTLEMON_TUNING_H
#define BATTLEMON_TUNING_H

#include "Config.h"

#include <cstdlib>
#include <map>
#include <string>
#include <type_traits>

// Live overrides of the module's .conf options. A GM sets one from the admin panel; it is saved in
// world.battlemon_admin_option and every Battlemon LoadConfig reads through Option(), so re-running a loader applies
// it at once and the value survives restarts and `.reload config`. Clearing an override falls back to the .conf.
namespace BattlemonTuning
{
    bool Lookup(std::string const& name, std::string& value);
    void Set(std::string const& name, std::string const& value);
    void Clear(std::string const& name);
    // Reads every saved override (world DB). Called once the world database is up.
    void LoadFromDb();
    std::map<std::string, std::string> Snapshot();

    template<class T>
    T Option(std::string const& name, T const& def)
    {
        std::string text;
        if (!Lookup(name, text))
            return sConfigMgr->GetOption<T>(name, def);
        if constexpr (std::is_same_v<T, bool>)
            return text == "1" || text == "true";
        else if constexpr (std::is_same_v<T, float>)
            return std::strtof(text.c_str(), nullptr);
        else if constexpr (std::is_same_v<T, std::string>)
            return text;
        else
            return static_cast<T>(std::strtoul(text.c_str(), nullptr, 10));
    }
}

#endif

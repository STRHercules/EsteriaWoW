#include "BattlemonTuning.h"

#include "DatabaseEnv.h"
#include "QueryResult.h"
#include "Log.h"

#include <mutex>

namespace
{
// The sidecar thread can reach a loader too, so the map is guarded.
std::mutex Lock;
std::map<std::string, std::string> Overrides;

std::string Quote(std::string s)
{
    WorldDatabase.EscapeString(s);
    return "'" + s + "'";
}
}

bool BattlemonTuning::Lookup(std::string const& name, std::string& value)
{
    std::lock_guard<std::mutex> guard(Lock);
    auto it = Overrides.find(name);
    if (it == Overrides.end())
        return false;
    value = it->second;
    return true;
}

void BattlemonTuning::Set(std::string const& name, std::string const& value)
{
    {
        std::lock_guard<std::mutex> guard(Lock);
        Overrides[name] = value;
    }
    WorldDatabase.Execute("REPLACE INTO battlemon_admin_option (name, value) VALUES ({}, {})", Quote(name),
                          Quote(value));
}

void BattlemonTuning::Clear(std::string const& name)
{
    {
        std::lock_guard<std::mutex> guard(Lock);
        Overrides.erase(name);
    }
    WorldDatabase.Execute("DELETE FROM battlemon_admin_option WHERE name = {}", Quote(name));
}

void BattlemonTuning::LoadFromDb()
{
    std::map<std::string, std::string> loaded;
    if (QueryResult result = WorldDatabase.Query("SELECT name, value FROM battlemon_admin_option"))
    {
        do
        {
            Field* f = result->Fetch();
            loaded[f[0].Get<std::string>()] = f[1].Get<std::string>();
        } while (result->NextRow());
    }
    std::lock_guard<std::mutex> guard(Lock);
    Overrides = std::move(loaded);
    LOG_INFO("module", "Battlemon: {} live option overrides", Overrides.size());
}

std::map<std::string, std::string> BattlemonTuning::Snapshot()
{
    std::lock_guard<std::mutex> guard(Lock);
    return Overrides;
}

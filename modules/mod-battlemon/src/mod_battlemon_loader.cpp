/* Unified AzerothCore module entry point. */

void AddSC_battlemon();
void AddSC_battlemon_sidecar();
void AddSC_battlemon_overworld();
void AddSC_battlemon_battles();
void AddSC_battlemon_center();
void AddSC_battlemon_ball();
void AddSC_battlemon_dexnav();
void AddSC_battlemon_auction();
void AddSC_battlemon_pen();
void AddSC_battlemon_eggs();
void AddSC_battlemon_ride();
void AddSC_battlemon_housing();

void Addmod_battlemonScripts()
{
    AddSC_battlemon();
    AddSC_battlemon_center();
    AddSC_battlemon_ball();
    AddSC_battlemon_dexnav();
    AddSC_battlemon_auction();
    AddSC_battlemon_pen();
    AddSC_battlemon_eggs();
    AddSC_battlemon_ride();
    AddSC_battlemon_housing();
    AddSC_battlemon_sidecar();
    AddSC_battlemon_battles();
    AddSC_battlemon_overworld();
}

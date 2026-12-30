/*
 * The second tamed pet's ability bar. The client's pet bar is for one pet only, so the EsteriaPets addon draws this one:
 *
 *   ESTPET\tbar                  -> bar\t<spell>:<casts itself: 0 never, 1 off, 2 on>:<cooldown left in ms>,...
 *   ESTPET\tcast\t<spell>        at the player's target, as from the pet bar
 *   ESTPET\tauto\t<spell>\t<0|1> whether it casts it by itself
 *
 * The bar is also sent whenever it changes. The pet bar gives both pets their orders and stance, see HandlePetAction.
 */

#include "EsteriaPets.h"
#include "GameTime.h"
#include "Pet.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringConvert.h"
#include "WorldSession.h"

#include <algorithm>

namespace
{
    constexpr char KEY[] = "EsteriaPetBar";
    constexpr std::size_t SLOTS = 10;       // the pet bar's, and what fits in one addon message
    constexpr uint32 CHECK_EVERY = 250;

    struct Button
    {
        uint32 spell;
        uint32 automatic;
        uint32 ready;       // game time in ms, 0 once it is
        bool operator==(Button const&) const = default;
    };

    struct Bar : public DataMap::Base
    {
        std::vector<Button> sent;
        uint32 sinceCheck = 0;
    };

    std::vector<Button> Buttons(Pet* pet)
    {
        uint32 const now = GameTime::GetGameTimeMS().count();
        std::vector<Button> buttons;
        for (auto const& [id, spell] : pet->m_spells)
        {
            SpellInfo const* info = sSpellMgr->GetSpellInfo(id);
            if (!info || info->IsPassive() || spell.state == PETSPELL_REMOVED)
                continue;
            // A cooldown that starts only when the effect ends is not counting down yet.
            uint32 const left = pet->GetSpellCooldown(id);
            buttons.push_back({ id, !info->IsAutocastable() ? 0u : spell.active == ACT_ENABLED ? 2u : 1u,
                left && left < infinityCooldownDelayCheck ? now + left : 0 });
        }
        std::sort(buttons.begin(), buttons.end(), [](Button const& a, Button const& b) { return a.spell < b.spell; });
        if (buttons.size() > SLOTS)
            buttons.resize(SLOTS);
        return buttons;
    }

    void SendBar(Player* player, Pet* pet, bool changesOnly)
    {
        Bar* bar = pet->CustomData.GetDefault<Bar>(KEY);
        std::vector<Button> buttons = Buttons(pet);
        if (changesOnly && buttons == bar->sent)
            return;
        uint32 const now = GameTime::GetGameTimeMS().count();
        std::string text = "bar\t";
        for (Button const& button : buttons)
            text += Acore::StringFormat("{}:{}:{},", button.spell, button.automatic,
                button.ready ? button.ready - now : 0);
        bar->sent = std::move(buttons);
        EsteriaPets::Send(player, text);
    }
}

bool EsteriaPets::HandleBarRequest(Player* player, std::vector<std::string_view> const& args)
{
    if (args[0] != "bar" && args[0] != "cast" && args[0] != "auto")
        return false;
    Pet* pet = player->GetSecondPet();
    if (!pet)
        return true;

    uint32 const spell = args.size() > 1 ? Acore::StringTo<uint32>(args[1]).value_or(0) : 0;
    if (args[0] == "cast" && pet->IsAlive())
        player->GetSession()->HandlePetActionHelper(pet, pet->GetGUID(), spell, ACT_ENABLED, player->GetTarget());
    else if (args[0] == "auto" && args.size() > 2 && pet->HasSpell(spell))
        if (SpellInfo const* info = sSpellMgr->GetSpellInfo(spell); info && info->IsAutocastable())
        {
            pet->ToggleAutocast(info, args[2] == "1");
            pet->GetCharmInfo()->SetSpellAutocast(info, args[2] == "1");
        }

    if ((pet = player->GetSecondPet())) // a spell may have cost it its life
        SendBar(player, pet, args[0] != "bar");
    return true;
}

class esteria_pet_bar_creaturescript : public AllCreatureScript
{
public:
    esteria_pet_bar_creaturescript() : AllCreatureScript("esteria_pet_bar_creaturescript") { }

    // Its own casts, talents and training change the bar as well as the player does.
    void OnAllCreatureUpdate(Creature* creature, uint32 diff) override
    {
        Pet* pet = creature->ToPet();
        if (!pet || !pet->IsSecond())
            return;
        Bar* bar = pet->CustomData.GetDefault<Bar>(KEY);
        if ((bar->sinceCheck += diff) < CHECK_EVERY)
            return;
        bar->sinceCheck = 0;
        if (Player* player = pet->GetOwner(); player && player->GetSecondPet() == pet && !player->GetSession()->IsBot())
            SendBar(player, pet, true);
    }
};

void AddSC_esteria_pet_bar()
{
    new esteria_pet_bar_creaturescript();
}

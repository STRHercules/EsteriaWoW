// Standalone check for src/BattlemonHeldItems.h; tests/test_helditems.py compiles and runs it.
#include "BattlemonHeldItems.h"

#include <cstdio>

using namespace BattlemonHeldItems;

#define CHECK(x)                                             \
    do                                                       \
    {                                                        \
        if (!(x))                                            \
        {                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #x); \
            return 1;                                        \
        }                                                    \
    } while (0)

int main()
{
    CHECK(IsHoldable("LEFTOVERS") && IsHoldable("EVERSTONE") && !IsHoldable("POTION") && !IsHoldable(""));
    CHECK(IsChoice("CHOICEBAND") && IsChoice("CHOICESCARF") && !IsChoice("LIFEORB"));

    // Attack: a type booster only helps its own type; choice items only their category; nothing else is touched.
    CHECK(AttackMul("CHARCOAL", "Special", "FIRE") == 1.2f && AttackMul("CHARCOAL", "Special", "WATER") == 1.0f);
    CHECK(AttackMul("CHOICEBAND", "Physical", "NORMAL") == 1.5f && AttackMul("CHOICEBAND", "Special", "NORMAL") == 1.0f);
    CHECK(AttackMul("CHOICESPECS", "Special", "NORMAL") == 1.5f && AttackMul("CHOICESPECS", "Physical", "NORMAL") == 1.0f);
    CHECK(AttackMul("MUSCLEBAND", "Physical", "") == 1.1f && AttackMul("WISEGLASSES", "Special", "") == 1.1f);
    CHECK(AttackMul("LIFEORB", "Status", "") == 1.3f);
    CHECK(AttackMul("", "Physical", "FIRE") == 1.0f && AttackMul("LEFTOVERS", "Physical", "FIRE") == 1.0f);

    CHECK(SpeedMul("CHOICESCARF") == 1.5f && SpeedMul("CHOICEBAND") == 1.0f && SpeedMul("") == 1.0f);
    CHECK(AfterEffMul("EXPERTBELT", 2.0f) == 1.2f && AfterEffMul("EXPERTBELT", 1.0f) == 1.0f && AfterEffMul("", 4.0f) == 1.0f);
    CHECK(ExpMul("LUCKYEGG") == 1.5f && ExpMul("") == 1.0f);

    CHECK(LifeOrbRecoil("LIFEORB", 200) == 20 && LifeOrbRecoil("LIFEORB", 5) == 1 && LifeOrbRecoil("CHOICEBAND", 200) == 0);
    CHECK(EndOfRoundHp("LEFTOVERS", 160, false) == 10 && EndOfRoundHp("LEFTOVERS", 8, false) == 1);
    CHECK(EndOfRoundHp("BLACKSLUDGE", 160, true) == 10 && EndOfRoundHp("BLACKSLUDGE", 160, false) == -20);
    CHECK(EndOfRoundHp("", 160, false) == 0);

    CHECK(SashSaves("FOCUSSASH", 100, 100, 100) && SashSaves("FOCUSSASH", 100, 100, 250));
    CHECK(!SashSaves("FOCUSSASH", 99, 100, 250));                // only from full HP
    CHECK(!SashSaves("FOCUSSASH", 100, 100, 40));                // only if it would have fainted
    CHECK(!SashSaves("", 100, 100, 250));

    // Berries: heal at half HP or less, never at full HP or when fainted; status berries cure what they name.
    BerryUse b = Berry("ORANBERRY", 50, 100, 0);
    CHECK(b.eat && b.heal == 10 && !b.cure);
    CHECK(!Berry("ORANBERRY", 51, 100, 0).eat);                  // above half
    CHECK(!Berry("ORANBERRY", 100, 100, 0).eat);                 // full HP
    CHECK(!Berry("ORANBERRY", 0, 100, 0).eat);                   // fainted
    b = Berry("SITRUSBERRY", 40, 200, 0);
    CHECK(b.eat && b.heal == 50);                                // 25% of 200
    CHECK(Berry("CHERIBERRY", 80, 100, 2).cure && !Berry("CHERIBERRY", 80, 100, 1).eat);
    CHECK(Berry("PECHABERRY", 80, 100, 4).cure && Berry("PECHABERRY", 80, 100, 5).cure);   // poison and bad poison
    CHECK(Berry("LUMBERRY", 80, 100, 6).cure && Berry("LUMBERRY", 80, 100, 3).cure);
    CHECK(!Berry("LUMBERRY", 80, 100, 0).eat);                   // nothing to cure
    CHECK(!Berry("LEFTOVERS", 10, 100, 2).eat);

    // EV training: Macho Brace doubles a win's EVs, a Power item adds 8 to its own stat.
    uint16_t gain[6] = {0, 1, 0, 2, 0, 0};
    ScaleEvs("MACHOBRACE", gain);
    CHECK(gain[1] == 2 && gain[3] == 4 && gain[0] == 0);
    ScaleEvs("POWERANKLET", gain);
    CHECK(gain[5] == 8 && gain[1] == 2);
    ScaleEvs("LEFTOVERS", gain);
    CHECK(gain[5] == 8 && IsHoldable("POWERBAND") && IsHoldable("MACHOBRACE"));

    // Stat items: Light Ball only helps Pikachu; Eviolite only while it can still evolve; Assault Vest hits SpD.
    CHECK(StatMul("LIGHTBALL", "PIKACHU", 1, true) == 2.0f && StatMul("LIGHTBALL", "PIKACHU", 3, true) == 2.0f);
    CHECK(StatMul("LIGHTBALL", "RAICHU", 1, false) == 1.0f && StatMul("LIGHTBALL", "PIKACHU", 2, true) == 1.0f);
    CHECK(StatMul("THICKCLUB", "MAROWAK", 1, false) == 2.0f && StatMul("THICKCLUB", "CUBONE", 1, true) == 2.0f);
    CHECK(StatMul("EVIOLITE", "CHANSEY", 2, true) == 1.5f && StatMul("EVIOLITE", "BLISSEY", 4, false) == 1.0f);
    CHECK(StatMul("EVIOLITE", "CHANSEY", 1, true) == 1.0f && StatMul("ASSAULTVEST", "ANYTHING", 4, false) == 1.5f);
    CHECK(StatMul("ASSAULTVEST", "ANYTHING", 2, false) == 1.0f && StatMul("LEFTOVERS", "PIKACHU", 1, true) == 1.0f);
    CHECK(CritBonus("SCOPELENS") == 1 && CritBonus("RAZORCLAW") == 1 && CritBonus("LEFTOVERS") == 0);
    CHECK(Is("EXPSHARE", Kind::ExpShare) && IsHoldable("EVIOLITE"));

    // Pinch berries at a quarter HP (half with Gluttony); Figy family heals a third; Persim and Lum cure confusion.
    CHECK(Berry("LIECHIBERRY", 25, 100, 0).stat == 0 && !Berry("LIECHIBERRY", 26, 100, 0).eat);
    CHECK(Berry("SALACBERRY", 50, 100, 0, false, true).stat == 4 && !Berry("SALACBERRY", 50, 100, 0).eat);
    CHECK(Berry("STARFBERRY", 10, 100, 0).stat == 8 && Berry("LANSATBERRY", 10, 100, 0).stat == 7);
    CHECK(!Berry("FIGYBERRY", 76, 300, 0).eat);                  // just above a quarter
    b = Berry("FIGYBERRY", 75, 300, 0);
    CHECK(b.eat && b.heal == 99);                                // a third of 300
    CHECK(Berry("PERSIMBERRY", 80, 100, 0, true).cureConfusion && !Berry("PERSIMBERRY", 80, 100, 0).eat);
    b = Berry("LUMBERRY", 80, 100, 0, true);
    CHECK(b.eat && b.cureConfusion && !b.cure);
    // Resist berries: only a super-effective hit of their type (Chilan: any Normal hit).
    CHECK(ResistBerry("OCCABERRY", "FIRE", 2.f) && !ResistBerry("OCCABERRY", "FIRE", 1.f));
    CHECK(!ResistBerry("OCCABERRY", "WATER", 2.f) && ResistBerry("CHILANBERRY", "NORMAL", 1.f));
    // Plates boost and type Judgment; Memories and Drives only type Multi-Attack and Techno Blast.
    CHECK(ItemType("FLAMEPLATE") == "FIRE" && AttackMul("FLAMEPLATE", "Special", "FIRE") == 1.2f);
    CHECK(ItemType("DARKMEMORY") == "DARK" && AttackMul("DARKMEMORY", "Physical", "DARK") == 1.0f);
    CHECK(ItemType("SHOCKDRIVE") == "ELECTRIC" && ItemType("CHARCOAL").empty() && ItemType("").empty());
    CHECK(Is("AMULETCOIN", Kind::AmuletCoin) && IsHoldable("SHEDSHELL") && IsHoldable("LEPPABERRY"));
    std::puts("ok");
    return 0;
}

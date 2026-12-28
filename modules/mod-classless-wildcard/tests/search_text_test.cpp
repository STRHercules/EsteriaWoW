// g++ -std=c++20 search_text_test.cpp && ./a.out
#include "../src/SearchText.h"

#include <cassert>

using namespace ClasslessWildcard;

int main()
{
    assert(PlainSpellText("draining 20 |cffcfa6ffInsanity|r.") == "draining 20 Insanity.");
    assert(PlainSpellText("|cffffffffOrb|r|cffffffffs|r") == "Orbs");
    assert(PlainSpellText("cut short |cff") == "cut short ");
    assert(PlainSpellText("ends in |") == "ends in |");

    std::wstring_view const blast = L"blasts the target, knocking it back. absorbs 5 damage.";
    assert(MatchesEveryWord(L"frostbolt", L"", L"frost bo"));
    assert(MatchesEveryWord(L"frostbolt", L"", L"bolt"));
    assert(MatchesEveryWord(L"blast", blast, L"knock back"));
    assert(MatchesEveryWord(L"blast", blast, L"back  knock "));
    assert(MatchesEveryWord(L"blast", L"immune to knockbacks.", L"knock back"));
    assert(MatchesEveryWord(L"arcane orb", blast, L"orb knock"));
    assert(!MatchesEveryWord(L"blast", blast, L"orb"));
    assert(!MatchesEveryWord(L"blast", blast, L"mage"));
    assert(!MatchesEveryWord(L"blast", blast, L"knock silence"));
    assert(MatchesEveryWord(L"blast", L"", L""));
}

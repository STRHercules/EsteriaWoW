#ifndef ESTERIA_PET_BANK_RULES_H
#define ESTERIA_PET_BANK_RULES_H

#include <cstdint>

// Kept free of core types so tests/test_petbankrules.cpp can compile it alone.
namespace PetBankRules
{
    struct Progress
    {
        std::uint8_t level = 1;
        std::uint32_t experience = 0;
    };

    // A pet capped by a low-level holder must not lose what it had reached before.
    inline Progress Further(Progress const& a, Progress const& b)
    {
        if (a.level != b.level)
            return a.level > b.level ? a : b;
        return a.experience >= b.experience ? a : b;
    }

    // What a pet shows while this character has it.
    inline Progress CappedTo(Progress const& reached, std::uint8_t holderLevel)
    {
        return reached.level > holderLevel ? Progress{ holderLevel, 0 } : reached;
    }

    // Who has the Pet Bank ability. Whoever knows a Tame ability does, and once an account has had a pet in the bank
    // its characters keep it for good.
    constexpr bool HasBank(bool knowsTame, bool hasBanked) { return knowsTame || hasBanked; }
}

#endif

#include "PetBankRules.h"

#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::printf("failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

using namespace PetBankRules;

int main()
{
    Progress const veteran{ 80, 1234 };

    // A level 10 character borrows a level 80 pet, trains it a little and gives it back.
    Progress const lent = CappedTo(veteran, 10);
    CHECK(lent.level == 10 && lent.experience == 0);
    Progress const back = Further({ 12, 500 }, veteran);
    CHECK(back.level == 80 && back.experience == 1234);

    // At or below the holder's level nothing changes.
    CHECK(CappedTo(veteran, 80).experience == 1234);
    CHECK(CappedTo({ 5, 7 }, 80).level == 5);

    // Real progress is kept, in either order.
    CHECK(Further({ 21, 0 }, { 20, 900 }).level == 21);
    CHECK(Further({ 20, 900 }, { 21, 0 }).level == 21);
    CHECK(Further({ 20, 100 }, { 20, 900 }).experience == 900);

    // The Pet Bank ability comes with the first Tame, and once a pet was banked no unlearning takes it away.
    CHECK(!HasBank(false, false));
    CHECK(HasBank(true, false));
    CHECK(HasBank(true, true));
    CHECK(HasBank(false, true));

    std::puts("pet bank rules: all checks passed");
}

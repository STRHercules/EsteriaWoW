#include "EsteriaItemRules.h"
#include "ItemIdentity.h"
#include "gtest/gtest.h"

using namespace EsteriaItems;

TEST(EsteriaItemsTest, Names)
{
    EXPECT_TRUE(IsValidName("Dawnbreaker"));
    EXPECT_TRUE(IsValidName("Arthas' Half-Moon"));
    EXPECT_TRUE(IsValidName("\xC3\x89toile"));              // accented first letter
    EXPECT_TRUE(IsValidName(std::string(MaxName, 'a')));

    EXPECT_FALSE(IsValidName(""));
    EXPECT_FALSE(IsValidName("ab"));
    EXPECT_FALSE(IsValidName(std::string(MaxName + 1, 'a')));
    EXPECT_FALSE(IsValidName(" Blade"));
    EXPECT_FALSE(IsValidName("Blade "));
    EXPECT_FALSE(IsValidName("Two  Spaces"));
    EXPECT_FALSE(IsValidName("Blade 2"));
    EXPECT_FALSE(IsValidName("|cffff8000Blade|r"));
    EXPECT_FALSE(IsValidName("Bla\nde"));
    EXPECT_FALSE(IsValidName("\xFF\xFE\xFD"));              // not UTF-8
}

TEST(EsteriaItemsTest, Descriptions)
{
    EXPECT_TRUE(IsValidDescription(""));
    EXPECT_TRUE(IsValidDescription("Forged in 2 days, for a friend. 100% steel!"));
    EXPECT_FALSE(IsValidDescription("|TInterface\\Icons\\x:0|t"));
    EXPECT_FALSE(IsValidDescription("one\ntwo"));
    EXPECT_FALSE(IsValidDescription(std::string(MaxDescription + 1, 'a')));
}

TEST(EsteriaItemsTest, SpacedOutWordsAreCheckedTogether)
{
    EXPECT_EQ(WordsToCheck("The Old-Blade"), (std::vector<std::string>{ "The", "Old", "Blade", "TheOldBlade" }));
    EXPECT_EQ(WordsToCheck("Blade"), (std::vector<std::string>{ "Blade" }));
    EXPECT_TRUE(WordsToCheck("... 12").empty());
}

TEST(EsteriaItemsTest, OnlyTheMakerAndOnlyOnce)
{
    ItemIdentity identity;
    identity.CreatorGuid = 7;
    EXPECT_TRUE(identity.MayBePersonalizedBy(7));
    EXPECT_FALSE(identity.MayBePersonalizedBy(8));

    identity.Flags = ITEM_IDENTITY_CHANGED_HANDS;
    EXPECT_FALSE(identity.MayBePersonalizedBy(7));
    identity.Flags = ITEM_IDENTITY_PERSONALIZED;
    EXPECT_FALSE(identity.MayBePersonalizedBy(7));

    EXPECT_FALSE(ItemIdentity().MayBePersonalizedBy(0));    // no known maker
}

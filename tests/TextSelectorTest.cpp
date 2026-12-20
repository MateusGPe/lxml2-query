#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    TEST(TextSelectorTest, Contains_Match)
    {
        lxq::NativeNodePtr node = createNode("<div>Test Content</div>");
        TextSelector selector(TextSelector::Operator::Contains, "test");
        EXPECT_TRUE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, Contains_NoMatch)
    {
        lxq::NativeNodePtr node = createNode("<div>Test Content</div>");
        TextSelector selector(TextSelector::Operator::Contains, "wrong");
        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, Contains_NormalizedText)
    {
        lxq::NativeNodePtr node = createNode("<div> Test \n Content </div>");
        TextSelector selector(TextSelector::Operator::Contains, "test content");
        EXPECT_TRUE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, OwnContains_Match)
    {
        lxq::NativeNodePtr node = createNode("<div>Test <span>Nested</span> Content</div>");
        TextSelector selector(TextSelector::Operator::OwnContains, "test content");
        EXPECT_TRUE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, OwnContains_NoMatchNested)
    {
        lxq::NativeNodePtr node = createNode("<div>Test <span>Nested</span> Content</div>");
        TextSelector selector(TextSelector::Operator::OwnContains, "nested");
        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, Matches_Match)
    {
        lxq::NativeNodePtr node = createNode("<div>Test 123 Content</div>");
        TextSelector selector(TextSelector::Operator::Matches, "\\d+");
        EXPECT_TRUE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, Matches_NoMatch)
    {
        lxq::NativeNodePtr node = createNode("<div>Test Content</div>");
        TextSelector selector(TextSelector::Operator::Matches, "\\d+");
        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, MatchesOwn_Match)
    {
        lxq::NativeNodePtr node = createNode("<div>Test 123 <span>Nested</span> Content</div>");
        TextSelector selector(TextSelector::Operator::MatchesOwn, "\\d+");
        EXPECT_TRUE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, MatchesOwn_NoMatchNested)
    {
        lxq::NativeNodePtr node = createNode("<div>Test <span>123</span> Content</div>");
        TextSelector selector(TextSelector::Operator::MatchesOwn, "\\d+");
        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }

    TEST(TextSelectorTest, ToString_Contains)
    {
        TextSelector selector(TextSelector::Operator::Contains, "test");
        EXPECT_EQ(selector.toString(), ":contains(test)");
    }

    TEST(TextSelectorTest, ToString_OwnContains)
    {
        TextSelector selector(TextSelector::Operator::OwnContains, "test");
        EXPECT_EQ(selector.toString(), ":contains-own(test)");
    }

    TEST(TextSelectorTest, ToString_Matches)
    {
        TextSelector selector(TextSelector::Operator::Matches, "\\d+");
        EXPECT_EQ(selector.toString(), ":matches(\\d+)");
    }

    TEST(TextSelectorTest, ToString_MatchesOwn)
    {
        TextSelector selector(TextSelector::Operator::MatchesOwn, "\\d+");
        EXPECT_EQ(selector.toString(), ":matches-own(\\d+)");
    }

    TEST(TextSelectorTest, NullNode)
    {
        TextSelector selector(TextSelector::Operator::Contains, "test");
        EXPECT_FALSE(selector.matches(nullptr));
    }

#ifdef LXQ_CSS_USE_RE2
    TEST(TextSelectorTest, Re2_MatchesAndEcmascriptCompat)
    {
        lxq::NativeNodePtr node = createNode("<div>hello <span>42</span></div>");

        TextSelector direct(TextSelector::Operator::Matches, "(?i)HELLO\\s+(?P<n>\\d+)");
        EXPECT_TRUE(direct.matches(node));

        TextSelector ecmaNamed(TextSelector::Operator::MatchesOwn, "^\\u0068ello(?<sp>[^])$");
        EXPECT_TRUE(ecmaNamed.matches(node));

        EXPECT_THROW(
            TextSelector(TextSelector::Operator::Matches, "(a)\\1"),
            lxml2::InvalidSelectorException);

        freeNode(node);
    }
#endif

    TEST(TextSelectorTest, NullAndNonElementAndAllToStrings)
    {
        TextSelector contains(TextSelector::Operator::Contains, "hi");
        TextSelector own(TextSelector::Operator::OwnContains, "hi");
        TextSelector matches(TextSelector::Operator::Matches, "hi");
        TextSelector matchesOwn(TextSelector::Operator::MatchesOwn, "hi");
        EXPECT_EQ(contains.toString(), ":contains(hi)");
        EXPECT_EQ(own.toString(), ":contains-own(hi)");
        EXPECT_EQ(matches.toString(), ":matches(hi)");
        EXPECT_EQ(matchesOwn.toString(), ":matches-own(hi)");

        lxq::NativeNodePtr div = createNode("<div>hi<span>bye</span></div>");
        lxq::NativeNodePtr textNode = lxq::dom::firstChild(div);
        EXPECT_FALSE(contains.matches(textNode));
        EXPECT_FALSE(own.matches(nullptr));
        EXPECT_FALSE(matches.matches(textNode));
        EXPECT_FALSE(matchesOwn.matches(nullptr));
        EXPECT_TRUE(own.matches(div));
        freeNode(div);
    }
    } // namespace lxml2query

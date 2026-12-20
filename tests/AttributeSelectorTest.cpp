#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    TEST(AttributeSelectorTest, Exists)
    {
        lxq::NativeNodePtr node = createNode("<test attr1='value1' attr2='value2'/>");
        AttributeSelector selector(AttributeSelector::Operator::Exists, "attr1", "", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Exists, "attr3", "", true);
        EXPECT_FALSE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Equals)
    {
        lxq::NativeNodePtr node = createNode("<test attr='value' attr2='VALUE'/>");
        AttributeSelector selector(AttributeSelector::Operator::Equals, "attr", "value", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Equals, "attr", "wrong", true);
        EXPECT_FALSE(selector2.matches(node));

        AttributeSelector selector3(AttributeSelector::Operator::Equals, "attr", "VALUE", false);
        EXPECT_FALSE(selector3.matches(node));

        AttributeSelector selector4(AttributeSelector::Operator::Equals, "attr2", "value", true);
        EXPECT_TRUE(selector4.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Includes)
    {
        lxq::NativeNodePtr node = createNode("<test attr='value1 value2 VALUE4'/>");
        AttributeSelector selector(AttributeSelector::Operator::Includes, "attr", "value1", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Includes, "attr", "value3", true);
        EXPECT_FALSE(selector2.matches(node));

        AttributeSelector selector3(AttributeSelector::Operator::Includes, "attr", "VALUE1", false);
        EXPECT_FALSE(selector3.matches(node));

        AttributeSelector selector4(AttributeSelector::Operator::Includes, "attr", "value4", true);
        EXPECT_TRUE(selector4.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, DashMatch)
    {
        lxq::NativeNodePtr node = createNode("<test attr='value-test'/>");
        AttributeSelector selector(AttributeSelector::Operator::DashMatch, "attr", "value", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::DashMatch, "attr", "wrong", true);
        EXPECT_FALSE(selector2.matches(node));

        lxq::NativeNodePtr node2 = createNode("<test attr='value'/>");
        EXPECT_TRUE(selector.matches(node2));

        freeNode(node);
        freeNode(node2);
    }

    TEST(AttributeSelectorTest, Prefix)
    {
        lxq::NativeNodePtr node = createNode("<test attr='value-test'/>");
        AttributeSelector selector(AttributeSelector::Operator::Prefix, "attr", "value", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Prefix, "attr", "wrong", true);
        EXPECT_FALSE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Suffix)
    {
        lxq::NativeNodePtr node = createNode("<test attr='test-value'/>");
        AttributeSelector selector(AttributeSelector::Operator::Suffix, "attr", "-value", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Suffix, "attr", "wrong", true);
        EXPECT_FALSE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, SubString)
    {
        lxq::NativeNodePtr node = createNode("<test attr='test-value-test'/>");
        AttributeSelector selector(AttributeSelector::Operator::SubString, "attr", "value", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::SubString, "attr", "wrong", true);
        EXPECT_FALSE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Regex)
    {
        lxq::NativeNodePtr node = createNode("<test attr='test-value-test'/>");
        AttributeSelector selector(AttributeSelector::Operator::Regex, "attr", "test.*test", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Regex, "attr", "wrong", true);
        EXPECT_FALSE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, ToString)
    {
        AttributeSelector selector1(AttributeSelector::Operator::Equals, "id", "testId", false);
        EXPECT_EQ(selector1.toString(), "#testId");

        AttributeSelector selector2(AttributeSelector::Operator::Includes, "class", "testClass", false);
        EXPECT_EQ(selector2.toString(), ".testClass");

        AttributeSelector selector3(AttributeSelector::Operator::DashMatch, "attr", "value", true);
        EXPECT_EQ(selector3.toString(), "[attr|=\"value\" i]");

        AttributeSelector selector4(AttributeSelector::Operator::Prefix, "attr", "value", true);
        EXPECT_EQ(selector4.toString(), "[attr^=\"value\" i]");

        AttributeSelector selector5(AttributeSelector::Operator::Suffix, "attr", "value", true);
        EXPECT_EQ(selector5.toString(), "[attr$=\"value\" i]");

        AttributeSelector selector6(AttributeSelector::Operator::SubString, "attr", "value", true);
        EXPECT_EQ(selector6.toString(), "[attr*=\"value\" i]");

        AttributeSelector selector7(AttributeSelector::Operator::Regex, "attr", "value", true);
        EXPECT_EQ(selector7.toString(), "[attr#=\"value\" i]");

        AttributeSelector selector8(AttributeSelector::Operator::Equals, "attr", "value", false);
        EXPECT_EQ(selector8.toString(), "[attr=\"value\"]");

        AttributeSelector selector9(AttributeSelector::Operator::Exists, "attr", "value", false);
        EXPECT_EQ(selector9.toString(), "[attr]");
    }

    TEST(AttributeSelectorTest, Equals_MultipleAttributes)
    {
        lxq::NativeNodePtr node = createNode("<test attr1='value1' attr2='value2'/>");
        AttributeSelector selector1(AttributeSelector::Operator::Equals, "attr1", "value1", true);
        EXPECT_TRUE(selector1.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Equals, "attr2", "value2", true);
        EXPECT_TRUE(selector2.matches(node));

        AttributeSelector selector3(AttributeSelector::Operator::Equals, "attr1", "value2", true);
        EXPECT_FALSE(selector3.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Includes_MultipleIncludes)
    {
        lxq::NativeNodePtr node = createNode("<test attr='value1 value2 value3'/>");
        AttributeSelector selector1(AttributeSelector::Operator::Includes, "attr", "value1", true);
        EXPECT_TRUE(selector1.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Includes, "attr", "value2", true);
        EXPECT_TRUE(selector2.matches(node));

        AttributeSelector selector3(AttributeSelector::Operator::Includes, "attr", "value3", true);
        EXPECT_TRUE(selector3.matches(node));

        AttributeSelector selector4(AttributeSelector::Operator::Includes, "attr", "value4", true);
        EXPECT_FALSE(selector4.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, DashMatch_DifferentDash)
    {
        lxq::NativeNodePtr node = createNode("<test attr='value_test'/>");
        AttributeSelector selector(AttributeSelector::Operator::DashMatch, "attr", "value", true);
        EXPECT_FALSE(selector.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Prefix_PartialMatch)
    {
        lxq::NativeNodePtr node = createNode("<test attr='value-test'/>");
        AttributeSelector selector(AttributeSelector::Operator::Prefix, "attr", "val", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Prefix, "attr", "value-tes", true);
        EXPECT_TRUE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Suffix_PartialMatch)
    {
        lxq::NativeNodePtr node = createNode("<test attr='test-value'/>");
        AttributeSelector selector(AttributeSelector::Operator::Suffix, "attr", "lue", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Suffix, "attr", "test-val", true);
        EXPECT_FALSE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, SubString_Overlapping)
    {
        lxq::NativeNodePtr node = createNode("<test attr='valuevalue'/>");
        AttributeSelector selector(AttributeSelector::Operator::SubString, "attr", "value", true);
        EXPECT_TRUE(selector.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Regex_ComplexRegex)
    {
        lxq::NativeNodePtr node = createNode("<test attr='abc123def456ghi'/>");
        AttributeSelector selector(AttributeSelector::Operator::Regex, "attr", "[0-9]+", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Regex, "attr", "[a-z]{3}[0-9]{3}", true);
        EXPECT_TRUE(selector2.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, ToString_SpecialChars)
    {
        AttributeSelector selector1(AttributeSelector::Operator::Equals, "attr", "value with spaces", true);
        EXPECT_EQ(selector1.toString(), "[attr=\"value with spaces\" i]");

        AttributeSelector selector2(AttributeSelector::Operator::Regex, "attr", ".*[a-z]+.*", true);
        EXPECT_EQ(selector2.toString(), "[attr#=\".*[a-z]+.*\" i]");

        freeNode(createNode("<test attr='dummy'/>"));
    }

    TEST(AttributeSelectorTest, EdgeCase_EmptyString)
    {
        lxq::NativeNodePtr node = createNode("<test attr=''/>");
        AttributeSelector selector(AttributeSelector::Operator::Equals, "attr", "", true);
        EXPECT_TRUE(selector.matches(node));

        AttributeSelector selector2(AttributeSelector::Operator::Includes, "attr", "", true);
        EXPECT_FALSE(selector2.matches(node));

        AttributeSelector selector3(AttributeSelector::Operator::DashMatch, "attr", "", true);
        EXPECT_TRUE(selector3.matches(node));

        AttributeSelector selector4(AttributeSelector::Operator::Prefix, "attr", "", true);
        EXPECT_TRUE(selector4.matches(node));

        AttributeSelector selector5(AttributeSelector::Operator::Suffix, "attr", "", true);
        EXPECT_TRUE(selector5.matches(node));

        AttributeSelector selector6(AttributeSelector::Operator::SubString, "attr", "", true);
        EXPECT_TRUE(selector6.matches(node));

        AttributeSelector selector7(AttributeSelector::Operator::Regex, "attr", "", true);
        EXPECT_TRUE(selector7.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, ToStringPreservesFlagsAndNamespacesOnIdAndClass)
    {
        AttributeSelector idPlain(AttributeSelector::Operator::Equals, "id", "foo", false);
        EXPECT_EQ(idPlain.toString(), "#foo");

        AttributeSelector idIcase(AttributeSelector::Operator::Equals, "id", "Foo", true);
        EXPECT_EQ(idIcase.toString(), "[id=\"foo\" i]");

        AttributeSelector idNs(AttributeSelector::Operator::Equals, "id", "foo", false, Selector::NsMode::Prefix, "ns");
        EXPECT_EQ(idNs.toString(), "[ns|id=\"foo\"]");

        AttributeSelector classPlain(AttributeSelector::Operator::Includes, "class", "bar", false);
        EXPECT_EQ(classPlain.toString(), ".bar");

        AttributeSelector classIcase(AttributeSelector::Operator::Includes, "class", "Bar", true);
        EXPECT_EQ(classIcase.toString(), "[class~=\"bar\" i]");

        AttributeSelector anyNs(AttributeSelector::Operator::Exists, "href", "", false, Selector::NsMode::Any, "");
        EXPECT_EQ(anyNs.toString(), "[*|href]");
        EXPECT_FALSE(anyNs.matches(nullptr));
    }

#ifdef LXQ_CSS_USE_RE2
    TEST(AttributeSelectorTest, Re2_DirectAndEcmascriptCompat)
    {
        lxq::NativeNodePtr node = createNode("<test attr='abc123' u='a' ctrl='&#9;'/>");

        // Direct RE2 named group (?P<...>) and inline (?i)
        AttributeSelector re2Direct(AttributeSelector::Operator::Regex, "attr", "(?i)^ABC(?P<num>\\d+)$", false);
        EXPECT_TRUE(re2Direct.matches(node));

        // Autodetected ECMAScript named group (?<...>)
        AttributeSelector ecmaNamed(AttributeSelector::Operator::Regex, "attr", "^abc(?<num>\\d+)$", false);
        EXPECT_TRUE(ecmaNamed.matches(node));

        // Autodetected ECMAScript \uXXXX and \u{...}
        AttributeSelector ecmaUnicode4(AttributeSelector::Operator::Regex, "u", "^\\u0061$", false);
        EXPECT_TRUE(ecmaUnicode4.matches(node));
        AttributeSelector ecmaUnicodeBrace(AttributeSelector::Operator::Regex, "u", "^\\u{61}$", false);
        EXPECT_TRUE(ecmaUnicodeBrace.matches(node));

        // Autodetected ECMAScript \cI control escape (\t)
        AttributeSelector ecmaCtrl(AttributeSelector::Operator::Regex, "ctrl", "^\\cI$", false);
        EXPECT_TRUE(ecmaCtrl.matches(node));

        // Autodetected ECMAScript empty / negated-empty character classes [] and [^]
        AttributeSelector ecmaEmptyClass(AttributeSelector::Operator::Regex, "u", "[]", false);
        EXPECT_FALSE(ecmaEmptyClass.matches(node));
        AttributeSelector ecmaNegEmptyClass(AttributeSelector::Operator::Regex, "u", "^[^]$", false);
        EXPECT_TRUE(ecmaNegEmptyClass.matches(node));

        freeNode(node);
    }

    TEST(AttributeSelectorTest, Re2_UnsupportedEcmascriptThrows)
    {
        // Backreferences must throw rather than being misparsed as RE2 octal
        EXPECT_THROW(
            AttributeSelector(AttributeSelector::Operator::Regex, "attr", "(a)\\1", false),
            lxml2::InvalidSelectorException);

        // Lookahead and lookbehind must throw
        EXPECT_THROW(
            AttributeSelector(AttributeSelector::Operator::Regex, "attr", "a(?=b)", false),
            lxml2::InvalidSelectorException);
        EXPECT_THROW(
            AttributeSelector(AttributeSelector::Operator::Regex, "attr", "(?<=a)b", false),
            lxml2::InvalidSelectorException);
    }

    TEST(AttributeSelectorTest, Re2_ReDoSResistance)
    {
        lxq::NativeNodePtr node = createNode("<test attr='aaaaaaaaaaaaaaaaaaaaaaaaaaaa!'/>");
        AttributeSelector selector(AttributeSelector::Operator::Regex, "attr", "^(a+)+$", false);
        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }
#endif
    } // namespace lxml2query

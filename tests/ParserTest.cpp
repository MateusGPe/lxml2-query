#include <gtest/gtest.h>
//#include <gtest/gtest-spi.h>

#include "TestsUtils.hpp"

namespace lxml2query
{
    class SelectorParserTest : public ::testing::Test
    {
    protected:
        std::unique_ptr<SelectorParser> parser_;

        void SetUp() override {}

        void TearDown() override {}

        SelectorPtr Parse(std::string_view input)
        {
            return SelectorParser::Create(input);
        }

        void freeXmlNode(lxq::NativeNodePtr node)
        {
            freeNode(node);
        }
    };

    TEST_F(SelectorParserTest, Create_ValidInput)
    {
        auto selector = Parse("div");
        EXPECT_NE(selector, nullptr);
    }

    TEST_F(SelectorParserTest, Create_EmptyInput)
    {
        try
        {
            Parse("");
            FAIL() << "Expected ParseException for empty input";
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_EQ(e.offset(), 0u);
        }
    }

    TEST_F(SelectorParserTest, ParseTypeSelector_Valid)
    {
        auto selector = Parse("div");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "div");
    }

    TEST_F(SelectorParserTest, ParseIdSelector_Valid)
    {
        auto selector = Parse("#myId");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "#myId");
    }

    TEST_F(SelectorParserTest, ParseClassSelector_Valid)
    {
        auto selector = Parse(".myClass");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), ".myClass");
    }

    TEST_F(SelectorParserTest, ParseAttributeSelector_Valid)
    {
        auto selector = Parse("[data-value=\"test\"]");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "[data-value=\"test\"]");
    }

    TEST_F(SelectorParserTest, ParseAttributeSelector_NoMatch)
    {
        auto selector = Parse("[data-value=\"test\"]");
        ASSERT_NE(selector, nullptr);
        lxq::NativeNodePtr node = createNode("<div data-value=\"other\"></div>");
        EXPECT_FALSE(selector->matches(node));
        freeXmlNode(node);
    }

    TEST_F(SelectorParserTest, ParsePseudoclassSelector_Valid)
    {
        auto selector = Parse(":first-child()");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), ":first-child()");
    }

    TEST_F(SelectorParserTest, ParseNth_Valid)
    {
        auto selector = Parse(":nth-child(2n+1)");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), ":nth-child(odd)"); // 2n+1
    }

    TEST_F(SelectorParserTest, ParseMultipleSelectors_Valid)
    {
        auto selector = Parse("div#myId.myClass[data-value=\"test\"]:first-child():nth-child(2n+3)");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "div #myId .myClass [data-value=\"test\"] :first-child() :nth-child(2n+3)");
    }

    TEST_F(SelectorParserTest, ParseMultipleClassSelectors_Valid)
    {
        auto selector = Parse(".class1.class2.class3");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), ".class1 .class2 .class3");
    }

    TEST_F(SelectorParserTest, ParseMultipleAttributeSelectors_Valid)
    {
        auto selector = Parse("[attr1=\"val1\"][attr2=\"val2\"][attr3=\"val3\"]");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "[attr1=\"val1\"] [attr2=\"val2\"] [attr3=\"val3\"]");
    }

    TEST_F(SelectorParserTest, ParseAttributeSelector_WithSpaces_Valid)
    {
        auto selector = Parse("[ data-value = \"test\" ]");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "[data-value=\"test\"]");
    }

    TEST_F(SelectorParserTest, ParseAttributeSelector_DifferentOperators_Valid)
    {
        auto selector1 = Parse("[attr~=\"value\"]");
        ASSERT_NE(selector1, nullptr);
        EXPECT_EQ(selector1->toString(), "[attr~=\"value\"]");

        auto selector2 = Parse("[attr|=\"value\"]");
        ASSERT_NE(selector2, nullptr);
        EXPECT_EQ(selector2->toString(), "[attr|=\"value\"]");

        auto selector3 = Parse("[attr^=\"value\"]");
        ASSERT_NE(selector3, nullptr);
        EXPECT_EQ(selector3->toString(), "[attr^=\"value\"]");

        auto selector4 = Parse("[attr$=\"value\"]");
        ASSERT_NE(selector4, nullptr);
        EXPECT_EQ(selector4->toString(), "[attr$=\"value\"]");

        auto selector5 = Parse("[attr*=\"value\"]");
        ASSERT_NE(selector5, nullptr);
        EXPECT_EQ(selector5->toString(), "[attr*=\"value\"]");
    }

    TEST_F(SelectorParserTest, ParseNthChild_DifferentForms_Valid)
    {
        auto selector1 = Parse(":nth-child(even)");

        ASSERT_NE(selector1, nullptr);
        EXPECT_EQ(selector1->toString(), ":nth-child(even)");

        auto selector2 = Parse(":nth-child(odd)");

        ASSERT_NE(selector2, nullptr);
        EXPECT_EQ(selector2->toString(), ":nth-child(odd)");

        auto selector3 = Parse(":nth-child(3n)");

        ASSERT_NE(selector3, nullptr);
        EXPECT_EQ(selector3->toString(), ":nth-child(3n)");

        auto selector4 = Parse(":nth-child(3n-1)");

        ASSERT_NE(selector4, nullptr);
        EXPECT_EQ(selector4->toString(), ":nth-child(3n-1)");

        auto selector5 = Parse(":nth-child(0)");

        ASSERT_NE(selector5, nullptr);
        EXPECT_EQ(selector5->toString(), ":nth-child(0n)");

        auto selector6 = Parse(":nth-child(-1)");

        ASSERT_NE(selector6, nullptr);
        EXPECT_EQ(selector6->toString(), ":nth-child(0n-1)");

        auto selector7 = Parse(":nth-child(+1)");

        ASSERT_NE(selector7, nullptr);
        EXPECT_EQ(selector7->toString(), ":first-child()");

        auto selector8 = Parse(":nth-child(0n)");
        ASSERT_NE(selector8, nullptr);
        EXPECT_EQ(selector8->toString(), ":nth-child(0n)");

        auto selector9 = Parse(":nth-child(0n+5)");
        ASSERT_NE(selector9, nullptr);
        EXPECT_EQ(selector9->toString(), ":nth-child(0n+5)");

        auto selector10 = Parse(":nth-child(0n-3)");
        ASSERT_NE(selector10, nullptr);
        EXPECT_EQ(selector10->toString(), ":nth-child(0n-3)");

        auto selector11 = Parse(":nth-child(n)");
        ASSERT_NE(selector11, nullptr);
        EXPECT_EQ(selector11->toString(), ":nth-child(1n)");

        auto selector12 = Parse(":nth-child(-n)");
        ASSERT_NE(selector12, nullptr);
        EXPECT_EQ(selector12->toString(), ":nth-child(-1n)");

        auto selector13 = Parse(":nth-child(+n)");
        ASSERT_NE(selector13, nullptr);
        EXPECT_EQ(selector13->toString(), ":nth-child(1n)");

        auto selector14 = Parse(":nth-child(-n+3)");
        ASSERT_NE(selector14, nullptr);
        EXPECT_EQ(selector14->toString(), ":nth-child(-1n+3)");

        auto selector15 = Parse(":nth-child(2n + 1)");
        ASSERT_NE(selector15, nullptr);
        EXPECT_EQ(selector15->toString(), ":nth-child(odd)");

        auto selector16 = Parse(":nth-child(2n - 1)");
        ASSERT_NE(selector16, nullptr);
        EXPECT_EQ(selector16->toString(), ":nth-child(2n-1)");
    }

    TEST_F(SelectorParserTest, ParsePseudoclass_DifferentForms_Valid)
    {
        auto selector1 = Parse(":last-child()");
        ASSERT_NE(selector1, nullptr);
        EXPECT_EQ(selector1->toString(), ":last-child()");

        auto selector2 = Parse(":only-child()");
        ASSERT_NE(selector2, nullptr);
        EXPECT_EQ(selector2->toString(), ":only-child()");

        auto selector3 = Parse(":empty()");
        ASSERT_NE(selector3, nullptr);
        EXPECT_EQ(selector3->toString(), ":empty()");
    }

    TEST_F(SelectorParserTest, ParseCombinators_Valid)
    {
        auto selector1 = Parse("div p");
        ASSERT_NE(selector1, nullptr);
        EXPECT_EQ(selector1->toString(), "div p");

        auto selector2 = Parse("div > p");
        ASSERT_NE(selector2, nullptr);
        EXPECT_EQ(selector2->toString(), "div > p");

        auto selector3 = Parse("div + p");
        ASSERT_NE(selector3, nullptr);
        EXPECT_EQ(selector3->toString(), "div + p");

        auto selector4 = Parse("div ~ p");
        ASSERT_NE(selector4, nullptr);
        EXPECT_EQ(selector4->toString(), "div ~ p");
    }

    TEST_F(SelectorParserTest, ParseComplexCombinations_Valid)
    {
        auto selector = Parse("div#id.class > p[attr=\"val\"] + span:first-child()");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "div #id .class > p [attr=\"val\"] + span :first-child()");
    }

    TEST_F(SelectorParserTest, ParseQuotedAttributeValues_Valid)
    {
        auto selector1 = Parse("[attr=\"quoted value\"]");
        ASSERT_NE(selector1, nullptr);
        EXPECT_EQ(selector1->toString(), "[attr=\"quoted value\"]");

        auto selector2 = Parse("[attr='quoted value']");
        ASSERT_NE(selector2, nullptr);
        EXPECT_EQ(selector2->toString(), "[attr=\"quoted value\"]");
    }

    TEST_F(SelectorParserTest, ParseEscapedCharacters_Valid)
    {
        auto selector1 = Parse("#id\\:with\\:colon");
        ASSERT_NE(selector1, nullptr);
        EXPECT_EQ(selector1->toString(), "#id:with:colon");

        auto selector2 = Parse(".class\\.with\\.dot");
        ASSERT_NE(selector2, nullptr);
        EXPECT_EQ(selector2->toString(), ".class.with.dot");

        auto selector3 = Parse("[attr=\"value\\\"with\\\"quotes\"]");
        ASSERT_NE(selector3, nullptr);
        EXPECT_EQ(selector3->toString(), "[attr=\"value\\\"with\\\"quotes\"]");

        auto selector4 = Parse("[attr='value\\'with\\'quotes']");
        ASSERT_NE(selector4, nullptr);
        EXPECT_EQ(selector4->toString(), "[attr=\"value'with'quotes\"]");

        auto selector94 = Parse("p.highlight[data-index][disabled][disabled] + input.item[lang=\"en\"][disabled][data-index]:not(.hidden)");
        ASSERT_NE(selector94, nullptr);
        EXPECT_EQ(selector94->toString(), "p .highlight [data-index] [disabled] [disabled] + input .item [lang=\"en\"] [disabled] [data-index] :not(.hidden)");

        auto selector9 = Parse("button.item:nth-child(3n+1)  section.error.text[data-index][data-value=\"123\"][href=\"#\"][data-index]");
        ASSERT_NE(selector9, nullptr);
        EXPECT_EQ(selector9->toString(), "button .item :nth-child(3n+1) section .error .text [data-index] [data-value=\"123\"] [href=\"#\"] [data-index]");
    }

    TEST_F(SelectorParserTest, ParseUniversalSelector_Valid)
    {
        auto selector = Parse("*");
        ASSERT_NE(selector, nullptr);
        EXPECT_EQ(selector->toString(), "*");
    }

    TEST_F(SelectorParserTest, ParseInvalidSelectors_ThrowsException)
    {
        auto validSel = Parse("div[attr='value']");
        ASSERT_NE(validSel, nullptr);
        EXPECT_EQ(validSel->toString(), "div [attr=\"value\"]");

        auto expectParseErr = [this](const std::string &sel, std::size_t minOffset) {
            try
            {
                (void)Parse(sel);
                FAIL() << "Expected ParseException for: " << sel;
            }
            catch (const lxml2::ParseException &e)
            {
                EXPECT_GE(e.offset(), minOffset) << "Selector: " << sel;
            }
        };

        expectParseErr("div#", 4);
        expectParseErr("div.", 4);
        expectParseErr("div[", 4);
        expectParseErr("div:", 4);
        expectParseErr("div>", 4);
        expectParseErr("div+", 4);
        expectParseErr("div~", 4);
        expectParseErr("div[attr=\"value]", 9);
        expectParseErr("div:nth-child(abc)", 14);
        expectParseErr("div:nth-child()", 14);
        expectParseErr("div:nth-child(n+)", 14);
        expectParseErr("div:nth-child(n-)", 14);
        expectParseErr("div:nth-child(n-a)", 14);
        expectParseErr("div:nth-child(an+)", 14);
        expectParseErr("div:nth-child(an-)", 14);
        expectParseErr("div:nth-child(an-b)", 14);
        expectParseErr("div:nth-child(an+b)", 14);
        expectParseErr("div:nth-child(a+b)", 14);
        expectParseErr("div:nth-child(2n 3)", 14);
        expectParseErr("div:nth-child(2n+3n)", 14);
    }

    TEST_F(SelectorParserTest, DetailedExceptions)
    {
        try
        {
            Parse("div[attr=");
            FAIL() << "Expected ParseException";
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_GT(e.offset(), 0);
        }

        // Invalid regex should throw InvalidSelectorException
        EXPECT_THROW(Parse("div[attr#=/(unclosed/]]"), lxml2::InvalidSelectorException);
    }

    TEST_F(SelectorParserTest, RecursionDepthLimit)
    {
        // Construct deeply nested :not(:not(...)) selector exceeding 64 levels
        std::string nested;
        for (int i = 0; i < 70; ++i)
        {
            nested += ":not(";
        }
        nested += "div";
        for (int i = 0; i < 70; ++i)
        {
            nested += ")";
        }

        EXPECT_THROW(Parse(nested), lxml2::ParseException);
    }

    TEST_F(SelectorParserTest, SelectorLengthLimit)
    {
        // Construct selector exceeding MAX_SELECTOR_LENGTH (2048)
        std::string longSelector = "div";
        while (longSelector.length() <= 2048)
        {
            longSelector += " > span.class-name";
        }

        EXPECT_THROW(Parse(longSelector), lxml2::ParseException);
    }

    TEST_F(SelectorParserTest, RegexLengthLimit)
    {
        // Construct regex pattern exceeding MAX_REGEX_LENGTH (512)
        std::string longRegex(600, 'a');
        std::string selector = "div[attr#=/" + longRegex + "/]";
        EXPECT_THROW(Parse(selector), lxml2::ParseException);

        std::string matchesSelector = "div:matches(\"" + longRegex + "\")";
        EXPECT_THROW(Parse(matchesSelector), lxml2::ParseException);
    }

    TEST_F(SelectorParserTest, CssSyntaxEscapesAndComments)
    {
        // Comments in compound selector are allowed, but not as implicit combinators
        EXPECT_NO_THROW((void)Parse("span/* comment */[id]/* comment */:not([id=\"1\"])"));
        EXPECT_THROW((void)Parse("div/* comment */span"), lxml2::ParseException);
    }

    TEST_F(SelectorParserTest, Css4MatchesAndNestingAmp)
    {
        ::Document doc;
        ASSERT_TRUE(doc.parseMemory("<html id='root'><body><div><p><span id='1'>a</span><a id='2' href='#'>b</a></p></div></body></html>"));

        auto m1 = doc.Find(":matches(span, a)");
        ASSERT_EQ(m1.size(), 2u);
        EXPECT_EQ(m1[0]->Attribute("id").value_or(""), "1");
        EXPECT_EQ(m1[1]->Attribute("id").value_or(""), "2");

        auto m2 = doc.Find(":matches(span, a:matches(#\\32))");
        ASSERT_EQ(m2.size(), 2u);

        auto r1 = doc.Find("&");
        ASSERT_EQ(r1.size(), 1u);
        EXPECT_EQ(r1[0]->Attribute("id").value_or(""), "root");

        auto r2 = doc.Find("& > body > div");
        ASSERT_EQ(r2.size(), 1u);
    }

#ifndef LXQ_BACKEND_LEXBOR
    TEST_F(SelectorParserTest, XmlLinkPseudoClass)
    {
        ::Document doc;
        ASSERT_TRUE(doc.parseXmlMemory("<Tag id='1'><a id='4' href='http://x.org'/></Tag>"));

        auto rLink = doc.Find("a:link");
        EXPECT_TRUE(rLink.empty());
    }
#endif
    } // namespace lxml2query

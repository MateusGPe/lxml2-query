#include "CssParserTestFixture.hpp"

namespace lxml2query
{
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

        // Escaped quotes inside string attributes and functional pseudo-classes
        auto escapedAttr = Parse("div[data-k=\"a\\\"b\\\r\nc\"]");
        ASSERT_NE(escapedAttr, nullptr);
        EXPECT_EQ(escapedAttr->toString(), "div [data-k=\"a\\\"bc\"]");

        EXPECT_NO_THROW((void)Parse(":is(div[data-k=\"a\\\"b\"], span[title='x\\'y'])"));
        EXPECT_NO_THROW((void)Parse(":has(> div[data-k='a\\'b'])"));

        // Escaped slash inside attribute regex literal
        auto escapedRegex = Parse("div[href#=/^https:\\/\\/example\\.com/]");
        ASSERT_NE(escapedRegex, nullptr);
        EXPECT_NE(escapedRegex->toString().find("https://example"), std::string::npos);

        // Missing '(' after functional pseudo-classes
        EXPECT_THROW((void)Parse("div:not"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:is"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:has"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:lang"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:nth-child"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:contains"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:matches"), lxml2::ParseException);

        // Lexer error paths: unclosed regex, unexpected newline in string, invalid/overflow integer
        EXPECT_THROW((void)Parse("div[attr#=/unclosed"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div[attr=\"line1\nline2\"]"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:nth-child(99999999999999999999)"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:nth-child(+ )"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("div:nth-child(- )"), lxml2::ParseException);
        EXPECT_THROW((void)Parse("-"), lxml2::ParseException);
    }

    TEST_F(SelectorParserTest, DirectLexerEdgeCases)
    {
        {
            SelectorLexer lx("");
            EXPECT_THROW((void)lx.ReadInteger(), lxml2::ParseException);
            EXPECT_THROW((void)lx.ReadString(), lxml2::ParseException);
            EXPECT_THROW((void)lx.ReadRegex(), lxml2::ParseException);
            EXPECT_THROW((void)lx.ReadIdentifier(), lxml2::ParseException);
        }
        {
            SelectorLexer lx("+");
            EXPECT_THROW((void)lx.ReadInteger(), lxml2::ParseException);
        }
        {
            SelectorLexer lx("abc");
            EXPECT_THROW((void)lx.ReadInteger(), lxml2::ParseException);
        }
        {
            SelectorLexer lx("99999999999999999999");
            EXPECT_THROW((void)lx.ReadInteger(), lxml2::ParseException);
        }
        {
            SelectorLexer lx("\"a\\\r\nb\"");
            EXPECT_EQ(lx.ReadString(), "ab");
        }
        {
            SelectorLexer lx("\"a\nb\"");
            EXPECT_THROW((void)lx.ReadString(), lxml2::ParseException);
        }
        {
            SelectorLexer lx("/a\\/b\\c/");
            EXPECT_EQ(lx.ConsumeChar(), '/');
            EXPECT_EQ(lx.ReadRegex(), "a/b\\c");
        }
        {
            SelectorLexer lx("/unterminated");
            EXPECT_EQ(lx.ConsumeChar(), '/');
            EXPECT_THROW((void)lx.ReadRegex(), lxml2::ParseException);
        }
        {
            SelectorLexer lx("div");
            EXPECT_EQ(lx.CurrentChar(), 'd');
            EXPECT_EQ(lx.PeekChar(), 'd');
        }
    }

} // namespace lxml2query

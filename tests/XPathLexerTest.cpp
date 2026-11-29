#include <gtest/gtest.h>
#include "xpath/XPathLexer.h"
#include "Exceptions.h"

using namespace lxml2::xpath;

TEST(XPathLexerTest, DeeplyNestedCommentsAndCommentOnlyInput)
{
    XPathLexer onlyComments("(: a (: b (: c :) b :) a :)");
    auto tokens = onlyComments.tokenize();
    ASSERT_EQ(tokens.size(), 1u);
    EXPECT_EQ(tokens[0].type, TokenType::Eof);

    // Unterminated nested comment must throw ParseException with offset
    try
    {
        (void)XPathLexer("(: outer (: inner :) still open").tokenize();
        FAIL() << "Expected ParseException";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_GE(e.offset(), 0u);
    }
}

TEST(XPathLexerTest, QuotedStringsAndDoubledQuotes)
{
    XPathLexer lx("'it''s a ''test''' , \"say \"\"hello\"\"\"");
    auto tokens = lx.tokenize();
    ASSERT_GE(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].type, TokenType::String);
    EXPECT_EQ(tokens[0].text, "it's a 'test'");
    EXPECT_EQ(tokens[1].type, TokenType::Comma);
    EXPECT_EQ(tokens[2].type, TokenType::String);
    EXPECT_EQ(tokens[2].text, "say \"hello\"");

    try
    {
        (void)XPathLexer("\"unterminated").tokenize();
        FAIL() << "Expected ParseException";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_EQ(e.offset(), 0u);
    }
}

TEST(XPathLexerTest, NumericLiteralsAndScientificNotation)
{
    XPathLexer lx("42 3.14 .5 1e-5 2.5E+3");
    auto tokens = lx.tokenize();
    ASSERT_GE(tokens.size(), 6u);
    EXPECT_EQ(tokens[0].type, TokenType::Integer);
    EXPECT_EQ(tokens[0].text, "42");
    EXPECT_EQ(tokens[1].type, TokenType::Decimal);
    EXPECT_EQ(tokens[1].text, "3.14");
    EXPECT_EQ(tokens[2].type, TokenType::Decimal);
    EXPECT_EQ(tokens[2].text, ".5");
    EXPECT_EQ(tokens[3].type, TokenType::Double);
    EXPECT_EQ(tokens[4].type, TokenType::Double);

    auto expectLexErr = [](const std::string &input, std::size_t expectedOffset) {
        try
        {
            (void)XPathLexer(input).tokenize();
            FAIL() << "Expected ParseException for: " << input;
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_EQ(e.offset(), expectedOffset) << "Input: " << input;
        }
    };
    expectLexErr("1.5e", 0);
    expectLexErr("1e+", 0);
}

TEST(XPathLexerTest, EqNamesOperatorsAndAxes)
{
    XPathLexer lx("Q{}local Q{urn:x}a .. // => || := != <= >= << >> # ? ?*");
    auto tokens = lx.tokenize();
    ASSERT_GE(tokens.size(), 14u);
    EXPECT_EQ(tokens[0].type, TokenType::EQName);
    EXPECT_EQ(tokens[0].text, "Q{}local");
    EXPECT_EQ(tokens[1].type, TokenType::EQName);
    EXPECT_EQ(tokens[1].text, "Q{urn:x}a");
    EXPECT_EQ(tokens[2].type, TokenType::DotDot);
    EXPECT_EQ(tokens[3].type, TokenType::DoubleSlash);
    EXPECT_EQ(tokens[4].type, TokenType::Arrow);
    EXPECT_EQ(tokens[5].type, TokenType::Concat);
    EXPECT_EQ(tokens[6].type, TokenType::Assign);
    EXPECT_EQ(tokens[7].type, TokenType::Ne);
    EXPECT_EQ(tokens[8].type, TokenType::Le);
    EXPECT_EQ(tokens[9].type, TokenType::Ge);
    EXPECT_EQ(tokens[10].type, TokenType::NodeBefore);
    EXPECT_EQ(tokens[11].type, TokenType::NodeAfter);
    EXPECT_EQ(tokens[12].type, TokenType::Hash);

    try
    {
        (void)XPathLexer("Q{unclosed").tokenize();
        FAIL() << "Expected ParseException";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_EQ(e.offset(), 0u);
    }
}

TEST(XPathLexerTest, UnexpectedCharactersAndBangToken)
{
    XPathLexer bang("(1, 2) ! .");
    auto tokens = bang.tokenize();
    bool hasBang = false;
    for (const auto &t : tokens)
    {
        if (t.type == TokenType::Bang)
            hasBang = true;
    }
    EXPECT_TRUE(hasBang);

    for (const char *bad : {"~", "$"})
    {
        try
        {
            (void)XPathLexer(bad).tokenize();
            FAIL() << "Expected ParseException for: " << bad;
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_EQ(e.offset(), 0u) << "Input: " << bad;
        }
    }
}

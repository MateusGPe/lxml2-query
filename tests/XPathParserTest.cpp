#include <gtest/gtest.h>
#include "xpath/XPathLexer.h"
#include "xpath/XPathParser.h"
#include "Exceptions.h"

using namespace lxml2::xpath;

TEST(XPathParserTest, LexerTokensAndComments)
{
    XPathLexer lx("(: outer (: nested :) comment :) //ns:item[@id = 'a''b' and 1.5e2]");
    auto tokens = lx.tokenize();
    ASSERT_FALSE(tokens.empty());
    EXPECT_EQ(tokens[0].type, TokenType::DoubleSlash);
    EXPECT_EQ(tokens[1].type, TokenType::QName);
    EXPECT_EQ(tokens[1].text, "ns:item");
    EXPECT_EQ(tokens[2].type, TokenType::OpenBracket);
    EXPECT_EQ(tokens[3].type, TokenType::At);
    EXPECT_EQ(tokens[4].type, TokenType::QName);
    EXPECT_EQ(tokens[4].text, "id");
    EXPECT_EQ(tokens[5].type, TokenType::Eq);
    EXPECT_EQ(tokens[6].type, TokenType::String);
    EXPECT_EQ(tokens[6].text, "a'b");
}

TEST(XPathParserTest, LexerEQNameAndOperators)
{
    XPathLexer lx("Q{http://example.com}foo || $x => upper-case()");
    auto tokens = lx.tokenize();
    ASSERT_GE(tokens.size(), 6u);
    EXPECT_EQ(tokens[0].type, TokenType::EQName);
    EXPECT_EQ(tokens[0].text, "Q{http://example.com}foo");
    EXPECT_EQ(tokens[1].type, TokenType::Concat);
    EXPECT_EQ(tokens[2].type, TokenType::VarName);
    EXPECT_EQ(tokens[2].text, "x");
    EXPECT_EQ(tokens[3].type, TokenType::Arrow);
}

TEST(XPathParserTest, ParseValidXPath31Expressions)
{
    EXPECT_NO_THROW((void)XPathParser::Create("//div[@class = 'main']/p[1]/text()"));
    EXPECT_NO_THROW((void)XPathParser::Create("for $x in 1 to 5 return $x * 2"));
    EXPECT_NO_THROW((void)XPathParser::Create("let $a := 10, $b := 20 return $a + $b"));
    EXPECT_NO_THROW((void)XPathParser::Create("if (count(//p) gt 0) then 'yes' else 'no'"));
    EXPECT_NO_THROW((void)XPathParser::Create("some $x in //item satisfies $x/@id = '1'"));
    EXPECT_NO_THROW((void)XPathParser::Create("every $x in (1, 2, 3) satisfies $x gt 0"));
    EXPECT_NO_THROW((void)XPathParser::Create("map { 'a': 1, 'b': [2, 3] }"));
    EXPECT_NO_THROW((void)XPathParser::Create("array { 1, 2, 3 }"));
    EXPECT_NO_THROW((void)XPathParser::Create("function($x) { $x + 1 }(5)"));
    EXPECT_NO_THROW((void)XPathParser::Create("'hello' => upper-case() => substring(1, 3)"));
    EXPECT_NO_THROW((void)XPathParser::Create("(1, 2, 3) ! (. * 10)"));
}

TEST(XPathParserTest, ParseErrorsAndSafetyLimits)
{
    // Unterminated string
    EXPECT_THROW((void)XPathParser::Create("'unterminated"), lxml2::ParseException);
    // Unterminated comment
    EXPECT_THROW((void)XPathParser::Create("(: unterminated"), lxml2::ParseException);
    // Trailing garbage
    EXPECT_THROW((void)XPathParser::Create("1 + 2 )"), lxml2::ParseException);
    // Empty expression
    EXPECT_THROW((void)XPathParser::Create("   "), lxml2::ParseException);

    // Exceeding MAX_XPATH_LENGTH
    std::string tooLong(XPathParser::MAX_XPATH_LENGTH + 1, 'a');
    EXPECT_THROW((void)XPathParser::Create(tooLong), lxml2::ParseException);

    // Exceeding MAX_RECURSION_DEPTH
    std::string deep(XPathParser::MAX_RECURSION_DEPTH + 10, '(');
    deep += "1";
    deep.append(XPathParser::MAX_RECURSION_DEPTH + 10, ')');
    EXPECT_THROW((void)XPathParser::Create(deep), lxml2::ParseException);
}

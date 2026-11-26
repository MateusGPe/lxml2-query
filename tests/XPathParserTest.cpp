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

TEST(XPathParserTest, M3LexerRulesAndErrors)
{
    // spaceBefore / spaceAfter tracking for map { a : b } vs a:b
    {
        XPathLexer lx("map { a : b }");
        auto tokens = lx.tokenize();
        bool foundColon = false;
        for (const auto &tok : tokens)
        {
            if (tok.type == TokenType::Colon)
            {
                foundColon = true;
                EXPECT_TRUE(tok.spaceBefore);
                EXPECT_TRUE(tok.spaceAfter);
            }
        }
        EXPECT_TRUE(foundColon);
    }

    // Numeric literal immediately followed by NCNameStart -> XPST0003
    EXPECT_THROW((void)XPathLexer("1abc").tokenize(), lxml2::ParseException);
    EXPECT_THROW((void)XPathLexer("10div").tokenize(), lxml2::ParseException);
    EXPECT_THROW((void)XPathLexer("1.5foo").tokenize(), lxml2::ParseException);

    // Malformed EQName -> XPST0003
    EXPECT_THROW((void)XPathLexer("Q{http://example.com} local").tokenize(), lxml2::ParseException);
    EXPECT_THROW((void)XPathLexer("Q{http://example.com}").tokenize(), lxml2::ParseException);

    // Valid UTF-8 NCName
    EXPECT_NO_THROW((void)XPathLexer("//café/naïve").tokenize());
    // Invalid UTF-8 / punctuation in NCName (e.g. U+2013 en-dash as start)
    EXPECT_THROW((void)XPathLexer("//\xE2\x80\x93" "foo").tokenize(), lxml2::ParseException);
}

TEST(XPathParserTest, M3TryCatchFlworLookupArrowAndPrecedence)
{
    // try/catch
    EXPECT_NO_THROW((void)XPathParser::Create("try { 1 div 0 } catch err:FOAR0001 { 0 }"));
    EXPECT_NO_THROW((void)XPathParser::Create("try { $x } catch err:XPDY0002 | err:XPTY0004 { () } catch * { 'other' }"));

    // FLWOR with interleaved for/let, at $pos, as Type, and where
    EXPECT_NO_THROW((void)XPathParser::Create(
        "for $x as xs:integer at $i in (10, 20, 30) "
        "let $y as xs:integer := $x * $i "
        "where $y gt 20 "
        "return $y"));

    // Unary lookup & postfix lookup
    EXPECT_NO_THROW((void)XPathParser::Create("?name"));
    EXPECT_NO_THROW((void)XPathParser::Create("?1"));
    EXPECT_NO_THROW((void)XPathParser::Create("?*"));
    EXPECT_NO_THROW((void)XPathParser::Create("?('a', 'b')"));
    EXPECT_NO_THROW((void)XPathParser::Create("$m?key?1?*?('x')"));

    // Partial function application (?)
    EXPECT_NO_THROW((void)XPathParser::Create("substring('hello', ?, 2)"));
    EXPECT_NO_THROW((void)XPathParser::Create("$fn(?, 10)"));
    EXPECT_NO_THROW((void)XPathParser::Create("'hello' => substring(?, 2)"));

    // Dynamic arrow
    EXPECT_NO_THROW((void)XPathParser::Create("'hello' => $fn(1)"));
    EXPECT_NO_THROW((void)XPathParser::Create("'hello' => (function($s) { $s })()"));

    // Precedence: -1 => abs() parses as (-1) => abs(), not -(1 => abs())
    auto arrowAst = XPathParser::Create("-1 => abs()");
    EXPECT_NE(arrowAst->toString().find("=>"), std::string::npos);

    // canStartStep() disambiguation: leading '/' before binary operator
    EXPECT_NO_THROW((void)XPathParser::Create("/ and true()"));
    EXPECT_NO_THROW((void)XPathParser::Create("/ union /a"));

    // Keywords used as NameTest steps (HTML tags like <map>, <for>, <if>, <array>)
    EXPECT_NO_THROW((void)XPathParser::Create("//map/area"));
    EXPECT_NO_THROW((void)XPathParser::Create("/for/let/if/array"));
    EXPECT_NO_THROW((void)XPathParser::Create("child::if"));

    // SequenceType parsing
    EXPECT_NO_THROW((void)XPathParser::Create("1 instance of xs:integer+"));
    EXPECT_NO_THROW((void)XPathParser::Create("() instance of empty-sequence()"));
    EXPECT_NO_THROW((void)XPathParser::Create("map{'a': 1} instance of map(xs:string, xs:integer)"));
    EXPECT_NO_THROW((void)XPathParser::Create("[1, 2] instance of array(xs:integer)"));
    EXPECT_NO_THROW((void)XPathParser::Create("fn:abs#1 instance of function(xs:double) as xs:double"));

    // Integer literal overflow -> ParseException
    EXPECT_THROW((void)XPathParser::Create("99999999999999999999999999999"), lxml2::ParseException);
}

TEST(XPathParserTest, PrecedenceEmptyLiteralsAndNamedRefs)
{
    EXPECT_NO_THROW((void)XPathParser::Create("map {}"));
    EXPECT_NO_THROW((void)XPathParser::Create("array {}"));
    EXPECT_NO_THROW((void)XPathParser::Create("[]"));
    EXPECT_NO_THROW((void)XPathParser::Create("fn:concat#3"));
    EXPECT_NO_THROW((void)XPathParser::Create("1 instance of item()?"));
    EXPECT_NO_THROW((void)XPathParser::Create("() instance of node()*"));
    EXPECT_NO_THROW((void)XPathParser::Create("'a' castable as xs:string?"));

    auto ast = XPathParser::Create("for $x in 1 to 3 return $x + 1");
    ASSERT_NE(ast, nullptr);
    EXPECT_FALSE(ast->toString().empty());

    // Malformed constructs
    EXPECT_THROW((void)XPathParser::Create("if (1) then 2"), lxml2::ParseException);
    EXPECT_THROW((void)XPathParser::Create("for $x in 1 return"), lxml2::ParseException);
    EXPECT_THROW((void)XPathParser::Create("map { 'a' 1 }"), lxml2::ParseException);
}

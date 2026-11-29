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
    auto checkAst = [](const std::string &expr, const std::string &expectedSubstr) {
        auto ast = XPathParser::Create(expr);
        ASSERT_NE(ast, nullptr) << expr;
        auto s = ast->toString();
        EXPECT_FALSE(s.empty()) << expr;
        if (!expectedSubstr.empty())
            EXPECT_NE(s.find(expectedSubstr), std::string::npos) << expr << " -> " << s;
    };

    checkAst("//div[@class = 'main']/p[1]/text()", "/div/p/");
    checkAst("for $x in 1 to 5 return $x * 2", "flwor");
    checkAst("let $a := 10, $b := 20 return $a + $b", "flwor");
    checkAst("if (count(//p) gt 0) then 'yes' else 'no'", "if");
    checkAst("some $x in //item satisfies $x/@id = '1'", "some");
    checkAst("every $x in (1, 2, 3) satisfies $x gt 0", "every");
    checkAst("map { 'a': 1, 'b': [2, 3] }", "map");
    checkAst("array { 1, 2, 3 }", "array");
    checkAst("function($x) { $x + 1 }(5)", "function");
    checkAst("'hello' => upper-case() => substring(1, 3)", "=>");
    checkAst("(1, 2, 3) ! (. * 10)", "op");
}

TEST(XPathParserTest, ParseErrorsAndSafetyLimits)
{
    auto expectParseErr = [](const std::string &expr, std::size_t minOffset) {
        try
        {
            (void)XPathParser::Create(expr);
            FAIL() << "Expected ParseException for: " << expr.substr(0, 64);
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_GE(e.offset(), minOffset) << expr.substr(0, 64);
        }
    };

    // Unterminated string
    expectParseErr("'unterminated", 0);
    // Unterminated comment
    expectParseErr("(: unterminated", 0);
    // Trailing garbage
    expectParseErr("1 + 2 )", 6);
    // Empty expression
    expectParseErr("   ", 0);

    // Exceeding MAX_XPATH_LENGTH
    std::string tooLong(XPathParser::MAX_XPATH_LENGTH + 1, 'a');
    expectParseErr(tooLong, 0);

    // Exceeding MAX_RECURSION_DEPTH (each '(' enters 2 parser frames)
    std::string deep(XPathParser::MAX_RECURSION_DEPTH + 10, '(');
    deep += "1";
    deep.append(XPathParser::MAX_RECURSION_DEPTH + 10, ')');
    expectParseErr(deep, XPathParser::MAX_RECURSION_DEPTH / 2);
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
    auto checkAst = [](const std::string &expr) {
        auto ast = XPathParser::Create(expr);
        EXPECT_NE(ast, nullptr) << expr;
        if (ast)
        {
            EXPECT_FALSE(ast->toString().empty()) << expr;
        }
        return ast;
    };

    // try/catch
    checkAst("try { 1 div 0 } catch err:FOAR0001 { 0 }");
    checkAst("try { $x } catch err:XPDY0002 | err:XPTY0004 { () } catch * { 'other' }");

    // FLWOR with interleaved for/let, at $pos, as Type, and where
    checkAst(
        "for $x as xs:integer at $i in (10, 20, 30) "
        "let $y as xs:integer := $x * $i "
        "where $y gt 20 "
        "return $y");

    // Unary lookup & postfix lookup
    checkAst("?name");
    checkAst("?1");
    checkAst("?*");
    checkAst("?('a', 'b')");
    checkAst("$m?key?1?*?('x')");

    // Partial function application (?)
    checkAst("substring('hello', ?, 2)");
    checkAst("$fn(?, 10)");
    checkAst("'hello' => substring(?, 2)");

    // Dynamic arrow
    checkAst("'hello' => $fn(1)");
    checkAst("'hello' => (function($s) { $s })()");

    // Precedence: -1 => abs() parses as (-1) => abs(), not -(1 => abs())
    auto arrowAst = checkAst("-1 => abs()");
    EXPECT_NE(arrowAst->toString().find("=>"), std::string::npos);

    // canStartStep() disambiguation: leading '/' before binary operator
    checkAst("/ and true()");
    checkAst("/ union /a");

    // Keywords used as NameTest steps (HTML tags like <map>, <for>, <if>, <array>)
    checkAst("//map/area");
    checkAst("/for/let/if/array");
    checkAst("child::if");

    // SequenceType parsing
    checkAst("1 instance of xs:integer+");
    checkAst("() instance of empty-sequence()");
    checkAst("map{'a': 1} instance of map(xs:string, xs:integer)");
    checkAst("[1, 2] instance of array(xs:integer)");
    checkAst("fn:abs#1 instance of function(xs:double) as xs:double");

    // Integer literal overflow -> ParseException with offset
    try
    {
        (void)XPathParser::Create("99999999999999999999999999999");
        FAIL() << "Expected ParseException for integer overflow";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_EQ(e.offset(), 0u);
    }
}

TEST(XPathParserTest, PrecedenceEmptyLiteralsAndNamedRefs)
{
    auto checkAst = [](const std::string &expr, const std::string &substr) {
        auto ast = XPathParser::Create(expr);
        ASSERT_NE(ast, nullptr) << expr;
        EXPECT_NE(ast->toString().find(substr), std::string::npos) << expr << " -> " << ast->toString();
    };

    checkAst("map {}", "map");
    checkAst("array {}", "array");
    checkAst("[]", "[...]");
    checkAst("fn:concat#3", "concat");
    checkAst("1 instance of item()?", "type");
    checkAst("() instance of node()*", "type");
    checkAst("'a' castable as xs:string?", "type xs:string");

    auto ast = XPathParser::Create("for $x in 1 to 3 return $x + 1");
    ASSERT_NE(ast, nullptr);
    EXPECT_NE(ast->toString().find("flwor"), std::string::npos);

    // Malformed constructs with byte offset checks
    for (const char *bad : {"if (1) then 2", "for $x in 1 return", "map { 'a' 1 }"})
    {
        try
        {
            (void)XPathParser::Create(bad);
            FAIL() << "Expected ParseException for: " << bad;
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_GT(e.offset(), 0u) << bad;
        }
    }
}

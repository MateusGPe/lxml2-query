#include <gtest/gtest.h>
#include "Document.h"
#include "Exceptions.h"
#include "css/Parser.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathLexer.h"
#include "xpath/XPathParser.h"
#include <string>

namespace lxml2query
{

TEST(ResourceLimitsAuditTest, CssSelectorLengthAndRecursionDepthGuards)
{
    // Exact boundary: 2048 bytes succeeds, 2049 throws ParseException
    std::string okSel(SelectorParser::MAX_SELECTOR_LENGTH, 'a');
    auto parsedOk = SelectorParser::Create(okSel);
    ASSERT_NE(parsedOk, nullptr);
    EXPECT_EQ(parsedOk->toString(), okSel);

    std::string overSel(SelectorParser::MAX_SELECTOR_LENGTH + 1, 'a');
    try
    {
        (void)SelectorParser::Create(overSel);
        FAIL() << "Expected ParseException for MAX_SELECTOR_LENGTH";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_EQ(e.offset(), 0u);
    }

    // Chained combinators exceeding MAX_RECURSION_DEPTH (64)
    std::string deepChain = "div";
    for (std::size_t i = 0; i < SelectorParser::MAX_RECURSION_DEPTH + 5; ++i)
    {
        deepChain += " > span";
    }
    try
    {
        (void)SelectorParser::Create(deepChain);
        FAIL() << "Expected ParseException for deep combinator chain";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_GT(e.offset(), 0u);
    }

    // Nested :has() exceeding MAX_RECURSION_DEPTH (64)
    std::string deepHas;
    for (std::size_t i = 0; i < SelectorParser::MAX_RECURSION_DEPTH + 5; ++i)
    {
        deepHas += ":has(";
    }
    deepHas += "div";
    deepHas.append(SelectorParser::MAX_RECURSION_DEPTH + 5, ')');
    EXPECT_THROW((void)SelectorParser::Create(deepHas), lxml2::ParseException);
}

TEST(ResourceLimitsAuditTest, XPathLengthParserDepthEvalDepthAndOpLimit)
{
    // XPathLexer::MAX_XPATH_LENGTH (16384)
    std::string overXPath(lxml2::xpath::XPathLexer::MAX_XPATH_LENGTH + 1, ' ');
    try
    {
        (void)lxml2::xpath::XPathParser::Create(overXPath);
        FAIL() << "Expected ParseException for MAX_XPATH_LENGTH";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_EQ(e.offset(), lxml2::xpath::XPathLexer::MAX_XPATH_LENGTH);
    }

    // XPathParser::MAX_RECURSION_DEPTH (128) - each '(' enters 2 parser frames
    std::string deepExpr(lxml2::xpath::XPathParser::MAX_RECURSION_DEPTH + 5, '(');
    deepExpr += "1";
    deepExpr.append(lxml2::xpath::XPathParser::MAX_RECURSION_DEPTH + 5, ')');
    try
    {
        (void)lxml2::xpath::XPathParser::Create(deepExpr);
        FAIL() << "Expected ParseException for MAX_RECURSION_DEPTH";
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_GE(e.offset(), lxml2::xpath::XPathParser::MAX_RECURSION_DEPTH / 2);
    }

    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // XPathContext::MAX_OPS (1,000,000) via range expression
    try
    {
        (void)doc.EvaluateXPath("1 to 2000000");
        FAIL() << "Expected XPathException(FOER0000) for range > MAX_OPS";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FOER0000");
    }

    // XPathContext::MAX_OPS via combinatorial FLWOR
    try
    {
        (void)doc.EvaluateXPath("count(for $a in 1 to 1000, $b in 1 to 1001 return $a + $b)");
        FAIL() << "Expected XPathException(FOER0000) for combinatorial FLWOR";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FOER0000");
    }

    // XPathContext::MAX_EVAL_DEPTH (256) via recursive closure
    try
    {
        (void)doc.EvaluateXPath(
            "let $f := function($self, $n) { if ($n le 0) then 0 else $self($self, $n - 1) } "
            "return $f($f, 300)");
        FAIL() << "Expected XPathException for MAX_EVAL_DEPTH";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_FALSE(std::string(e.what()).empty());
    }
}

TEST(ResourceLimitsAuditTest, DeepDomTreeDepthGuard)
{
    // Build a 200-deep XML tree (within libxml2's 256 default XML limit) to exercise DOM traversal without stack overflow
    std::string xml;
    for (int i = 0; i < 200; ++i)
        xml += "<div>";
    xml += "<span id='leaf'>ok</span>";
    for (int i = 0; i < 200; ++i)
        xml += "</div>";

    Document doc;
#ifdef LXQ_BACKEND_LEXBOR
    ASSERT_TRUE(doc.parseMemory(xml));
#else
    ASSERT_TRUE(doc.parseXmlMemory(xml));
#endif

    auto cssRes = doc.Find("span#leaf");
    ASSERT_EQ(cssRes.size(), 1u);
    EXPECT_EQ(cssRes[0]->Text(), "ok");

    auto xpRes = doc.EvaluateXPath("//span[@id='leaf']/text()");
    ASSERT_EQ(xpRes.size(), 1u);
    EXPECT_EQ(xpRes[0].stringValue(), "ok");

    // HTML parser handles deep nesting without crashing (lexbor > 256, libxml2 up to 256)
    std::string html;
#ifdef LXQ_HAS_HTML5
    const int htmlDepth = 300;
#else
    const int htmlDepth = 200;
#endif
    for (int i = 0; i < htmlDepth; ++i)
        html += "<div>";
    html += "<span id='hleaf'>ok</span>";
    for (int i = 0; i < htmlDepth; ++i)
        html += "</div>";
    Document htmlDoc;
    ASSERT_TRUE(htmlDoc.parseMemory(html));
    EXPECT_EQ(htmlDoc.Find("span#hleaf").size(), 1u);

    auto leaf = htmlDoc.Find("span#hleaf")[0];
    ASSERT_TRUE(leaf.has_value());
    EXPECT_EQ(leaf->Text(), "ok");
    EXPECT_EQ(leaf->Ancestors().size(), static_cast<std::size_t>(htmlDepth + 2)); // divs + body + html
    auto outer = leaf->OuterHtml();
    ASSERT_TRUE(outer.has_value());
    EXPECT_EQ(*outer, "<span id=\"hleaf\">ok</span>");

#ifdef LXQ_HAS_XPATH3
    auto ancCount = htmlDoc.EvaluateXPath("count(//span[@id='hleaf']/ancestor::div)");
    ASSERT_EQ(ancCount.size(), 1u);
    EXPECT_EQ(ancCount[0].asAtomic().asInteger(), htmlDepth);
#endif
}

} // namespace lxml2query

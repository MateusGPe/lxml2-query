#include <gtest/gtest.h>
#include "Document.h"
#include "Node.h"
#include "QueryResult.h"
#include "Exceptions.h"
#include "css/Parser.h"
#include <string>
#include <vector>

namespace lxml2query
{
namespace
{
std::vector<std::string> collectIds(const QueryResult &res)
{
    std::vector<std::string> ids;
    ids.reserve(res.size());
    for (const auto &node : res)
    {
        ids.push_back(node.Attribute("id").value_or(""));
    }
    return ids;
}

void expectCssParseError(const std::string &sel, std::size_t minOffset)
{
    try
    {
        (void)SelectorParser::Create(sel);
        FAIL() << "Expected ParseException for selector: " << sel;
    }
    catch (const lxml2::ParseException &e)
    {
        EXPECT_GE(e.offset(), minOffset) << "Selector: " << sel << " | what: " << e.what();
    }
}
} // namespace

TEST(CssAuditTest, CombinatorsExhaustive)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory(R"(
        <root id="r">
            <div id="d1" class="box">
                <h1 id="h1">Title</h1>
                <p id="p1" class="lead">First</p>
                <p id="p2">Second</p>
                <span id="s1"><p id="p3">Nested</p></span>
            </div>
            <div id="d2" class="box">
                <p id="p4">Other</p>
            </div>
        </root>
    )"));

    // Descendant ( )
    EXPECT_EQ(collectIds(doc.Find("div#d1 p")), (std::vector<std::string>{"p1", "p2", "p3"}));
    // Child (>)
    EXPECT_EQ(collectIds(doc.Find("div#d1 > p")), (std::vector<std::string>{"p1", "p2"}));
    // Adjacent sibling (+)
    EXPECT_EQ(collectIds(doc.Find("h1 + p")), (std::vector<std::string>{"p1"}));
    EXPECT_TRUE(doc.Find("h1 + span").empty());
    // General sibling (~)
    EXPECT_EQ(collectIds(doc.Find("h1 ~ p")), (std::vector<std::string>{"p1", "p2"}));
    EXPECT_EQ(collectIds(doc.Find("h1 ~ span > p")), (std::vector<std::string>{"p3"}));
    // Selector list (,) deduplicated in document order
    EXPECT_EQ(collectIds(doc.Find("p#p4, h1, div#d1 > p.lead, p#p1")), (std::vector<std::string>{"h1", "p1", "p4"}));
}

TEST(CssAuditTest, AttributeOperatorsFlagsAndNamespaces)
{
#ifdef LXQ_BACKEND_LEXBOR
    GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#else
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(R"(
        <root xmlns:ns="urn:test" xmlns:alt="urn:alt">
            <item id="a1" class="foo bar-baz" lang="en-US" href="https://example.com/file.PDF" data-code="Item-42" ns:tag="Alpha" alt:tag="Beta" plain=""/>
            <item id="a2" class="foobar" lang="en" href="http://example.com/file.pdf" data-code="ITEM-99" ns:tag="gamma"/>
            <item id="a3" class="" lang="fr-CA" href="ftp://other.org/doc.txt" data-code="none"/>
        </root>
    )"));

    // Existence (= empty value too)
    EXPECT_EQ(collectIds(doc.Find("[plain]")), (std::vector<std::string>{"a1"}));
    // Exact (=)
    EXPECT_EQ(collectIds(doc.Find("[lang='en-US']")), (std::vector<std::string>{"a1"}));
    EXPECT_TRUE(doc.Find("[lang='en-us']").empty());
    EXPECT_EQ(collectIds(doc.Find("[lang='en-us' i]")), (std::vector<std::string>{"a1"}));
    EXPECT_TRUE(doc.Find("[lang='en-us' s]").empty());
    // Whitespace list (~=)
    EXPECT_EQ(collectIds(doc.Find("[class~='foo']")), (std::vector<std::string>{"a1"}));
    EXPECT_EQ(collectIds(doc.Find("[class~='FOO' i]")), (std::vector<std::string>{"a1"}));
    EXPECT_TRUE(doc.Find("[class~=''] ").empty());
    // Dash prefix (|=)
    EXPECT_EQ(collectIds(doc.Find("[lang|='en']")), (std::vector<std::string>{"a1", "a2"}));
    EXPECT_EQ(collectIds(doc.Find("[lang|='EN' i]")), (std::vector<std::string>{"a1", "a2"}));
    // Prefix (^=)
    EXPECT_EQ(collectIds(doc.Find("[href^='https://']")), (std::vector<std::string>{"a1"}));
    EXPECT_EQ(collectIds(doc.Find("[href^='HTTPS://' i]")), (std::vector<std::string>{"a1"}));
    // Suffix ($=)
    EXPECT_EQ(collectIds(doc.Find("[href$='.pdf']")), (std::vector<std::string>{"a2"}));
    EXPECT_EQ(collectIds(doc.Find("[href$='.pdf' i]")), (std::vector<std::string>{"a1", "a2"}));
    // Substring (*=)
    EXPECT_EQ(collectIds(doc.Find("[href*='example.com']")), (std::vector<std::string>{"a1", "a2"}));
    EXPECT_EQ(collectIds(doc.Find("[data-code*='item' i]")), (std::vector<std::string>{"a1", "a2"}));
    // Regex (#=/.../)
    EXPECT_EQ(collectIds(doc.Find("[data-code#=/^Item-\\d+$/]")), (std::vector<std::string>{"a1"}));
    EXPECT_EQ(collectIds(doc.Find("[data-code#=/^item-\\d+$/ i]")), (std::vector<std::string>{"a1", "a2"}));
    EXPECT_TRUE(doc.Find("[data-code#=/^item-\\d+$/ s]").empty());

    // Attribute namespace qualifiers: ns|attr, *|attr, |attr
    EXPECT_EQ(collectIds(doc.Find("[ns|tag='Alpha']")), (std::vector<std::string>{"a1"}));
    EXPECT_EQ(collectIds(doc.Find("[*|tag='Beta']")), (std::vector<std::string>{"a1"}));
    EXPECT_EQ(collectIds(doc.Find("[|lang='en']")), (std::vector<std::string>{"a2"}));
    EXPECT_TRUE(doc.Find("[|tag]").empty());

    // Invalid regex must throw InvalidSelectorException
    EXPECT_THROW((void)SelectorParser::Create("[id#=/[unclosed/]"), lxml2::InvalidSelectorException);
#endif
}

TEST(CssAuditTest, NestedFunctionalAndNthOfSSelectors)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory(R"(
        <ul id="list">
            <li id="l1" class="item special"><span>One</span></li>
            <li id="l2" class="note">Two</li>
            <li id="l3" class="item"><b>Three</b></li>
            <li id="l4" class="item special">Four</li>
            <li id="l5" class="item"><em>Five</em></li>
        </ul>
    )"));

    // :nth-child(An+B of S), :nth-child(An of S), and :nth-last-child(An+B of S)
    EXPECT_EQ(collectIds(doc.Find("li:nth-child(2n+1 of .item)")), (std::vector<std::string>{"l1", "l4"}));
    EXPECT_EQ(collectIds(doc.Find("li:nth-child(2n of .item)")), (std::vector<std::string>{"l3", "l5"}));
    EXPECT_EQ(collectIds(doc.Find("li:nth-last-child(1 of .special)")), (std::vector<std::string>{"l4"}));
    EXPECT_EQ(collectIds(doc.Find("li:nth-child(even of .item)")), (std::vector<std::string>{"l3", "l5"}));

    // Complex nested :has(), :is(), :where(), :not()
    EXPECT_EQ(
        collectIds(doc.Find("li:is(.item, .missing, [broken=]):not(:has(> span)):has(> b, > em)")),
        (std::vector<std::string>{"l3", "l5"}));
    EXPECT_EQ(
        collectIds(doc.Find("li:where(:unknown, .special):not(:has(> span))")),
        (std::vector<std::string>{"l4"}));

    // Strict vs forgiving error handling
    EXPECT_TRUE(doc.Find(":is(:unknown, [unclosed)").empty());
    EXPECT_TRUE(doc.Find(":where(:unknown, div:has())").empty());
    expectCssParseError(":not(div, :unknown)", 5);
    expectCssParseError(":not()", 5);
    expectCssParseError("li:nth-child(2n of )", 19);
    expectCssParseError("li:nth-child(2n of :unknown)", 19);
}

TEST(CssAuditTest, ElementNamespacesUtf8AndUnicodeEscapes)
{
#ifdef LXQ_BACKEND_LEXBOR
    GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#else
    Document xmlDoc;
    ASSERT_TRUE(xmlDoc.parseXmlMemory(R"(
        <root xmlns:svg="http://www.w3.org/2000/svg" xmlns:x="urn:x">
            <svg:rect id="r1"/>
            <x:rect id="r2"/>
            <rect id="r3"/>
            <café id="u1" class="naïve-btn" data-val="ç"/>
            <div id="esc1" class="a.b:c"/>
        </root>
    )"));

    // Namespace qualifiers: ns|E, *|E, |E
    EXPECT_EQ(collectIds(xmlDoc.Find("svg|rect")), (std::vector<std::string>{"r1"}));
    EXPECT_EQ(collectIds(xmlDoc.Find("*|rect")), (std::vector<std::string>{"r1", "r2", "r3"}));
    EXPECT_EQ(collectIds(xmlDoc.Find("|rect")), (std::vector<std::string>{"r3"}));
    EXPECT_EQ(collectIds(xmlDoc.Find("x|*")), (std::vector<std::string>{"r2"}));

    // Native UTF-8 identifiers
    EXPECT_EQ(collectIds(xmlDoc.Find("café.naïve-btn[data-val='ç']")), (std::vector<std::string>{"u1"}));

    // Valid CSS hex escapes (6-digit, short with trailing space, CRLF trailing whitespace, max 10FFFF, char escapes)
    EXPECT_EQ(collectIds(xmlDoc.Find("caf\\0000e9")), (std::vector<std::string>{"u1"}));
    EXPECT_EQ(collectIds(xmlDoc.Find("caf\\e9 .naïve-btn")), (std::vector<std::string>{"u1"}));
    EXPECT_EQ(collectIds(xmlDoc.Find("[data-val='\\0000e7']")), (std::vector<std::string>{"u1"}));
    EXPECT_EQ(collectIds(xmlDoc.Find("[data-val='\\e7\r\n']")), (std::vector<std::string>{"u1"}));
    EXPECT_EQ(collectIds(xmlDoc.Find(".a\\.b\\:c")), (std::vector<std::string>{"esc1"}));

    // Boundary max codepoint \10FFFF parses cleanly
    auto maxCp = SelectorParser::Create("[data-val='\\10FFFF']");
    ASSERT_NE(maxCp, nullptr);

    // Malformed / out-of-range CSS escapes must throw ParseException with offset
    expectCssParseError("div.\\0", 6);
    expectCssParseError("div.\\D800", 9);
    expectCssParseError("div.\\DFFF", 9);
    expectCssParseError("div.\\110000", 11);
    expectCssParseError("div\\", 3);
    expectCssParseError("div\\\n", 4);
#endif
}

TEST(CssAuditTest, HtmlVsXmlCaseSensitivityPerSpec)
{
    // Per docs/css.md: tag and attribute names are matched ASCII case-insensitively
    // in both HTML and XML, whereas attribute values (and .class/#id) are case-sensitive
    // unless 'i' flag is used.
    const char *markup = "<DIV id='Box1' class='Hero' DATA-KEY='Val'><SPAN id='s1'>hi</SPAN></DIV>";

    Document htmlDoc;
    ASSERT_TRUE(htmlDoc.parseMemory(markup));
    EXPECT_EQ(collectIds(htmlDoc.Find("div > span")), (std::vector<std::string>{"s1"}));
    EXPECT_EQ(collectIds(htmlDoc.Find("DIV[data-key='Val']")), (std::vector<std::string>{"Box1"}));
    EXPECT_TRUE(htmlDoc.Find("div[data-key='val']").empty());
    EXPECT_EQ(collectIds(htmlDoc.Find("div[data-key='val' i]")), (std::vector<std::string>{"Box1"}));
    EXPECT_TRUE(htmlDoc.Find(".hero").empty());
    EXPECT_TRUE(htmlDoc.Find("#box1").empty());

#ifdef LXQ_BACKEND_LIBXML2
    Document xmlDoc;
    ASSERT_TRUE(xmlDoc.parseXmlMemory(markup));
    EXPECT_EQ(collectIds(xmlDoc.Find("div > span")), (std::vector<std::string>{"s1"}));
    EXPECT_EQ(collectIds(xmlDoc.Find("DIV[data-key='Val']")), (std::vector<std::string>{"Box1"}));
    EXPECT_TRUE(xmlDoc.Find("div[data-key='val']").empty());
    EXPECT_EQ(collectIds(xmlDoc.Find("div[data-key='val' i]")), (std::vector<std::string>{"Box1"}));
    EXPECT_TRUE(xmlDoc.Find(".hero").empty());
    EXPECT_TRUE(xmlDoc.Find("#box1").empty());
#endif
}
} // namespace lxml2query

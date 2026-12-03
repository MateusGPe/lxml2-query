#include "E2ETestHelpers.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <string>

namespace
{

using namespace lxml2::e2e;

// ============================================================================
// Tier 5: White-Box Adversarial Hardening
// ============================================================================

TEST(XPathE2ETier5Test, RejectsOverlongXPathExpression)
{
    std::string huge(200000, ' ');
    huge += "1";
    expectParseError(huge);
}

TEST(XPathE2ETier5Test, EnforcesParserDepthGuardOnDeepNesting)
{
    std::string expr;
    for (int i = 0; i < 300; ++i)
        expr += "(";
    expr += "1";
    for (int i = 0; i < 300; ++i)
        expr += ")";
    expectParseError(expr);
}

TEST(XPathE2ETier5Test, EnforcesEvalOpLimitOnCartesianFlwor)
{
    Document doc = makeStubDoc();
    EXPECT_THROW(
        (void)doc.EvaluateXPath(
            "count(for $a in 1 to 500, $b in 1 to 500, $c in 1 to 500 return $a + $b + $c)"),
        lxml2::XPathException);
}

TEST(XPathE2ETier5Test, Re2PreventsReDoSCatastrophicBacktracking)
{
    const auto start = std::chrono::steady_clock::now();
    expectFalse("fn:matches('aaaaaaaaaaaaaaaaaaaaaaaaaaaa!', '^(a+)+$')");
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    EXPECT_LT(elapsedMs, 1000);
}

TEST(XPathE2ETier5Test, Re2RejectsInvalidPatternsAndFlags)
{
    expectXPathError("fn:matches('abc', '(unclosed')", "FORX0002");
    expectXPathError("fn:matches('abc', 'a', 'invalid')", "FORX0001");
    expectXPathError("fn:replace('abc', 'a*', 'x')", "FORX0003");
    expectXPathError("fn:tokenize('abc', 'a*')", "FORX0003");
    expectXPathError("fn:replace('abc', 'a', '$x')", "FORX0004");
}

TEST(XPathE2ETier5Test, FindXPathStrictlyRejectsAllNonElementItems)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<?pi x?><r a=\"1\" xmlns:p=\"urn:p\"><!--c-->text<el/></r>");
    expectFindXPathTypeError(doc, "/");
    expectFindXPathTypeError(doc, "/r/@a");
    expectFindXPathTypeError(doc, "/r/text()");
    expectFindXPathTypeError(doc, "/r/comment()");
    expectFindXPathTypeError(doc, "/processing-instruction(pi)");
    expectFindXPathTypeError(doc, "/r/namespace::p");
    expectFindXPathTypeError(doc, "1");
    expectFindXPathTypeError(doc, "map{'a': 1}");
    expectFindXPathTypeError(doc, "[1, 2]");
    expectFindXPathTypeError(doc, "function($x){ $x }");
    expectFindXPathTypeError(doc, "(/r/el, 42)");
}

TEST(XPathE2ETier5Test, ImmutableClosuresMapsAndArraysAreLeakFree)
{
    expectInteger(
        "let $make := function($n) { "
        "  let $m := map{'v': $n, 'arr': [$n, $n + 1]} "
        "  return function($k) { $m?v + $m?arr?2 + $k } "
        "} "
        "return $make(10)(5)",
        26);

    expectInteger(
        "fn:fold-left(1 to 50, map{}, function($m, $i){ map:put($m, string($i), [$i, $i * 2]) }) => map:size()",
        50);
}

TEST(XPathE2ETier5Test, CrossDocumentSortAndDeduplicateMaintainsStrictWeakOrder)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document d1 = parseXmlDoc("<r><a/><b/></r>");
    Document d2 = parseXmlDoc("<r><c/><d/></r>");
    Document d3 = parseHtmlDoc("<div><p/></div>");

    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(d1.getNativeDoc()));
    ctx.setVariable("d1", lxml2::xpath::XdmValue::fromNode(lxml2::xpath::NodeHandle::fromNativeDoc(d1.getNativeDoc())));
    ctx.setVariable("d2", lxml2::xpath::XdmValue::fromNode(lxml2::xpath::NodeHandle::fromNativeDoc(d2.getNativeDoc())));
    ctx.setVariable("d3", lxml2::xpath::XdmValue::fromNode(lxml2::xpath::NodeHandle::fromNativeDoc(d3.getNativeDoc())));

    expectInteger(
        d1,
        "count(($d1//* | $d2//* | $d3//body//* | $d1//* | $d2//* | $d3//body//*))",
        ctx,
        8);
}

} // namespace

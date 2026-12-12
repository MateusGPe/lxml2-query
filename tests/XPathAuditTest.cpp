#include <gtest/gtest.h>
#include "Document.h"
#include "Node.h"
#include "Exceptions.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathParser.h"
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace lxml2query
{
namespace
{
void expectXPathCode(Document &doc, const std::string &expr, const std::string &expectedCode)
{
    try
    {
        (void)doc.EvaluateXPath(expr);
        FAIL() << "Expected XPathException(" << expectedCode << ") for: " << expr;
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), expectedCode) << "Expr: " << expr << " | what: " << e.what();
    }
}

[[maybe_unused]] void expectXPathCodeWithCtx(Document &doc, const std::string &expr,
                                             const lxml2::xpath::XPathContext &ctx, const std::string &expectedCode)
{
    try
    {
        (void)doc.EvaluateXPath(expr, ctx);
        FAIL() << "Expected XPathException(" << expectedCode << ") for: " << expr;
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), expectedCode) << "Expr: " << expr << " | what: " << e.what();
    }
}

[[maybe_unused]] std::vector<std::string> collectNames(const lxml2::xpath::XdmValue &val)
{
    std::vector<std::string> names;
    for (std::size_t i = 0; i < val.size(); ++i)
    {
        names.push_back(val[i].asNode().nodeName());
    }
    return names;
}
} // namespace

TEST(XPathAuditTest, All13AxesAcrossAllNodeKindsAndEmptyContext)
{
#ifdef LXQ_BACKEND_LEXBOR
    GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#else
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(
        "<root xmlns:ns='urn:test'>"
        "<!--c1-->"
        "<a id='1'><b attr='v'>txt<?pi arg?></b></a>"
        "<c><d/></c>"
        "</root>"));

    // 1. Document root context (/)
    EXPECT_EQ(collectNames(doc.EvaluateXPath("child::*")), (std::vector<std::string>{"root"}));
    EXPECT_EQ(doc.EvaluateXPath("count(descendant::*)")[0].asAtomic().asInteger(), 5);
    EXPECT_TRUE(doc.EvaluateXPath("attribute::*").empty());
    EXPECT_TRUE(doc.EvaluateXPath("parent::node()").empty());
    EXPECT_TRUE(doc.EvaluateXPath("ancestor::node()").empty());
    EXPECT_TRUE(doc.EvaluateXPath("following::node()").empty());
    EXPECT_TRUE(doc.EvaluateXPath("preceding::node()").empty());
    EXPECT_TRUE(doc.EvaluateXPath("following-sibling::node()").empty());
    EXPECT_TRUE(doc.EvaluateXPath("preceding-sibling::node()").empty());
    EXPECT_TRUE(doc.EvaluateXPath("namespace::*").empty());
    EXPECT_EQ(doc.EvaluateXPath("count(self::document-node())")[0].asAtomic().asInteger(), 1);
    EXPECT_EQ(doc.EvaluateXPath("count(ancestor-or-self::node())")[0].asAtomic().asInteger(), 1);
    EXPECT_EQ(doc.EvaluateXPath("count(descendant-or-self::*)")[0].asAtomic().asInteger(), 5);

    // 2. Element context (<b>)
    auto bCtx = lxml2::xpath::XPathContext(doc.EvaluateXPath("//b")[0].asNode());
    EXPECT_EQ(collectNames(doc.EvaluateXPath("parent::*", bCtx)), (std::vector<std::string>{"a"}));
    EXPECT_EQ(collectNames(doc.EvaluateXPath("ancestor::*", bCtx)), (std::vector<std::string>{"root", "a"}));
    EXPECT_EQ(collectNames(doc.EvaluateXPath("ancestor-or-self::*", bCtx)), (std::vector<std::string>{"root", "a", "b"}));
    EXPECT_EQ(collectNames(doc.EvaluateXPath("attribute::*", bCtx)), (std::vector<std::string>{"attr"}));
    EXPECT_EQ(collectNames(doc.EvaluateXPath("following::*", bCtx)), (std::vector<std::string>{"c", "d"}));
    EXPECT_EQ(doc.EvaluateXPath("count(preceding::comment())", bCtx)[0].asAtomic().asInteger(), 1);
    EXPECT_GE(doc.EvaluateXPath("count(namespace::*)", bCtx)[0].asAtomic().asInteger(), 1);

    // 3. Attribute context (@attr)
    auto attrCtx = lxml2::xpath::XPathContext(doc.EvaluateXPath("//b/@attr")[0].asNode());
    EXPECT_EQ(collectNames(doc.EvaluateXPath("parent::*", attrCtx)), (std::vector<std::string>{"b"}));
    EXPECT_EQ(collectNames(doc.EvaluateXPath("ancestor::*", attrCtx)), (std::vector<std::string>{"root", "a", "b"}));
    EXPECT_TRUE(doc.EvaluateXPath("child::node()", attrCtx).empty());
    EXPECT_TRUE(doc.EvaluateXPath("following-sibling::node()", attrCtx).empty());
    EXPECT_TRUE(doc.EvaluateXPath("preceding-sibling::node()", attrCtx).empty());
    EXPECT_EQ(doc.EvaluateXPath("string(self::attribute())", attrCtx).stringValue(), "v");

    // 4. Text, Comment, PI context nodes
    auto textCtx = lxml2::xpath::XPathContext(doc.EvaluateXPath("//b/text()")[0].asNode());
    EXPECT_EQ(doc.EvaluateXPath("string(self::text())", textCtx).stringValue(), "txt");
    EXPECT_EQ(collectNames(doc.EvaluateXPath("following-sibling::processing-instruction()", textCtx)),
              (std::vector<std::string>{"pi"}));

    auto piCtx = lxml2::xpath::XPathContext(doc.EvaluateXPath("//b/processing-instruction(pi)")[0].asNode());
    EXPECT_EQ(doc.EvaluateXPath("string(self::processing-instruction())", piCtx).stringValue(), "arg");
    EXPECT_EQ(doc.EvaluateXPath("string(preceding-sibling::text())", piCtx).stringValue(), "txt");
    EXPECT_EQ(collectNames(doc.EvaluateXPath("following::*", piCtx)), (std::vector<std::string>{"c", "d"}));

    auto commentCtx = lxml2::xpath::XPathContext(doc.EvaluateXPath("/root/comment()")[0].asNode());
    EXPECT_EQ(doc.EvaluateXPath("string(self::comment())", commentCtx).stringValue(), "c1");
    EXPECT_EQ(collectNames(doc.EvaluateXPath("following-sibling::*", commentCtx)), (std::vector<std::string>{"a", "c"}));

    // 5. Empty context item -> XPDY0002 on context-dependent expressions
    lxml2::xpath::XPathContext emptyCtx;
    expectXPathCodeWithCtx(doc, ".", emptyCtx, "XPDY0002");
    expectXPathCodeWithCtx(doc, "child::a", emptyCtx, "XPDY0002");
#endif
}

TEST(XPathAuditTest, ArithmeticComparisonsNodeOrderAndErrorCodes)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root><n v='10'></n><n v='20'></n><n v='30'></n></root>"));

    // Arithmetic precedence & operators
    EXPECT_EQ(doc.EvaluateXPath("2 + 3 * 4 - 10 idiv 3 + 7 mod 4")[0].asAtomic().asInteger(), 14);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("7 div 2")[0].asAtomic().asDouble(), 3.5);

    // Division by zero -> FOAR0001 for integer/decimal, +INF for IEEE-754 double
    expectXPathCode(doc, "1 div 0", "FOAR0001");
    expectXPathCode(doc, "1 idiv 0", "FOAR0001");
    expectXPathCode(doc, "1 mod 0", "FOAR0001");
    expectXPathCode(doc, "1.5 div 0.0", "FOAR0001");
    EXPECT_TRUE(std::isinf(doc.EvaluateXPath("1.5 div 0.0e0")[0].asAtomic().asDouble()));

    // Numeric overflow -> FOAR0002 (exceeding BigInt::kMaxLimbs = 48 limbs ~ 432 digits)
    expectXPathCode(
        doc,
        "let $big := 1000000000000000000 * 1000000000000000000 "
        "return fold-left(1 to 15, $big, function($acc, $i) { $acc * $big })",
        "FOAR0002");

    // Value comparisons (eq/ne/lt/le/gt/ge) vs General comparisons (=, !=, <, <=, >, >=)
    EXPECT_TRUE(doc.EvaluateXPath("(1, 2, 3) = 2").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("(1, 2, 3) != 2").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("(1, 5) < (2, 4)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("(1, 2) <= (1, 0)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("(3, 1) >= (2, 5)").effectiveBooleanValue());
    expectXPathCode(doc, "(1, 2) eq 1", "XPTY0004");
    EXPECT_TRUE(doc.EvaluateXPath("() eq 1").empty());
    EXPECT_FALSE(doc.EvaluateXPath("() = 1").effectiveBooleanValue());

    // UntypedAtomic promotion: general comparison casts to numeric, value comparison casts to xs:string (XPTY0004 vs integer)
    EXPECT_TRUE(doc.EvaluateXPath("//n[1]/@v = 10").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("//n[2]/@v gt '15'").effectiveBooleanValue());
    expectXPathCode(doc, "//n[2]/@v gt 15", "XPTY0004");

    // Node comparisons: is, <<, >> (same doc + cross-doc determinism)
    EXPECT_TRUE(doc.EvaluateXPath("//n[1] is //n[@v='10']").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("//n[1] is //n[2]").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("//n[1] << //n[2]").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("//n[3] >> //n[1]").effectiveBooleanValue());

    Document doc2;
    ASSERT_TRUE(doc2.parseMemory("<other><x></x></other>"));
    lxml2::xpath::XPathContext crossCtx(doc.EvaluateXPath("//n[1]")[0].asNode());
    crossCtx.setVariable("otherNode", doc2.EvaluateXPath("//x"));
    bool ltCross = doc.EvaluateXPath(". << $otherNode", crossCtx).effectiveBooleanValue();
    bool gtCross = doc.EvaluateXPath(". >> $otherNode", crossCtx).effectiveBooleanValue();
    EXPECT_NE(ltCross, gtCross);
    EXPECT_FALSE(doc.EvaluateXPath(". is $otherNode", crossCtx).effectiveBooleanValue());

    // Set operations: union/|, intersect, except
    EXPECT_EQ(doc.EvaluateXPath("count(//n[@v='10'] | //n[@v='20'])")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("count(//n intersect //n[@v='20'])")[0].asAtomic().asInteger(), 1);
    EXPECT_EQ(doc.EvaluateXPath("count(//n except //n[@v='20'])")[0].asAtomic().asInteger(), 2);
}

TEST(XPathAuditTest, XPath31OperatorsFlworTryCatchAndSequenceTypes)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // to, ||, =>, !, ? lookup, map{}, array{}/[]
    EXPECT_EQ(doc.EvaluateXPath("string-join((1 to 4) ! string(. * 2), ',')").stringValue(), "2,4,6,8");
    EXPECT_EQ(doc.EvaluateXPath("('hi' || ' ' || 'there') => upper-case()").stringValue(), "HI THERE");
    EXPECT_EQ(doc.EvaluateXPath("map{'a': [10, 20], 'b': 30}?a?2")[0].asAtomic().asInteger(), 20);
    EXPECT_EQ(doc.EvaluateXPath("count(map{'a': 1, 'b': 2}?*)")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("array{ 1 to 3 }?3")[0].asAtomic().asInteger(), 3);

    // FLWOR + quantifiers
    EXPECT_EQ(
        doc.EvaluateXPath("sum(for $i at $p in (10, 20, 30) let $v := $i + $p where $v gt 15 return $v)")[0]
            .asAtomic()
            .asInteger(),
        55);
    EXPECT_TRUE(doc.EvaluateXPath("some $x in (1, 4, 9) satisfies $x eq 4").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("every $x in (1, 4, 9) satisfies $x lt 9").effectiveBooleanValue());

    // try / catch with $err:code and $err:description
    EXPECT_EQ(
        doc.EvaluateXPath("try { 1 div 0 } catch err:FOAR0001 { local-name-from-QName($err:code) }").stringValue(),
        "FOAR0001");
    EXPECT_FALSE(
        doc.EvaluateXPath("try { 1 div 0 } catch * { $err:description }").stringValue().empty());

    // Inline functions & partial application (?)
    EXPECT_EQ(
        doc.EvaluateXPath("let $add := function($a, $b) { $a + $b }, $inc := $add(?, 1) return $inc(41)")[0]
            .asAtomic()
            .asInteger(),
        42);

    // instance of / treat as / cast as / castable as
    EXPECT_TRUE(doc.EvaluateXPath("42 instance of xs:integer").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("() instance of empty-sequence()").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("42 castable as xs:double").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("'nope' castable as xs:integer").effectiveBooleanValue());
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("('42' cast as xs:double) treat as xs:double")[0].asAtomic().asDouble(), 42.0);
    expectXPathCode(doc, "'abc' treat as xs:integer", "XPDY0050");
    expectXPathCode(doc, "'abc' cast as xs:integer", "FORG0001");
}

TEST(XPathAuditTest, BuiltinsBoundaryInputsIEEE754RegexJsonUnicode)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // Empty sequence () boundaries
    EXPECT_TRUE(doc.EvaluateXPath("empty(())").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("exists(())").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("head(())").empty());
    EXPECT_TRUE(doc.EvaluateXPath("tail(())").empty());
    EXPECT_TRUE(doc.EvaluateXPath("reverse(())").empty());
    EXPECT_EQ(doc.EvaluateXPath("sum(())")[0].asAtomic().asInteger(), 0);
    EXPECT_EQ(doc.EvaluateXPath("sum((), 99)")[0].asAtomic().asInteger(), 99);
    EXPECT_TRUE(doc.EvaluateXPath("avg(())").empty());
    EXPECT_TRUE(doc.EvaluateXPath("min(())").empty());
    EXPECT_TRUE(doc.EvaluateXPath("max(())").empty());

    // IEEE-754 specials: NaN, INF, -INF, -0.0
    EXPECT_TRUE(std::isnan(doc.EvaluateXPath("math:sqrt(-1)")[0].asAtomic().asDouble()));
    EXPECT_TRUE(std::isnan(doc.EvaluateXPath("math:acos(2)")[0].asAtomic().asDouble()));
    EXPECT_TRUE(std::isinf(doc.EvaluateXPath("math:log(0)")[0].asAtomic().asDouble()));
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("math:exp(0)")[0].asAtomic().asDouble(), 1.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("math:sin(0)")[0].asAtomic().asDouble(), 0.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("math:cos(0)")[0].asAtomic().asDouble(), 1.0);
    EXPECT_TRUE(std::isnan(doc.EvaluateXPath("abs(xs:double('NaN'))")[0].asAtomic().asDouble()));
    EXPECT_TRUE(std::signbit(doc.EvaluateXPath("xs:double('-0.0')")[0].asAtomic().asDouble()));

    // RE2 regex error codes: FORX0001 (bad flag), FORX0002 (bad pattern/backref), FORX0003 (zero-length match)
    expectXPathCode(doc, "matches('abc', 'a', 'g')", "FORX0001");
    expectXPathCode(doc, "matches('abc', '(a)\\1')", "FORX0002");
    expectXPathCode(doc, "tokenize('abc', 'a*')", "FORX0003");
    expectXPathCode(doc, "replace('abc', 'a*', 'x')", "FORX0003");

    // JSON error codes: FOJS0001 (invalid JSON), FOJS0003 (duplicate key), FOJS0005 (bad option)
    expectXPathCode(doc, "parse-json('[1, 2,')", "FOJS0001");
    expectXPathCode(doc, "parse-json('{\"k\":1,\"k\":2}')", "FOJS0003");
    expectXPathCode(doc, "parse-json('{}', map{'duplicates':'invalid'})", "FOJS0005");

    // utf8proc Unicode normalization forms + FOCH0003
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('e\xCC\x81', 'NFC')").stringValue(), "\xC3\xA9");
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('\xC3\xA9', 'NFD')").stringValue(), "e\xCC\x81");
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('\xEF\xAC\x81', 'NFKC')").stringValue(), "fi");
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('\xEF\xAC\x81', 'NFKD')").stringValue(), "fi");
    expectXPathCode(doc, "normalize-unicode('abc', 'BADFORM')", "FOCH0003");

    // UnicodeCaseFold collation methods
    const char *uniCi = "http://www.w3.org/2010/09/qt-fots-catalog/collation/caseblind";
    EXPECT_TRUE(doc.EvaluateXPath(std::string("starts-with('Café', 'CAF', '") + uniCi + "')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath(std::string("ends-with('Café', 'FÉ', '") + uniCi + "')").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath(std::string("substring-before('Straße-end', '-END', '") + uniCi + "')").stringValue(), "Straße");
    EXPECT_EQ(doc.EvaluateXPath(std::string("substring-after('Straße-end', 'STRASSE-', '") + uniCi + "')").stringValue(), "end");
}
} // namespace lxml2query

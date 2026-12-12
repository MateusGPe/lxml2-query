#include <gtest/gtest.h>
#include <cmath>
#include "Document.h"
#include "Node.h"
#include "xpath/XPathParser.h"
#include "xpath/XPathCollation.h"
#include "xpath/XPathContext.h"

using namespace lxml2::xpath;

namespace
{

const char *BOOKS_XML = R"(
<catalog xmlns:bk="http://example.com/books">
  <bk:book id="1" price="10">
    <title>XPath 3.1</title>
    <author>Alice</author>
  </bk:book>
  <bk:book id="2" price="25">
    <title>C++17</title>
    <author>Bob</author>
  </bk:book>
  <magazine id="3">Weekly</magazine>
</catalog>
)";

} // namespace

#ifdef LXQ_BACKEND_LEXBOR
#define SKIP_IF_LEXBOR() GTEST_SKIP() << "XML-only test skipped on lexbor backend"
#else
#define SKIP_IF_LEXBOR() ((void)0)
#endif

TEST(XPathEvaluateTest, DocumentAndNodeFindXPath)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    auto books = doc.FindXPath("//bk:book");
    ASSERT_EQ(books.size(), 2u);
    EXPECT_EQ(books[0]->Attribute("id"), "1");
    EXPECT_EQ(books[1]->Attribute("id"), "2");

    // Scoped on Node
    auto title = books[1]->FindXPath("title");
    ASSERT_EQ(title.size(), 1u);
    EXPECT_EQ(title[0]->Text(), "C++17");

    // Strict FindXPath throws XPathTypeException on non-element results
    EXPECT_THROW((void)doc.FindXPath("//bk:book/@id"), lxml2::XPathTypeException);
    EXPECT_THROW((void)doc.FindXPath("1 + 2"), lxml2::XPathTypeException);
}

TEST(XPathEvaluateTest, ArithmeticComparisonsAndLogic)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    EXPECT_EQ(doc.EvaluateXPath("1 + 2 * 3").atomize()[0].asInteger(), 7);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("5 div 2").atomize()[0].asDouble(), 2.5);
    EXPECT_EQ(doc.EvaluateXPath("5 idiv 2").atomize()[0].asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("7 mod 3").atomize()[0].asInteger(), 1);
    EXPECT_EQ(doc.EvaluateXPath("--5").atomize()[0].asInteger(), 5);

    // Untyped attribute vs integer comparison
    auto cheap = doc.FindXPath("//bk:book[@price < 20]");
    ASSERT_EQ(cheap.size(), 1u);
    EXPECT_EQ(cheap[0]->Attribute("id"), "1");

    // Value vs general comparison
    EXPECT_TRUE(doc.EvaluateXPath("(1, 2) = 2").effectiveBooleanValue());
    EXPECT_THROW((void)doc.EvaluateXPath("(1, 2) eq 2"), lxml2::XPathTypeException);
    EXPECT_TRUE(doc.EvaluateXPath("'a' || '-' || 'b'").stringValue() == "a-b");
}

TEST(XPathEvaluateTest, FlworIfQuantifiedMapsArraysClosures)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    // for + let + if
    auto res = doc.EvaluateXPath("for $b in //bk:book let $p := xs:integer($b/@price) return if ($p > 15) then $b/title/string() else ()");
    ASSERT_EQ(res.size(), 1u);
    EXPECT_EQ(res[0].stringValue(), "C++17");

    // some / every
    EXPECT_TRUE(doc.EvaluateXPath("some $x in (1, 2, 3) satisfies $x = 2").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("every $x in (1, 2, 3) satisfies $x > 1").effectiveBooleanValue());

    // map & array & lookup
    EXPECT_EQ(doc.EvaluateXPath("map { 'k': [10, 20, 30] }?k?2").atomize()[0].asInteger(), 20);
    EXPECT_EQ(doc.EvaluateXPath("array { 1 to 4 }?3").atomize()[0].asInteger(), 3);

    // inline function closure
    auto fnRes = doc.EvaluateXPath("let $inc := function($x) { $x + 1 } return $inc(41)");
    ASSERT_EQ(fnRes.size(), 1u);
    EXPECT_EQ(fnRes[0].asAtomic().asInteger(), 42);

    // simple map (!) and range (to)
    auto mapped = doc.EvaluateXPath("(1 to 3) ! (. * 10)");
    ASSERT_EQ(mapped.size(), 3u);
    EXPECT_EQ(mapped[2].asAtomic().asInteger(), 30);
}

TEST(XPathEvaluateTest, PredicatesAndSetOperators)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    auto secondBook = doc.FindXPath("//bk:book[2]");
    ASSERT_EQ(secondBook.size(), 1u);
    EXPECT_EQ(secondBook[0]->Attribute("id"), "2");

    auto unionRes = doc.FindXPath("//bk:book[@id='1'] | //magazine");
    ASSERT_EQ(unionRes.size(), 2u);
    EXPECT_EQ(unionRes[0]->Attribute("id"), "1");
    EXPECT_EQ(unionRes[1]->Attribute("id"), "3");

    auto exceptRes = doc.FindXPath("//bk:book except //bk:book[@id='1']");
    ASSERT_EQ(exceptRes.size(), 1u);
    EXPECT_EQ(exceptRes[0]->Attribute("id"), "2");

    // Node identity & order
    EXPECT_TRUE(doc.EvaluateXPath("//bk:book[1] << //magazine").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("//bk:book[1] is //bk:book[@id='1']").effectiveBooleanValue());
}

TEST(XPathEvaluateTest, HtmlDocumentCaseInsensitivity)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<html><body><DIV class='box'><P>Hi</P></DIV></body></html>"));
    auto p = doc.FindXPath("//div[@class='box']/p");
    ASSERT_EQ(p.size(), 1u);
    EXPECT_EQ(p[0]->Text(), "Hi");
}

TEST(XPathEvaluateTest, M4TryCatchAndErrorBindings)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    auto r1 = doc.EvaluateXPath("try { 1 idiv 0 } catch err:FOAR0001 { 'div-zero' }");
    ASSERT_EQ(r1.size(), 1u);
    EXPECT_EQ(r1.stringValue(), "div-zero");

    auto r2 = doc.EvaluateXPath("try { 1 idiv 0 } catch * { string($err:code) }");
    ASSERT_EQ(r2.size(), 1u);
    EXPECT_EQ(r2.stringValue(), "err:FOAR0001");

    // Multiple catch clauses & '|' error list
    auto r3 = doc.EvaluateXPath("try { (1, 2) eq 2 } catch err:FOAR0001 { 'arith' } catch err:XPTY0004 | err:XPDY0002 { 'type-or-dyn' }");
    ASSERT_EQ(r3.size(), 1u);
    EXPECT_EQ(r3.stringValue(), "type-or-dyn");
}

TEST(XPathEvaluateTest, M4FlworWhereAtAndPlaceholders)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    auto res = doc.EvaluateXPath(
        "for $b at $i in //bk:book "
        "let $p := xs:integer($b/@price) "
        "where $p > 15 "
        "return $i || ':' || $b/title");
    ASSERT_EQ(res.size(), 1u);
    EXPECT_EQ(res.stringValue(), "2:C++17");

    // Partial function application (?)
    auto pf1 = doc.EvaluateXPath("let $f := substring('abcdef', ?, 2) return $f(3)");
    ASSERT_EQ(pf1.size(), 1u);
    EXPECT_EQ(pf1.stringValue(), "cd");

    auto pf2 = doc.EvaluateXPath("let $add := function($a, $b) { $a + $b }, $inc := $add(?, 1) return $inc(41)");
    ASSERT_EQ(pf2.size(), 1u);
    EXPECT_EQ(pf2[0].asAtomic().asInteger(), 42);

    // Unary lookup (?)
    auto ul = doc.EvaluateXPath("map { 'x': 99 } ! ?x");
    ASSERT_EQ(ul.size(), 1u);
    EXPECT_EQ(ul[0].asAtomic().asInteger(), 99);

    // Dynamic arrow
    auto da = doc.EvaluateXPath("let $dbl := function($x) { $x * 2 } return 21 => $dbl()");
    ASSERT_EQ(da.size(), 1u);
    EXPECT_EQ(da[0].asAtomic().asInteger(), 42);
}

TEST(XPathEvaluateTest, M4NumericPrecisionUntypedAndClosures)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    // FOAR0001 for integer/decimal div 0, IEEE-754 for double div 0
    EXPECT_THROW((void)doc.EvaluateXPath("1 div 0"), lxml2::XPathException);
    EXPECT_THROW((void)doc.EvaluateXPath("1.5 div 0.0"), lxml2::XPathException);
    EXPECT_TRUE(std::isinf(doc.EvaluateXPath("1e0 div 0e0")[0].asAtomic().asDouble()));

    // Integer div returns decimal
    auto divRes = doc.EvaluateXPath("5 div 2");
    EXPECT_EQ(divRes[0].asAtomic().type(), AtomicType::Decimal);
    EXPECT_DOUBLE_EQ(divRes[0].asAtomic().asDouble(), 2.5);

    // Decimal arithmetic preserves Decimal
    auto decRes = doc.EvaluateXPath("1.5 + 2.25");
    EXPECT_EQ(decRes[0].asAtomic().type(), AtomicType::Decimal);
    EXPECT_DOUBLE_EQ(decRes[0].asAtomic().asDouble(), 3.75);

    // UntypedAtomic in general (=) vs value (eq) comparison
    EXPECT_TRUE(doc.EvaluateXPath("//bk:book[1]/@id = 1").effectiveBooleanValue());
    EXPECT_THROW((void)doc.EvaluateXPath("//bk:book[1]/@id eq 1"), lxml2::XPathTypeException);
    EXPECT_THROW((void)doc.EvaluateXPath("'1' = 1"), lxml2::XPathTypeException);

    // Closure clears defining focus (XPDY0002 if '.' used inside closure without focus)
    EXPECT_THROW((void)doc.EvaluateXPath("let $f := function() { . } return $f()"), lxml2::XPathException);
}

TEST(XPathEvaluateTest, M4ReverseAxisPredicatesAndTypeOps)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(BOOKS_XML));

    // Reverse axis predicate: ancestor::*[1] is closest parent, (ancestor::*)[1] is document-first
    auto closest = doc.FindXPath("//bk:book[1]/title/ancestor::*[1]");
    ASSERT_EQ(closest.size(), 1u);
    EXPECT_EQ(closest[0]->TagName(), "book");

    auto docFirst = doc.FindXPath("(//bk:book[1]/title/ancestor::*)[1]");
    ASSERT_EQ(docFirst.size(), 1u);
    EXPECT_EQ(docFirst[0]->TagName(), "catalog");

    // Node comparisons with empty sequence return ()
    EXPECT_TRUE(doc.EvaluateXPath("() is //bk:book[1]").empty());
    EXPECT_TRUE(doc.EvaluateXPath("//bk:book[1] << ()").empty());

    // instance of / treat as / cast as / castable as
    EXPECT_TRUE(doc.EvaluateXPath("map {'a': 1} instance of map(xs:string, xs:integer)").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("map {'a': 'x'} instance of map(xs:string, xs:integer)").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath("(42 treat as xs:integer) + 1")[0].asAtomic().asInteger(), 43);
    EXPECT_THROW((void)doc.EvaluateXPath("'abc' treat as xs:integer"), lxml2::XPathTypeException);
    EXPECT_TRUE(doc.EvaluateXPath("'123' castable as xs:integer").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("'abc' castable as xs:integer").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath("'123' cast as xs:integer")[0].asAtomic().asInteger(), 123);
}

TEST(XPathEvaluateTest, M4CollationSupport)
{
    auto cp = XPathCollation::fromUri(XPathCollation::CODEPOINT_URI);
    EXPECT_LT(cp.compare("A", "a"), 0);
    EXPECT_FALSE(cp.contains("Hello", "ELL"));

    auto htmlCi = XPathCollation::fromUri(XPathCollation::HTML_ASCII_CI_URI);
    EXPECT_EQ(htmlCi.compare("Hello", "hello"), 0);
    EXPECT_TRUE(htmlCi.contains("Hello World", "WORLD"));
    EXPECT_TRUE(htmlCi.startsWith("Hello", "hel"));
    EXPECT_TRUE(htmlCi.endsWith("Hello", "LLO"));
    EXPECT_EQ(htmlCi.substringBefore("foo-BAR-baz", "-bar-"), "foo");
    EXPECT_EQ(htmlCi.substringAfter("foo-BAR-baz", "-bar-"), "baz");

    auto uniCi = XPathCollation::fromUri(XPathCollation::UNICODE_CASEFOLD_URI);
    EXPECT_EQ(uniCi.compare("STRASSE", "straße"), 0);
    EXPECT_TRUE(uniCi.contains("Café", "CAFÉ"));

    // UCA with fallback=yes falls back to codepoint; unknown / UCA without fallback throws FOCH0002
    auto ucaFallback = XPathCollation::fromUri("http://www.w3.org/2013/collation/UCA?lang=en;fallback=yes");
    EXPECT_LT(ucaFallback.compare("A", "a"), 0);
    for (const char *badCol : {
             "http://www.w3.org/2013/collation/UCA?lang=en",
             "http://example.com/unknown-collation"})
    {
        try
        {
            (void)XPathCollation::fromUri(badCol);
            FAIL() << "Expected FOCH0002 for: " << badCol;
        }
        catch (const lxml2::XPathException &e)
        {
            EXPECT_EQ(e.code(), "FOCH0002") << badCol;
        }
    }
}

TEST(XPathEvaluateTest, IEEE754SpecialsAndTemporalEdgeCases)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // IEEE-754 specials: NaN, +INF, -INF, -0.0
    EXPECT_TRUE(std::isnan(doc.EvaluateXPath("xs:double('NaN') + 1")[0].asAtomic().asDouble()));
    EXPECT_FALSE(doc.EvaluateXPath("xs:double('NaN') eq xs:double('NaN')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("xs:double('NaN') ne xs:double('NaN')").effectiveBooleanValue());
    EXPECT_TRUE(std::isinf(doc.EvaluateXPath("xs:double('INF') + 1")[0].asAtomic().asDouble()));
    EXPECT_TRUE(std::isnan(doc.EvaluateXPath("xs:double('INF') + xs:double('-INF')")[0].asAtomic().asDouble()));
    EXPECT_EQ(doc.EvaluateXPath("string(xs:double('-0'))").stringValue(), "0");
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("round(2.5)")[0].asAtomic().asDouble(), 3.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("round(-2.5)")[0].asAtomic().asDouble(), -2.0);

    // Temporal types, leap years, timezones, and durations
    EXPECT_TRUE(doc.EvaluateXPath("xs:date('2024-02-29') gt xs:date('2024-02-28')").effectiveBooleanValue());
    try
    {
        (void)doc.EvaluateXPath("xs:date('2023-02-29')");
        FAIL() << "Expected FORG0001 for invalid leap day";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FORG0001");
    }
    EXPECT_TRUE(doc.EvaluateXPath("xs:time('14:30:05Z') lt xs:time('15:00:00Z')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("xs:dateTime('2024-05-01T08:45:00+02:00') eq xs:dateTime('2024-05-01T06:45:00Z')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("xs:dayTimeDuration('P3DT4H') gt xs:dayTimeDuration('P3D')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("xs:date('2024-01-01') + xs:yearMonthDuration('P1M') eq xs:date('2024-02-01')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("xs:date('2024-03-01') - xs:date('2024-02-29') eq xs:dayTimeDuration('P1D')").effectiveBooleanValue());
}

TEST(XPathEvaluateTest, SequenceTypeKindTestsAndFunctionSubtypes)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<?pi val?><root attr='v'><!--c-->hello<el/></root>"));

    EXPECT_TRUE(doc.EvaluateXPath("/ instance of document-node()").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("/ instance of document-node(element(root))").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("/ instance of document-node(element(other))").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("/root instance of element(root)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("/root/@attr instance of attribute(attr)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("/root/text() instance of text()").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("/root/comment() instance of comment()").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("/processing-instruction(pi) instance of processing-instruction(pi)").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("/processing-instruction(pi) instance of processing-instruction(other)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("map {'a': 1} instance of map(*)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("[1, 2] instance of array(*)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("fn:abs#1 instance of function(*)").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("(1, 2) instance of xs:integer+").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("(1, 2) instance of xs:integer?").effectiveBooleanValue());
}

TEST(XPathEvaluateTest, NestedEnvVariableShadowing)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    auto res = doc.EvaluateXPath(
        "let $x := 10 "
        "return (let $x := 20 return $x) + $x");
    ASSERT_EQ(res.size(), 1u);
    EXPECT_EQ(res[0].asAtomic().asInteger(), 30);
}

TEST(XPathEvaluateTest, DescendantAndSimpleAttrPredicateFastPath)
{
	Document htmlDoc;
	ASSERT_TRUE(htmlDoc.parseMemory(
	    "<section>"
	    "<article class='card' data-id='1'><h2 class='title'>One</h2><p class='empty' data-empty=''></p></article>"
	    "<article class='other' data-id='2'><h2 class='title'>Two</h2></article>"
	    "<article class='card' data-id='3' data-active='yes'><h2 class='title'>Three</h2></article>"
	    "</section>"));

	EXPECT_EQ(htmlDoc.FindXPath("//article[@class='card']//h2[@class='title']").size(), 2u);
	EXPECT_EQ(htmlDoc.EvaluateXPath("count(//article[@class='card']//h2[@class='title']/text())").stringValue(), "2");
	EXPECT_EQ(htmlDoc.FindXPath("//article[@data-active]").size(), 1u);
	EXPECT_EQ(htmlDoc.FindXPath("//article[@class='card'][@data-active='yes']").size(), 1u);
	EXPECT_EQ(htmlDoc.FindXPath("//p[@data-empty='']").size(), 1u);
	EXPECT_EQ(htmlDoc.FindXPath("//article[@class='missing']").size(), 0u);
	// Mixed positional + attribute predicates
	auto firstCard = htmlDoc.FindXPath("//article[@class='card'][1]/h2");
	ASSERT_EQ(firstCard.size(), 1u);
	EXPECT_EQ(firstCard[0]->Text(), "One");
	auto secondCard = htmlDoc.FindXPath("//article[@class='card'][2]/h2");
	ASSERT_EQ(secondCard.size(), 1u);
	EXPECT_EQ(secondCard[0]->Text(), "Three");

	// XML case sensitivity & namespaced attributes (when backend supports XML parsing)
	Document xmlTestDoc;
	if (xmlTestDoc.parseXmlMemory("<root xmlns:ns='urn:test'>"
	                              "<Item Code='A' ns:tag='x'/><Item code='A'/>"
	                              "</root>"))
	{
		EXPECT_EQ(xmlTestDoc.FindXPath("//Item[@Code='A']").size(), 1u);
		EXPECT_EQ(xmlTestDoc.FindXPath("//item[@Code='A']").size(), 0u);
		EXPECT_EQ(xmlTestDoc.FindXPath("//Item[@ns:tag='x']").size(), 1u);
	}
}

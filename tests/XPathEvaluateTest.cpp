#include <gtest/gtest.h>
#include "Document.h"
#include "Node.h"
#include "xpath/XPathParser.h"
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

TEST(XPathEvaluateTest, DocumentAndNodeFindXPath)
{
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

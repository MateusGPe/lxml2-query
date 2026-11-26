#include <gtest/gtest.h>
#include "Document.h"

using namespace lxml2::xpath;

TEST(XPathFunctionsTest, StringFunctions)
{
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<root><item>  Hello   World  </item></root>"));

    EXPECT_EQ(doc.EvaluateXPath("concat('a', 'b', 1)").stringValue(), "ab1");
    EXPECT_EQ(doc.EvaluateXPath("string-join(('a', 'b', 'c'), '-')").stringValue(), "a-b-c");
    EXPECT_EQ(doc.EvaluateXPath("normalize-space(//item)").stringValue(), "Hello World");
    EXPECT_EQ(doc.EvaluateXPath("upper-case('abc')").stringValue(), "ABC");
    EXPECT_EQ(doc.EvaluateXPath("lower-case('ABC')").stringValue(), "abc");
    EXPECT_EQ(doc.EvaluateXPath("substring('12345', 2, 3)").stringValue(), "234");
    EXPECT_EQ(doc.EvaluateXPath("string-length('hello')").atomize()[0].asInteger(), 5);
    EXPECT_TRUE(doc.EvaluateXPath("contains('foobar', 'oba')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("starts-with('foobar', 'foo')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("ends-with('foobar', 'bar')").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath("substring-before('a:b', ':')").stringValue(), "a");
    EXPECT_EQ(doc.EvaluateXPath("substring-after('a:b', ':')").stringValue(), "b");
    EXPECT_EQ(doc.EvaluateXPath("translate('bar', 'abc', 'ABC')").stringValue(), "BAr");
    EXPECT_TRUE(doc.EvaluateXPath("matches('abc123', '[a-z]+[0-9]+')").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath("replace('a-b-c', '-', '_')").stringValue(), "a_b_c");

    auto toks = doc.EvaluateXPath("tokenize('a,b,c', ',')");
    ASSERT_EQ(toks.size(), 3u);
    EXPECT_EQ(toks[1].stringValue(), "b");
}

TEST(XPathFunctionsTest, NumericAndAggregateFunctions)
{
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<nums><n>10</n><n>20</n><n>30</n></nums>"));

    EXPECT_EQ(doc.EvaluateXPath("count(//n)").atomize()[0].asInteger(), 3);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("sum(//n)").atomize()[0].asDouble(), 60.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("avg(//n)").atomize()[0].asDouble(), 20.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("min(//n)").atomize()[0].asDouble(), 10.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("max(//n)").atomize()[0].asDouble(), 30.0);
    EXPECT_EQ(doc.EvaluateXPath("abs(-5)").atomize()[0].asInteger(), 5);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("ceiling(1.2)").atomize()[0].asDouble(), 2.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("floor(1.8)").atomize()[0].asDouble(), 1.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("round(2.5)").atomize()[0].asDouble(), 3.0);
}

TEST(XPathFunctionsTest, SequenceMapArrayAndHigherOrderFunctions)
{
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<root><a/><b/><c/></root>"));

    EXPECT_TRUE(doc.EvaluateXPath("empty(())").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("exists((1, 2))").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath("head((10, 20, 30))").atomize()[0].asInteger(), 10);
    EXPECT_EQ(doc.EvaluateXPath("count(tail((10, 20, 30)))").atomize()[0].asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("reverse((1, 2, 3))[1]").atomize()[0].asInteger(), 3);
    EXPECT_EQ(doc.EvaluateXPath("count(distinct-values((1, 2, 2, 3, 1)))").atomize()[0].asInteger(), 3);

    // Higher-order
    auto mapped = doc.EvaluateXPath("for-each((1, 2, 3), function($x) { $x * 2 })");
    ASSERT_EQ(mapped.size(), 3u);
    EXPECT_EQ(mapped[2].asAtomic().asInteger(), 6);

    auto filtered = doc.EvaluateXPath("filter((1, 2, 3, 4), function($x) { $x mod 2 = 0 })");
    ASSERT_EQ(filtered.size(), 2u);
    EXPECT_EQ(filtered[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(filtered[1].asAtomic().asInteger(), 4);

    auto folded = doc.EvaluateXPath("fold-left((1, 2, 3, 4), 0, function($acc, $x) { $acc + $x })");
    EXPECT_EQ(folded.atomize()[0].asInteger(), 10);

    // map:* and array:*
    EXPECT_EQ(doc.EvaluateXPath("map:size(map{'a':1, 'b':2})").atomize()[0].asInteger(), 2);
    EXPECT_TRUE(doc.EvaluateXPath("map:contains(map{'a':1}, 'a')").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath("map:get(map:put(map{'a':1}, 'b', 9), 'b')").atomize()[0].asInteger(), 9);
    EXPECT_EQ(doc.EvaluateXPath("array:size([10, 20, 30])").atomize()[0].asInteger(), 3);
    EXPECT_EQ(doc.EvaluateXPath("array:get([10, 20, 30], 2)").atomize()[0].asInteger(), 20);
    EXPECT_EQ(doc.EvaluateXPath("count(array:flatten([[1, 2], 3]))").atomize()[0].asInteger(), 3);
}

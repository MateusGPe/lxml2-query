#include <gtest/gtest.h>
#include <cmath>
#include "Document.h"

using namespace lxml2::xpath;

TEST(XPathFunctionsTest, StringFunctions)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root><item>  Hello   World  </item></root>"));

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
    ASSERT_TRUE(doc.parseMemory("<nums><n>10</n><n>20</n><n>30</n></nums>"));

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
    ASSERT_TRUE(doc.parseMemory("<root><a></a><b></b><c></c></root>"));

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

TEST(XPathFunctionsTest, M5Utf8StringsRoundingAndAggregates)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // UTF-8 codepoint indexing
    EXPECT_EQ(doc.EvaluateXPath("string-length('café')").atomize()[0].asInteger(), 4);
    EXPECT_EQ(doc.EvaluateXPath("substring('café', 3, 2)").stringValue(), "fé");
    EXPECT_EQ(doc.EvaluateXPath("translate('café', 'é', 'e')").stringValue(), "cafe");

    // round#1..2 & -0.0 preservation (xs:double/xs:float preserve -0.0; xs:decimal has no negative zero)
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("round(-0.5)")[0].asAtomic().asDouble(), 0.0);
    EXPECT_TRUE(std::signbit(doc.EvaluateXPath("round(-0.5e0)")[0].asAtomic().asDouble()));
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("round(3.14159, 2)")[0].asAtomic().asDouble(), 3.14);

    // min/max NaN propagation & distinct-values NaN == NaN
    EXPECT_TRUE(std::isnan(doc.EvaluateXPath("min((1, number('NaN'), 2))")[0].asAtomic().asDouble()));
    EXPECT_EQ(doc.EvaluateXPath("count(distinct-values((1, number('NaN'), number('NaN'), 1)))")[0].asAtomic().asInteger(), 2);

    // sum precision preservation
    EXPECT_EQ(doc.EvaluateXPath("sum((1, 2, 3))")[0].asAtomic().type(), AtomicType::Integer);
    EXPECT_EQ(doc.EvaluateXPath("sum((), 42)")[0].asAtomic().asInteger(), 42);
}

TEST(XPathFunctionsTest, M5RegexViaRe2)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    EXPECT_TRUE(doc.EvaluateXPath("matches('Hello', 'hello', 'i')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("matches('a\nb', 'a.b', 's')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("matches('foo', '\\i\\c*')").effectiveBooleanValue());
    EXPECT_TRUE(doc.EvaluateXPath("matches('b', '[a-z-[aeiou]]')").effectiveBooleanValue());
    EXPECT_FALSE(doc.EvaluateXPath("matches('a', '[a-z-[aeiou]]')").effectiveBooleanValue());

    EXPECT_EQ(doc.EvaluateXPath("replace('foo123bar', '([a-z]+)([0-9]+)', '$2-$1')").stringValue(), "123-foobar");
    auto toks = doc.EvaluateXPath("tokenize('a, b , c', '\\s*,\\s*')");
    ASSERT_EQ(toks.size(), 3u);
    EXPECT_EQ(toks[1].stringValue(), "b");

    auto expectErrCode = [&doc](const std::string &expr, const std::string &expectedCode) {
        try
        {
            (void)doc.EvaluateXPath(expr);
            FAIL() << "Expected XPathException(" << expectedCode << ") for: " << expr;
        }
        catch (const lxml2::XPathException &e)
        {
            EXPECT_EQ(e.code(), expectedCode) << "Expression: " << expr << " | what: " << e.what();
        }
    };

    // FORX0001 invalid flags, FORX0002 invalid pattern, FORX0003 zero-length match
    expectErrCode("matches('a', 'a', 'z')", "FORX0001");
    expectErrCode("matches('a', '[unclosed')", "FORX0002");
    expectErrCode("replace('abc', 'a*', 'x')", "FORX0003");
}

TEST(XPathFunctionsTest, M5JsonAndUnicodeNormalization)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // parse-json
    auto j = doc.EvaluateXPath("parse-json('{\"name\":\"lxml2\",\"items\":[1,2,3],\"ok\":true}')");
    ASSERT_EQ(j.size(), 1u);
    EXPECT_EQ(doc.EvaluateXPath("parse-json('{\"a\":1}')?a")[0].asAtomic().asInteger(), 1);
    EXPECT_EQ(doc.EvaluateXPath("parse-json('[10,20,30]')?2")[0].asAtomic().asInteger(), 20);
    try
    {
        (void)doc.EvaluateXPath("parse-json('{bad}')");
        FAIL() << "Expected FOJS0001";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FOJS0001");
    }
    try
    {
        (void)doc.EvaluateXPath("parse-json('{\"a\":1,\"a\":2}')");
        FAIL() << "Expected FOJS0003";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FOJS0003");
    }
    EXPECT_EQ(doc.EvaluateXPath("parse-json('{\"a\":1,\"a\":2}', map{'duplicates':'use-last'})?a")[0].asAtomic().asInteger(), 2);

    // xml-to-json
#ifdef LXQ_BACKEND_LIBXML2
    Document jsonXmlDoc;
    ASSERT_TRUE(jsonXmlDoc.parseXmlMemory(
        "<map xmlns='http://www.w3.org/2005/xpath-functions'>"
        "<string key='k'>v</string><number key='n'>42</number></map>"));
    auto xj = jsonXmlDoc.EvaluateXPath("xml-to-json(/*)");
    EXPECT_EQ(xj.stringValue(), "{\"k\":\"v\",\"n\":42}");
#endif

    // normalize-unicode & collation string functions
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('e\xCC\x81', 'NFC')").stringValue(), "\xC3\xA9");
    EXPECT_EQ(doc.EvaluateXPath("compare('a', 'A', 'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive')")[0].asAtomic().asInteger(), 0);
    EXPECT_TRUE(doc.EvaluateXPath("contains('Hello', 'ELL', 'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive')").effectiveBooleanValue());
}

TEST(XPathFunctionsTest, M5MathMapArrayHofAndQName)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root><a id='1'></a><b id='2'></b></root>"));

    // math:*
    EXPECT_NEAR(doc.EvaluateXPath("math:pi()")[0].asAtomic().asDouble(), 3.14159265358979, 1e-12);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("math:sqrt(16)")[0].asAtomic().asDouble(), 4.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("math:pow(2, 10)")[0].asAtomic().asDouble(), 1024.0);
    EXPECT_DOUBLE_EQ(doc.EvaluateXPath("math:log10(1000)")[0].asAtomic().asDouble(), 3.0);

    // HOFs
    auto sorted = doc.EvaluateXPath("sort((3, 1, 2))");
    ASSERT_EQ(sorted.size(), 3u);
    EXPECT_EQ(sorted[0].asAtomic().asInteger(), 1);
    EXPECT_EQ(sorted[2].asAtomic().asInteger(), 3);

    EXPECT_EQ(doc.EvaluateXPath("fold-right((1, 2, 3), '', function($x, $acc) { $x || $acc })").stringValue(), "123");
    EXPECT_EQ(doc.EvaluateXPath("apply(concat#2, ['hi-', 'there'])").stringValue(), "hi-there");
    EXPECT_TRUE(doc.EvaluateXPath("deep-equal(map{'a': [1, number('NaN')]}, map{'a': [1, number('NaN')]})").effectiveBooleanValue());

    // map:* & array:*
    EXPECT_EQ(doc.EvaluateXPath("map:get(map:merge((map{'a':1}, map{'b':2})), 'b')")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("array:size(array:subarray([10, 20, 30, 40], 2, 2))")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("array:get(array:reverse([1, 2, 3]), 1)")[0].asAtomic().asInteger(), 3);

    // QName & xs:* constructors
    EXPECT_EQ(doc.EvaluateXPath("local-name-from-QName(QName('http://example.com', 'ex:item'))").stringValue(), "item");
    EXPECT_EQ(doc.EvaluateXPath("xs:integer('42') + 1")[0].asAtomic().asInteger(), 43);
    EXPECT_EQ(doc.EvaluateXPath("xs:decimal('1.25')")[0].asAtomic().type(), AtomicType::Decimal);
    auto idA = doc.EvaluateXPath("generate-id(//a)").stringValue();
    auto idB = doc.EvaluateXPath("generate-id(//b)").stringValue();
    EXPECT_FALSE(idA.empty());
    EXPECT_NE(idA, idB);
    EXPECT_EQ(idA, doc.EvaluateXPath("generate-id(//a)").stringValue());
}

TEST(XPathFunctionsTest, NormalizeUnicodeAndSubstringEdgeCases)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // normalize-unicode forms
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('e\xCC\x81', 'NFD')").stringValue(), "e\xCC\x81");
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('\xEF\xAC\x81', 'NFKC')").stringValue(), "fi");
    EXPECT_EQ(doc.EvaluateXPath("normalize-unicode('abc', '')").stringValue(), "abc");

    // substring edge cases: negative start, NaN, INF
    EXPECT_EQ(doc.EvaluateXPath("substring('12345', 0, 3)").stringValue(), "12");
    EXPECT_EQ(doc.EvaluateXPath("substring('12345', -1, 4)").stringValue(), "12");
    EXPECT_EQ(doc.EvaluateXPath("substring('12345', xs:double('NaN'))").stringValue(), "");
    EXPECT_EQ(doc.EvaluateXPath("substring('12345', 2, xs:double('INF'))").stringValue(), "2345");
}

TEST(XPathFunctionsTest, MapAndArrayExtendedOperations)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // map:remove, map:keys, map:for-each, map:find, map:merge duplicates
    EXPECT_FALSE(doc.EvaluateXPath("map:contains(map:remove(map{'a':1, 'b':2}, 'a'), 'a')").effectiveBooleanValue());
    EXPECT_EQ(doc.EvaluateXPath("count(map:keys(map{'a':1, 'b':2}))")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("count(map:for-each(map{'a':1, 'b':2}, function($k, $v) { $v }))")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("array:size(map:find((map{'x':1}, [map{'x':2}]), 'x'))")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("map:get(map:merge((map{'a':1}, map{'a':2}), map{'duplicates':'use-last'}), 'a')")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("map:get(map:merge((map{'a':1}, map{'a':2}), map{'duplicates':'use-first'}), 'a')")[0].asAtomic().asInteger(), 1);

    // array:insert-before, array:remove, array:append, array:join, array:for-each, array:filter, array:fold-left/right, array:sort
    EXPECT_EQ(doc.EvaluateXPath("array:get(array:insert-before([1, 3], 2, 2), 2)")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("array:size(array:remove([1, 2, 3], 2))")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("array:get(array:append([1, 2], 3), 3)")[0].asAtomic().asInteger(), 3);
    EXPECT_EQ(doc.EvaluateXPath("array:size(array:join(([1, 2], [3, 4])))")[0].asAtomic().asInteger(), 4);
    EXPECT_EQ(doc.EvaluateXPath("array:get(array:for-each([1, 2], function($x){ $x * 10 }), 2)")[0].asAtomic().asInteger(), 20);
    EXPECT_EQ(doc.EvaluateXPath("array:size(array:filter([1, 2, 3, 4], function($x){ $x > 2 }))")[0].asAtomic().asInteger(), 2);
    EXPECT_EQ(doc.EvaluateXPath("array:fold-left([1, 2, 3], 0, function($a, $b){ $a + $b })")[0].asAtomic().asInteger(), 6);
    EXPECT_EQ(doc.EvaluateXPath("array:fold-right([1, 2, 3], '', function($x, $a){ $x || $a })").stringValue(), "123");
    EXPECT_EQ(doc.EvaluateXPath("array:get(array:sort([3, 1, 2]), 1)")[0].asAtomic().asInteger(), 1);
}

TEST(XPathFunctionsTest, XmlToJsonAndParseJsonOptions)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // Invalid option types / mutually exclusive options -> FOJS0005
    for (const char *badOptExpr : {
             "parse-json('{\"a\":1}', map{'liberal': 'bad'})",
             "parse-json('{\"a\":1}', map{'escape': true(), 'fallback': function($s){$s}})"})
    {
        try
        {
            (void)doc.EvaluateXPath(badOptExpr);
            FAIL() << "Expected FOJS0005 for: " << badOptExpr;
        }
        catch (const lxml2::XPathException &e)
        {
            EXPECT_EQ(e.code(), "FOJS0005") << badOptExpr;
        }
    }

#ifdef LXQ_BACKEND_LIBXML2
    Document xmlJson;
    ASSERT_TRUE(xmlJson.parseXmlMemory(
        "<map xmlns='http://www.w3.org/2005/xpath-functions'>"
        "<array key='arr'><boolean>true</boolean><null/><number>3.5</number></array>"
        "</map>"));
    EXPECT_EQ(xmlJson.EvaluateXPath("xml-to-json(/*)").stringValue(), "{\"arr\":[true,null,3.5]}");
    EXPECT_NE(xmlJson.EvaluateXPath("xml-to-json(/*, map{'indent': true()})").stringValue().find('\n'), std::string::npos);
    try
    {
        (void)xmlJson.EvaluateXPath("xml-to-json(/*, map{'indent': 'yes'})");
        FAIL() << "Expected FOJS0005";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FOJS0005");
    }
#endif
}

TEST(XPathFunctionsTest, NumericAndAggregatePrecisionAndTypes)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // Exact 64-bit / BigInt & Decimal preservation for abs, ceiling, floor, round, round-half-to-even
    EXPECT_EQ(doc.EvaluateXPath("fn:abs(xs:int('-2147483648'))").stringValue(), "2147483648");
    EXPECT_EQ(doc.EvaluateXPath("fn:abs(xs:int('-2147483648')) instance of xs:integer").stringValue(), "true");

    EXPECT_EQ(doc.EvaluateXPath("fn:ceiling(xs:integer('-999999999999999999'))").stringValue(), "-999999999999999999");
    EXPECT_EQ(doc.EvaluateXPath("fn:ceiling(xs:integer('-999999999999999999')) instance of xs:integer").stringValue(), "true");
    EXPECT_EQ(doc.EvaluateXPath("fn:ceiling(xs:decimal('1.2')) instance of xs:decimal").stringValue(), "true");

    EXPECT_EQ(doc.EvaluateXPath("fn:floor(xs:integer('-999999999999999999'))").stringValue(), "-999999999999999999");
    EXPECT_EQ(doc.EvaluateXPath("fn:floor(xs:integer('-999999999999999999')) instance of xs:integer").stringValue(), "true");
    EXPECT_EQ(doc.EvaluateXPath("fn:floor(xs:decimal('-1.2'))").stringValue(), "-2");

    EXPECT_EQ(doc.EvaluateXPath("fn:round(xs:integer('-999999999999999999'))").stringValue(), "-999999999999999999");
    EXPECT_EQ(doc.EvaluateXPath("fn:round(xs:int('-2147483648')) instance of xs:integer").stringValue(), "true");

    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(0.5)").stringValue(), "0");
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(1.5)").stringValue(), "2");
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(2.5)").stringValue(), "2");
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(9372.253, 2)").stringValue(), "9372.25");
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(35612.25, -2)").stringValue(), "35600");
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(xs:integer('-999999999999999999'))").stringValue(), "-999999999999999999");

    // Exact sum, avg, min, max
    EXPECT_EQ(doc.EvaluateXPath("fn:sum((xs:decimal('-999999999999999999')))").stringValue(), "-999999999999999999");
    EXPECT_EQ(doc.EvaluateXPath("fn:sum((xs:long('-92233720368547758')))").stringValue(), "-92233720368547758");
    EXPECT_EQ(doc.EvaluateXPath("fn:avg((xs:integer('-999999999999999999')))").stringValue(), "-999999999999999999");
    EXPECT_EQ(doc.EvaluateXPath("fn:max((xs:integer('-999999999999999999')))").stringValue(), "-999999999999999999");
    EXPECT_EQ(doc.EvaluateXPath("fn:min((xs:integer('-999999999999999999')))").stringValue(), "-999999999999999999");
}

TEST(XPathFunctionsTest, SequenceAndCodepointFunctions)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<root/>"));

    // fn:subsequence
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:subsequence(('a', 'b', 'c'), 2), ' ')").stringValue(), "b c");
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:subsequence(('a', 'b', 'c'), 1, 2), ' ')").stringValue(), "a b");
    EXPECT_EQ(doc.EvaluateXPath("fn:subsequence(('a', 'b', 'c'), 0, 2)").stringValue(), "a");
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:subsequence(('a', 'b', 'c'), 1.5, 1.5), ' ')").stringValue(), "b c");

    // fn:remove
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:remove(('a', 'b', 'c'), 2), ' ')").stringValue(), "a c");
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:remove(('a', 'b', 'c'), 0), ' ')").stringValue(), "a b c");
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:remove(('a', 'b', 'c'), 5), ' ')").stringValue(), "a b c");

    // fn:insert-before
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:insert-before(('a', 'b', 'c'), 1, 'z'), ' ')").stringValue(), "z a b c");
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:insert-before(('a', 'b', 'c'), 2, ('x', 'y')), ' ')").stringValue(), "a x y b c");
    EXPECT_EQ(doc.EvaluateXPath("string-join(fn:insert-before(('a', 'b', 'c'), 10, 'z'), ' ')").stringValue(), "a b c z");

    // fn:codepoints-to-string & fn:string-to-codepoints
    EXPECT_EQ(doc.EvaluateXPath("fn:codepoints-to-string((98, 223, 1682, 12365, 63744))").stringValue(), "b\xC3\x9F\xDA\x92\xE3\x81\x8D\xEF\xA4\x80");
    EXPECT_EQ(doc.EvaluateXPath("fn:codepoints-to-string(())").stringValue(), "");
    EXPECT_EQ(doc.EvaluateXPath("string-join(for $c in fn:string-to-codepoints('b\xC3\x9F\xDA\x92\xE3\x81\x8D\xEF\xA4\x80') return string($c), ' ')").stringValue(), "98 223 1682 12365 63744");
    EXPECT_TRUE(doc.EvaluateXPath("fn:string-to-codepoints('')").empty());

    try
    {
        (void)doc.EvaluateXPath("fn:codepoints-to-string(0)");
        FAIL() << "Expected FOCH0001";
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FOCH0001");
    }

    // op:to with BigInt
    EXPECT_EQ(doc.EvaluateXPath("count(xs:integer('18446744073709551616') to xs:integer('18446744073709551620'))").stringValue(), "5");
}

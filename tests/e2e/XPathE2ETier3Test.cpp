#include "E2ETestHelpers.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using namespace lxml2::e2e;

TEST(XPathE2ETier3Test, P01_TemporalFlworSortAndIsoFormatting)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc(
        "<events>"
        "<e ts=\"2025-12-01T09:00:00Z\">B</e>"
        "<e ts=\"2025-01-15T18:30:00Z\">A</e>"
        "</events>");
    expectStrings(
        doc,
        "for $e in fn:sort(/events/e, (), function($n){ xs:dateTime($n/@ts) }) "
        "return string(xs:date(xs:dateTime($e/@ts))) || ':' || string($e)",
        {"2025-01-15Z:A", "2025-12-01Z:B"});
}

TEST(XPathE2ETier3Test, P02_ParseJsonMapPutArrowAndDeepEqual)
{
    expectTrue(
        "let $m := fn:parse-json('{\"a\":1,\"b\":2}') => map:put('c', 3) "
        "return fn:deep-equal($m, map{'a': 1.0e0, 'b': 2.0e0, 'c': 3})");
}

TEST(XPathE2ETier3Test, P03_RegexTokenizeReplaceAndSimpleMap)
{
    expectStrings(
        "fn:tokenize('id=12,id=34', ',') ! fn:replace(., '^id=(\\d+)$', '$1')",
        {"12", "34"});
}

TEST(XPathE2ETier3Test, P04_TryCatchFOAR0001AndErrCodeQName)
{
    expectString(
        "try { 10 idiv 0 } catch err:FOAR0001 { fn:local-name-from-QName($err:code) }",
        "FOAR0001");
}

TEST(XPathE2ETier3Test, P05_TryCatchCastFailureAndIf)
{
    expectString(
        "try { 'x' cast as xs:integer } catch * { "
        "if (fn:local-name-from-QName($err:code) eq 'FORG0001') then 'bad-lex' else 'other' }",
        "bad-lex");
}

TEST(XPathE2ETier3Test, P06_MathNegZeroPreservedInDivAndString)
{
    expectString("string(1 div math:atan2(-0.0e0, 1.0e0))", "-INF");
    expectString("string(math:atan2(-0.0e0, 1.0e0))", "0");
}

TEST(XPathE2ETier3Test, P07_MathNaNInMapKeysMerge)
{
    expectInteger(
        "map:size(map:merge(for $x in (math:sqrt(-1), math:log(-2)) return map:entry($x, 1)))",
        1);
}

TEST(XPathE2ETier3Test, P08_HtmlCaseInsensitiveNameTestWithHtmlCICollationSort)
{
    Document htmlDoc = parseHtmlDoc("<UL><LI>b</LI><LI>A</LI><LI>c</LI></UL>");
    expectStrings(
        htmlDoc,
        "fn:sort(//ul/li ! string(.), "
        "'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive')",
        {"A", "b", "c"});
}

TEST(XPathE2ETier3Test, P09_UntypedAtomicCastableAndInstanceOf)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><v>42</v><v>abc</v></r>");
    expectStrings(
        doc,
        "for $v in /r/v "
        "let $typed := if ($v castable as xs:integer) then xs:integer($v) else string($v) "
        "return if ($typed instance of xs:integer) then 'int:' || $typed "
        "else if ($typed instance of xs:string) then 'str:' || $typed "
        "else 'other'",
        {"int:42", "str:abc"});
}

TEST(XPathE2ETier3Test, P10_ReverseAxisPredicateWithNodeFindXPath)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><a><b><c/></b></a></r>");
    QueryResult cRes = doc.FindXPath("//c");
    ASSERT_EQ(cRes.size(), 1u);
    const Node cNode = *cRes[0];

    QueryResult closest = cNode.FindXPath("ancestor::*[1]");
    ASSERT_EQ(closest.size(), 1u);
    EXPECT_EQ(closest[0]->TagName().value_or(""), "b");

    QueryResult outermost = cNode.FindXPath("(ancestor::*)[1]");
    ASSERT_EQ(outermost.size(), 1u);
    EXPECT_EQ(outermost[0]->TagName().value_or(""), "r");
}

TEST(XPathE2ETier3Test, P11_ArrayForEachPlaceholderPartialApplication)
{
    expectStrings(
        "let $f := fn:replace(?, '[0-9]+', '#', ?) "
        "return ['a1b', 'c2d'] => array:for-each(function($s){ $f($s, '') }) => array:flatten()",
        {"a#b", "c#d"});
}

TEST(XPathE2ETier3Test, P12_XmlToJsonAndParseJsonRoundTrip)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc(
        "<fn:map xmlns:fn=\"http://www.w3.org/2005/xpath-functions\">"
        "  <fn:array key=\"items\">"
        "    <fn:map><fn:number key=\"id\">1</fn:number><fn:boolean key=\"ok\">true</fn:boolean></fn:map>"
        "    <fn:map><fn:number key=\"id\">2</fn:number><fn:boolean key=\"ok\">false</fn:boolean></fn:map>"
        "  </fn:array>"
        "</fn:map>");
    expectTrue(
        doc,
        "let $first := /fn:map/fn:array[@key='items']/fn:map[1], "
        "$round := fn:parse-json(fn:xml-to-json($first)) "
        "return count(//fn:map[fn:boolean[@key='ok'] = 'true']) eq 1 "
        "and $round?id eq 1e0 and $round?ok eq true()");
}

TEST(XPathE2ETier3Test, P13_InheritedNamespaceAndFnQName)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r xmlns:ns=\"urn:test\"><c/></r>");
    expectTrue(
        doc,
        "let $uri := string(/r/c/namespace::ns) "
        "return fn:QName($uri, 'ns:item') eq fn:QName('urn:test', 'other:item')");
}

TEST(XPathE2ETier3Test, P15_FlworAtAndFallback)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><g id=\"1\"><a>x</a></g><g id=\"2\"/></r>");
    expectStrings(
        doc,
        "for $g at $idx in /r/g "
        "return $idx || ':' || $g/@id || '=' || ($g/a, 'NONE')[1]",
        {"1:1=x", "2:2=NONE"});
}

TEST(XPathE2ETier3Test, P16_FoldLeftWithMapPutImmutability)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<items><i k=\"a\">1</i><i k=\"b\">2</i><i k=\"a\">3</i></items>");
    expectIntegers(
        doc,
        "fn:fold-left(/items/i, map{}, "
        "function($m, $i){ map:put($m, string($i/@k), (map:get($m, string($i/@k)), xs:integer($i))) })?a",
        {1, 3});
}

TEST(XPathE2ETier3Test, P17_FoldRightWithArrayAppend)
{
    expectIntegers(
        "fn:fold-right((1, 2, 3), [], function($x, $acc){ array:append($acc, $x) }) => array:flatten()",
        {3, 2, 1});
}

TEST(XPathE2ETier3Test, P18_ForEachPairDecimalAndSum)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc(
        "<order><qty>2</qty><qty>3</qty><price>1.25</price><price>2.50</price></order>");
    expectTrue(
        doc,
        "let $total := fn:sum(fn:for-each-pair(/order/qty, /order/price, "
        "function($q, $p){ xs:integer($q) * xs:decimal($p) })) "
        "return ($total instance of xs:decimal) and ($total eq 10.00)");
}

TEST(XPathE2ETier3Test, P19_InstanceOfFunctionClosureFocusXPDY0002AndTryCatch)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r/>");
    expectTrue(
        doc,
        "let $f := function() { . } "
        "return ($f instance of function() as item()) and "
        "(try { string($f()) } catch err:XPDY0002 { 'no-focus' }) eq 'no-focus'");
}

TEST(XPathE2ETier3Test, P20_XsdRegexUnicodeCategoryAndUtf8StringLengthSubstring)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<w>caf\xC3\xA9-\xF0\x9D\x84\x9E</w>");
    expectTrue(doc, "fn:matches(string(/w), '^\\p{L}+-.$')");
    expectInteger(doc, "fn:string-length(string(/w))", 6);
    expectString(doc, "fn:substring(string(/w), 6, 1)", "\xF0\x9D\x84\x9E");
}

TEST(XPathE2ETier3Test, P21_UnicodeCaseFoldWithArraySort)
{
    expectStrings(
        "array:sort(['b', 'A', 'c'], 'http://www.w3.org/2010/09/qt-fots-catalog/collation/caseblind') => array:flatten()",
        {"A", "b", "c"});
}

TEST(XPathE2ETier3Test, P22_RoundHalfToPosInfWithIntegerCast)
{
    expectInteger("xs:integer(fn:round(3.5))", 4);
}

TEST(XPathE2ETier3Test, P23_DocumentNodeElementKindTestInInstanceOf)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<doc><body/></doc>");
    expectString(
        doc,
        "if (/ instance of document-node(element(doc))) then 'matched' else 'miss'",
        "matched");
}

TEST(XPathE2ETier3Test, P24_ProcessingInstructionKindTestVsFindXPathStrictness)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><?app cmd?><a/></r>");
    expectString(doc, "string(//processing-instruction(app))", "cmd");
    expectFindXPathTypeError(doc, "//processing-instruction(app)");
}

TEST(XPathE2ETier3Test, P25_XmlIdDocumentOrderAndGenerateId)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><n xml:id=\"b\"/><n xml:id=\"a\" ref=\"b\"/></r>");
    expectTrue(
        doc,
        "//*[@xml:id='b'] << //*[@xml:id='a'] "
        "and fn:generate-id(//*[@xml:id='b']) ne fn:generate-id(//*[@xml:id='a'])");
}

TEST(XPathE2ETier3Test, P26_SimpleMapUnaryLookupAndSum)
{
    expectInteger("(map{'a':10}, map{'a':20}) ! ?a => fn:sum()", 30);
}

TEST(XPathE2ETier3Test, P27_CastToFloatNaNAndDeepEqual)
{
    expectTrue("fn:deep-equal(xs:float('NaN'), xs:double('NaN'))");
    expectTrue("fn:deep-equal('1.5' cast as xs:float, 1.5e0)");
}

TEST(XPathE2ETier3Test, P29_ParseJsonFOJS0003CaughtAndDuplicatesUseLast)
{
    expectString(
        "try { (fn:parse-json('{\"x\":1,\"x\":2}'), 'ok')[2] } catch err:FOJS0003 { 'dup' }",
        "dup");
    expectDouble(
        "fn:parse-json('{\"x\":1,\"x\":2}', map{'duplicates':'use-last'})?x",
        2.0);
}

TEST(XPathE2ETier3Test, P30_CastableTreatAsXPDY0050AndTryCatch)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><v>bad</v></r>");
    expectInteger(
        doc,
        "try { (/r/v cast as xs:integer) treat as xs:integer } catch err:FORG0001 { -1 }",
        -1);
    expectInteger(
        doc,
        "try { 'bad' treat as xs:integer } catch err:XPDY0050 { -2 }",
        -2);
}

TEST(XPathE2ETier3Test, P33_CollationFOCH0002CaughtByTryCatch)
{
    expectInteger(
        "try { fn:compare('a', 'b', 'urn:no-such-collation') } catch err:FOCH0002 { 999 }",
        999);
}

TEST(XPathE2ETier3Test, P34_ArrayFOAY0001AndFOAY0002CaughtByTryCatch)
{
    expectStrings(
        "(try { string(array:get([1], 2)) } catch err:FOAY0001 { 'oob' }, "
        "try { string(array:size(array:subarray([1,2], 1, -1))) } catch err:FOAY0002 { 'neg' })",
        {"oob", "neg"});
}

} // namespace

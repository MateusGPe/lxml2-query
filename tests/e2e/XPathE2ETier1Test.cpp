#include "E2ETestHelpers.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

namespace
{

using namespace lxml2::e2e;

// ============================================================================
// Group 1: Temporal, Duration & QName Types (7 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G1_T1_01_DateTime2400Rollover)
{
    expectString("string(xs:dateTime('2024-02-28T24:00:00Z'))", "2024-02-29T00:00:00Z");
    expectTrue("xs:dateTime('2024-02-28T24:00:00Z') instance of xs:dateTime");
}

TEST(XPathE2ETier1Test, G1_T1_03_TimeFractionalSecondsCanonical)
{
    expectString("string(xs:time('14:05:09.5000Z'))", "14:05:09.5Z");
    expectTrue("xs:time('14:05:09.5000Z') instance of xs:time");
}

TEST(XPathE2ETier1Test, G1_T1_04_DurationCanonicalizationAndNegZero)
{
    expectStrings(
        "(string(xs:duration('P1Y14M2DT25H70M90S')), string(xs:dayTimeDuration('-PT0.000S')))",
        {"P2Y2M3DT2H11M30S", "PT0S"});
}

TEST(XPathE2ETier1Test, G1_T1_07_QNameEqualityAcrossPrefixes)
{
    expectTrue("fn:QName('urn:ex', 'a:item') eq fn:QName('urn:ex', 'b:item')");
    expectString("string(fn:QName('urn:ex', 'a:item'))", "a:item");
    expectTrue("fn:QName('urn:ex', 'a:item') instance of xs:QName");
}

// ============================================================================
// Group 2: Casting, Constructors & SequenceType (7 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G2_T1_01_CrossTypeCastAndBoolean)
{
    expectBooleans(
        "('1' cast as xs:boolean, 'false' cast as xs:boolean, 0 cast as xs:boolean)",
        {true, false, false});
    expectInteger("'42' cast as xs:integer", 42);
    expectTrue("'42' cast as xs:integer instance of xs:integer");
}

TEST(XPathE2ETier1Test, G2_T1_02_CastableAsAndOptional)
{
    expectBooleans(
        "(() castable as xs:integer?, () castable as xs:integer, "
        "'2025-01-01' castable as xs:date, 'bad' castable as xs:date)",
        {true, false, true, false});
}

TEST(XPathE2ETier1Test, G2_T1_03_BinaryHexAndBase64Conversion)
{
    expectString("xs:hexBinary('48656c6c6f') cast as xs:base64Binary cast as xs:string", "SGVsbG8=");
    expectTrue("xs:base64Binary('SGVsbG8=') cast as xs:hexBinary instance of xs:hexBinary");
}

TEST(XPathE2ETier1Test, G2_T1_04_DerivedIntegerAndStringSubtypes)
{
    expectBooleans(
        "(xs:byte(-128) instance of xs:integer, "
        "xs:unsignedShort(65535) instance of xs:nonNegativeInteger, "
        "xs:NCName('abc_1') instance of xs:Name)",
        {true, true, true});
}

TEST(XPathE2ETier1Test, G2_T1_05_InstanceOfMapArrayFunction)
{
    expectBooleans(
        "(map{'a': 1} instance of map(xs:string, xs:integer), "
        "[1, 2] instance of array(xs:integer), "
        "(function($x as xs:integer) as xs:string { string($x) }) instance of function(xs:integer) as xs:string)",
        {true, true, true});
}

TEST(XPathE2ETier1Test, G2_T1_06_TreatAsPassThrough)
{
    expectIntegers("(1, 2, 3) treat as xs:integer+", {1, 2, 3});
}

TEST(XPathE2ETier1Test, G2_T1_07_FunctionTypeVariance)
{
    expectTrue(
        "(function($x as xs:anyAtomicType) as xs:integer { 1 }) "
        "instance of function(xs:integer) as xs:decimal");
}

// ============================================================================
// Group 3: Axes, Namespaces, HTML/XML NameTest & KindTests (8 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G3_T1_01_All13AxesTraversal)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><a><b id=\"1\"/></a><c/><d><e/></d></r>");
    expectStrings(doc, "//b/ancestor::* ! name()", {"r", "a"});
    expectStrings(doc, "//b/ancestor-or-self::* ! name()", {"r", "a", "b"});
    expectStrings(doc, "//b/following::* ! name()", {"c", "d", "e"});
    expectStrings(doc, "//e/preceding::* ! name()", {"a", "b", "c"});
    expectStrings(doc, "//c/preceding-sibling::* ! name()", {"a"});
    expectStrings(doc, "//a/following-sibling::* ! name()", {"c", "d"});
    expectStrings(doc, "//b/@id/parent::* ! name()", {"b"});
    expectString(doc, "string(//b/@id/descendant-or-self::node())", "1");
    expectStrings(doc, "/r/child::* ! name()", {"a", "c", "d"});
    expectStrings(doc, "/r/d/descendant::* ! name()", {"e"});
    expectStrings(doc, "//b/self::* ! name()", {"b"});
    expectString(doc, "string(//b/attribute::id)", "1");
}

TEST(XPathE2ETier1Test, G3_T1_02_InheritedNamespaceAndImplicitXml)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r xmlns:a=\"urn:a\"><c xmlns:b=\"urn:b\"/></r>");
    expectString(doc, "string(/r/c/namespace::a)", "urn:a");
    expectString(doc, "string(/r/c/namespace::b)", "urn:b");
    expectString(doc, "string(/r/c/namespace::xml)", "http://www.w3.org/XML/1998/namespace");
}

TEST(XPathE2ETier1Test, G3_T1_04_HtmlCaseInsensitiveVsXmlCaseSensitive)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document htmlDoc = parseHtmlDoc("<DIV Class=\"hero\"><Span DATA-X=\"1\">hi</Span></DIV>");
    expectString(htmlDoc, "string(//div/span/@data-x)", "1");
    expectString(htmlDoc, "string(//Q{}SPAN)", "hi");

    Document xmlDoc = parseXmlDoc("<DIV Class=\"hero\"><Span DATA-X=\"1\">hi</Span></DIV>");
    expectEmpty(xmlDoc, "//div");
    expectString(xmlDoc, "string(//DIV/Span/@DATA-X)", "1");
}

TEST(XPathE2ETier1Test, G3_T1_05_EQNameWildcardAndPrefixWildcard)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r xmlns:x=\"urn:x\"><x:a/><x:b/><y/></r>");
    expectStrings(doc, "//Q{urn:x}* ! local-name()", {"a", "b"});
    expectStrings(doc, "//*:a ! name()", {"x:a"});
}

TEST(XPathE2ETier1Test, G3_T1_06_ProcessingInstructionTargetKindTest)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><?php echo 1;?><?xml-stylesheet href=\"a.css\"?></r>");
    expectInteger(doc, "count(//processing-instruction('php'))", 1);
    expectString(doc, "string(//processing-instruction(xml-stylesheet))", "href=\"a.css\"");
}

TEST(XPathE2ETier1Test, G3_T1_07_DocumentNodeElementWithCommentsAndPIs)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<?pi x?>\n<!--c-->\n<root><child/></root>\n<!--end-->");
    expectInteger(doc, "count(/self::document-node(element(root)))", 1);
    expectTrue(doc, "/ instance of document-node(element(root))");
}

TEST(XPathE2ETier1Test, G3_T1_08_DocumentOrderHierarchy)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r xmlns:p=\"urn:p\" a=\"1\"><child/></r>");
    expectBooleans(
        doc,
        "(/ << /r, /r << /r/namespace::p, /r/namespace::p << /r/@a, /r/@a << /r/child)",
        {true, true, true, true});
}

// ============================================================================
// Group 4: Lexer, Parser & 3.1/XQuery Control Flow (8 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G4_T1_01_TryCatchWithErrCodeAndNamespace)
{
    expectString(
        "try { 1 idiv 0 } catch err:FOAR0001 { "
        "fn:local-name-from-QName($err:code) || ':' || "
        "(fn:namespace-uri-from-QName($err:code) eq 'http://www.w3.org/2005/xqt-errors') }",
        "FOAR0001:true");
}

TEST(XPathE2ETier1Test, G4_T1_04_FlworAtAndWhere)
{
    expectStrings(
        "for $n at $p in (3, 1, 2) where $n > 1 return ($p || ':' || $n)",
        {"1:3", "3:2"});
}

TEST(XPathE2ETier1Test, G4_T1_05_PrecedenceSimpleMapUnaryMinusArrow)
{
    expectIntegers("(-1 => fn:abs(), (1, 2) ! (-.) => fn:count())", {1, 2});
    expectInteger("-2 => fn:abs()", 2);
}

TEST(XPathE2ETier1Test, G4_T1_06_UnaryLookupAndDynamicArrow)
{
    expectString(
        "let $f := fn:upper-case#1 return map{'a': 'hello'} ! (?a => $f())",
        "HELLO");
}

TEST(XPathE2ETier1Test, G4_T1_07_PlaceholderPartialApplication)
{
    expectString(
        "let $sub := fn:substring(?, 2, 3) return $sub('abcdef')",
        "bcd");
    expectString(
        "'abcdef' => fn:substring(?, 2, 3)",
        "bcd");
}

TEST(XPathE2ETier1Test, G4_T1_08_NestedCommentsEQNamesKeywordStepsAndSlashAnd)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<root><if><for>ok</for></if></root>");
    expectString(
        doc,
        "(: outer (: inner :) still comment :) string(/Q{}root/if/for/text())",
        "ok");
    expectTrue(doc, "(/ and true())");
}

// ============================================================================
// Group 5: IEEE-754 Arithmetic, untypedAtomic, Node Order & Focus (7 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G5_T1_01_NegZeroStringVsArithmeticSign)
{
    expectString("string(-0.0e0)", "0");
    expectString("xs:string(-0.0e0)", "0");
    expectString("string(1 div -0.0e0)", "-INF");
    expectTrue("-0.0e0 eq 0.0e0");
}

TEST(XPathE2ETier1Test, G5_T1_02_IntegerDivDecimalAndExactDecimal)
{
    expectBooleans(
        "((5 div 2) instance of xs:decimal, fn:abs((0.1 + 0.2) - 0.3) lt 1e-12)",
        {true, true});
    expectTrue("(5 div 2) eq 2.5");
}

TEST(XPathE2ETier1Test, G5_T1_03_XSFloatSinglePrecisionRounding)
{
    expectTrue("xs:float('1.0000001') eq xs:float('1.00000012')");
    expectTrue("(xs:float(1) + xs:float(2)) instance of xs:float");
}

TEST(XPathE2ETier1Test, G5_T1_04_UntypedAtomicGeneralVsValueComparison)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><n>01</n><s>01</s></r>");
    expectBooleans(doc, "(/r/n = 1, /r/n eq '01', /r/n = 1.0)", {true, true, true});
}

TEST(XPathE2ETier1Test, G5_T1_05_ReverseAxisPredicateVsParenthesized)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<a><b><c/></b></a>");
    expectStrings(
        doc,
        "(name(/a/b/c/ancestor::*[1]), name((/a/b/c/ancestor::*)[1]))",
        {"b", "a"});
}

TEST(XPathE2ETier1Test, G5_T1_06_NodeOrderOperatorsIsLtGtWithEmpty)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><a/><b/></r>");
    expectBooleans(
        doc,
        "(/r/a is /r/a, /r/a << /r/b, /r/b >> /r/a, empty(/r/a is /r/missing))",
        {true, true, true, true});
}

TEST(XPathE2ETier1Test, G5_T1_07_ClosureLexicalCaptureWithParam)
{
    expectInteger(
        "let $x := 10, $f := function($y) { $x + $y } return let $x := 99 return $f(5)",
        15);
}

// ============================================================================
// Group 6: XSD Regex Engine via RE2 (5 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G6_T1_02_XsdRegexNameCharsUnicodeCatsSubtraction)
{
    expectBooleans(
        "(fn:matches('_foo9', '^\\i\\c*$'), "
        "fn:matches('Abc', '^\\p{Lu}\\p{Ll}+$'), "
        "fn:matches('k', '[a-z-[m-z]]'), "
        "fn:matches('m', '[a-z-[m-z]]'))",
        {true, true, true, false});
}

TEST(XPathE2ETier1Test, G6_T1_03_RegexFlagsImsx)
{
    expectBooleans(
        "(fn:matches('Hello', 'hello', 'i'), "
        "fn:matches(\"a\nb\", '^b$', 'm'), "
        "fn:matches(\"a\nb\", 'a.b', 's'), "
        "fn:matches('abc', ' a b c ', 'x'))",
        {true, true, true, true});
}

TEST(XPathE2ETier1Test, G6_T1_04_RegexFlagQLiteralMode)
{
    expectTrue("fn:matches('a+b[0]', 'a+b[0]', 'q')");
    expectString("fn:replace('a.b', '.', '-', 'q')", "a-b");
    expectStrings("fn:tokenize('a|b|c', '|', 'q')", {"a", "b", "c"});
}

TEST(XPathE2ETier1Test, G6_T1_05_ReplaceBackreferencesAndDollarZero)
{
    expectString(
        "fn:replace('2025-11-25', '(\\d{4})-(\\d{2})-(\\d{2})', '$3/$2/$1 [$0]')",
        "25/11/2025 [2025-11-25]");
}

TEST(XPathE2ETier1Test, G6_T1_06_TokenizeOneArgAndEmptyTokens)
{
    expectStrings("fn:tokenize(\"  a  b\tc \")", {"a", "b", "c"});
    expectStrings("fn:tokenize('a,,b', ',')", {"a", "", "b"});
}

// ============================================================================
// Group 9: JSON & XML-to-JSON Functions (4 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G9_T1_01_ParseJsonAllTypesAndNull)
{
    expectTrue(
        "let $m := fn:parse-json('{\"s\":\"hi\",\"n\":3.5,\"b\":true,\"z\":null,\"a\":[1,2]}') "
        "return $m?s eq 'hi' and $m?n eq 3.5e0 and $m?b eq true() and empty($m?z) and $m?a?2 eq 2e0");
}

TEST(XPathE2ETier1Test, G9_T1_02_ParseJsonDuplicatesUseFirstAndUseLast)
{
    expectDouble(
        "fn:parse-json('{\"a\":1,\"a\":2}', map{'duplicates':'use-first'})?a",
        1.0);
    expectDouble(
        "fn:parse-json('{\"a\":1,\"a\":2}', map{'duplicates':'use-last'})?a",
        2.0);
}

TEST(XPathE2ETier1Test, G9_T1_05_XmlToJsonRoundTripAndIndent)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc(
        "<fn:map xmlns:fn=\"http://www.w3.org/2005/xpath-functions\">"
        "  <fn:array key=\"a\">"
        "    <fn:number>1</fn:number>"
        "    <fn:string>b</fn:string>"
        "    <fn:boolean>false</fn:boolean>"
        "    <fn:null/>"
        "  </fn:array>"
        "</fn:map>");
    expectTrue(
        doc,
        "let $j := fn:xml-to-json(/*) "
        "return fn:deep-equal(fn:parse-json($j), map{'a': [1e0, 'b', false(), ()]})");
    expectTrue(
        doc,
        "contains(fn:xml-to-json(/*, map{'indent': true()}), '\n')");
}

// ============================================================================
// Group 10: Sequence, HOF, Node & Existing Function Fixes (8 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G10_T1_01_Utf8StringLengthSubstringTranslate)
{
    expectInteger(
        "fn:string-length('a\xE2\x82\xAC\xF0\x9D\x84\x9E" "b')",
        4);
    expectString(
        "fn:substring('a\xE2\x82\xAC\xF0\x9D\x84\x9E" "b', 2, 2)",
        "\xE2\x82\xAC\xF0\x9D\x84\x9E");
    expectString(
        "fn:translate('caf\xC3\xA9', '\xC3\xA9\xC3\xA0', 'ea')",
        "cafe");
}

TEST(XPathE2ETier1Test, G10_T1_02_RoundHalfToPosInfNegZeroAndPrecision)
{
    expectInteger("xs:integer(fn:round(2.5))", 3);
    expectInteger("xs:integer(fn:round(-2.5))", -2);
    expectString("string(1 div fn:round(-0.5e0))", "-INF");
    expectTrue("fn:round(1.256, 2) eq 1.26");
    expectInteger("xs:integer(fn:round(1234, -2))", 1200);
}

TEST(XPathE2ETier1Test, G10_T1_03_SortWithKeyFunction)
{
    expectStrings(
        "fn:sort(('pear', 'fig', 'apple'), (), fn:string-length#1)",
        {"fig", "pear", "apple"});
}

TEST(XPathE2ETier1Test, G10_T1_04_FoldLeftFoldRightAndForEachPair)
{
    expectString(
        "fn:fold-left((1, 2, 3), '0', function($acc, $x){ $acc || '-' || $x })",
        "0-1-2-3");
    expectString(
        "fn:fold-right((1, 2, 3), '0', function($x, $acc){ $x || '-' || $acc })",
        "1-2-3-0");
    expectStrings(
        "fn:for-each-pair(('a', 'b'), (1, 2, 3), function($s, $n){ $s || $n })",
        {"a1", "b2"});
}

TEST(XPathE2ETier1Test, G10_T1_05_ApplyAndDeepEqual)
{
    expectString("fn:apply(fn:substring#3, ['abcdef', 2, 3])", "bcd");
    expectTrue(
        "fn:deep-equal((map{'a':1}, [2, xs:double('NaN')]), (map{'a':1.0}, [2, xs:double('NaN')]))");
}

TEST(XPathE2ETier1Test, G10_T1_06_GenerateId)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><item xml:id=\"i1\"/><item xml:id=\"i2\"/></r>");
    expectTrue(doc, "fn:generate-id(/r/item[1]) ne fn:generate-id(/r/item[2])");
    expectTrue(doc, "fn:generate-id(/r/item[1]) castable as xs:NCName");
}

TEST(XPathE2ETier1Test, G10_T1_07_DistinctValuesIndexOfMinMaxWithNaN)
{
    expectInteger(
        "count(fn:distinct-values((xs:double('NaN'), xs:double('NaN'), 1, 1.0)))",
        2);
    expectInteger(
        "fn:index-of((10, xs:double('NaN'), 20), xs:double('NaN'))",
        2);
    expectString("string(fn:min((1, xs:double('NaN'), -5)))", "NaN");
    expectString("string(fn:max((1, xs:double('NaN'), 99)))", "NaN");
}

TEST(XPathE2ETier1Test, G10_T1_08_SumPrecisionAndEmptyZero)
{
    expectBooleans(
        "(fn:sum((1, 2, 3)) instance of xs:integer, fn:abs(fn:sum((0.1, 0.2)) - 0.3) lt 1e-12)",
        {true, true});
    expectInteger("fn:sum((), 0)", 0);
}

// ============================================================================
// Group 11: math:* Namespace — All 14 Functions (6 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G11_T1_01_MathPiSinCosTan)
{
    expectBooleans(
        "(fn:abs(math:sin(math:pi() div 2) - 1.0e0) lt 1e-12, "
        "fn:abs(math:cos(math:pi()) + 1.0e0) lt 1e-12, "
        "fn:abs(math:tan(0.0e0)) lt 1e-12)",
        {true, true, true});
}

TEST(XPathE2ETier1Test, G11_T1_02_MathExpExp10LogLog10)
{
    expectBooleans(
        "(fn:abs(math:log(math:exp(2.0e0)) - 2.0e0) lt 1e-12, "
        "fn:abs(math:log10(math:exp10(3.0e0)) - 3.0e0) lt 1e-12)",
        {true, true});
}

TEST(XPathE2ETier1Test, G11_T1_03_MathPowAndSqrt)
{
    expectDouble("math:pow(2, 10)", 1024.0);
    expectDouble("math:sqrt(81)", 9.0);
    expectDouble("math:pow(9, 0.5)", 3.0);
}

TEST(XPathE2ETier1Test, G11_T1_04_MathAsinAcosAtan)
{
    expectBooleans(
        "(fn:abs(math:asin(1.0e0) - math:pi() div 2) lt 1e-12, "
        "fn:abs(math:acos(1.0e0)) lt 1e-12, "
        "fn:abs(math:atan(1.0e0) - math:pi() div 4) lt 1e-12)",
        {true, true, true});
}

TEST(XPathE2ETier1Test, G11_T1_05_MathAtan2Quadrants)
{
    expectBooleans(
        "(fn:abs(math:atan2(1.0e0, 1.0e0) - math:pi() div 4) lt 1e-12, "
        "fn:abs(math:atan2(-1.0e0, -1.0e0) + 3 * math:pi() div 4) lt 1e-12)",
        {true, true});
}

TEST(XPathE2ETier1Test, G11_T1_06_MathNumericPromotionToDouble)
{
    expectTrue("math:sqrt(16) instance of xs:double");
    expectTrue("math:pow(2, 3) instance of xs:double");
}

// ============================================================================
// Group 12: map:* Namespace & sameKey Equivalence (6 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G12_T1_01_MapEntryPutRemoveSizeContainsGet)
{
    expectTrue(
        "let $m := map:entry('a', 1) => map:put('b', 2) => map:remove('a') "
        "return map:size($m) eq 1 and not(map:contains($m, 'a')) and map:get($m, 'b') eq 2");
}

TEST(XPathE2ETier1Test, G12_T1_02_MapMergeModes)
{
    expectInteger("map:merge((map{'a':1}, map{'a':2}))?a", 1);
    expectInteger("map:merge((map{'a':1}, map{'a':2}), map{'duplicates':'use-last'})?a", 2);
    expectIntegers("map:merge((map{'a':1}, map{'a':2}), map{'duplicates':'combine'})?a", {1, 2});
}

TEST(XPathE2ETier1Test, G12_T1_03_MapForEachAndKeys)
{
    expectStrings(
        "fn:sort(map:for-each(map{'x':10, 'y':20}, function($k, $v){ $k || '=' || $v }))",
        {"x=10", "y=20"});
    expectStrings("fn:sort(map:keys(map{'b': 2, 'a': 1}))", {"a", "b"});
}

TEST(XPathE2ETier1Test, G12_T1_04_MapFindDeepSearch)
{
    expectIntegers(
        "fn:sort(map:find([map{'id': 1}, map{'nested': map{'id': 2}}, map{'other': 3}], 'id') => array:flatten())",
        {1, 2});
}

TEST(XPathE2ETier1Test, G12_T1_05_MapSameKeyNumericAndNegZeroAndNaN)
{
    expectStrings(
        "(map{1: 'hit'}?(1.0), map{0.0e0: 'zero'}?(-0.0e0), map{xs:double('NaN'): 'nan'}?(xs:float('NaN')))",
        {"hit", "zero", "nan"});
}

TEST(XPathE2ETier1Test, G12_T1_06_MapImmutability)
{
    expectIntegers(
        "let $m1 := map{'a':1}, $m2 := map:put($m1, 'b', 2) return (map:size($m1), map:size($m2))",
        {1, 2});
}

// ============================================================================
// Group 13: array:* Namespace — All 18 Functions (7 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G13_T1_01_ArraySquareVsCurlyAndSizeHeadTail)
{
    expectIntegers(
        "(array:size([(1, 2), ()]), array:size(array{(1, 2), ()}), "
        "array:head([10, 20]), array:size(array:tail([10, 20])))",
        {2, 2, 10, 1});
}

TEST(XPathE2ETier1Test, G13_T1_02_ArrayAppendPutInsertBeforeRemove)
{
    expectIntegers(
        "[1, 2] => array:append(3) => array:put(2, 20) => array:insert-before(1, 0) => array:remove(3) => array:flatten()",
        {0, 1, 3});
}

TEST(XPathE2ETier1Test, G13_T1_03_ArraySubarrayReverseJoin)
{
    expectIntegers(
        "array:subarray([10, 20, 30, 40], 2, 2) => array:reverse() => array:flatten()",
        {30, 20});
    expectInteger("array:join(([1], [2, 3])) => array:size()", 3);
}

TEST(XPathE2ETier1Test, G13_T1_04_ArrayFlattenDeepNestedAndEmpty)
{
    expectIntegers("array:flatten([1, [2, (3, 4)], [], [[5]]])", {1, 2, 3, 4, 5});
}

TEST(XPathE2ETier1Test, G13_T1_05_ArrayForEachFilterForEachPair)
{
    expectIntegers(
        "array:for-each([1, 2, 3], function($x){ $x * 10 }) => array:flatten()",
        {10, 20, 30});
    expectIntegers(
        "array:filter([1, 2, 3, 4], function($x){ $x mod 2 = 0 }) => array:flatten()",
        {2, 4});
    expectStrings(
        "array:for-each-pair(['a', 'b'], [1, 2, 3], function($s, $n){ $s || $n }) => array:flatten()",
        {"a1", "b2"});
}

TEST(XPathE2ETier1Test, G13_T1_06_ArrayFoldLeftAndFoldRight)
{
    expectString(
        "array:fold-left(['a', 'b'], '0', function($acc, $x){ $acc || '-' || $x })",
        "0-a-b");
    expectString(
        "array:fold-right(['a', 'b'], '0', function($x, $acc){ $x || '-' || $acc })",
        "a-b-0");
}

TEST(XPathE2ETier1Test, G13_T1_07_ArraySortWithKeyFunction)
{
    expectStrings(
        "array:sort(['pear', 'fig', 'apple'], (), fn:string-length#1) => array:flatten()",
        {"fig", "pear", "apple"});
}

// ============================================================================
// Group 14: Collations (6 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G14_T1_01_HtmlAsciiCaseInsensitiveStringOps)
{
    constexpr const char *kHtmlCi = "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive";
    Document doc = makeStubDoc();
    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(doc.getNativeDoc()));
    ctx.setVariable("u", lxml2::xpath::XdmValue::fromString(kHtmlCi));
    expectInteger(doc, "fn:compare('Hello', 'hELLO', $u)", ctx, 0);
    expectTrue(doc, "fn:contains('Hello World', 'world', $u)", ctx);
    expectTrue(doc, "fn:starts-with('AbC', 'aB', $u)", ctx);
    expectTrue(doc, "fn:ends-with('AbC', 'bc', $u)", ctx);
}

TEST(XPathE2ETier1Test, G14_T1_02_HtmlAsciiCISubstringBeforeAndAfter)
{
    constexpr const char *kHtmlCi = "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive";
    Document doc = makeStubDoc();
    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(doc.getNativeDoc()));
    ctx.setVariable("u", lxml2::xpath::XdmValue::fromString(kHtmlCi));
    expectString(doc, "fn:substring-before('Key=Value', 'key=', $u)", ctx, "");
    expectString(doc, "fn:substring-after('Key=Value', 'key=', $u)", ctx, "Value");
}

TEST(XPathE2ETier1Test, G14_T1_04_UnicodeCaseFoldDistinctAndIndexOf)
{
    constexpr const char *kCaseFold = "http://www.w3.org/2010/09/qt-fots-catalog/collation/caseblind";
    Document doc = makeStubDoc();
    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(doc.getNativeDoc()));
    ctx.setVariable("cf", lxml2::xpath::XdmValue::fromString(kCaseFold));
    expectInteger(doc, "count(fn:distinct-values(('Caf\xC3\xA9', 'caf\xC3\xA9', 'CAF\xC3\x89'), $cf))", ctx, 1);
    expectInteger(doc, "fn:index-of(('alpha', 'Beta'), 'beta', $cf)", ctx, 2);
}

TEST(XPathE2ETier1Test, G14_T1_06_DeepEqualWithCollation)
{
    expectTrue(
        "fn:deep-equal(('A', 'B'), ('a', 'b'), "
        "'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive')");
}

// ============================================================================
// Group 15: Public DOM API, FindXPath & Baseline Integration (6 tests)
// ============================================================================

TEST(XPathE2ETier1Test, G15_T1_01_DocumentAndNodeFindXPath)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<root><sec id=\"1\"><p>a</p><p>b</p></sec><sec id=\"2\"><p>c</p></sec></root>");
    QueryResult res = doc.FindXPath("//sec[@id='1']/p");
    ASSERT_EQ(res.size(), 2u);
    EXPECT_EQ(res[0]->Text().value_or(""), "a");
    EXPECT_EQ(res[1]->Text().value_or(""), "b");

    QueryResult secs = doc.FindXPath("//sec[@id='1']");
    ASSERT_EQ(secs.size(), 1u);
    QueryResult sub = secs[0]->FindXPath("./p");
    ASSERT_EQ(sub.size(), 2u);
    EXPECT_EQ(sub[0]->Text().value_or(""), "a");
    EXPECT_EQ(sub[1]->Text().value_or(""), "b");
}

TEST(XPathE2ETier1Test, G15_T1_02_XPathExprPtrPrecompilationAndReuse)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    auto expr = lxml2::xpath::XPathParser::Create("//item[@active='true']");
    ASSERT_NE(expr, nullptr);

    Document doc1 = parseXmlDoc("<r><item active=\"true\">one</item><item active=\"false\">two</item></r>");
    Document doc2 = parseXmlDoc("<r><item active=\"true\">x</item><item active=\"true\">y</item></r>");

    QueryResult r1 = doc1.FindXPath(expr);
    QueryResult r2 = doc2.FindXPath(expr);
    ASSERT_EQ(r1.size(), 1u);
    ASSERT_EQ(r2.size(), 2u);
    EXPECT_EQ(r1[0]->Text().value_or(""), "one");
    EXPECT_EQ(r2[1]->Text().value_or(""), "y");

    auto rootNode = doc2.FindXPath("/r");
    ASSERT_EQ(rootNode.size(), 1u);
    auto v = rootNode[0]->EvaluateXPath(expr);
    EXPECT_EQ(v.size(), 2u);
}

TEST(XPathE2ETier1Test, G15_T1_03_ContextVarsNamespacesAndCustomFunction)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc(
        "<shop xmlns:ns=\"urn:shop\">"
        "<ns:item><ns:price>40</ns:price></ns:item>"
        "<ns:item><ns:price>100</ns:price></ns:item>"
        "</shop>");

    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(doc.getNativeDoc()));
    ctx.setVariable("threshold", lxml2::xpath::XdmValue::fromInteger(50));
    ctx.setNamespace("ns", "urn:shop");
    ctx.registerFunction("local:tax", 1, [](const std::vector<lxml2::xpath::XdmValue> &args, lxml2::xpath::XPathContext &) {
        const double price = args[0].empty() ? 0.0 : args[0][0].asAtomic().asDouble();
        return lxml2::xpath::XdmValue::fromDouble(price * 1.1);
    });

    const auto val = doc.EvaluateXPath("//ns:item[ns:price > $threshold]/local:tax(number(ns:price))", ctx);
    ASSERT_EQ(val.size(), 1u);
    EXPECT_NEAR(val[0].asAtomic().asDouble(), 110.0, 1e-9);
}

TEST(XPathE2ETier1Test, G15_T1_04_BaselineSetOpsRangeAndConcat)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<r><a k=\"1\"/><b k=\"2\"/><c k=\"3\"/></r>");
    expectStrings(doc, "(/r/* except /r/b)/@k ! string(.)", {"1", "3"});
    expectStrings(doc, "((1 to 3) ! ('n' || .))", {"n1", "n2", "n3"});
    expectStrings(doc, "((/r/a | /r/b) intersect (/r/b | /r/c)) ! name()", {"b"});
}

TEST(XPathE2ETier1Test, G15_T1_05_QuantifiersSomeEveryAndIfThenElse)
{
    expectBooleans(
        "(every $x in (2, 4, 6) satisfies $x mod 2 = 0, "
        "some $x in (1, 3, 4) satisfies $x mod 2 = 0)",
        {true, true});
    expectString("if (2 lt 3) then 'yes' else 'no'", "yes");
}

TEST(XPathE2ETier1Test, G15_T1_06_NodeEvaluateXPathRelativeVsRoot)
{
    LXQ_SKIP_XML_ON_LEXBOR();
    Document doc = parseXmlDoc("<root version=\"3\"><mid><leaf>hi</leaf></mid></root>");
    QueryResult leaves = doc.FindXPath("//leaf");
    ASSERT_EQ(leaves.size(), 1u);
    const Node leaf = *leaves[0];
    checkIntegerValue(leaf.EvaluateXPath("count(ancestor::*)"), 2, "count(ancestor::*)");
    checkStringValue(leaf.EvaluateXPath("string(/root/@version)"), "3", "string(/root/@version)");
}

} // namespace

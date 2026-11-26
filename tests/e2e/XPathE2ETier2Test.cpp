#include "E2ETestHelpers.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace
{

using namespace lxml2::e2e;

// ============================================================================
// Group 1: Temporal, Duration & QName Boundary/Error Cases (8 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G1_T2_01_NoYearZeroProlepticGregorian)
{
    expectTrue("xs:date('-0001-12-31') + xs:dayTimeDuration('P1D') eq xs:date('0001-01-01')");
    expectXPathError("xs:date('0000-01-01')", "FORG0001");
}

TEST(XPathE2ETier2Test, G1_T2_02_DateTimeStampMissingTimezone)
{
    expectXPathError("xs:dateTimeStamp('2025-06-15T10:30:00')", "FORG0001");
}

TEST(XPathE2ETier2Test, G1_T2_03_TimezoneBounds)
{
    expectString("string(xs:time('12:00:00+14:00'))", "12:00:00+14:00");
    expectString("string(xs:time('12:00:00-14:00'))", "12:00:00-14:00");
    expectXPathError("xs:time('12:00:00+14:01')", "FORG0001");
    expectXPathError("xs:time('12:00:00-14:01')", "FORG0001");
}

TEST(XPathE2ETier2Test, G1_T2_04_InvalidCalendarDatesAndTimes)
{
    expectXPathError("xs:date('2023-02-29')", "FORG0001");
    expectXPathError("xs:date('2024-04-31')", "FORG0001");
    expectXPathError("xs:time('24:00:01')", "FORG0001");
}

TEST(XPathE2ETier2Test, G1_T2_05_DurationOrderingForbiddenVsEquality)
{
    expectXPathError("xs:duration('P1Y') lt xs:duration('P2Y')", "XPTY0004");
    expectTrue("xs:duration('P1Y') eq xs:duration('P12M')");
    expectFalse("xs:duration('P1Y') eq xs:duration('P365D')");
}

TEST(XPathE2ETier2Test, G1_T2_06_DurationDivisionByZeroAndNaN)
{
    expectXPathErrorAny("xs:dayTimeDuration('P1D') div 0", {"FOAR0001", "FODT0002"});
    expectXPathErrorAny("xs:dayTimeDuration('P1D') * xs:double('NaN')", {"FODT0002", "FOCA0005"});
    expectXPathError("xs:dayTimeDuration('P1D') div xs:dayTimeDuration('PT0S')", "FOAR0001");
}

TEST(XPathE2ETier2Test, G1_T2_07_ZonedVsUnzonedComparisonConsistency)
{
    expectTrue(
        "let $tz := fn:implicit-timezone(), "
        "$zoned := xs:dateTime('2025-01-01T12:00:00Z'), "
        "$unzoned := xs:dateTime('2025-01-01T12:00:00') "
        "return ($zoned - $unzoned) eq (xs:dateTime('2025-01-01T12:00:00Z') - fn:adjust-dateTime-to-timezone($unzoned, $tz))");
}

TEST(XPathE2ETier2Test, G1_T2_08_GregorianTypesAndLeapDay)
{
    expectString("string(xs:gMonthDay('--02-29'))", "--02-29");
    expectXPathError("xs:gMonth('--13')", "FORG0001");
    expectXPathError("xs:gYear('0000')", "FORG0001");
    expectXPathError("xs:gDay('---32')", "FORG0001");
}

// ============================================================================
// Group 2: Casting, Constructors & SequenceType Boundary/Error Cases (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G2_T2_01_TreatAsFailureRaisesXPDY0050)
{
    expectXPathError("'abc' treat as xs:integer", "XPDY0050");
    expectXPathError("() treat as item()+", "XPDY0050");
}

TEST(XPathE2ETier2Test, G2_T2_02_CastDisallowedCrossCategory)
{
    expectXPathError("xs:date('2025-01-01') cast as xs:integer", "XPTY0004");
    expectFalse("xs:date('2025-01-01') castable as xs:integer");
}

TEST(XPathE2ETier2Test, G2_T2_03_CastInvalidLexicalAndRange)
{
    expectXPathError("'abc' cast as xs:integer", "FORG0001");
    expectXPathError("'128' cast as xs:byte", "FORG0001");
    expectXPathError("'-1' cast as xs:unsignedInt", "FORG0001");
    expectXPathError("'not_ncname:x' cast as xs:NCName", "FORG0001");
    expectXPathError("'ZZ' cast as xs:hexBinary", "FORG0001");
}

TEST(XPathE2ETier2Test, G2_T2_04_QNameCastingStaticVsDynamicRules)
{
    expectTrue("'foo' cast as xs:QName instance of xs:QName");
    expectXPathError("let $s := 'foo' return $s cast as xs:QName", "XPTY0004");
    expectXPathError("() cast as xs:QName", "XPTY0004");
}

TEST(XPathE2ETier2Test, G2_T2_05_EmptyOrMultiItemCastWithoutOptional)
{
    expectXPathError("() cast as xs:string", "XPTY0004");
    expectXPathError("(1, 2) cast as xs:integer", "XPTY0004");
}

TEST(XPathE2ETier2Test, G2_T2_06_FloatDoubleOverflowUnderflowAndInfToDecimal)
{
    expectTrue("(xs:double('1e39') cast as xs:float) eq xs:float('INF')");
    expectTrue("(xs:double('1e-50') cast as xs:float) eq xs:float(0)");
    expectXPathErrorAny("xs:double('INF') cast as xs:decimal", {"FOCA0002", "FORG0001"});
}

TEST(XPathE2ETier2Test, G2_T2_07_EmptySequenceAndOccurrenceEdgeCases)
{
    expectBooleans(
        "(() instance of empty-sequence(), "
        "() instance of item()*, "
        "() instance of item()+, "
        "(1, 'a') instance of xs:integer+)",
        {true, true, false, false});
}

// ============================================================================
// Group 3: Axes, Namespaces, HTML/XML NameTest & KindTests Boundary (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G3_T2_01_DistinctOwnerElementNamespaceIdentity)
{
    Document doc = parseXmlDoc("<r xmlns:p=\"urn:p\"><c/></r>");
    expectFalse(doc, "/r/namespace::p is /r/c/namespace::p");
    expectTrue(doc, "/r/namespace::p << /r/c/namespace::p");
    expectInteger(doc, "count(/r/namespace::p | /r/c/namespace::p)", 2);
}

TEST(XPathE2ETier2Test, G3_T2_02_NamespaceAxisWildcardRules)
{
    Document doc = parseXmlDoc("<r xmlns:p=\"urn:p\"/>");
    expectInteger(doc, "count(/r/namespace::p:*)", 0);
    expectString(doc, "string(/r/namespace::*:p)", "urn:p");
    expectString(doc, "string(/r/namespace::Q{}p)", "urn:p");
}

TEST(XPathE2ETier2Test, G3_T2_03_DocumentNodeElementMismatch)
{
    Document doc = parseXmlDoc("<root/>");
    expectEmpty(doc, "/self::document-node(element(other))");
    expectFalse(doc, "/ instance of document-node(element(other))");
}

TEST(XPathE2ETier2Test, G3_T2_04_ProcessingInstructionInvalidNCName)
{
    Document doc = parseXmlDoc("<r><?pi val?></r>");
    for (std::string_view expr : {"//processing-instruction('a:b')", "//processing-instruction('')"})
    {
        try
        {
            (void)doc.EvaluateXPath(expr);
            ADD_FAILURE() << "Expected ParseException or XPST0003 for: " << expr;
        }
        catch (const lxml2::ParseException &)
        {
            SUCCEED();
        }
        catch (const lxml2::XPathException &e)
        {
            EXPECT_TRUE(e.code() == "XPST0003" || e.code() == "FORG0001")
                << "Unexpected code " << e.code() << " for: " << expr;
        }
    }
}

TEST(XPathE2ETier2Test, G3_T2_05_CdataCoalescedAsTextNodes)
{
    Document doc = parseXmlDoc("<r>hello <![CDATA[world]]></r>");
    expectString(doc, "string(/r)", "hello world");
    expectTrue(doc, "count(/r/text()) >= 1");
    expectTrue(doc, "every $t in /r/text() satisfies $t instance of text()");
}

TEST(XPathE2ETier2Test, G3_T2_06_AttributesAndNamespacesExcludedFromChildDescendant)
{
    Document doc = parseXmlDoc("<r a=\"1\" xmlns:p=\"urn:p\"><c b=\"2\"/></r>");
    expectInteger(doc, "count(/r/descendant::attribute())", 0);
    expectInteger(doc, "count(/r/child::namespace-node())", 0);
}

TEST(XPathE2ETier2Test, G3_T2_07_CrossDocumentDeterministicOrderAndUnion)
{
    Document d1 = parseXmlDoc("<root id=\"1\"/>");
    Document d2 = parseXmlDoc("<root id=\"2\"/>");
    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(d1.getDoc()));
    ctx.setVariable("d1", lxml2::xpath::XdmValue::fromNode(lxml2::xpath::NodeHandle::fromDoc(d1.getDoc())));
    ctx.setVariable("d2", lxml2::xpath::XdmValue::fromNode(lxml2::xpath::NodeHandle::fromDoc(d2.getDoc())));

    expectInteger(d1, "count($d1/root | $d2/root | $d1/root)", ctx, 2);
    expectTrue(d1, "($d1/root << $d2/root) ne ($d2/root << $d1/root)", ctx);
}

// ============================================================================
// Group 4: Lexer, Parser & 3.1/XQuery Control Flow Boundary/Error (8 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G4_T2_01_TryCatchDoesNotCatchStaticSyntaxError)
{
    expectParseError("try { 1 + } catch * { 'caught' }");
}

TEST(XPathE2ETier2Test, G4_T2_02_TryCatchMultiCatchListAndRethrow)
{
    expectXPathError(
        "try { 1 idiv 0 } catch err:XPTY0004 | err:FOAR0002 { 'other' }",
        "FOAR0001");
}

TEST(XPathE2ETier2Test, G4_T2_03_SwitchIncomparableTypesUseDeepEqual)
{
    expectString(
        "switch ('abc') case 1 return 'int' case 'abc' return 'str' default return 'def'",
        "str");
}

TEST(XPathE2ETier2Test, G4_T2_04_LexerMalformedTokensAndUnterminatedComments)
{
    expectParseError("1abc");
    expectParseError("10div 2");
    expectParseError("Q{urn:x} local");
    expectParseError("Q {urn:x}a");
    expectParseError("(: a (: b :) ");
}

TEST(XPathE2ETier2Test, G4_T2_05_WhitespaceSensitiveColonInMapVsQName)
{
    Document doc = parseXmlDoc("<r xmlns:a=\"urn:a\"><a:b>prefixed</a:b><a>child_a</a></r>");
    expectString(doc, "string(/r/a:b/text())", "prefixed");
    expectString(doc, "/r/map { a : 'val' }?child_a", "val");
    expectInteger("let $k := 'x' return map{$k:1}?x", 1);
}

TEST(XPathE2ETier2Test, G4_T2_06_UnaryLookupWithoutContextItem)
{
    expectXPathError("let $f := function() { ?a } return $f()", "XPDY0002");
}

TEST(XPathE2ETier2Test, G4_T2_07_IntegerLiteralOverflowSafety)
{
    Document doc = makeStubDoc();
    constexpr std::string_view kHugeInt = "99999999999999999999999999999999999999";
    try
    {
        const auto val = doc.EvaluateXPath(kHugeInt);
        ASSERT_EQ(val.size(), 1u);
        ASSERT_TRUE(val[0].isAtomic());
        EXPECT_EQ(val[0].asAtomic().asString(), kHugeInt);
    }
    catch (const lxml2::ParseException &)
    {
        SUCCEED();
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_EQ(e.code(), "FOAR0002");
    }
}

TEST(XPathE2ETier2Test, G4_T2_08_Utf8NCNameVsInvalidLeadingDigit)
{
    Document doc = parseXmlDoc(
        "<caf\xC3\xA9 xmlns:\xCF\x80=\"urn:pi\"><\xCF\x80:item>42</\xCF\x80:item></caf\xC3\xA9>");
    expectString(doc, "string(/caf\xC3\xA9/\xCF\x80:item/text())", "42");
    expectParseError("1caf\xC3\xA9");
}

// ============================================================================
// Group 5: IEEE-754, untypedAtomic, Node Order & Focus Boundary (8 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G5_T2_01_NaNComparisonSemantics)
{
    expectBooleans(
        "(xs:double('NaN') = xs:double('NaN'), "
        "xs:double('NaN') != xs:double('NaN'), "
        "xs:double('NaN') < 0, "
        "xs:double('NaN') > 0)",
        {false, true, false, false});
}

TEST(XPathE2ETier2Test, G5_T2_02_FOAR0001DivisionAndModuloByZero)
{
    expectXPathError("1 div 0", "FOAR0001");
    expectXPathError("1.0 div 0.0", "FOAR0001");
    expectXPathError("5 idiv 0", "FOAR0001");
    expectXPathError("5.0 idiv 0.0", "FOAR0001");
    expectXPathError("5e0 idiv 0e0", "FOAR0001");
    expectXPathError("5 mod 0", "FOAR0001");
    expectXPathError("5.0 mod 0.0", "FOAR0001");
}

TEST(XPathE2ETier2Test, G5_T2_03_FOAR0002IdivNaNInfAndInt64MinSafety)
{
    expectXPathError("xs:double('NaN') idiv 1", "FOAR0002");
    expectXPathError("xs:double('INF') idiv 1", "FOAR0002");

    Document doc = makeStubDoc();
    for (std::string_view expr : {"(-9223372036854775807 - 1) idiv -1", "-(-9223372036854775807 - 1)"})
    {
        try
        {
            const auto val = doc.EvaluateXPath(expr);
            ASSERT_EQ(val.size(), 1u);
            EXPECT_EQ(val[0].asAtomic().asString(), "9223372036854775808") << "expr: " << expr;
        }
        catch (const lxml2::XPathException &e)
        {
            EXPECT_EQ(e.code(), "FOAR0002") << "expr: " << expr;
        }
    }
}

TEST(XPathE2ETier2Test, G5_T2_04_UntypedAtomicValueVsGeneralErrors)
{
    Document doc = parseXmlDoc("<r><n>1</n><t>abc</t></r>");
    expectXPathError(doc, "/r/n eq 1", "XPTY0004");
    expectXPathError(doc, "'1' = 1", "XPTY0004");
    expectXPathError(doc, "/r/t = 1", "FORG0001");
    expectXPathError(doc, "/r/n = fn:QName('', 'n')", "XPTY0004");
}

TEST(XPathE2ETier2Test, G5_T2_05_ClosureFocusAbsentRaisesXPDY0002)
{
    Document doc = parseXmlDoc("<r/>");
    expectXPathError(doc, "let $f := function() { . } return $f()", "XPDY0002");
    expectXPathError(doc, "let $g := function() { position() } return $g()", "XPDY0002");
}

TEST(XPathE2ETier2Test, G5_T2_06_NodeOrderOnNonNodeOrMultiNodeSequence)
{
    Document doc = parseXmlDoc("<a><b/><c/></a>");
    expectXPathError(doc, "1 is 1", "XPTY0004");
    expectXPathError(doc, "/a/* << /a", "XPTY0004");
}

TEST(XPathE2ETier2Test, G5_T2_07_EvalGuardThrowsXPathExceptionNotParseException)
{
    Document doc = makeStubDoc();
    constexpr std::string_view kDeepRec =
        "let $f := function($f, $n) { if ($n <= 0) then 0 else $f($f, $n - 1) } "
        "return $f($f, 10000)";
    try
    {
        (void)doc.EvaluateXPath(kDeepRec);
        ADD_FAILURE() << "Expected runtime XPathException from recursion/op limit";
    }
    catch (const lxml2::ParseException &e)
    {
        ADD_FAILURE() << "EvalGuard must throw XPathException, not ParseException: " << e.what();
    }
    catch (const lxml2::XPathException &e)
    {
        EXPECT_FALSE(std::string(e.what()).empty());
    }

    expectString(
        doc,
        "try { let $f := function($f, $n) { if ($n <= 0) then 0 else $f($f, $n - 1) } "
        "return string($f($f, 10000)) } catch * { 'caught' }",
        "caught");
}

TEST(XPathE2ETier2Test, G5_T2_08_CrossTypeNumericPromotion)
{
    expectBooleans(
        "((1 + 2.5) instance of xs:decimal, "
        "(1 + xs:float(2.5)) instance of xs:float, "
        "(xs:float(1) + 2.5e0) instance of xs:double)",
        {true, true, true});
}

// ============================================================================
// Group 6: fn:analyze-string & XSD Regex Boundary/Error Cases (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G6_T2_01_FORX0001InvalidRegexFlags)
{
    expectXPathError("fn:matches('abc', 'a', 'g')", "FORX0001");
    expectXPathError("fn:analyze-string('abc', 'a', 'z')", "FORX0001");
}

TEST(XPathE2ETier2Test, G6_T2_02_FORX0002MalformedRegexPattern)
{
    expectXPathError("fn:matches('a', '[unclosed')", "FORX0002");
    expectXPathError("fn:matches('a', '\\p{NoSuchBlock}')", "FORX0002");
    expectXPathError("fn:matches('a', '[a-z-[m-n]x]')", "FORX0002");
}

TEST(XPathE2ETier2Test, G6_T2_03_FORX0003ZeroLengthMatch)
{
    expectTrue("fn:matches('abc', 'a*')");
    expectXPathError("fn:analyze-string('abc', 'a*')", "FORX0003");
    expectXPathError("fn:replace('abc', '^', 'x')", "FORX0003");
    expectXPathError("fn:tokenize('abc', 'b*')", "FORX0003");
}

TEST(XPathE2ETier2Test, G6_T2_04_FORX0004InvalidReplacementString)
{
    expectXPathError("fn:replace('abc', 'a', '$')", "FORX0004");
    expectXPathError("fn:replace('abc', 'a', '\\')", "FORX0004");
    expectXPathError("fn:replace('abc', 'a', '$x')", "FORX0004");
    expectString("fn:replace('abc', 'a', '\\$')", "$bc");
    expectString("fn:replace('abc', 'a', '\\\\')", "\\bc");
}

TEST(XPathE2ETier2Test, G6_T2_05_EmptyStringInputAnalyzeStringAndTokenize)
{
    expectInteger("count(fn:analyze-string('', 'a')/*)", 0);
    expectInteger("count(fn:tokenize('', ','))", 0);
}

TEST(XPathE2ETier2Test, G6_T2_06_FlagQCombinedWithIAndLiteralDollarInReplace)
{
    expectTrue("fn:matches('A.B', 'a.b', 'qi')");
    expectString("fn:replace('x$1y', '$1', '$0', 'q')", "x$0y");
}

TEST(XPathE2ETier2Test, G6_T2_07_OptionalUncapturedGroupOmittedInAnalyzeString)
{
    expectStrings(
        "fn:analyze-string('ab', '(a)(x)?(b)')//fn:group ! (@nr || '=' || .)",
        {"1=a", "3=b"});
}

// ============================================================================
// Group 7: fn:serialize Boundary/Error Cases (6 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G7_T2_01_SENR0001AttributeNamespaceOrFunction)
{
    Document doc = parseXmlDoc("<r a=\"1\"/>");
    expectXPathError(doc, "fn:serialize(/r/@a)", "SENR0001");
    expectXPathError(doc, "fn:serialize(/r/namespace::xml)", "SENR0001");
    expectXPathError(doc, "fn:serialize(function($x){$x})", "SENR0001");
}

TEST(XPathE2ETier2Test, G7_T2_02_InvalidSerializationParameters)
{
    Document doc = parseXmlDoc("<a/>");
    expectXPathErrorAny(doc, "fn:serialize(/a, map{'method': 'bogus'})", {"SEPM0016", "SEPM0017"});
    expectXPathErrorAny(doc, "fn:serialize(/a, map{'indent': 'maybe'})", {"SEPM0017", "SEPM0016"});
}

TEST(XPathE2ETier2Test, G7_T2_03_JsonSerializationErrors)
{
    expectXPathError("fn:serialize(xs:double('NaN'), map{'method': 'json'})", "SERE0020");
    expectXPathError("fn:serialize(function(){1}, map{'method': 'json'})", "SERE0021");
    expectXPathError("fn:serialize((1, 2), map{'method': 'json'})", "SERE0023");
}

TEST(XPathE2ETier2Test, G7_T2_04_EmptySequenceSerialization)
{
    expectString("fn:serialize(())", "");
    expectString("fn:serialize((), map{'method': 'json'})", "null");
}

TEST(XPathE2ETier2Test, G7_T2_05_XmlEscapingPreserved)
{
    Document doc = parseXmlDoc("<r a=\"x&amp;&quot;y\">1&lt;2</r>");
    expectTrue(
        doc,
        "let $s := fn:serialize(/r, map{'omit-xml-declaration': true()}) "
        "return contains($s, '&amp;') and contains($s, '1&lt;2')");
}

TEST(XPathE2ETier2Test, G7_T2_06_Utf8MultiBytePreservationInJson)
{
    expectTrue(
        "let $v := '\xE2\x82\xAC caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E', "
        "$s := fn:serialize(map{'emoji': $v}, map{'method': 'json'}) "
        "return fn:parse-json($s)?emoji eq $v");
}

// ============================================================================
// Group 8: fn:format-* Boundary/Error Cases (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G8_T2_01_FODF1280UnknownDecimalFormat)
{
    expectXPathError("fn:format-number(10, '#0', 'unknown-format')", "FODF1280");
}

TEST(XPathE2ETier2Test, G8_T2_02_FODF1310InvalidNumberAndIntegerPictures)
{
    expectXPathError("fn:format-number(10, '0.0.0')", "FODF1310");
    expectXPathError("fn:format-number(10, '1;2;3')", "FODF1310");
    expectXPathError("fn:format-number(10, '')", "FODF1310");
    expectXPathError("fn:format-integer(10, '')", "FODF1310");
}

TEST(XPathE2ETier2Test, G8_T2_03_FormatNumberNaNInfAndEmpty)
{
    expectString("fn:format-number(xs:double('NaN'), '#0.0')", "NaN");
    expectString("fn:format-number(xs:double('-INF'), '#0.0')", "-Infinity");
    expectEmpty("fn:format-number((), '#0')");
}

TEST(XPathE2ETier2Test, G8_T2_04_FOFD1340MalformedDateTimePicture)
{
    expectXPathError("fn:format-date(xs:date('2025-01-01'), '[Y')", "FOFD1340");
    expectXPathError("fn:format-date(xs:date('2025-01-01'), ']')", "FOFD1340");
    expectXPathError("fn:format-time(xs:time('12:00:00'), '[Q]')", "FOFD1340");
}

TEST(XPathE2ETier2Test, G8_T2_05_FOFD1350InvalidComponentForDateOrTime)
{
    expectXPathError("fn:format-date(xs:date('2025-01-01'), '[H01]')", "FOFD1350");
    expectXPathError("fn:format-time(xs:time('12:00:00'), '[Y0001]')", "FOFD1350");
}

TEST(XPathE2ETier2Test, G8_T2_06_FormatIntegerZeroNegativeRomanAndEmpty)
{
    expectEmpty("fn:format-integer((), '00')");
    expectString("fn:format-integer(0, 'I')", "0");
    expectString("fn:format-integer(-5, 'I')", "-V");
}

TEST(XPathE2ETier2Test, G8_T2_07_FormatDateTimeUnzonedWithZComponent)
{
    expectString(
        "fn:normalize-space(fn:format-dateTime(xs:dateTime('2025-01-01T12:00:00'), '[Y]-[M01]-[D01] [Z]'))",
        "2025-01-01");
}

// ============================================================================
// Group 9: JSON & XML Boundary/Error Cases (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G9_T2_01_FOJS0001SyntaxErrorsAndTrailingGarbage)
{
    expectXPathError("fn:parse-json('{bad}')", "FOJS0001");
    expectXPathError("fn:parse-json('[1,]')", "FOJS0001");
    expectXPathError("fn:parse-json('{\"a\":1} extra')", "FOJS0001");
    expectXPathError("fn:json-to-xml('')", "FOJS0001");
}

TEST(XPathE2ETier2Test, G9_T2_02_FOJS0003DefaultDuplicatesReject)
{
    expectXPathError("fn:parse-json('{\"a\":1,\"a\":2}')", "FOJS0003");
    expectXPathError("fn:json-to-xml('{\"a\":1,\"a\":2}')", "FOJS0003");
}

TEST(XPathE2ETier2Test, G9_T2_03_FOJS0005InvalidOptions)
{
    expectXPathError("fn:parse-json('{}', map{'duplicates':'retain'})", "FOJS0005");
    expectXPathError("fn:parse-json('{}', map{'liberal':'yes'})", "FOJS0005");
    Document nullDoc = parseXmlDoc("<fn:null xmlns:fn=\"http://www.w3.org/2005/xpath-functions\"/>");
    expectXPathError(nullDoc, "fn:xml-to-json(/*, map{'indent':'bad'})", "FOJS0005");
}

TEST(XPathE2ETier2Test, G9_T2_04_FOJS0006InvalidXmlForXmlToJson)
{
    Document otherDoc = parseXmlDoc("<other/>");
    expectXPathError(otherDoc, "fn:xml-to-json(/*)", "FOJS0006");

    Document nanDoc = parseXmlDoc(
        "<fn:map xmlns:fn=\"http://www.w3.org/2005/xpath-functions\">"
        "<fn:number key=\"n\">nan</fn:number></fn:map>");
    expectXPathError(nanDoc, "fn:xml-to-json(/*)", "FOJS0006");

    Document missingKeyDoc = parseXmlDoc(
        "<fn:map xmlns:fn=\"http://www.w3.org/2005/xpath-functions\">"
        "<fn:string>missing-key</fn:string></fn:map>");
    expectXPathError(missingKeyDoc, "fn:xml-to-json(/*)", "FOJS0006");
}

TEST(XPathE2ETier2Test, G9_T2_05_FOJS0007InvalidJsonEscapeInXmlToJson)
{
    Document badEscapeDoc = parseXmlDoc(
        "<fn:string xmlns=\"http://www.w3.org/2005/xpath-functions\" escaped=\"true\">\\q</fn:string>");
    expectXPathError(badEscapeDoc, "fn:xml-to-json(/*)", "FOJS0007");
}

TEST(XPathE2ETier2Test, G9_T2_06_ParseJsonEscapeAndFallbackMutuallyExclusive)
{
    expectXPathError(
        "fn:parse-json('\"{}\"', map{'escape': true(), 'fallback': function($s){$s}})",
        "FOJS0005");
}

TEST(XPathE2ETier2Test, G9_T2_07_JsonFunctionsEmptySequenceInput)
{
    expectEmpty("fn:parse-json(())");
    expectEmpty("fn:json-to-xml(())");
    expectEmpty("fn:xml-to-json(())");
}

// ============================================================================
// Group 10: Sequence, HOF, Node & Existing Function Fixes Boundary (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G10_T2_01_SubstringNaNInfAndNonPositiveStart)
{
    expectStrings(
        "(fn:substring('abc', xs:double('NaN')), "
        "fn:substring('abc', 0, 2), "
        "fn:substring('abc', -1, 4), "
        "fn:substring('abc', 2, xs:double('INF')))",
        {"", "a", "ab", "bc"});
}

TEST(XPathE2ETier2Test, G10_T2_02_MinMaxHeterogeneousTypes)
{
    expectXPathErrorAny("fn:min((1, 'a'))", {"FORG0006", "XPTY0004"});
    expectXPathErrorAny("fn:max((xs:date('2025-01-01'), 1))", {"FORG0006", "XPTY0004"});
}

TEST(XPathE2ETier2Test, G10_T2_03_ApplyArityMismatch)
{
    expectXPathErrorAny("fn:apply(fn:substring#2, ['abc'])", {"FOAP0001", "XPTY0004"});
}

TEST(XPathE2ETier2Test, G10_T2_04_GenerateIdBoundaryAndErrors)
{
    Document doc = parseXmlDoc("<r><a/><b/></r>");
    expectString(doc, "fn:generate-id(())", "");
    expectXPathError(doc, "fn:generate-id((/r/a, /r/b))", "XPTY0004");
    expectXPathError(doc, "let $f := function() { fn:generate-id() } return $f()", "XPDY0002");
}

TEST(XPathE2ETier2Test, G10_T2_05_IdWithDetachedOrphanOrNonNode)
{
    Document doc = parseXmlDoc("<r/>");
    std::unique_ptr<xmlNode, decltype(&xmlFreeNode)> orphan(
        xmlNewNode(nullptr, BAD_CAST "orphan"), xmlFreeNode);
    ASSERT_NE(orphan, nullptr);

    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(doc.getDoc()));
    ctx.setVariable("orphan", lxml2::xpath::XdmValue::fromNode(
        lxml2::xpath::NodeHandle::fromNode(orphan.get())));
    expectXPathError(doc, "fn:id('x', $orphan)", ctx, "FODC0001");
    expectXPathError(doc, "fn:id('x', 42)", "XPTY0004");
}

TEST(XPathE2ETier2Test, G10_T2_06_SortEmptyKeysAndNaNOrdering)
{
    expectStrings(
        "fn:sort(('b', 'NaN', 'a', ''), (), "
        "function($s) { if ($s = '') then () else if ($s = 'NaN') then xs:double('NaN') else $s })",
        {"", "NaN", "a", "b"});
}

TEST(XPathE2ETier2Test, G10_T2_07_DeepEqualIgnoresAttributeOrderAndComments)
{
    Document d1 = parseXmlDoc("<a x=\"1\" y=\"2\"><!--c-->hi</a>");
    Document d2 = parseXmlDoc("<a y=\"2\" x=\"1\">hi</a>");
    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(d1.getDoc()));
    ctx.setVariable("d2", lxml2::xpath::XdmValue::fromNode(lxml2::xpath::NodeHandle::fromDoc(d2.getDoc())));
    expectTrue(d1, "fn:deep-equal(/a, $d2/a)", ctx);
}

// ============================================================================
// Group 11: math:* Boundary & IEEE-754 Edge Cases (6 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G11_T2_01_MathEmptySequencePropagation)
{
    expectEmpty("math:sin(())");
    expectEmpty("math:sqrt(())");
    expectEmpty("math:pow((), 2)");
}

TEST(XPathE2ETier2Test, G11_T2_02_MathOutOfDomainReturnsNaNWithoutThrowing)
{
    expectStrings(
        "(string(math:sqrt(-1)), string(math:log(-1)), string(math:asin(2)), string(math:acos(-2)))",
        {"NaN", "NaN", "NaN", "NaN"});
}

TEST(XPathE2ETier2Test, G11_T2_03_MathLogZeroAndExpInf)
{
    expectBooleans(
        "(math:log(0) eq xs:double('-INF'), "
        "math:log10(0) eq xs:double('-INF'), "
        "math:exp(xs:double('INF')) eq xs:double('INF'), "
        "math:exp(xs:double('-INF')) eq 0.0e0)",
        {true, true, true, true});
}

TEST(XPathE2ETier2Test, G11_T2_04_MathPowSpecialCases)
{
    expectDouble("math:pow(1, xs:double('NaN'))", 1.0);
    expectDouble("math:pow(xs:double('NaN'), 0)", 1.0);
    expectDouble("math:pow(0, 0)", 1.0);
    expectString("string(1 div math:pow(-0.0e0, -3))", "-INF");
}

TEST(XPathE2ETier2Test, G11_T2_05_MathAtan2NegZeroSignPreservation)
{
    expectTrue("fn:abs(math:atan2(-0.0e0, -1.0e0) + math:pi()) lt 1e-12");
    expectTrue("fn:abs(math:atan2(0.0e0, -1.0e0) - math:pi()) lt 1e-12");
    expectString("string(1 div math:atan2(-0.0e0, 1.0e0))", "-INF");
}

TEST(XPathE2ETier2Test, G11_T2_06_MathNonNumericTypeError)
{
    expectXPathError("math:sin('abc')", "XPTY0004");
    expectXPathError("math:pow(2, 'x')", "XPTY0004");
}

// ============================================================================
// Group 12: map:* Boundary & Key Equivalence Edge Cases (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G12_T2_01_LiteralDuplicateKeyRaisesXQDY0137)
{
    expectXPathError("map{1: 'a', 1.0: 'b'}", "XQDY0137");
    expectXPathError("map{xs:double('NaN'): 1, xs:float('NaN'): 2}", "XQDY0137");
    expectXPathError("map{-0.0e0: 1, 0.0e0: 2}", "XQDY0137");
}

TEST(XPathE2ETier2Test, G12_T2_02_MapMergeDuplicatesRejectRaisesFOJS0003)
{
    expectXPathError("map:merge((map{'a':1}, map{'a':2}), map{'duplicates':'reject'})", "FOJS0003");
}

TEST(XPathE2ETier2Test, G12_T2_03_MapMergeInvalidDuplicatesOptionRaisesFOJS0005)
{
    expectXPathError("map:merge((), map{'duplicates':'bogus'})", "FOJS0005");
}

TEST(XPathE2ETier2Test, G12_T2_04_ExactTwoToThe63VsInt64MaxKeyDistinction)
{
    expectBooleans(
        "let $m := map{9223372036854775807: 'max'} "
        "return (map:contains($m, 9223372036854775807), map:contains($m, xs:double('9223372036854775808')))",
        {true, false});
}

TEST(XPathE2ETier2Test, G12_T2_05_ZonedVsUnzonedTemporalKeysDistinct)
{
    expectInteger(
        "let $m := map:merge((map:entry(xs:date('2025-01-01'), 'unzoned'), "
        "map:entry(xs:date('2025-01-01Z'), 'zoned'))) return map:size($m)",
        2);
}

TEST(XPathE2ETier2Test, G12_T2_06_StringUntypedAtomicAndAnyURISameKey)
{
    expectInteger("map{'a': 1}(xs:anyURI('a'))", 1);
    expectTrue("map:contains(map{'a': 1}, xs:untypedAtomic('a'))");
}

TEST(XPathE2ETier2Test, G12_T2_07_MapKeyWithEmptyValueVsMissingKey)
{
    expectBooleans(
        "let $m := map{'a': ()} return (map:contains($m, 'a'), empty(map:get($m, 'a')), map:contains($m, 'b'))",
        {true, true, false});
}

// ============================================================================
// Group 13: array:* Boundary & Error Cases (7 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G13_T2_01_FOAY0001IndexOutOfBounds)
{
    expectXPathError("array:get([1, 2], 0)", "FOAY0001");
    expectXPathError("array:get([1, 2], 3)", "FOAY0001");
    expectXPathError("[1, 2](0)", "FOAY0001");
    expectXPathError("array:head([])", "FOAY0001");
    expectXPathError("array:tail([])", "FOAY0001");
    expectXPathError("array:put([1], 2, 9)", "FOAY0001");
    expectXPathError("array:insert-before([1], 3, 9)", "FOAY0001");
    expectXPathError("array:remove([1], 2)", "FOAY0001");
    expectXPathError("array:subarray([1], 2, 1)", "FOAY0001");

    expectIntegers("array:insert-before([1], 2, 9) => array:flatten()", {1, 9});
    expectInteger("array:size(array:subarray([1], 2, 0))", 0);
}

TEST(XPathE2ETier2Test, G13_T2_02_FOAY0002NegativeSubarrayLength)
{
    expectXPathError("array:subarray([1, 2, 3], 1, -1)", "FOAY0002");
}

TEST(XPathE2ETier2Test, G13_T2_03_FOAY0001SubarrayRangeExceedsSize)
{
    expectXPathError("array:subarray([1, 2], 2, 2)", "FOAY0001");
}

TEST(XPathE2ETier2Test, G13_T2_04_ArrayRemoveWithPositionSequence)
{
    expectStrings("array:remove(['a', 'b', 'c', 'd'], (2, 4)) => array:flatten()", {"a", "c"});
    expectXPathError("array:remove(['a', 'b'], (1, 5))", "FOAY0001");
}

TEST(XPathE2ETier2Test, G13_T2_05_ArrayAppendKeepsSequenceAsSingleMember)
{
    expectInteger("array:size(array:append([1], (2, 3)))", 2);
    expectEmpty("array:get(array:append([1], ()), 2)");
}

TEST(XPathE2ETier2Test, G13_T2_06_EmptyArrayOperations)
{
    expectInteger("array:size([])", 0);
    expectInteger("array:size(array:reverse([]))", 0);
    expectEmpty("array:flatten([])");
}

TEST(XPathE2ETier2Test, G13_T2_07_ArrayFunctionCallAndLookup)
{
    expectIntegers("let $a := [10, 20, 30] return ($a(2), $a?3, $a?*)", {20, 30, 10, 20, 30});
}

// ============================================================================
// Group 14: Collations Boundary & Error Cases (6 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G14_T2_01_FOCH0002UnknownCollationUri)
{
    expectXPathError("fn:compare('a', 'b', 'http://example.org/unknown-collation')", "FOCH0002");
    expectXPathError("for $x in ('a', 'b') order by $x collation 'urn:bad' return $x", "FOCH0002");
}

TEST(XPathE2ETier2Test, G14_T2_02_FOCH0002UcaFallbackNoUnsupportedParam)
{
    expectXPathError(
        "fn:compare('a', 'b', 'http://www.w3.org/2013/collation/UCA?fallback=no;nonexistent=yes')",
        "FOCH0002");
}

TEST(XPathE2ETier2Test, G14_T2_03_FOCH0004SubstringUnitUnsupported)
{
    expectXPathError(
        "fn:contains('a1', '1', 'http://www.w3.org/2013/collation/UCA?numeric=yes')",
        "FOCH0004");
}

TEST(XPathE2ETier2Test, G14_T2_04_HtmlAsciiCILeavesNonAsciiCaseSensitive)
{
    expectTrue(
        "fn:compare('\xC3\x89', '\xC3\xA9', "
        "'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive') ne 0");
}

TEST(XPathE2ETier2Test, G14_T2_05_DefaultCodepointCollationOrder)
{
    expectTrue("fn:compare('A', 'a') lt 0");
}

TEST(XPathE2ETier2Test, G14_T2_06_CollationEmptyStringAndEmptySequence)
{
    constexpr const char *kHtmlCi = "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive";
    Document doc = makeStubDoc();
    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(doc.getDoc()));
    ctx.setVariable("u", lxml2::xpath::XdmValue::fromString(kHtmlCi));
    expectTrue(doc, "fn:contains('abc', '', $u)", ctx);
    expectEmpty("fn:compare((), 'a', 'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive')");
}

// ============================================================================
// Group 15: Public DOM API & FindXPath Error Cases (8 tests)
// ============================================================================

TEST(XPathE2ETier2Test, G15_T2_01_FindXPathThrowsOnAtomicMapArrayFunction)
{
    Document doc = parseXmlDoc("<r><item id=\"1\"/></r>");
    expectFindXPathTypeError(doc, "1 + 2");
    expectFindXPathTypeError(doc, "'hello'");
    expectFindXPathTypeError(doc, "map{'a':1}");
    expectFindXPathTypeError(doc, "[1, 2]");
    expectFindXPathTypeError(doc, "fn:abs#1");
}

TEST(XPathE2ETier2Test, G15_T2_02_FindXPathThrowsOnNonElementDomNodes)
{
    Document doc = parseXmlDoc("<r id=\"1\"><!--c--><?pi v?>txt</r>");
    expectFindXPathTypeError(doc, "/");
    expectFindXPathTypeError(doc, "//@id");
    expectFindXPathTypeError(doc, "//text()");
    expectFindXPathTypeError(doc, "//comment()");
    expectFindXPathTypeError(doc, "//processing-instruction()");
    expectFindXPathTypeError(doc, "/r/namespace::xml");
}

TEST(XPathE2ETier2Test, G15_T2_03_FindXPathThrowsOnMixedSequence)
{
    Document doc = parseXmlDoc("<r><item id=\"1\"/></r>");
    expectFindXPathTypeError(doc, "(//item, 'trailing')");
    expectFindXPathTypeError(doc, "(//item, //item/@id)");
}

TEST(XPathE2ETier2Test, G15_T2_04_FindXPathEmptySequenceReturnsEmptyQueryResult)
{
    Document doc = parseXmlDoc("<r><item/></r>");
    QueryResult res = doc.FindXPath("//does-not-exist");
    EXPECT_TRUE(res.empty());
    EXPECT_EQ(res.size(), 0u);
}

TEST(XPathE2ETier2Test, G15_T2_05_InvalidUnparsedDocumentCleanException)
{
    Document emptyDoc;
    EXPECT_FALSE(emptyDoc.isValid());
    try
    {
        (void)emptyDoc.EvaluateXPath("/a");
        ADD_FAILURE() << "Expected DocumentException or XPathException on unparsed Document";
    }
    catch (const lxml2::DocumentException &)
    {
        SUCCEED();
    }
    catch (const lxml2::XPathException &)
    {
        SUCCEED();
    }

    try
    {
        (void)emptyDoc.FindXPath("/a");
        ADD_FAILURE() << "Expected DocumentException or XPathException on unparsed Document";
    }
    catch (const lxml2::DocumentException &)
    {
        SUCCEED();
    }
    catch (const lxml2::XPathException &)
    {
        SUCCEED();
    }
}

TEST(XPathE2ETier2Test, G15_T2_06_ParseExceptionExposesByteOffset)
{
    expectParseError("1 + * 2", true);
}

TEST(XPathE2ETier2Test, G15_T2_07_XPathExceptionExposesW3CErrorCode)
{
    expectXPathError("1 idiv 0", "FOAR0001");
}

TEST(XPathE2ETier2Test, G15_T2_08_NodeFindXPathWithExprPtrRejectsNonElement)
{
    Document doc = parseXmlDoc("<r><child/></r>");
    QueryResult roots = doc.FindXPath("/r");
    ASSERT_EQ(roots.size(), 1u);
    auto parentExpr = lxml2::xpath::XPathParser::Create("..");
    ASSERT_NE(parentExpr, nullptr);
    try
    {
        (void)roots[0]->FindXPath(parentExpr);
        ADD_FAILURE() << "Expected XPathTypeException when Node::FindXPath(..) yields Document node";
    }
    catch (const lxml2::XPathTypeException &e)
    {
        EXPECT_EQ(e.code(), "XPTY0004");
    }
}

} // namespace

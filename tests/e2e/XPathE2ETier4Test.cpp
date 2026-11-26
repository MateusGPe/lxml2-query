#include "E2ETestHelpers.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using namespace lxml2::e2e;

// Scenario 1: Financial Ledger / Invoice XML Reconciliation
TEST(XPathE2ETier4Test, S1_FinancialLedgerInvoiceReconciliation)
{
    Document doc = parseXmlDoc(
        "<ledger xmlns=\"urn:fin:v1\" currency=\"USD\" generated=\"2024-01-31T23:59:59Z\">"
        "  <invoice id=\"INV-102\" issued=\"2024-01-31\" term=\"P1M\" status=\"paid\">"
        "    <line qty=\"3\" unitPrice=\"19.95\" discount=\"0.10\"/>"
        "    <line qty=\"1\" unitPrice=\"100.00\"/>"
        "  </invoice>"
        "  <invoice id=\"INV-101\" issued=\"2024-01-15\" term=\"P15D\" status=\"overdue\">"
        "    <line qty=\"2\" unitPrice=\"50.00\"/>"
        "  </invoice>"
        "  <invoice id=\"INV-BAD\" issued=\"invalid-date\" term=\"P1M\" status=\"draft\"/>"
        "</ledger>");

    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(doc.getDoc()));
    ctx.setNamespace("fin", "urn:fin:v1");

    expectStrings(
        doc,
        "for $inv in /fin:ledger/fin:invoice "
        "order by string($inv/@id) "
        "let $due := try { "
        "  let $d := xs:date($inv/@issued) "
        "  return fn:format-date("
        "    if (starts-with($inv/@term, 'PT') or ends-with($inv/@term, 'D')) "
        "    then $d + xs:dayTimeDuration($inv/@term) "
        "    else $d + xs:yearMonthDuration($inv/@term), '[Y]-[M01]-[D01]') "
        "} catch err:FORG0001 { 'INVALID_DATE' } "
        "let $total := fn:round(fn:sum( "
        "  for $ln in $inv/fin:line "
        "  let $disc := if ($ln/@discount) then (1.0 - xs:decimal($ln/@discount)) else 1.0 "
        "  return xs:integer($ln/@qty) * xs:decimal($ln/@unitPrice) * $disc "
        "), 2) "
        "return $inv/@id || ':' || $due || ':' || fn:format-number($total, '$#,##0.00')",
        ctx,
        {
            "INV-101:2024-01-30:$100.00",
            "INV-102:2024-02-29:$153.87",
            "INV-BAD:INVALID_DATE:$0.00"
        });
}

// Scenario 2: HTML5 Product Catalog Analytics
TEST(XPathE2ETier4Test, S2_Html5ProductCatalogAnalytics)
{
    Document htmlDoc = parseHtmlDoc(
        "<html><body>"
        "  <DIV class=\"Catalog\" data-region=\"EU\">"
        "    <Article ID=\"sku-10\" data-price=\"EUR 19.50\">item10 \xE2\x80\x94 Caf\xC3\xA9</Article>"
        "    <Article ID=\"sku-2\"  data-price=\"EUR 5.00\">item2 \xE2\x80\x94 alpha</Article>"
        "    <Article ID=\"sku-bad\" data-price=\"N/A\">broken</Article>"
        "  </DIV>"
        "</body></html>");

    QueryResult articles = htmlDoc.FindXPath("//div[@class='Catalog']/article");
    ASSERT_EQ(articles.size(), 3u);

    expectFindXPathTypeError(htmlDoc, "//div/article/@data-price");

    QueryResult catalogDivs = htmlDoc.FindXPath("//div[@class='Catalog']");
    ASSERT_EQ(catalogDivs.size(), 1u);
    QueryResult validArticles = catalogDivs[0]->FindXPath("./article[@data-price != 'N/A']");
    ASSERT_EQ(validArticles.size(), 2u);

    expectStrings(
        htmlDoc,
        "fn:sort(//div/article[@data-price != 'N/A'] ! string(.), "
        "'http://www.w3.org/2013/collation/UCA?numeric=yes')",
        {"item2 \xE2\x80\x94 alpha", "item10 \xE2\x80\x94 Caf\xC3\xA9"});

    expectTrue(
        htmlDoc,
        "fn:contains(string(//div/article[@id='sku-2']), 'ALPHA', "
        "'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive')");

    expectInteger(
        htmlDoc,
        "fn:string-length(fn:substring-after(string(//div/article[@id='sku-10']), '\xE2\x80\x94 '))",
        4);

    expectStrings(
        htmlDoc,
        "for $a in //div/article "
        "let $parsed := fn:analyze-string(string($a/@data-price), '^([A-Z]{3})\\s+(\\d+\\.\\d{2})$') "
        "where exists($parsed//fn:match) "
        "return $parsed//fn:group[@nr='1'] || ':' || $parsed//fn:group[@nr='2']",
        {"EUR:19.50", "EUR:5.00"});
}

// Scenario 3: JSON-to-XML-to-JSON API Gateway Pipeline
TEST(XPathE2ETier4Test, S3_JsonToXmlToJsonApiGatewayPipeline)
{
    constexpr const char *kPayload =
        "{\"service\":\"billing\",\"records\":["
        "{\"id\":\"r2\",\"amount\":12.5,\"tags\":[\"eu\",\"vip\"]},"
        "{\"id\":\"r1\",\"amount\":-0.0,\"tags\":[\"us\"]}"
        "]}";

    Document doc = makeStubDoc();
    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(doc.getDoc()));
    ctx.setVariable("payload", lxml2::xpath::XdmValue::fromString(kPayload));

    expectTrue(
        doc,
        "let $root := fn:parse-json($payload), "
        "$sorted := array:sort($root?records, (), function($r){ $r?id }), "
        "$formatted := array:for-each($sorted, function($r){ "
        "  map{'id': $r?id, 'fmt': fn:format-number($r?amount, '0.00;(-0.00)'), 'tags': array:size($r?tags)} "
        "}), "
        "$outJson := fn:serialize(map{'service': $root?service, 'items': $formatted}, map{'method': 'json'}), "
        "$re := fn:parse-json($outJson) "
        "return $re?service eq 'billing' "
        "and $re?items?1?id eq 'r1' and $re?items?1?fmt eq '(-0.00)' "
        "and $re?items?2?id eq 'r2' and $re?items?2?fmt eq '12.50'",
        ctx);

    expectTrue(
        doc,
        "let $xml := fn:json-to-xml($payload), "
        "$r1 := $xml//fn:map[fn:string[@key='id']='r1'], "
        "$r1Json := fn:xml-to-json($r1), "
        "$r1Parsed := fn:parse-json($r1Json) "
        "return $r1Parsed?id eq 'r1' and $r1Parsed?amount eq 0e0 and $r1Parsed?tags?1 eq 'us'",
        ctx);
}

// Scenario 4: Server Telemetry Log Extraction & Math Aggregation
TEST(XPathE2ETier4Test, S4_ServerTelemetryLogExtractionAndMathAggregation)
{
    Document doc = parseXmlDoc(
        "<logs>"
        "  <entry host=\"api-1\">2025-11-25T10:00:01Z latency=12.5ms status=200</entry>"
        "  <entry host=\"api-2\">2025-11-25T10:00:02Z latency=87.5ms status=503</entry>"
        "  <entry host=\"api-1\">2025-11-25T10:00:03Z latency=NaNms status=500</entry>"
        "</logs>");

    expectString(
        doc,
        "let $latencies := "
        "  for $e in /logs/entry "
        "  let $m := fn:analyze-string(string($e), '^(\\S+)\\s+latency=([0-9.]+|NaN)ms\\s+status=(\\d+)$') "
        "  return xs:double($m//fn:group[@nr='2']) "
        "return string(fn:max($latencies)) || ':' || string(fn:sum($latencies))",
        "NaN:NaN");

    expectString(
        doc,
        "let $valid := "
        "  for $e in /logs/entry "
        "  let $m := fn:analyze-string(string($e), '^(\\S+)\\s+latency=([0-9.]+|NaN)ms\\s+status=(\\d+)$') "
        "  let $raw := string($m//fn:group[@nr='2']) "
        "  where $raw ne 'NaN' and ($raw castable as xs:double) "
        "  return xs:double($raw), "
        "$mean := fn:sum($valid) div count($valid), "
        "$var := fn:sum(for $v in $valid return math:pow($v - $mean, 2)) div count($valid), "
        "$stddev := math:sqrt($var) "
        "return fn:format-integer(1, '1;o') || ' mean=' || fn:format-number($mean, '0.0') || "
        "' sd=' || fn:format-number($stddev, '0.0')",
        "1st mean=50.0 sd=37.5");
}

// Scenario 5: Hierarchical BOM with xml:id, Reverse Axes, Namespaces & HOFs
TEST(XPathE2ETier4Test, S5_HierarchicalBomXmlIdReverseAxesNamespacesHofs)
{
    Document doc = parseXmlDoc(
        "<!DOCTYPE bom [ <!ATTLIST part ref IDREF #IMPLIED> ]>"
        "<bom xmlns=\"urn:mfg\" xmlns:ext=\"urn:mfg:ext\">"
        "  <part xml:id=\"P1\" cost=\"100.00\" ext:code=\"A\">"
        "    <part xml:id=\"P2\" cost=\"25.50\" ref=\"P3\"/>"
        "  </part>"
        "  <part xml:id=\"P3\" cost=\"10.00\"/>"
        "</bom>");

    QueryResult p2Res = doc.FindXPath("//Q{urn:mfg}part[@xml:id='P2']");
    ASSERT_EQ(p2Res.size(), 1u);
    const Node p2 = *p2Res[0];

    checkStringValue(p2.EvaluateXPath("string(ancestor::*[1]/@xml:id)"), "P1", "ancestor::*[1]/@xml:id");
    checkStringValue(p2.EvaluateXPath("local-name((ancestor::*)[1])"), "bom", "local-name((ancestor::*)[1])");
    checkStringValue(p2.EvaluateXPath("string(namespace::ext)"), "urn:mfg:ext", "namespace::ext");
    checkBoolValue(
        p2.EvaluateXPath("namespace::ext is /Q{urn:mfg}bom/namespace::ext"),
        false,
        "namespace::ext identity");

    expectTrue(
        doc,
        "fn:id('P3')/@cost eq '10.00' "
        "and fn:idref('P3')/../@xml:id eq 'P2' "
        "and (fn:id('P1') << fn:id('P2')) "
        "and (fn:generate-id(fn:id('P1')) ne fn:generate-id(fn:id('P2')))");

    expectTrue(
        doc,
        "fn:fold-left(//Q{urn:mfg}part/@cost, 0.0, "
        "function($acc, $c){ $acc + xs:decimal($c) }) eq 135.50");
}

// Scenario 6: Multi-Lingual UTF-8 Catalog with Collations & try/catch Resilience
TEST(XPathE2ETier4Test, S6_MultiLingualUtf8CatalogCollationsAndRecovery)
{
    Document doc = parseXmlDoc(
        "<catalog>"
        "  <item code=\"01\">Caf\xC3\xA9 Cr\xC3\xA8me</item>"
        "  <item code=\"02\">cafe creme</item>"
        "  <item code=\"03\">\xF0\x9D\x84\x9E Music</item>"
        "  <item code=\"04\">\xC3\x9C" "bung</item>"
        "</catalog>");

    expectInteger(doc, "fn:string-length(/catalog/item[@code='03'])", 7);
    expectString(doc, "fn:substring(/catalog/item[@code='03'], 1, 1)", "\xF0\x9D\x84\x9E");

    expectInteger(
        doc,
        "count(fn:distinct-values(/catalog/item ! string(.), "
        "'http://www.w3.org/2013/collation/UCA?strength=primary'))",
        3);

    expectInteger(
        doc,
        "count(fn:distinct-values(/catalog/item ! string(.), "
        "'http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive'))",
        4);

    expectStrings(
        doc,
        "try { fn:sort(/catalog/item ! string(.), 'urn:unsupported:collation') } "
        "catch err:FOCH0002 { fn:sort(/catalog/item[@code=('01','02')] ! string(.)) }",
        {"Caf\xC3\xA9 Cr\xC3\xA8me", "cafe creme"});
}

// Scenario 7: Atom Feed with Prolog PIs, Comments, Timezones & fn:serialize
TEST(XPathE2ETier4Test, S7_AtomFeedPrologPIsCommentsTimezonesAndSerialize)
{
    Document doc = parseXmlDoc(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<?feed-processor v2?>"
        "<!-- Generated feed -->"
        "<feed xmlns=\"http://www.w3.org/2005/Atom\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
        "  <title>Engineering Feed</title>"
        "  <entry>"
        "    <id>urn:e:1</id>"
        "    <updated>2025-11-25T08:00:00-05:00</updated>"
        "    <dc:creator>Alice</dc:creator>"
        "  </entry>"
        "</feed>");

    expectInteger(
        doc,
        "count(/self::document-node(element(Q{http://www.w3.org/2005/Atom}feed)))",
        1);
    expectString(doc, "string(/processing-instruction(feed-processor))", "v2");
    expectString(doc, "string(//Q{http://purl.org/dc/elements/1.1/}*)", "Alice");

    expectString(
        doc,
        "fn:format-dateTime("
        "fn:adjust-dateTime-to-timezone("
        "xs:dateTimeStamp(//Q{http://www.w3.org/2005/Atom}updated), xs:dayTimeDuration('PT0S')), "
        "'[Y]-[M01]-[D01]T[H01]:[m01]:[s01][Z]')",
        "2025-11-25T13:00:00Z");

    expectTrue(
        doc,
        "contains(fn:serialize(//Q{http://www.w3.org/2005/Atom}title, map{'method':'text'}), 'Engineering Feed')");
}

// Scenario 8: Pre-Compiled XPathExprPtr & XPathContext Multi-Document Policy Evaluator
TEST(XPathE2ETier4Test, S8_PrecompiledXPathExprAndContextPolicyEvaluator)
{
    auto itemExpr = lxml2::xpath::XPathParser::Create("//item[@tier='gold']");
    ASSERT_NE(itemExpr, nullptr);

    Document xmlDoc = parseXmlDoc(
        "<policy><item tier=\"gold\" base=\"80\">A</item><item tier=\"silver\" base=\"20\">B</item></policy>");
    Document htmlDoc = parseHtmlDoc(
        "<html><body><ITEM TIER=\"gold\" BASE=\"90\">H1</ITEM></body></html>");

    QueryResult xmlGold = xmlDoc.FindXPath(itemExpr);
    QueryResult htmlGold = htmlDoc.FindXPath(itemExpr);
    ASSERT_EQ(xmlGold.size(), 1u);
    ASSERT_EQ(htmlGold.size(), 1u);
    EXPECT_EQ(xmlGold[0]->Text().value_or(""), "A");
    EXPECT_EQ(htmlGold[0]->Text().value_or(""), "H1");

    lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(xmlDoc.getDoc()));
    ctx.setVariable("minScore", lxml2::xpath::XdmValue::fromInteger(50));
    ctx.registerFunction("local:risk-score", 2, [](const std::vector<lxml2::xpath::XdmValue> &args, lxml2::xpath::XPathContext &) {
        const double base = args[0][0].asAtomic().asDouble();
        const std::string tier = args[1][0].asAtomic().asString();
        const double mult = (tier == "gold") ? 1.5 : 1.0;
        return lxml2::xpath::XdmValue::fromDouble(base * mult);
    });

    expectStrings(
        xmlDoc,
        "for $it in //item "
        "let $score := local:risk-score(number($it/@base), string($it/@tier)) "
        "where $score ge $minScore "
        "return switch ($it/@tier) case 'gold' return 'HIGH:' || string($it) default return 'MED:' || string($it)",
        ctx,
        {"HIGH:A"});

    expectFindXPathTypeError(xmlDoc, "//item/@tier");
    expectFindXPathTypeError(xmlDoc, "count(//item)");
    expectParseError(xmlDoc, "//item[", true);
    expectXPathError(xmlDoc, "1 idiv 0", "FOAR0001");
}

} // namespace

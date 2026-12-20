#include <gtest/gtest.h>

#include "Document.h"
#include "Exceptions.h"
#include "xpath/XPathCollation.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathLexer.h"
#include "xpath/XPathParser.h"
#include "xpath/XPathTypes.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace lxml2query
{
namespace
{

template <typename Fn>
void expectXPathCode(Fn &&fn, const std::string &expectedCode)
{
    try
    {
        fn();
        FAIL() << "Expected XPathException with code " << expectedCode;
    }
    catch (const lxml2::XPathException &ex)
    {
        EXPECT_EQ(ex.code(), expectedCode) << "Unexpected message: " << ex.what();
    }
}

using lxml2::xpath::AtomicType;
using lxml2::xpath::NodeHandle;
using lxml2::xpath::XdmAtomicValue;
using lxml2::xpath::XdmValue;
using lxml2::xpath::XPathCollation;
using lxml2::xpath::XPathContext;
using lxml2::xpath::XPathParser;

TEST(XPathCoverageExpansionTest, Dragon4FloatAndDoubleCanonicalFormatting)
{
    // Exercise Dragon4 normal, subnormal, power-of-2 uneven margins, k<0, k==0, k>0,
    // mulPow5 multi-iteration loops, and tie-breaking branches via asString().
    const std::vector<double> doubles = {
        0.0,
        -0.0,
        1.0,
        -1.0,
        0.5,
        0.25,
        0.1,
        0.2,
        0.3,
        1.0 / 3.0,
        2.0 / 3.0,
        1.5,
        2.5,
        3.5,
        999999.0,
        1000000.0,
        1e-6,
        1e-7,
        1e-15,
        1e-20,
        1e-308,
        std::numeric_limits<double>::denorm_min(),
        std::numeric_limits<double>::min(),
        std::numeric_limits<double>::max(),
        std::pow(2.0, 20),
        std::pow(2.0, 53),
        std::pow(2.0, -20),
        std::pow(2.0, -1022),
        std::pow(2.0, -1023),
        1.2345678901234567e15,
        1.2345678901234567e-15,
        1.2345678901234567e200,
        1.2345678901234567e-200,
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN(),
    };

    for (double d : doubles)
    {
        XdmAtomicValue v(d, AtomicType::Double);
        const std::string s = v.asString();
        EXPECT_FALSE(s.empty());
        if (std::isnan(d))
        {
            EXPECT_EQ(s, "NaN");
        }
        else if (std::isinf(d))
        {
            EXPECT_EQ(s, d > 0 ? "INF" : "-INF");
        }
        else if (d == 0.0)
        {
            // Policy Decision #1: -0.0 serializes as "0"
            EXPECT_EQ(s, "0");
        }
        else
        {
            // Round-trip invariant: parsing the canonical string back yields the exact same double.
            EXPECT_DOUBLE_EQ(XdmAtomicValue(s).asDouble(), d) << "Canonical string: " << s;
        }
    }

    const std::vector<float> floats = {
        0.0f,
        -0.0f,
        1.0f,
        0.1f,
        0.5f,
        1.0f / 3.0f,
        1e-6f,
        1e-7f,
        1e-20f,
        std::numeric_limits<float>::denorm_min(),
        std::numeric_limits<float>::min(),
        std::numeric_limits<float>::max(),
        std::ldexp(1.0f, 10),
        std::ldexp(1.0f, -126),
        std::ldexp(1.0f, -127),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN(),
    };

    for (float f : floats)
    {
        XdmAtomicValue v = XdmAtomicValue::xsFloat(f);
        const std::string s = v.asString();
        EXPECT_FALSE(s.empty());
        if (std::isnan(f))
        {
            EXPECT_EQ(s, "NaN");
        }
        else if (std::isinf(f))
        {
            EXPECT_EQ(s, f > 0 ? "INF" : "-INF");
        }
        else if (f == 0.0f)
        {
            // Policy Decision #1: -0.0f serializes as "0"
            EXPECT_EQ(s, "0");
        }
        else
        {
            EXPECT_FLOAT_EQ(XdmAtomicValue(s).asFloat(), f) << "Canonical float string: " << s;
        }
    }
}

TEST(XPathCoverageExpansionTest, FloatDoubleLexicalErrorsAndExactDecimalCompare)
{
    expectXPathCode([] { (void)lxml2::xpath::castAtomic(XdmAtomicValue("1.2.3"), "xs:double"); }, "FORG0001");
    expectXPathCode([] { (void)lxml2::xpath::castAtomic(XdmAtomicValue("1e+"), "xs:float"); }, "FORG0001");
    expectXPathCode([] { (void)lxml2::xpath::castAtomic(XdmAtomicValue("abc"), "xs:float"); }, "FORG0001");
    expectXPathCode([] { (void)lxml2::xpath::castAtomic(XdmAtomicValue("1e2x"), "xs:float"); }, "FORG0001");
    EXPECT_TRUE(std::isinf(lxml2::xpath::castAtomic(XdmAtomicValue("1e40"), "xs:float").asFloat()));
    EXPECT_TRUE(std::isinf(lxml2::xpath::castAtomic(XdmAtomicValue("1e400"), "xs:double").asDouble()));
    EXPECT_EQ(lxml2::xpath::castAtomic(XdmAtomicValue("1e-400"), "xs:double").asDouble(), 0.0);

    // Exact decimal vs double / float comparison
    EXPECT_TRUE(XdmAtomicValue::decimal("0.25").sameKey(XdmAtomicValue(0.25, AtomicType::Double)));
    EXPECT_TRUE(XdmAtomicValue::decimal("0.25").sameKey(XdmAtomicValue::xsFloat(0.25f)));
    EXPECT_FALSE(XdmAtomicValue::decimal("0.2").sameKey(XdmAtomicValue(0.2, AtomicType::Double)));
    EXPECT_FALSE(XdmAtomicValue::decimal("0.2").sameKey(XdmAtomicValue::xsFloat(0.2f)));
    EXPECT_TRUE(XdmAtomicValue::decimal("9007199254740992").sameKey(XdmAtomicValue(9007199254740992.0, AtomicType::Double)));
    EXPECT_FALSE(XdmAtomicValue::decimal("9007199254740993").sameKey(XdmAtomicValue(9007199254740992.0, AtomicType::Double)));
}

TEST(XPathCoverageExpansionTest, TemporalAndDurationErrorBoundaries)
{
    // Year rollover overflow at 24:00:00 (MAX_TEMPORAL_YEAR = 999999999)
    EXPECT_EQ(XdmAtomicValue::dateTime("9999-12-31T24:00:00Z").asString(), "10000-01-01T00:00:00Z");
    expectXPathCode([] { (void)XdmAtomicValue::dateTime("999999999-12-31T24:00:00Z"); }, "FODT0001");

    // Valid leap-year 24:00:00 rollover
    EXPECT_EQ(XdmAtomicValue::dateTime("2024-02-28T24:00:00Z").asString(), "2024-02-29T00:00:00Z");
    EXPECT_EQ(XdmAtomicValue::dateTime("2024-02-29T24:00:00Z").asString(), "2024-03-01T00:00:00Z");

    // Duration error branches
    expectXPathCode([] { (void)XdmAtomicValue::duration("PX"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("P1M1Y"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("PT1S1M"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("P1.5Y"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("P1.5M"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("P1.5D"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("PT1.5H"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("PT1.5M"); }, "FORG0001");
    expectXPathCode([] { (void)XdmAtomicValue::duration("P999999999999999999Y"); }, "FODT0002");
}

TEST(XPathCoverageExpansionTest, JsonCollectionsRoundingAndNormalization)
{
#ifdef LXQ_BACKEND_LEXBOR
    GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#endif
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<root xmlns:ns='urn:ns'><ns:a>1</ns:a><a>2</a></root>"));
    XPathContext ctx(NodeHandle::fromNativeDoc(doc.getNativeDoc()));
    ctx.setNamespace("ns", "urn:ns");

    // fn:round / fn:round-half-to-even edge cases (xs:double preserves -0.0; xs:decimal has no negative zero)
    EXPECT_TRUE(std::signbit(doc.EvaluateXPath("fn:round(-0.4e0)", ctx)[0].asAtomic().asDouble()));
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(0.5)", ctx)[0].asAtomic().asDouble(), 0.0);
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(1.5)", ctx)[0].asAtomic().asDouble(), 2.0);
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(2.5)", ctx)[0].asAtomic().asDouble(), 2.0);
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(3.5)", ctx)[0].asAtomic().asDouble(), 4.0);
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(-2.5)", ctx)[0].asAtomic().asDouble(), -2.0);
    EXPECT_EQ(doc.EvaluateXPath("fn:round-half-to-even(-3.5)", ctx)[0].asAtomic().asDouble(), -4.0);

    // map:merge / array:join XPTY0004 & array:subarray slice
    expectXPathCode([&] { (void)doc.EvaluateXPath("map:merge((1, 2))", ctx); }, "XPTY0004");
    expectXPathCode([&] { (void)doc.EvaluateXPath("array:join((1, 2))", ctx); }, "XPTY0004");
    auto sub = doc.EvaluateXPath("array:subarray([10, 20, 30, 40], 2, 2)", ctx);
    ASSERT_EQ(sub.size(), 1u);
    EXPECT_EQ(sub[0].asArray()->size(), 2u);

    // JSON functions error paths & int64 visitor
    expectXPathCode([&] { (void)doc.EvaluateXPath("fn:parse-json('\"a\"', map{'escape':'invalid'})", ctx); }, "FOJS0005");
    Document textDoc;
    ASSERT_TRUE(textDoc.parseXmlMemory("<boolean xmlns='http://www.w3.org/2005/xpath-functions'>maybe</boolean>"));
    XPathContext textCtx(NodeHandle::fromNativeDoc(textDoc.getNativeDoc()));
    expectXPathCode([&] { (void)textDoc.EvaluateXPath("fn:xml-to-json(/*/text())", textCtx); }, "FOJS0006");
    expectXPathCode([&] { (void)textDoc.EvaluateXPath("fn:xml-to-json(/*)", textCtx); }, "FOJS0006");
    auto bigJson = doc.EvaluateXPath("fn:parse-json('{\"n\":9223372036854775807,\"neg\":-42}')?neg", ctx);
    ASSERT_EQ(bigJson.size(), 1u);
    EXPECT_DOUBLE_EQ(bigJson[0].asAtomic().asDouble(), -42.0);

    // Unicode normalization forms
    EXPECT_EQ(doc.EvaluateXPath("fn:normalize-unicode('e\xCC\x81', 'NFC')", ctx).stringValue(), "\xC3\xA9");
    EXPECT_EQ(doc.EvaluateXPath("fn:normalize-unicode('\xC3\xA9', 'NFD')", ctx).stringValue(), "e\xCC\x81");
    expectXPathCode([&] { (void)doc.EvaluateXPath("fn:normalize-unicode('abc', 'UNKNOWN')", ctx); }, "FOCH0003");
}

TEST(XPathCoverageExpansionTest, ParserLexerNamespacesAndCollations)
{
    // Empty try/catch bodies and namespace-node()
    EXPECT_NO_THROW((void)XPathParser::Create("try { } catch * { }"));
    EXPECT_NO_THROW((void)XPathParser::Create("//namespace-node()"));

    // Parser error messages for missing catch / satisfies / then
    EXPECT_THROW((void)XPathParser::Create("try { 1 }"), lxml2::ParseException);
    EXPECT_THROW((void)XPathParser::Create("some $x in (1) $x"), lxml2::ParseException);
    EXPECT_THROW((void)XPathParser::Create("if (1) 2 else 3"), lxml2::ParseException);

    // Unicode NCName characters in lexer
    EXPECT_NO_THROW((void)XPathParser::Create("//\xC3\xA9l\xC3\xA9ment"));
    EXPECT_NO_THROW((void)XPathParser::Create("//\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E"));
    EXPECT_THROW((void)XPathParser::Create("$\x01"), lxml2::ParseException);

#ifdef LXQ_BACKEND_LEXBOR
    // Collations (XML namespace block skipped on lexbor backend)
    EXPECT_EQ(XPathCollation::fromUri(XPathCollation::HTML_ASCII_CI_URI).compare("abc", "ABC"), 0);
    EXPECT_NE(XPathCollation::fromUri(XPathCollation::CODEPOINT_URI).compare("abc", "ABC"), 0);
    expectXPathCode([] { (void)XPathCollation::fromUri("http://example.com/no-such-collation"); }, "FOCH0002");
#else
    // Bound vs unbound namespace prefix & xsd: alias in node tests
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<root xmlns:ns='urn:ns'><ns:item>ok</ns:item><plain>no</plain></root>"));
    XPathContext boundCtx(NodeHandle::fromNativeDoc(doc.getNativeDoc()));
    boundCtx.setNamespace("ns", "urn:ns");
    EXPECT_EQ(doc.EvaluateXPath("//ns:item", boundCtx).size(), 1u);
    EXPECT_EQ(doc.EvaluateXPath("1 instance of xsd:integer", boundCtx)[0].asAtomic().asBoolean(), true);

    XPathContext unboundCtx(NodeHandle::fromNativeDoc(doc.getNativeDoc()));
    EXPECT_EQ(doc.EvaluateXPath("//ns:item", unboundCtx).size(), 1u);

    // Collations
    EXPECT_EQ(XPathCollation::fromUri(XPathCollation::HTML_ASCII_CI_URI).compare("abc", "ABC"), 0);
    EXPECT_NE(XPathCollation::fromUri(XPathCollation::CODEPOINT_URI).compare("abc", "ABC"), 0);
    expectXPathCode([] { (void)XPathCollation::fromUri("http://example.com/no-such-collation"); }, "FOCH0002");
#endif
}

} // namespace
} // namespace lxml2query

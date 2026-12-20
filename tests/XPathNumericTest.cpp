#include <gtest/gtest.h>
#include "Helpers.h"
#include "Exceptions.h"
#include "Document.h"
#include "xpath/XPathTypes.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathParser.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using namespace lxml2::xpath;

namespace
{

template <typename Fn>
void expectXPathErrorCode(Fn &&fn, const std::string &expectedCode)
{
    try
    {
        fn();
        FAIL() << "Expected XPathException with code " << expectedCode;
    }
    catch (const lxml2::XPathException &ex)
    {
        EXPECT_EQ(ex.code(), expectedCode) << "Message: " << ex.what();
    }
}

} // namespace


TEST(XPathTypesTest, QNameRepresentationAndEquality)
{
    auto q1 = XdmAtomicValue::qname("p1", "http://example.com", "elem");
    auto q2 = XdmAtomicValue::qname("p2", "http://example.com", "elem");
    auto q3 = XdmAtomicValue::qname("p1", "http://other.com", "elem");

    EXPECT_EQ(q1.type(), AtomicType::QName);
    EXPECT_EQ(q1.asString(), "p1:elem");
    EXPECT_EQ(XdmAtomicValue::qname("", "http://example.com", "elem").asString(), "elem");
    EXPECT_TRUE(q1.sameKey(q2));
    EXPECT_TRUE(q1.deepEqual(q2));
    EXPECT_FALSE(q1.sameKey(q3));
    expectXPathErrorCode([&] { (void)q1.asBoolean(); }, "FORG0006");

    std::unordered_map<std::string, std::string> ns = {{"bk", "http://example.com/books"}, {"", "http://default.org"}};
    auto c1 = castAtomic(XdmAtomicValue("bk:book"), "xs:QName", &ns);
    EXPECT_EQ(c1.type(), AtomicType::QName);
    EXPECT_EQ(c1.asQName().uri, "http://example.com/books");
    EXPECT_EQ(c1.asQName().local, "book");
    EXPECT_EQ(c1.asQName().prefix, "bk");

    auto c2 = castAtomic(XdmAtomicValue("item"), "xs:QName", &ns);
    EXPECT_EQ(c2.asQName().uri, "http://default.org");
    expectXPathErrorCode([&] { (void)castAtomic(XdmAtomicValue("missing:book"), "xs:QName", &ns); }, "FONS0004");
    expectXPathErrorCode([&] { (void)castAtomic(XdmAtomicValue("1bad"), "xs:QName", &ns); }, "FORG0001");
    expectXPathErrorCode([&] { (void)castAtomic(XdmAtomicValue(static_cast<int64_t>(42)), "xs:QName", &ns); }, "XPTY0004");
}

// ============================================================================
// F5: Numeric Precision, -0.0 -> "0", Locale-Free Formatting
// ============================================================================

TEST(XPathTypesTest, NumericPrecisionNegZeroAndFormatting)
{
    double negZero = -0.0;
    XdmAtomicValue dz(negZero, AtomicType::Double);
    EXPECT_TRUE(std::signbit(dz.asDouble()));
    EXPECT_EQ(formatDoubleXPath(negZero), "0");
    EXPECT_EQ(dz.asString(), "0");

    float negZeroF = -0.0f;
    XdmAtomicValue fz(static_cast<double>(negZeroF), AtomicType::Float);
    EXPECT_TRUE(std::signbit(fz.asDouble()));
    EXPECT_EQ(formatFloatXPath(negZeroF), "0");
    EXPECT_EQ(fz.asString(), "0");

    // Scientific boundaries and formatting
    EXPECT_EQ(formatDoubleXPath(1e6), "1.0E6");
    EXPECT_EQ(formatDoubleXPath(999999.0), "999999");
    EXPECT_EQ(formatDoubleXPath(1e-6), "0.000001");
    EXPECT_EQ(formatDoubleXPath(9.99e-7), "9.99E-7");
    EXPECT_EQ(formatDoubleXPath(std::numeric_limits<double>::quiet_NaN()), "NaN");
    EXPECT_EQ(formatDoubleXPath(std::numeric_limits<double>::infinity()), "INF");
    EXPECT_EQ(formatDoubleXPath(-std::numeric_limits<double>::infinity()), "-INF");

    // XSFloat float32 rounding
    XdmAtomicValue fRound(16777217.0, AtomicType::Float);
    EXPECT_EQ(fRound.asDouble(), 16777216.0);
    XdmAtomicValue fOver(1e40, AtomicType::Float);
    EXPECT_TRUE(std::isinf(fOver.asDouble()) && fOver.asDouble() > 0);
    XdmAtomicValue fUnder(1e-50, AtomicType::Float);
    EXPECT_EQ(fUnder.asDouble(), 0.0);

    // Case-sensitive INF / NaN parsing (reject lowercase/hex floats)
    expectXPathErrorCode([] { (void)XdmAtomicValue("inf").asDouble(); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue("nan").asDouble(); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue("0x1.0p0").asDouble(); }, "FORG0001");
    EXPECT_TRUE(std::isinf(XdmAtomicValue("INF").asDouble()));
    EXPECT_TRUE(std::isinf(XdmAtomicValue("+INF").asDouble()));
    EXPECT_TRUE(std::isnan(XdmAtomicValue("NaN").asDouble()));

    // Exact BigInt beyond UINT64_MAX
    auto big1 = XdmAtomicValue::integer("18446744073709551616000");
    auto big2 = XdmAtomicValue::integer("18446744073709551616001");
    EXPECT_EQ(big1.asString(), "18446744073709551616000");
    EXPECT_FALSE(big1.sameKey(big2));

    // Exact DecimalValue
    auto dA = DecimalValue::parse("0.1");
    auto dB = DecimalValue::parse("0.2");
    auto dC = DecimalValue::parse("0.3");
    EXPECT_EQ(dA + dB, dC);
    EXPECT_EQ((dA + dB).toString(), "0.3");
    EXPECT_EQ(DecimalValue::parse("12345678901234567890.00100").toString(), "12345678901234567890.001");
    EXPECT_EQ(DecimalValue::parse("1.000").toString(), "1");
    EXPECT_EQ(DecimalValue::parse("-0.00").toString(), "0");
    expectXPathErrorCode([] { (void)DecimalValue::parse("1e2"); }, "FORG0001");
    expectXPathErrorCode([] { (void)DecimalValue::parse("NaN"); }, "FORG0001");
}

TEST(XPathTypesTest, FloatAndDoubleShortestFormattingBoundaries)
{
    auto roundtripDouble = [](double d) {
        const std::string s = formatDoubleXPath(d);
        EXPECT_FALSE(s.empty());
        EXPECT_EQ(s.find('e'), std::string::npos) << "lowercase e in: " << s;
        char *end = nullptr;
        const double parsed = std::strtod(s.c_str(), &end);
        ASSERT_NE(end, s.c_str()) << "failed to parse: " << s;
        EXPECT_EQ(*end, '\0') << "trailing chars in: " << s;
        if (d == 0.0)
        {
            EXPECT_EQ(s, "0");
            EXPECT_EQ(parsed, 0.0);
        }
        else
        {
            uint64_t origBits = 0;
            uint64_t parsedBits = 0;
            std::memcpy(&origBits, &d, sizeof(origBits));
            std::memcpy(&parsedBits, &parsed, sizeof(parsedBits));
            EXPECT_EQ(parsedBits, origBits) << "formatted=" << s;
        }
    };

    auto roundtripFloat = [](float f) {
        const std::string s = formatFloatXPath(f);
        EXPECT_FALSE(s.empty());
        EXPECT_EQ(s.find('e'), std::string::npos) << "lowercase e in: " << s;
        char *end = nullptr;
        const float parsed = std::strtof(s.c_str(), &end);
        ASSERT_NE(end, s.c_str()) << "failed to parse: " << s;
        EXPECT_EQ(*end, '\0') << "trailing chars in: " << s;
        if (f == 0.0f)
        {
            EXPECT_EQ(s, "0");
            EXPECT_EQ(parsed, 0.0f);
        }
        else
        {
            uint32_t origBits = 0;
            uint32_t parsedBits = 0;
            std::memcpy(&origBits, &f, sizeof(origBits));
            std::memcpy(&parsedBits, &parsed, sizeof(parsedBits));
            EXPECT_EQ(parsedBits, origBits) << "formatted=" << s;
        }
    };

    const double doubleCases[] = {
        0.0,
        -0.0,
        1.0,
        -1.0,
        2.0,
        4.0,
        0.5,
        0.25,
        0.1,
        0.2,
        0.3,
        -0.1,
        1.5,
        1.25,
        999999.0,
        1000000.0,
        1e-6,
        9.999999999999999e-7,
        1e-5,
        1e20,
        1e-20,
        1e100,
        1e-100,
        1e308,
        1e-308,
        1e-315,
        1e-323,
        std::ldexp(1.0, 53),
        std::ldexp(1.0, 54),
        std::ldexp(1.0, -53),
        std::ldexp(1.0, -1074),
        1.0000000000000002,
        1.0000000000000004,
        9007199254740992.0,
        9007199254740994.0,
        std::numeric_limits<double>::min(),
        -std::numeric_limits<double>::min(),
        std::nextafter(std::numeric_limits<double>::min(), 0.0),
        std::numeric_limits<double>::denorm_min(),
        -std::numeric_limits<double>::denorm_min(),
        std::numeric_limits<double>::max(),
        -std::numeric_limits<double>::max(),
    };
    for (double d : doubleCases)
    {
        roundtripDouble(d);
    }

    const float floatCases[] = {
        0.0f,
        -0.0f,
        1.0f,
        -1.0f,
        2.0f,
        4.0f,
        0.5f,
        0.1f,
        0.2f,
        0.3f,
        999999.0f,
        1000000.0f,
        1e-6f,
        9.999999e-7f,
        1e20f,
        1e-20f,
        1e38f,
        1e-38f,
        1e-42f,
        1e-45f,
        std::ldexp(1.0f, 24),
        std::ldexp(1.0f, -24),
        std::ldexp(1.0f, -149),
        std::numeric_limits<float>::min(),
        -std::numeric_limits<float>::min(),
        std::nextafter(std::numeric_limits<float>::min(), 0.0f),
        std::numeric_limits<float>::denorm_min(),
        -std::numeric_limits<float>::denorm_min(),
        std::numeric_limits<float>::max(),
        -std::numeric_limits<float>::max(),
    };
    for (float f : floatCases)
    {
        roundtripFloat(f);
    }

    EXPECT_EQ(formatDoubleXPath(0.1), "0.1");
    EXPECT_EQ(formatDoubleXPath(0.3), "0.3");
    EXPECT_EQ(formatFloatXPath(0.1f), "0.1");
    EXPECT_EQ(formatFloatXPath(0.3f), "0.3");
    EXPECT_EQ(formatDoubleXPath(1e20), "1.0E20");
    EXPECT_EQ(formatDoubleXPath(1e-20), "1.0E-20");
}

TEST(XPathNumericTest, BigIntDecimalAndSubtypeBoundaries)
{
    // BigInt parse/sign/zero/compare/arithmetic
    auto a = BigInt::parse("  +123456789012345678901234567890  ");
    auto b = BigInt::parse("-123456789012345678901234567890");
    EXPECT_TRUE((a + b).isZero());
    EXPECT_TRUE((-b) == a);
    EXPECT_TRUE(b < a);
    EXPECT_TRUE(a > b);
    EXPECT_EQ((a * BigInt(0)).toString(), "0");
    EXPECT_EQ((a / BigInt(10)).toString(), "12345678901234567890123456789");
    EXPECT_EQ((a % BigInt(10)).toString(), "0");
    EXPECT_FALSE(a.fitsInt64());
    EXPECT_TRUE(BigInt(std::numeric_limits<int64_t>::max()).fitsInt64());
    EXPECT_TRUE(BigInt(std::numeric_limits<int64_t>::min()).fitsInt64());
    expectXPathErrorCode([] { (void)BigInt::parse(""); }, "FORG0001");
    expectXPathErrorCode([] { (void)BigInt::parse("12a"); }, "FORG0001");
    expectXPathErrorCode([] { (void)BigInt::parse("+"); }, "FORG0001");
    expectXPathErrorCode([&] { (void)(a / BigInt(0)); }, "FOAR0001");
    expectXPathErrorCode([&] { (void)(a % BigInt(0)); }, "FOAR0001");

    // Decimal arithmetic, scale alignment, division, rounding, errors
    auto d1 = DecimalValue::parse("  +12.3400 ");
    EXPECT_EQ(d1.toString(), "12.34");
    auto d2 = DecimalValue::parse("-0.34");
    EXPECT_EQ((d1 + d2).toString(), "12");
    EXPECT_EQ((d1 - d2).toString(), "12.68");
    EXPECT_EQ((DecimalValue::parse("1.5") * DecimalValue::parse("2.5")).toString(), "3.75");
    EXPECT_EQ((DecimalValue::parse("10") / DecimalValue::parse("4")).toString(), "2.5");
    expectXPathErrorCode([] { (void)(DecimalValue::parse("1") / DecimalValue::parse("0")); }, "FOAR0001");
    expectXPathErrorCode([] { (void)DecimalValue::parse(""); }, "FORG0001");
    expectXPathErrorCode([] { (void)DecimalValue::parse("1.2.3"); }, "FORG0001");
    expectXPathErrorCode([] { (void)DecimalValue::parse("."); }, "FORG0001");
    expectXPathErrorCode([] { (void)DecimalValue::fromDouble(std::numeric_limits<double>::quiet_NaN()); }, "FOCA0002");
    expectXPathErrorCode([] { (void)DecimalValue::fromDouble(std::numeric_limits<double>::infinity()); }, "FOCA0002");
    EXPECT_EQ(DecimalValue::fromDouble(-0.0).toString(), "0");
    EXPECT_EQ(DecimalValue::parse("-2.7").toBigInt().toInt64(), -2);
    EXPECT_EQ(DecimalValue::parse("2.7").toBigInt().toInt64(), 2);
    EXPECT_TRUE(DecimalValue::parse("1.0") == DecimalValue::parse("1.000"));
    EXPECT_TRUE(DecimalValue::parse("1.0") < DecimalValue::parse("1.001"));

    // Integer subtype boundary checks (valid min/max and off-by-one failures)
    EXPECT_EQ(XdmAtomicValue::integer("127", AtomicType::Byte).asInteger(), 127);
    EXPECT_EQ(XdmAtomicValue::integer("-128", AtomicType::Byte).asInteger(), -128);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("-129", AtomicType::Byte); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("32767", AtomicType::Short).asInteger(), 32767);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("32768", AtomicType::Short); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("-32768", AtomicType::Short).asInteger(), -32768);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("-32769", AtomicType::Short); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("2147483647", AtomicType::Int).asInteger(), 2147483647);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("2147483648", AtomicType::Int); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("-2147483648", AtomicType::Int).asInteger(), -2147483648LL);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("-2147483649", AtomicType::Int); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("255", AtomicType::UnsignedByte).asInteger(), 255);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("256", AtomicType::UnsignedByte); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("65535", AtomicType::UnsignedShort).asInteger(), 65535);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("65536", AtomicType::UnsignedShort); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("4294967295", AtomicType::UnsignedInt).asInteger(), 4294967295LL);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("4294967296", AtomicType::UnsignedInt); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("0", AtomicType::NonNegativeInteger).asInteger(), 0);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("-1", AtomicType::NonNegativeInteger); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("0", AtomicType::NonPositiveInteger).asInteger(), 0);
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("1", AtomicType::NonPositiveInteger); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::integer("9223372036854775807", AtomicType::Long).asString(), "9223372036854775807");
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("9223372036854775808", AtomicType::Long); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("-9223372036854775809", AtomicType::Long); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::integer("18446744073709551616", AtomicType::UnsignedLong); },
                         "FORG0001");
}

// ============================================================================
// F6: sameKey, deepEqual, XdmMap
// ============================================================================


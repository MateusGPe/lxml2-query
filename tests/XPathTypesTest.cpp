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

// ============================================================================
// F1: Temporal Types (xs:date, xs:dateTime, xs:dateTimeStamp, xs:time)
// ============================================================================

TEST(XPathTypesTest, TemporalParsingAndCanonicalFormatting)
{
    auto d1 = XdmAtomicValue::date("  2024-02-29+00:00  ");
    EXPECT_EQ(d1.type(), AtomicType::Date);
    EXPECT_EQ(d1.asString(), "2024-02-29Z");
    EXPECT_TRUE(d1.asDateTime().hasTz);
    EXPECT_EQ(d1.asDateTime().tzOffsetMins, 0);

    auto d2 = XdmAtomicValue::date("2024-03-01-00:00");
    EXPECT_EQ(d2.asString(), "2024-03-01Z");

    auto dNeg = XdmAtomicValue::date("-0001-02-29"); // 1 BCE is leap under no-year-0
    EXPECT_EQ(dNeg.asString(), "-0001-02-29");

    // 24:00:00 rollover
    auto dt1 = XdmAtomicValue::dateTime("1999-12-31T24:00:00Z");
    EXPECT_EQ(dt1.asString(), "2000-01-01T00:00:00Z");

    auto dt2 = XdmAtomicValue::dateTime("2000-02-28T24:00:00");
    EXPECT_EQ(dt2.asString(), "2000-02-29T00:00:00");

    auto dt3 = XdmAtomicValue::dateTime("1999-12-31T24:00:00.000");
    EXPECT_EQ(dt3.asString(), "2000-01-01T00:00:00");

    // Crossing -0001 -> 0001 (proleptic Gregorian no year 0)
    auto dtCross = XdmAtomicValue::dateTime("-0001-12-31T24:00:00");
    EXPECT_EQ(dtCross.asString(), "0001-01-01T00:00:00");

    // Fractional seconds trailing zeros trimmed
    auto dtFrac = XdmAtomicValue::dateTime("2024-01-02T03:04:05.123000+02:30");
    EXPECT_EQ(dtFrac.asString(), "2024-01-02T03:04:05.123+02:30");

    // xs:dateTimeStamp requires timezone
    auto dts = XdmAtomicValue::dateTimeStamp("2024-01-01T12:00:00-05:00");
    EXPECT_EQ(dts.type(), AtomicType::DateTimeStamp);
    EXPECT_EQ(dts.asString(), "2024-01-01T12:00:00-05:00");

    // xs:time 24:00:00 normalizes to 00:00:00 without date rollover
    auto t1 = XdmAtomicValue::time("24:00:00Z");
    EXPECT_EQ(t1.asString(), "00:00:00Z");

    auto t2 = XdmAtomicValue::time("24:00:00.000+02:00");
    EXPECT_EQ(t2.asString(), "00:00:00+02:00");

    // Extended years > 4 digits
    auto dBigYr = XdmAtomicValue::date("12345-06-07");
    EXPECT_EQ(dBigYr.asString(), "12345-06-07");

    // Timezone boundary ±14:00
    EXPECT_EQ(XdmAtomicValue::date("2024-01-01+14:00").asString(), "2024-01-01+14:00");
    EXPECT_EQ(XdmAtomicValue::date("2024-01-01-14:00").asString(), "2024-01-01-14:00");
}

TEST(XPathTypesTest, TemporalErrorCases)
{
    // Year 0000 rejected (proleptic Gregorian no year 0)
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("0000-01-01"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("-0000-01-01"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTime("0000-01-01T00:00:00Z"); }, "FORG0001");

    // -0004 is NOT leap under no-year-0 (-0001 is leap, -0005 is leap)
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("-0004-02-29"); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::date("-0005-02-29").asString(), "-0005-02-29");

    // Non-leap 2100
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("2100-02-29"); }, "FORG0001");
    // Leading zero on >4 digit year
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("01234-01-01"); }, "FORG0001");
    // Invalid 24:00:00.1 / bare dot
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTime("2020-01-01T24:00:00.1"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTime("2020-01-01T24:00:00."); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::time("24:01:00"); }, "FORG0001");
    // Invalid timezone
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("2020-01-01+14:01"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("2020-01-01-14:30"); }, "FORG0001");
    // Missing timezone for xs:dateTimeStamp
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTimeStamp("2024-01-01T00:00:00"); }, "FORG0001");
    // Year overflow -> FODT0001
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("999999999999-01-01"); }, "FODT0001");
    // EBV of temporal throws FORG0006
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("2024-01-01").asBoolean(); }, "FORG0006");
}

// ============================================================================
// F2: Duration Types (xs:duration, xs:yearMonthDuration, xs:dayTimeDuration)
// ============================================================================

TEST(XPathTypesTest, DurationParsingNormalizationAndSubtypes)
{
    auto dur = XdmAtomicValue::duration("P1Y15M2DT25H61M61.500S");
    EXPECT_EQ(dur.type(), AtomicType::Duration);
    EXPECT_EQ(dur.asString(), "P2Y3M3DT2H2M1.5S");

    auto negZero = XdmAtomicValue::duration("-PT0S");
    EXPECT_EQ(negZero.asString(), "PT0S");
    EXPECT_FALSE(negZero.asDuration().negative);

    auto ymd = XdmAtomicValue::yearMonthDuration("P2Y14M");
    EXPECT_EQ(ymd.asString(), "P3Y2M");

    auto ymdZero = XdmAtomicValue::yearMonthDuration("-P0Y");
    EXPECT_EQ(ymdZero.asString(), "P0M");

    auto dtd = XdmAtomicValue::dayTimeDuration("PT90000S");
    EXPECT_EQ(dtd.asString(), "P1DT1H");

    // Precision beyond float64 (2^53) in seconds
    auto bigSec = XdmAtomicValue::dayTimeDuration("PT9007199254740993S");
    auto bigSec2 = XdmAtomicValue::dayTimeDuration("PT9007199254740992S");
    EXPECT_FALSE(bigSec.sameKey(bigSec2));

    // Lexical errors
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("P"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("-P"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("PT"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("P1YT"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("P1M1Y"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("P1.5D"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::yearMonthDuration("PT0S"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::yearMonthDuration("P0D"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::dayTimeDuration("P0Y"); }, "FORG0001");

    // Subtype casts
    auto dMixed = XdmAtomicValue::duration("P1Y2M3DT4H");
    auto cYmd = castAtomic(dMixed, "xs:yearMonthDuration");
    EXPECT_EQ(cYmd.type(), AtomicType::YearMonthDuration);
    EXPECT_EQ(cYmd.asString(), "P1Y2M");

    auto cDtd = castAtomic(dMixed, "xs:dayTimeDuration");
    EXPECT_EQ(cDtd.type(), AtomicType::DayTimeDuration);
    EXPECT_EQ(cDtd.asString(), "P3DT4H");

    auto ymdToDtd = castAtomic(cYmd, "xs:dayTimeDuration");
    EXPECT_EQ(ymdToDtd.asString(), "PT0S");

    auto dtdToYmd = castAtomic(cDtd, "xs:yearMonthDuration");
    EXPECT_EQ(dtdToYmd.asString(), "P0M");
}

// ============================================================================
// F3: Temporal & Duration Arithmetic / Comparisons
// ============================================================================

TEST(XPathTypesTest, TemporalAndDurationArithmeticAndComparisons)
{
    // Month-end clamping
    auto jan31_2001 = XdmAtomicValue::date("2001-01-31");
    auto jan31_2000 = XdmAtomicValue::date("2000-01-31");
    auto feb29_2000 = XdmAtomicValue::date("2000-02-29");
    auto p1m = XdmAtomicValue::yearMonthDuration("P1M");
    auto p1y = XdmAtomicValue::yearMonthDuration("P1Y");

    EXPECT_EQ(addDurationToDateTime(jan31_2001, p1m).asString(), "2001-02-28");
    EXPECT_EQ(addDurationToDateTime(jan31_2000, p1m).asString(), "2000-02-29");
    EXPECT_EQ(addDurationToDateTime(feb29_2000, p1y).asString(), "2001-02-28");

    // Year-0 skip in arithmetic
    auto d0001 = XdmAtomicValue::date("0001-01-01");
    EXPECT_EQ(addDurationToDateTime(d0001, p1y, true).asString(), "-0001-01-01");
    auto dNeg1 = XdmAtomicValue::date("-0001-12-31");
    EXPECT_EQ(addDurationToDateTime(dNeg1, XdmAtomicValue::dayTimeDuration("P1D")).asString(), "0001-01-01");

    // xs:time single-day timeline wrap & comparison
    auto t23 = XdmAtomicValue::time("23:00:00");
    auto pt2h = XdmAtomicValue::dayTimeDuration("PT2H");
    EXPECT_EQ(addDurationToDateTime(t23, pt2h).asString(), "01:00:00");
    EXPECT_EQ(addDurationToDateTime(XdmAtomicValue::time("01:00:00"), pt2h, true).asString(), "23:00:00");
    EXPECT_TRUE(compareTemporal(
        XdmAtomicValue::time("23:00:00-05:00"),
        XdmAtomicValue::time("01:00:00Z"),
        AtomicCmpOp::Gt));

    // xs:time + YMD -> XPTY0004
    expectXPathErrorCode([&] { (void)addDurationToDateTime(t23, p1m); }, "XPTY0004");

    // dateTime - dateTime with implicit timezone
    auto dtZ = XdmAtomicValue::dateTime("2024-01-01T12:00:00Z");
    auto dtNoTz = XdmAtomicValue::dateTime("2024-01-01T12:00:00");
    EXPECT_EQ(subtractDateTimes(dtZ, dtNoTz, 0).asString(), "PT0S");
    EXPECT_EQ(subtractDateTimes(dtZ, dtNoTz, 120).asString(), "PT2H");

    // Duration + / - / * / div
    auto pt005 = XdmAtomicValue::dayTimeDuration("PT0.05S");
    EXPECT_EQ(addDurations(pt005, pt005).asString(), "PT0.1S");

    // YMD * half-towards-+Inf
    EXPECT_EQ(scaleDuration(p1y, XdmAtomicValue(1.5)).asString(), "P1Y6M");
    EXPECT_EQ(scaleDuration(p1m, XdmAtomicValue(-0.5)).asString(), "P0M");
    EXPECT_EQ(scaleDuration(p1m, XdmAtomicValue(0.5)).asString(), "P1M");

    // Duration arithmetic errors
    auto pt10s = XdmAtomicValue::dayTimeDuration("PT10S");
    auto pt0s = XdmAtomicValue::dayTimeDuration("PT0S");
    expectXPathErrorCode([&] { (void)scaleDuration(pt10s, XdmAtomicValue(std::numeric_limits<double>::quiet_NaN())); }, "FOCA0005");
    expectXPathErrorCode([&] { (void)scaleDuration(pt10s, XdmAtomicValue(static_cast<int64_t>(0)), true); }, "FODT0002");
    expectXPathErrorCode([&] { (void)scaleDuration(pt0s, XdmAtomicValue(std::numeric_limits<double>::infinity())); }, "FODT0002");
    expectXPathErrorCode([&] { (void)divideDurations(pt10s, pt0s); }, "FODT0002");

    auto divRes = divideDurations(pt10s, XdmAtomicValue::dayTimeDuration("PT4S"));
    EXPECT_EQ(divRes.type(), AtomicType::Decimal);
    EXPECT_EQ(divRes.asString(), "2.5");

    // Duration comparisons
    EXPECT_TRUE(compareDurations(XdmAtomicValue::duration("P1Y"), XdmAtomicValue::duration("P12M"), AtomicCmpOp::Eq));
    EXPECT_TRUE(compareDurations(XdmAtomicValue::yearMonthDuration("P0M"), pt0s, AtomicCmpOp::Eq));
    expectXPathErrorCode([] {
        (void)compareDurations(XdmAtomicValue::duration("P1Y"), XdmAtomicValue::duration("P2Y"), AtomicCmpOp::Lt);
    }, "XPTY0004");
    expectXPathErrorCode([&] {
        (void)compareDurations(p1y, pt10s, AtomicCmpOp::Lt);
    }, "XPTY0004");
}

// ============================================================================
// F4: xs:QName
// ============================================================================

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

// ============================================================================
// F6: sameKey, deepEqual, XdmMap
// ============================================================================

TEST(XPathTypesTest, SameKeyDeepEqualAndXdmMap)
{
    XdmAtomicValue nanDouble(std::numeric_limits<double>::quiet_NaN(), AtomicType::Double);
    XdmAtomicValue nanFloat(std::numeric_limits<double>::quiet_NaN(), AtomicType::Float);
    EXPECT_TRUE(nanDouble.sameKey(nanFloat));
    EXPECT_TRUE(nanDouble.deepEqual(nanFloat));

    XdmAtomicValue negZero(-0.0, AtomicType::Double);
    XdmAtomicValue posZero(0.0, AtomicType::Double);
    XdmAtomicValue intZero(static_cast<int64_t>(0));
    EXPECT_TRUE(negZero.sameKey(posZero));
    EXPECT_TRUE(negZero.sameKey(intZero));

    // float32 collapse
    EXPECT_TRUE(XdmAtomicValue(16777216.0, AtomicType::Float).sameKey(XdmAtomicValue(16777217.0, AtomicType::Float)));

    // 2^63 vs INT64_MAX / INT64_MIN
    XdmAtomicValue intMax(std::numeric_limits<int64_t>::max());
    XdmAtomicValue intMin(std::numeric_limits<int64_t>::min());
    XdmAtomicValue pow63(9223372036854775808.0, AtomicType::Double);
    EXPECT_FALSE(pow63.sameKey(intMax));
    EXPECT_FALSE(pow63.sameKey(intMin));

    // decimal(0.1) != double(0.1)
    EXPECT_FALSE(XdmAtomicValue::decimal("0.1").sameKey(XdmAtomicValue(0.1, AtomicType::Double)));
    // decimal(0.5) == double(0.5)
    EXPECT_TRUE(XdmAtomicValue::decimal("0.5").sameKey(XdmAtomicValue(0.5, AtomicType::Double)));

    // Zoned vs unzoned temporal keys distinct in sameKey, equal in deepEqual with matching implicitTZ
    auto dtNoTz = XdmAtomicValue::dateTime("2020-01-01T00:00:00");
    auto dtUtc = XdmAtomicValue::dateTime("2020-01-01T00:00:00Z");
    EXPECT_FALSE(dtNoTz.sameKey(dtUtc));
    EXPECT_TRUE(dtNoTz.deepEqual(dtUtc, 0));
    EXPECT_FALSE(dtNoTz.deepEqual(dtUtc, 60));

    // Normalized duration keys
    EXPECT_TRUE(XdmAtomicValue::duration("P1Y").sameKey(XdmAtomicValue::duration("P12M")));
    EXPECT_TRUE(XdmAtomicValue::duration("-PT0S").sameKey(XdmAtomicValue::dayTimeDuration("PT0S")));

    // untypedAtomic in sameKey vs deepEqual
    auto untypedOne = XdmAtomicValue::untyped("1");
    auto strOne = XdmAtomicValue("1", AtomicType::String);
    auto intOne = XdmAtomicValue(static_cast<int64_t>(1));
    auto uriOne = XdmAtomicValue("1", AtomicType::AnyURI);
    EXPECT_TRUE(untypedOne.sameKey(strOne));
    EXPECT_TRUE(uriOne.sameKey(strOne));
    EXPECT_FALSE(untypedOne.sameKey(intOne));
    EXPECT_FALSE(untypedOne.deepEqual(intOne));
    EXPECT_TRUE(untypedOne.deepEqual(strOne));
    EXPECT_TRUE(uriOne.deepEqual(strOne));

    // XdmMap wired to sameKey
    XdmMap map({
        {nanDouble, XdmValue::fromInteger(1)},
        {nanFloat, XdmValue::fromInteger(2)},
        {intMax, XdmValue::fromString("max")},
        {pow63, XdmValue::fromString("pow63")},
        {intMin, XdmValue::fromString("min")},
        {dtNoTz, XdmValue::fromInteger(10)},
        {dtUtc, XdmValue::fromInteger(20)},
    });
    EXPECT_EQ(map.size(), 6u);
    EXPECT_TRUE(map.contains(nanDouble));
    EXPECT_EQ(map.get(nanDouble)->atomize()[0].asInteger(), 2);
    EXPECT_EQ(map.get(intMax)->stringValue(), "max");
    EXPECT_EQ(map.get(pow63)->stringValue(), "pow63");
    EXPECT_EQ(map.get(intMin)->stringValue(), "min");
    EXPECT_EQ(map.get(dtNoTz)->atomize()[0].asInteger(), 10);
    EXPECT_EQ(map.get(dtUtc)->atomize()[0].asInteger(), 20);
}

// ============================================================================
// F7: Full Casting Matrix & SequenceType
// ============================================================================

TEST(XPathTypesTest, CastingMatrixGregorianBinaryAndSubtypes)
{
    // Gregorian
    EXPECT_EQ(castAtomic(XdmAtomicValue("2024+00:00"), "xs:gYear").asString(), "2024Z");
    EXPECT_EQ(castAtomic(XdmAtomicValue("2024-05-00:00"), "xs:gYearMonth").asString(), "2024-05Z");
    EXPECT_EQ(castAtomic(XdmAtomicValue("--02-29"), "xs:gMonthDay").asString(), "--02-29");
    EXPECT_EQ(castAtomic(XdmAtomicValue("---31"), "xs:gDay").asString(), "---31");
    EXPECT_EQ(castAtomic(XdmAtomicValue("--12"), "xs:gMonth").asString(), "--12");
    EXPECT_EQ(castAtomic(XdmAtomicValue::date("2024-05-06Z"), "xs:gYearMonth").asString(), "2024-05Z");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("0000"), "xs:gYear"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("--02-30"), "xs:gMonthDay"); }, "FORG0001");

    // Binary hexBinary <-> base64Binary
    auto b64 = castAtomic(XdmAtomicValue("Zg=="), "xs:base64Binary");
    EXPECT_EQ(b64.type(), AtomicType::Base64Binary);
    auto hex = castAtomic(b64, "xs:hexBinary");
    EXPECT_EQ(hex.type(), AtomicType::HexBinary);
    EXPECT_EQ(hex.asString(), "66");
    EXPECT_EQ(castAtomic(XdmAtomicValue("0f"), "xs:hexBinary").asString(), "0F");
    EXPECT_EQ(castAtomic(XdmAtomicValue("Zm8="), "xs:base64Binary").asString(), "Zm8=");
    // Non-zero trailing pad bits rejected in strict XSD base64
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("Zm9="), "xs:base64Binary"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("abc"), "xs:hexBinary"); }, "FORG0001");

    // Integer subtypes
    auto ul = castAtomic(XdmAtomicValue("18446744073709551615"), "xs:unsignedLong");
    EXPECT_EQ(ul.type(), AtomicType::UnsignedLong);
    EXPECT_EQ(ul.asString(), "18446744073709551615");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("-1"), "xs:unsignedLong"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("128"), "xs:byte"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("0"), "xs:positiveInteger"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("1"), "xs:negativeInteger"); }, "FORG0001");

    // String subtypes
    EXPECT_EQ(castAtomic(XdmAtomicValue("a\tb\nc"), "xs:normalizedString").asString(), "a b c");
    EXPECT_EQ(castAtomic(XdmAtomicValue("  a\t\n  b  "), "xs:token").asString(), "a b");
    EXPECT_EQ(castAtomic(XdmAtomicValue("en-US"), "xs:language").asString(), "en-US");
    EXPECT_EQ(castAtomic(XdmAtomicValue("foo_bar"), "xs:NCName").asString(), "foo_bar");
    EXPECT_EQ(castAtomic(XdmAtomicValue("a:b"), "xs:Name").asString(), "a:b");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("a:b"), "xs:NCName"); }, "FORG0001");

    // Abstract target XPST0080 (even in castableTo)
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue(static_cast<int64_t>(1)), "xs:anyAtomicType"); }, "XPST0080");
    expectXPathErrorCode([] { (void)castableTo(XdmAtomicValue(static_cast<int64_t>(1)), "xs:NOTATION"); }, "XPST0080");
    expectXPathErrorCode([] { (void)castableTo(XdmAtomicValue(static_cast<int64_t>(1)), "xs:unknownType"); }, "XPST0051");
}

TEST(XPathTypesTest, SequenceTypeParsingMatchingAndSubtyping)
{
    auto stEmpty = SequenceType::parse("empty-sequence()");
    EXPECT_TRUE(stEmpty.matches(XdmValue{}));
    EXPECT_FALSE(stEmpty.matches(XdmValue::fromInteger(1)));

    auto stIntPlus = SequenceType::parse("xs:integer+");
    EXPECT_FALSE(stIntPlus.matches(XdmValue{}));
    EXPECT_TRUE(stIntPlus.matches(XdmValue::fromInteger(42)));
    EXPECT_TRUE(stIntPlus.matches(XdmValue(std::vector<XdmItem>{
        XdmItem(XdmAtomicValue(static_cast<int64_t>(1), AtomicType::Byte)),
        XdmItem(XdmAtomicValue(static_cast<int64_t>(2), AtomicType::PositiveInteger)),
    })));
    EXPECT_FALSE(stIntPlus.matches(XdmValue::fromString("42")));

    auto stNum = SequenceType::parse("xs:numeric?");
    EXPECT_TRUE(stNum.matches(XdmValue{}));
    EXPECT_TRUE(stNum.matches(XdmValue(XdmItem(XdmAtomicValue(1.5, AtomicType::Decimal)))));

    // Map & Array SequenceTypes
    auto m = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{
        {XdmAtomicValue("a"), XdmValue::fromInteger(1)},
        {XdmAtomicValue("b"), XdmValue(std::vector<XdmItem>{XdmItem(XdmAtomicValue(static_cast<int64_t>(2))), XdmItem(XdmAtomicValue(static_cast<int64_t>(3)))})},
    });
    EXPECT_TRUE(SequenceType::parse("map(xs:string, xs:integer+)").matches(XdmValue(XdmItem(m))));
    EXPECT_FALSE(SequenceType::parse("map(xs:string, xs:integer)").matches(XdmValue(XdmItem(m))));
    EXPECT_TRUE(SequenceType::parse("function(*)").matches(XdmValue(XdmItem(m))));
    EXPECT_TRUE(SequenceType::parse("function(xs:string) as xs:integer*").matches(XdmValue(XdmItem(m))));
    EXPECT_FALSE(SequenceType::parse("function(xs:string) as xs:integer+").matches(XdmValue(XdmItem(m))));

    auto arr = std::make_shared<const XdmArray>(std::vector<XdmValue>{
        XdmValue::fromDouble(1.5),
        XdmValue{},
    });
    EXPECT_TRUE(SequenceType::parse("array(xs:double?)").matches(XdmValue(XdmItem(arr))));
    EXPECT_FALSE(SequenceType::parse("array(xs:double)").matches(XdmValue(XdmItem(arr))));

    // Function contravariant params & covariant return
    auto stDecimal = std::make_shared<const SequenceType>(SequenceType::parse("xs:decimal"));
    auto stInt = std::make_shared<const SequenceType>(SequenceType::parse("xs:integer"));
    auto stDouble = std::make_shared<const SequenceType>(SequenceType::parse("xs:double"));
    auto fn = std::make_shared<const XdmFunction>(
        "f", 1,
        [](const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromInteger(1); },
        std::vector<std::shared_ptr<const SequenceType>>{stDecimal},
        stInt);
    EXPECT_TRUE(SequenceType::parse("function(xs:integer) as xs:decimal").matches(XdmValue(XdmItem(fn))));
    EXPECT_FALSE(SequenceType::parse("function(xs:double) as xs:decimal").matches(XdmValue(XdmItem(fn))));
    EXPECT_FALSE(SequenceType::parse("function(xs:integer) as xs:byte").matches(XdmValue(XdmItem(fn))));
    EXPECT_TRUE(SequenceType::parse("xs:byte").isSubtypeOf(*stDouble) == false);
    EXPECT_TRUE(SequenceType::parse("xs:byte").isSubtypeOf(*stDecimal));

    // Nested document-node(element(root))
    Document doc;
#ifdef LXQ_BACKEND_LEXBOR
    ASSERT_TRUE(doc.parseMemory("<root><child/></root>"));
    XdmValue docVal(XdmItem(NodeHandle::fromNativeDoc(doc.getNativeDoc())));
    EXPECT_TRUE(SequenceType::parse("document-node(element(html))").matches(docVal));
#else
    ASSERT_TRUE(doc.parseXmlMemory("<root><child/></root>"));
    XdmValue docVal(XdmItem(NodeHandle::fromNativeDoc(doc.getNativeDoc())));
    EXPECT_TRUE(SequenceType::parse("document-node(element(root))").matches(docVal));
#endif
    EXPECT_FALSE(SequenceType::parse("document-node(element(other))").matches(docVal));
}

// ============================================================================
// F8: Helpers.h (UTF-8, XML NCName, DepthGuard, EvalDepthGuard)
// ============================================================================

TEST(XPathTypesTest, SharedHelpersUtf8NcNameAndDepthGuards)
{
    // Valid UTF-8 (ASCII + 2-byte + 3-byte + 4-byte emoji)
    std::string s = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"; // "aé€😀"
    EXPECT_TRUE(lxml2::utf8Valid(s));
    EXPECT_EQ(lxml2::utf8Length(s), 4u);
    auto cps = lxml2::utf8ToCodepoints(s);
    ASSERT_EQ(cps.size(), 4u);
    EXPECT_EQ(cps[0], U'a');
    EXPECT_EQ(cps[1], 0x00E9u);
    EXPECT_EQ(cps[2], 0x20ACu);
    EXPECT_EQ(cps[3], 0x1F600u);
    EXPECT_EQ(lxml2::utf8Slice(s, 1, 2), "\xC3\xA9\xE2\x82\xAC");

    // Invalid UTF-8: surrogate U+D800, overlong '/', > U+10FFFF
    EXPECT_FALSE(lxml2::utf8Valid("\xED\xA0\x80"));
    EXPECT_FALSE(lxml2::utf8Valid("\xC0\xAF"));
    EXPECT_FALSE(lxml2::utf8Valid("\xF4\x90\x80\x80"));
    EXPECT_FALSE(lxml2::utf8Valid("\x80"));

    // XML 1.0 5th ed NCName / Name / QName / PI target
    EXPECT_FALSE(lxml2::isXmlNCNameStart(0xD7)); // ×
    EXPECT_FALSE(lxml2::isXmlNCNameStart(0xF7)); // ÷
    EXPECT_TRUE(lxml2::isXmlNCNameStart(0xC0));  // À
    EXPECT_TRUE(lxml2::isValidNCName("foo_bar-1.2"));
    EXPECT_FALSE(lxml2::isValidNCName("a:b"));
    EXPECT_TRUE(lxml2::isValidQName("a:b"));
    EXPECT_FALSE(lxml2::isValidQName("a:b:c"));
    EXPECT_TRUE(lxml2::isValidXmlName(":a:b"));
    EXPECT_TRUE(lxml2::isValidNMTOKEN("123-abc"));
    EXPECT_TRUE(lxml2::isValidPITarget("my-pi"));
    EXPECT_FALSE(lxml2::isValidPITarget("xml"));
    EXPECT_FALSE(lxml2::isValidPITarget("XML"));

    // DepthGuard must not leak depth on throw
    std::size_t parseDepth = 2;
    EXPECT_THROW({ lxml2::DepthGuard g(parseDepth, 2, "limit", 0); }, lxml2::ParseException);
    EXPECT_EQ(parseDepth, 2u);

    // EvalDepthGuard throws XPathException("FOER0000") and must not leak depth on throw
    std::size_t evalDepth = 2;
    expectXPathErrorCode([&] { lxml2::EvalDepthGuard g(evalDepth, 2, "eval limit"); }, "FOER0000");
    EXPECT_EQ(evalDepth, 2u);
}

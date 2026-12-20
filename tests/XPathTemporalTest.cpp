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

TEST(XPathTemporalTest, TemporalAndDurationBoundaryAndErrorMatrix)
{
    // Century non-leap year 1900 vs leap year 2000
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("1900-02-29"); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::date("2000-02-29").asString(), "2000-02-29");
    EXPECT_EQ(XdmAtomicValue::date("2024-04-30").asString(), "2024-04-30");
    expectXPathErrorCode([] { (void)XdmAtomicValue::date("2024-04-31"); }, "FORG0001");

    // Timezone offset limits (-14:00, +14:00 valid; ±14:01 invalid)
    EXPECT_EQ(XdmAtomicValue::dateTime("2024-06-15T12:00:00+14:00").asString(), "2024-06-15T12:00:00+14:00");
    EXPECT_EQ(XdmAtomicValue::dateTime("2024-06-15T12:00:00-14:00").asString(), "2024-06-15T12:00:00-14:00");
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTime("2024-06-15T12:00:00+14:01"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTime("2024-06-15T12:00:00-14:01"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTime("2024-06-15T12:00:00+01:60"); }, "FORG0001");

    // Time 24:00:00 midnight & invalid times
    EXPECT_EQ(XdmAtomicValue::time("24:00:00").asString(), "00:00:00");
    EXPECT_EQ(XdmAtomicValue::time("24:00:00Z").asString(), "00:00:00Z");
    expectXPathErrorCode([] { (void)XdmAtomicValue::time("24:00:01"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::time("25:00:00"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::time("12:60:00"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::time("12:00:60"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::time("12:00:00."); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::time("12:00:00.123456000Z").asString(), "12:00:00.123456Z");
    EXPECT_EQ(XdmAtomicValue::time("12:00:00.000Z").asString(), "12:00:00Z");

    // DateTimeStamp requires timezone
    expectXPathErrorCode([] { (void)XdmAtomicValue::dateTimeStamp("2024-06-15T12:00:00"); }, "FORG0001");
    EXPECT_EQ(XdmAtomicValue::dateTimeStamp("2024-06-15T12:00:00+02:00").asString(), "2024-06-15T12:00:00+02:00");

    // Negative years & month-end clamping on duration add
    auto jan31 = XdmAtomicValue::date("2023-01-31");
    auto febClamped = addDurationToDateTime(jan31, XdmAtomicValue::yearMonthDuration("P1M"));
    EXPECT_EQ(febClamped.asString(), "2023-02-28");
    auto febLeapClamped = addDurationToDateTime(XdmAtomicValue::date("2024-01-31"), XdmAtomicValue::yearMonthDuration("P1M"));
    EXPECT_EQ(febLeapClamped.asString(), "2024-02-29");
    auto subYear = addDurationToDateTime(XdmAtomicValue::date("2024-03-31"), XdmAtomicValue::yearMonthDuration("-P1M"));
    EXPECT_EQ(subYear.asString(), "2024-02-29");

    // Negative date arithmetic crossing year boundary and BCE
    auto dtDec = XdmAtomicValue::dateTime("2024-01-01T00:00:00Z");
    EXPECT_EQ(addDurationToDateTime(dtDec, XdmAtomicValue::dayTimeDuration("-PT1S")).asString(), "2023-12-31T23:59:59Z");
    EXPECT_EQ(addDurationToDateTime(XdmAtomicValue::date("0001-01-01"), XdmAtomicValue::dayTimeDuration("-P1D")).asString(),
              "-0001-12-31");

    // Subtracting dates/times/dateTimes
    auto diffD = subtractDateTimes(XdmAtomicValue::date("2024-01-10Z"), XdmAtomicValue::date("2024-01-01Z"), 0);
    EXPECT_EQ(diffD.asString(), "P9D");
    auto diffT = subtractDateTimes(XdmAtomicValue::time("14:30:00Z"), XdmAtomicValue::time("12:00:00Z"), 0);
    EXPECT_EQ(diffT.asString(), "PT2H30M");
    expectXPathErrorCode([] {
        (void)subtractDateTimes(XdmAtomicValue::date("2024-01-01Z"), XdmAtomicValue::time("12:00:00Z"), 0);
    }, "XPTY0004");

    // Duration comparisons: Ne, Le, Gt, Ge
    auto pt1 = XdmAtomicValue::dayTimeDuration("PT1S");
    auto pt2 = XdmAtomicValue::dayTimeDuration("PT2S");
    EXPECT_TRUE(compareDurations(pt1, pt2, AtomicCmpOp::Ne));
    EXPECT_TRUE(compareDurations(pt1, pt2, AtomicCmpOp::Lt));
    EXPECT_TRUE(compareDurations(pt1, pt2, AtomicCmpOp::Le));
    EXPECT_TRUE(compareDurations(pt2, pt1, AtomicCmpOp::Gt));
    EXPECT_TRUE(compareDurations(pt2, pt1, AtomicCmpOp::Ge));
    EXPECT_TRUE(compareDurations(pt1, pt1, AtomicCmpOp::Ge));
    EXPECT_TRUE(compareDurations(pt1, pt1, AtomicCmpOp::Le));

    // Temporal comparisons across all ops with implicit timezone
    auto d1 = XdmAtomicValue::date("2024-06-01");
    auto d2 = XdmAtomicValue::date("2024-06-02");
    EXPECT_TRUE(compareTemporal(d1, d2, AtomicCmpOp::Lt, 0));
    EXPECT_TRUE(compareTemporal(d1, d2, AtomicCmpOp::Le, 0));
    EXPECT_TRUE(compareTemporal(d2, d1, AtomicCmpOp::Gt, 0));
    EXPECT_TRUE(compareTemporal(d2, d1, AtomicCmpOp::Ge, 0));
    EXPECT_TRUE(compareTemporal(d1, d2, AtomicCmpOp::Ne, 0));
    EXPECT_TRUE(compareTemporal(d1, d1, AtomicCmpOp::Eq, 0));
    EXPECT_TRUE(compareTemporal(XdmAtomicValue::time("12:00:00Z"), XdmAtomicValue::time("14:00:00+02:00"),
                                AtomicCmpOp::Eq, 0));

    // Duration parsing edge cases
    EXPECT_EQ(XdmAtomicValue::duration("-P0Y0M0DT0H0M0S").asString(), "PT0S");
    EXPECT_EQ(XdmAtomicValue::yearMonthDuration("-P2Y3M").asString(), "-P2Y3M");
    EXPECT_EQ(XdmAtomicValue::dayTimeDuration("P1DT2H3M4.500S").asString(), "P1DT2H3M4.5S");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("P"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("PT"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("1Y"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::yearMonthDuration("P1D"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::dayTimeDuration("P1Y"); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue::duration("P1DT2H3M4."); }, "FORG0001");

    // Gregorian invalid & edge forms
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("--13"), "xs:gMonth"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("--00"), "xs:gMonth"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("---32"), "xs:gDay"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("---00"), "xs:gDay"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("2024-13"), "xs:gYearMonth"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("2024-00"), "xs:gYearMonth"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("--04-31"), "xs:gMonthDay"); }, "FORG0001");
    EXPECT_EQ(castAtomic(XdmAtomicValue("-0001Z"), "xs:gYear").asString(), "-0001Z");
    EXPECT_EQ(castAtomic(XdmAtomicValue("2024+05:30"), "xs:gYear").asString(), "2024+05:30");
}

// ============================================================================
// F4: xs:QName
// ============================================================================


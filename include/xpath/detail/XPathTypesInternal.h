#pragma once

#include "xpath/XPathTypes.h"
#include "Helpers.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace lxml2::xpath::detail
{

inline constexpr uint32_t BIGINT_BASE = 1000000000u; // 10^9
inline constexpr int64_t MAX_TEMPORAL_YEAR = 999999999LL;
inline constexpr int64_t YEAR_SHIFT_400 = 1200000000LL; // multiple of 400
inline constexpr int64_t DAYS_400_YEARS = 146097LL;
inline constexpr int64_t JDN_SHIFT = (YEAR_SHIFT_400 / 400LL) * DAYS_400_YEARS;

struct DyadicRational
{
    BigInt num;
    uint32_t denShift{0};
};

struct DecimalSciParts
{
    bool negative{false};
    std::string digits;
    int exp10{0};
};

struct UtcInstant
{
    int64_t jdn{0};
    int secondsInDay{0}; // 0..86399
    int32_t nanosecond{0};

    bool operator==(const UtcInstant &o) const noexcept
    {
        return jdn == o.jdn && secondsInDay == o.secondsInDay && nanosecond == o.nanosecond;
    }
    bool operator<(const UtcInstant &o) const noexcept
    {
        if (jdn != o.jdn) return jdn < o.jdn;
        if (secondsInDay != o.secondsInDay) return secondsInDay < o.secondsInDay;
        return nanosecond < o.nanosecond;
    }
};

std::string normalizeWhitespaceStr(std::string_view sv);
std::string collapseWhitespaceStr(std::string_view sv);

int64_t floorDiv64(int64_t a, int64_t b) noexcept;
int64_t floorMod64(int64_t a, int64_t b) noexcept;
int64_t toAstroYear(int64_t xsdYear) noexcept;
int64_t fromAstroYear(int64_t astroYear) noexcept;
bool isLeapYearXsd(int64_t xsdYear) noexcept;
int daysInMonthXsd(int64_t xsdYear, int month) noexcept;
int64_t dateToJdnXsd(int64_t xsdYear, int month, int day) noexcept;
void jdnToDateXsd(int64_t jdn, int64_t &xsdYear, int &month, int &day) noexcept;

std::string formatZeroPaddedInt(int64_t v, int width);
std::string formatTimezoneSuffix(bool hasTz, int tzOffsetMins);
bool parseTwoDigits(std::string_view s, std::size_t pos, int &out) noexcept;
bool parseTimezoneSuffix(std::string_view s, std::size_t &pos, bool &hasTz, int &tzOffsetMins) noexcept;
bool parseXsdYearPrefix(std::string_view s, std::size_t &pos, int64_t &yearOut, bool &overflowOut) noexcept;
bool parseTimeBody(
    std::string_view s,
    std::size_t pos,
    int &hour,
    int &minute,
    int &second,
    int32_t &nano,
    bool &hasTz,
    int &tzOffsetMins,
    bool &nextDay);

DyadicRational doubleToDyadic(double f);
bool dyadicEqualsDecimal(const DyadicRational &dy, const DecimalValue &dec);

std::pair<BigInt, BigInt> integerBoundsForSubtype(AtomicType t);
void validateIntegerSubtypeRange(const BigInt &n, AtomicType t);

DateTimeValue parseGregorianToDateTime(AtomicType gType, std::string_view sv);
std::string formatGregorianFromDateTime(AtomicType gType, const DateTimeValue &dt);

UtcInstant toUtcInstant(const DateTimeValue &dt, bool isTimeOnly, int implicitTzMins);
bool applyCmpOp(AtomicCmpOp op, int cmp) noexcept;

std::string_view normalizePrefixXsd(std::string_view name, std::string &scratch);
bool isAbstractTypeName(std::string_view name) noexcept;

double parseXsdDouble(std::string_view sv, const char *targetLabel = "xs:double");
DecimalSciParts decomposeShortestDouble(double v);

bool utf8procMapString(std::string_view input, int options, std::string &out);

} // namespace lxml2::xpath::detail

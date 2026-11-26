#include "xpath/XPathTypes.h"
#include "xpath/detail/XPathTypesInternal.h"
#include "QueryResult.h"
#include "Helpers.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <locale>
#include <sstream>

namespace lxml2::xpath
{
using namespace detail;
namespace detail {
int64_t floorDiv64(int64_t a, int64_t b) noexcept
{
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0)))
    {
        --q;
    }
    return q;
}

int64_t floorMod64(int64_t a, int64_t b) noexcept
{
    return a - floorDiv64(a, b) * b;
}

// Proleptic Gregorian without year 0:
// -0001 maps to astronomical 0 (leap), -0004 maps to -3 (not leap), 0001 maps to 1.
int64_t toAstroYear(int64_t xsdYear) noexcept
{
    return (xsdYear < 0) ? (xsdYear + 1) : xsdYear;
}

int64_t fromAstroYear(int64_t astroYear) noexcept
{
    return (astroYear <= 0) ? (astroYear - 1) : astroYear;
}

bool isLeapYearXsd(int64_t xsdYear) noexcept
{
    int64_t ya = toAstroYear(xsdYear);
    int64_t ym400 = floorMod64(ya, 400);
    return (ym400 % 4 == 0 && ym400 % 100 != 0) || (ym400 == 0);
}

int daysInMonthXsd(int64_t xsdYear, int month) noexcept
{
    static constexpr int kDays[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && isLeapYearXsd(xsdYear))
    {
        return 29;
    }
    return (month >= 1 && month <= 12) ? kDays[month] : 0;
}

int64_t dateToJdnXsd(int64_t xsdYear, int month, int day) noexcept
{
    int64_t ya = toAstroYear(xsdYear) + YEAR_SHIFT_400;
    int64_t a = (14 - month) / 12;
    int64_t y = ya + 4800 - a;
    int64_t m = month + 12 * a - 3;
    int64_t jdn = day + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
    return jdn - JDN_SHIFT;
}

void jdnToDateXsd(int64_t jdn, int64_t &xsdYear, int &month, int &day) noexcept
{
    int64_t j = jdn + JDN_SHIFT;
    int64_t f = j + 1401 + (((4 * j + 274277) / 146097) * 3) / 4 - 38;
    int64_t e = 4 * f + 3;
    int64_t g = (e % 1461) / 4;
    int64_t h = 5 * g + 2;
    day = static_cast<int>((h % 153) / 5 + 1);
    month = static_cast<int>((h / 153 + 2) % 12 + 1);
    int64_t ya = (e / 1461) - 4716 + (12 + 2 - month) / 12 - YEAR_SHIFT_400;
    xsdYear = fromAstroYear(ya);
}

std::string formatZeroPaddedInt(int64_t v, int width)
{
    std::string s = std::to_string(v < 0 ? -v : v);
    if (static_cast<int>(s.size()) < width)
    {
        s.insert(0, static_cast<std::size_t>(width) - s.size(), '0');
    }
    if (v < 0)
    {
        s.insert(s.begin(), '-');
    }
    return s;
}

std::string formatTimezoneSuffix(bool hasTz, int tzOffsetMins)
{
    if (!hasTz)
    {
        return "";
    }
    if (tzOffsetMins == 0)
    {
        return "Z";
    }
    char sign = (tzOffsetMins < 0) ? '-' : '+';
    int absMins = (tzOffsetMins < 0) ? -tzOffsetMins : tzOffsetMins;
    int hh = absMins / 60;
    int mm = absMins % 60;
    char buf[8];
    buf[0] = sign;
    buf[1] = static_cast<char>('0' + (hh / 10));
    buf[2] = static_cast<char>('0' + (hh % 10));
    buf[3] = ':';
    buf[4] = static_cast<char>('0' + (mm / 10));
    buf[5] = static_cast<char>('0' + (mm % 10));
    buf[6] = '\0';
    return std::string(buf, 6);
}

bool parseTwoDigits(std::string_view s, std::size_t pos, int &out) noexcept
{
    if (pos + 2 > s.size() || !isAsciiDigit(s[pos]) || !isAsciiDigit(s[pos + 1]))
    {
        return false;
    }
    out = (s[pos] - '0') * 10 + (s[pos + 1] - '0');
    return true;
}

bool parseTimezoneSuffix(std::string_view s, std::size_t &pos, bool &hasTz, int &tzOffsetMins) noexcept
{
    hasTz = false;
    tzOffsetMins = 0;
    if (pos == s.size())
    {
        return true;
    }
    if (s[pos] == 'Z')
    {
        ++pos;
        hasTz = true;
        tzOffsetMins = 0;
        return pos == s.size();
    }
    if (s[pos] == '+' || s[pos] == '-')
    {
        if (pos + 6 != s.size() || s[pos + 3] != ':')
        {
            return false;
        }
        int hh = 0;
        int mm = 0;
        if (!parseTwoDigits(s, pos + 1, hh) || !parseTwoDigits(s, pos + 4, mm))
        {
            return false;
        }
        if (hh > 14 || mm > 59 || (hh == 14 && mm != 0))
        {
            return false;
        }
        int total = hh * 60 + mm;
        hasTz = true;
        tzOffsetMins = (s[pos] == '-') ? -total : total;
        pos += 6;
        return true;
    }
    return false;
}

bool parseXsdYearPrefix(std::string_view s, std::size_t &pos, int64_t &yearOut, bool &overflowOut) noexcept
{
    overflowOut = false;
    bool neg = false;
    if (pos < s.size() && s[pos] == '-')
    {
        neg = true;
        ++pos;
    }
    std::size_t start = pos;
    while (pos < s.size() && isAsciiDigit(s[pos]))
    {
        ++pos;
    }
    std::size_t digits = pos - start;
    if (digits < 4)
    {
        return false;
    }
    if (digits > 4 && s[start] == '0')
    {
        return false; // XSD forbids leading zero on >4-digit years
    }
    int64_t acc = 0;
    for (std::size_t i = start; i < pos; ++i)
    {
        acc = acc * 10 + (s[i] - '0');
        if (acc > MAX_TEMPORAL_YEAR)
        {
            overflowOut = true;
            return false;
        }
    }
    if (acc == 0)
    {
        return false; // Proleptic Gregorian no year 0
    }
    yearOut = neg ? -acc : acc;
    return true;
}

bool parseTimeBody(
    std::string_view s,
    std::size_t &pos,
    int &hour,
    int &minute,
    int &second,
    int32_t &nanosecond,
    bool &isMidnight24) noexcept
{
    isMidnight24 = false;
    nanosecond = 0;
    if (pos + 8 > s.size() || s[pos + 2] != ':' || s[pos + 5] != ':')
    {
        return false;
    }
    if (!parseTwoDigits(s, pos, hour) ||
        !parseTwoDigits(s, pos + 3, minute) ||
        !parseTwoDigits(s, pos + 6, second))
    {
        return false;
    }
    pos += 8;

    if (pos < s.size() && s[pos] == '.')
    {
        ++pos;
        std::size_t fracStart = pos;
        int32_t ns = 0;
        int32_t scale = 100000000;
        bool anyNonZero = false;
        while (pos < s.size() && isAsciiDigit(s[pos]))
        {
            if (s[pos] != '0')
            {
                anyNonZero = true;
            }
            if (scale > 0)
            {
                ns += static_cast<int32_t>(s[pos] - '0') * scale;
                scale /= 10;
            }
            ++pos;
        }
        if (pos == fracStart)
        {
            return false; // bare trailing '.'
        }
        if (hour == 24 && anyNonZero)
        {
            return false;
        }
        nanosecond = ns;
    }

    if (hour == 24)
    {
        if (minute != 0 || second != 0 || nanosecond != 0)
        {
            return false;
        }
        hour = 0;
        isMidnight24 = true;
        return true;
    }
    return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59 && second >= 0 && second <= 59;
}

DateTimeValue parseGregorianToDateTime(AtomicType gType, std::string_view sv)
{
    std::string_view s = trimAscii(sv);
    DateTimeValue dt{};
    dt.year = 1972;
    dt.month = 1;
    dt.day = 1;
    std::size_t pos = 0;
    bool overflow = false;

    switch (gType)
    {
    case AtomicType::GDay:
        // ---DD[tz]
        if (s.size() < 5 || s.substr(0, 3) != "---" || !parseTwoDigits(s, 3, dt.day))
        {
            throw lxml2::XPathTypeException("Invalid xs:gDay: " + std::string(s), "FORG0001");
        }
        if (dt.day < 1 || dt.day > 31)
        {
            throw lxml2::XPathTypeException("Invalid xs:gDay day: " + std::string(s), "FORG0001");
        }
        dt.month = 12;
        pos = 5;
        break;
    case AtomicType::GMonth:
        // --MM[tz]
        if (s.size() < 4 || s.substr(0, 2) != "--" || !parseTwoDigits(s, 2, dt.month))
        {
            throw lxml2::XPathTypeException("Invalid xs:gMonth: " + std::string(s), "FORG0001");
        }
        if (dt.month < 1 || dt.month > 12)
        {
            throw lxml2::XPathTypeException("Invalid xs:gMonth month: " + std::string(s), "FORG0001");
        }
        pos = 4;
        break;
    case AtomicType::GMonthDay:
        // --MM-DD[tz]
        if (s.size() < 7 || s.substr(0, 2) != "--" || s[4] != '-' ||
            !parseTwoDigits(s, 2, dt.month) || !parseTwoDigits(s, 5, dt.day))
        {
            throw lxml2::XPathTypeException("Invalid xs:gMonthDay: " + std::string(s), "FORG0001");
        }
        if (dt.month < 1 || dt.month > 12 || dt.day < 1 || dt.day > daysInMonthXsd(1972, dt.month))
        {
            throw lxml2::XPathTypeException("Invalid xs:gMonthDay value: " + std::string(s), "FORG0001");
        }
        pos = 7;
        break;
    case AtomicType::GYear:
        if (!parseXsdYearPrefix(s, pos, dt.year, overflow))
        {
            throw lxml2::XPathTypeException(
                "Invalid xs:gYear: " + std::string(s),
                overflow ? "FODT0001" : "FORG0001");
        }
        break;
    case AtomicType::GYearMonth:
        if (!parseXsdYearPrefix(s, pos, dt.year, overflow))
        {
            throw lxml2::XPathTypeException(
                "Invalid xs:gYearMonth: " + std::string(s),
                overflow ? "FODT0001" : "FORG0001");
        }
        if (pos + 3 > s.size() || s[pos] != '-' || !parseTwoDigits(s, pos + 1, dt.month))
        {
            throw lxml2::XPathTypeException("Invalid xs:gYearMonth: " + std::string(s), "FORG0001");
        }
        if (dt.month < 1 || dt.month > 12)
        {
            throw lxml2::XPathTypeException("Invalid xs:gYearMonth month: " + std::string(s), "FORG0001");
        }
        pos += 3;
        break;
    default:
        throw lxml2::XPathTypeException("Not a Gregorian type", "XPTY0004");
    }

    if (!parseTimezoneSuffix(s, pos, dt.hasTz, dt.tzOffsetMins))
    {
        throw lxml2::XPathTypeException("Invalid timezone in Gregorian value: " + std::string(s), "FORG0001");
    }
    return dt;
}

std::string formatGregorianFromDateTime(AtomicType gType, const DateTimeValue &dt)
{
    std::string tz = formatTimezoneSuffix(dt.hasTz, dt.tzOffsetMins);
    switch (gType)
    {
    case AtomicType::GDay:
        return "---" + formatZeroPaddedInt(dt.day, 2) + tz;
    case AtomicType::GMonth:
        return "--" + formatZeroPaddedInt(dt.month, 2) + tz;
    case AtomicType::GMonthDay:
        return "--" + formatZeroPaddedInt(dt.month, 2) + "-" + formatZeroPaddedInt(dt.day, 2) + tz;
    case AtomicType::GYear:
        return formatZeroPaddedInt(dt.year, 4) + tz;
    case AtomicType::GYearMonth:
        return formatZeroPaddedInt(dt.year, 4) + "-" + formatZeroPaddedInt(dt.month, 2) + tz;
    default:
        return "";
    }
}

UtcInstant toUtcInstant(const DateTimeValue &dt, bool isTimeOnly, int implicitTzMins)
{
    int64_t baseJdn = isTimeOnly ? dateToJdnXsd(1972, 12, 31) : dateToJdnXsd(dt.year, dt.month, dt.day);
    int tzMins = dt.hasTz ? dt.tzOffsetMins : implicitTzMins;
    int64_t rawSecs = static_cast<int64_t>(dt.hour) * 3600 +
                      static_cast<int64_t>(dt.minute) * 60 +
                      static_cast<int64_t>(dt.second) -
                      static_cast<int64_t>(tzMins) * 60;
    int64_t dayCarry = floorDiv64(rawSecs, 86400);
    int secsInDay = static_cast<int>(floorMod64(rawSecs, 86400));
    return UtcInstant{baseJdn + dayCarry, secsInDay, dt.nanosecond};
}

} // namespace detail

// ============================================================================
// DateTimeValue
// ============================================================================

DateTimeValue DateTimeValue::parseDate(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
    DateTimeValue dt{};
    dt.hour = 0;
    dt.minute = 0;
    dt.second = 0;
    dt.nanosecond = 0;

    std::size_t pos = 0;
    bool overflow = false;
    if (!parseXsdYearPrefix(s, pos, dt.year, overflow))
    {
        throw lxml2::XPathTypeException(
            "Invalid xs:date lexical value: " + std::string(s),
            overflow ? "FODT0001" : "FORG0001");
    }
    if (pos + 6 > s.size() || s[pos] != '-' || s[pos + 3] != '-' ||
        !parseTwoDigits(s, pos + 1, dt.month) || !parseTwoDigits(s, pos + 4, dt.day))
    {
        throw lxml2::XPathTypeException("Invalid xs:date lexical value: " + std::string(s), "FORG0001");
    }
    pos += 6;
    if (dt.month < 1 || dt.month > 12 || dt.day < 1 || dt.day > daysInMonthXsd(dt.year, dt.month))
    {
        throw lxml2::XPathTypeException("Invalid xs:date calendar value: " + std::string(s), "FORG0001");
    }
    if (!parseTimezoneSuffix(s, pos, dt.hasTz, dt.tzOffsetMins))
    {
        throw lxml2::XPathTypeException("Invalid xs:date timezone: " + std::string(s), "FORG0001");
    }
    return dt;
}

DateTimeValue DateTimeValue::parseDateTime(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
    DateTimeValue dt{};
    std::size_t pos = 0;
    bool overflow = false;
    if (!parseXsdYearPrefix(s, pos, dt.year, overflow))
    {
        throw lxml2::XPathTypeException(
            "Invalid xs:dateTime lexical value: " + std::string(s),
            overflow ? "FODT0001" : "FORG0001");
    }
    if (pos + 7 > s.size() || s[pos] != '-' || s[pos + 3] != '-' || s[pos + 6] != 'T' ||
        !parseTwoDigits(s, pos + 1, dt.month) || !parseTwoDigits(s, pos + 4, dt.day))
    {
        throw lxml2::XPathTypeException("Invalid xs:dateTime lexical value: " + std::string(s), "FORG0001");
    }
    pos += 7;
    if (dt.month < 1 || dt.month > 12 || dt.day < 1 || dt.day > daysInMonthXsd(dt.year, dt.month))
    {
        throw lxml2::XPathTypeException("Invalid xs:dateTime calendar value: " + std::string(s), "FORG0001");
    }
    bool isMidnight24 = false;
    if (!parseTimeBody(s, pos, dt.hour, dt.minute, dt.second, dt.nanosecond, isMidnight24))
    {
        throw lxml2::XPathTypeException("Invalid xs:dateTime time component: " + std::string(s), "FORG0001");
    }
    if (!parseTimezoneSuffix(s, pos, dt.hasTz, dt.tzOffsetMins))
    {
        throw lxml2::XPathTypeException("Invalid xs:dateTime timezone: " + std::string(s), "FORG0001");
    }
    if (isMidnight24)
    {
        int64_t jdn = dateToJdnXsd(dt.year, dt.month, dt.day) + 1;
        jdnToDateXsd(jdn, dt.year, dt.month, dt.day);
        if (dt.year > MAX_TEMPORAL_YEAR || dt.year < -MAX_TEMPORAL_YEAR)
        {
            throw lxml2::XPathTypeException("xs:dateTime year overflow after 24:00:00 rollover", "FODT0001");
        }
    }
    return dt;
}

DateTimeValue DateTimeValue::parseDateTimeStamp(std::string_view sv)
{
    DateTimeValue dt = parseDateTime(sv);
    if (!dt.hasTz)
    {
        throw lxml2::XPathTypeException("xs:dateTimeStamp requires a timezone", "FORG0001");
    }
    return dt;
}

DateTimeValue DateTimeValue::parseTime(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
    DateTimeValue dt{};
    dt.year = 1972;
    dt.month = 12;
    dt.day = 31;
    std::size_t pos = 0;
    bool isMidnight24 = false;
    if (!parseTimeBody(s, pos, dt.hour, dt.minute, dt.second, dt.nanosecond, isMidnight24))
    {
        throw lxml2::XPathTypeException("Invalid xs:time lexical value: " + std::string(s), "FORG0001");
    }
    if (!parseTimezoneSuffix(s, pos, dt.hasTz, dt.tzOffsetMins))
    {
        throw lxml2::XPathTypeException("Invalid xs:time timezone: " + std::string(s), "FORG0001");
    }
    return dt;
}

std::string DateTimeValue::formatDate() const
{
    return formatZeroPaddedInt(year, 4) + "-" +
           formatZeroPaddedInt(month, 2) + "-" +
           formatZeroPaddedInt(day, 2) +
           formatTimezoneSuffix(hasTz, tzOffsetMins);
}

std::string DateTimeValue::formatDateTime() const
{
    return formatZeroPaddedInt(year, 4) + "-" +
           formatZeroPaddedInt(month, 2) + "-" +
           formatZeroPaddedInt(day, 2) + "T" +
           formatTime();
}

std::string DateTimeValue::formatTime() const
{
    std::string out = formatZeroPaddedInt(hour, 2) + ":" +
                      formatZeroPaddedInt(minute, 2) + ":" +
                      formatZeroPaddedInt(second, 2);
    if (nanosecond > 0)
    {
        std::string frac = formatZeroPaddedInt(nanosecond, 9);
        while (!frac.empty() && frac.back() == '0')
        {
            frac.pop_back();
        }
        out.push_back('.');
        out += frac;
    }
    out += formatTimezoneSuffix(hasTz, tzOffsetMins);
    return out;
}

// ============================================================================
// DurationValue
// ============================================================================

DurationValue DurationValue::parseDuration(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
    if (s.empty())
    {
        throw lxml2::XPathTypeException("Empty xs:duration lexical value", "FORG0001");
    }

    DurationValue d;
    std::size_t i = 0;
    if (s[i] == '-')
    {
        d.negative = true;
        ++i;
    }
    if (i >= s.size() || s[i] != 'P')
    {
        throw lxml2::XPathTypeException("Invalid xs:duration lexical value: " + std::string(s), "FORG0001");
    }
    ++i;

    bool seenComponent = false;
    bool seenTimeComponent = false;
    bool inTime = false;
    int lastOrder = 0;
    DecimalValue secsAccum;

    while (i < s.size())
    {
        if (s[i] == 'T')
        {
            if (inTime || i + 1 == s.size())
            {
                throw lxml2::XPathTypeException("Invalid xs:duration lexical value: " + std::string(s), "FORG0001");
            }
            inTime = true;
            ++i;
            continue;
        }

        std::size_t numStart = i;
        bool seenDot = false;
        while (i < s.size() && (isAsciiDigit(s[i]) || s[i] == '.'))
        {
            if (s[i] == '.')
            {
                if (seenDot)
                {
                    throw lxml2::XPathTypeException("Invalid xs:duration number: " + std::string(s), "FORG0001");
                }
                seenDot = true;
            }
            ++i;
        }
        if (i == numStart || i >= s.size() || s[numStart] == '.' || s[i - 1] == '.')
        {
            throw lxml2::XPathTypeException("Invalid xs:duration lexical value: " + std::string(s), "FORG0001");
        }
        std::string_view numStr = s.substr(numStart, i - numStart);
        char designator = s[i++];

        if (!inTime)
        {
            if (seenDot)
            {
                throw lxml2::XPathTypeException("Fractional non-second component in xs:duration: " + std::string(s), "FORG0001");
            }
            if (designator == 'Y')
            {
                if (lastOrder >= 1)
                {
                    throw lxml2::XPathTypeException("Invalid xs:duration component order: " + std::string(s), "FORG0001");
                }
                lastOrder = 1;
                BigInt yrs = BigInt::parse(numStr);
                BigInt m = yrs * BigInt(12);
                if (!m.fitsInt64() || d.months > std::numeric_limits<int64_t>::max() - m.toInt64())
                {
                    throw lxml2::XPathTypeException("Duration year/month overflow", "FODT0002");
                }
                d.months += m.toInt64();
            }
            else if (designator == 'M')
            {
                if (lastOrder >= 2)
                {
                    throw lxml2::XPathTypeException("Invalid xs:duration component order: " + std::string(s), "FORG0001");
                }
                lastOrder = 2;
                BigInt m = BigInt::parse(numStr);
                if (!m.fitsInt64() || d.months > std::numeric_limits<int64_t>::max() - m.toInt64())
                {
                    throw lxml2::XPathTypeException("Duration month overflow", "FODT0002");
                }
                d.months += m.toInt64();
            }
            else if (designator == 'D')
            {
                if (lastOrder >= 3)
                {
                    throw lxml2::XPathTypeException("Invalid xs:duration component order: " + std::string(s), "FORG0001");
                }
                lastOrder = 3;
                BigInt days = BigInt::parse(numStr);
                secsAccum = secsAccum + DecimalValue::fromBigInt(days * BigInt(86400));
            }
            else
            {
                throw lxml2::XPathTypeException("Invalid xs:duration designator: " + std::string(s), "FORG0001");
            }
        }
        else
        {
            if (designator != 'S' && seenDot)
            {
                throw lxml2::XPathTypeException("Fractional non-second component in xs:duration: " + std::string(s), "FORG0001");
            }
            if (designator == 'H')
            {
                if (lastOrder >= 4)
                {
                    throw lxml2::XPathTypeException("Invalid xs:duration component order: " + std::string(s), "FORG0001");
                }
                lastOrder = 4;
                BigInt hrs = BigInt::parse(numStr);
                secsAccum = secsAccum + DecimalValue::fromBigInt(hrs * BigInt(3600));
            }
            else if (designator == 'M')
            {
                if (lastOrder >= 5)
                {
                    throw lxml2::XPathTypeException("Invalid xs:duration component order: " + std::string(s), "FORG0001");
                }
                lastOrder = 5;
                BigInt mins = BigInt::parse(numStr);
                secsAccum = secsAccum + DecimalValue::fromBigInt(mins * BigInt(60));
            }
            else if (designator == 'S')
            {
                if (lastOrder >= 6)
                {
                    throw lxml2::XPathTypeException("Invalid xs:duration component order: " + std::string(s), "FORG0001");
                }
                lastOrder = 6;
                DecimalValue secVal = DecimalValue::parse(numStr);
                secsAccum = secsAccum + secVal;
            }
            else
            {
                throw lxml2::XPathTypeException("Invalid xs:duration time designator: " + std::string(s), "FORG0001");
            }
            seenTimeComponent = true;
        }
        seenComponent = true;
    }

    if (!seenComponent || (inTime && !seenTimeComponent))
    {
        throw lxml2::XPathTypeException("Invalid xs:duration lexical value: " + std::string(s), "FORG0001");
    }

    d.totalSeconds = std::move(secsAccum);
    if (d.isZero())
    {
        d.negative = false;
    }
    return d;
}

DurationValue DurationValue::parseYearMonthDuration(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
    if (s.find('D') != std::string_view::npos || s.find('T') != std::string_view::npos ||
        s.find('H') != std::string_view::npos || s.find('S') != std::string_view::npos)
    {
        throw lxml2::XPathTypeException("Invalid xs:yearMonthDuration lexical value: " + std::string(s), "FORG0001");
    }
    DurationValue d = parseDuration(s);
    if (!d.totalSeconds.isZero())
    {
        throw lxml2::XPathTypeException("Invalid xs:yearMonthDuration lexical value: " + std::string(s), "FORG0001");
    }
    return d;
}

DurationValue DurationValue::parseDayTimeDuration(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
    std::size_t tPos = s.find('T');
    std::string_view datePart = (tPos == std::string_view::npos) ? s : s.substr(0, tPos);
    if (datePart.find('Y') != std::string_view::npos || datePart.find('M') != std::string_view::npos)
    {
        throw lxml2::XPathTypeException("Invalid xs:dayTimeDuration lexical value: " + std::string(s), "FORG0001");
    }
    DurationValue d = parseDuration(s);
    if (d.months != 0)
    {
        throw lxml2::XPathTypeException("Invalid xs:dayTimeDuration lexical value: " + std::string(s), "FORG0001");
    }
    return d;
}

std::string DurationValue::format(AtomicType kind) const
{
    if (isZero())
    {
        return (kind == AtomicType::YearMonthDuration) ? "P0M" : "PT0S";
    }
    std::string out;
    if (negative)
    {
        out.push_back('-');
    }
    out.push_back('P');

    int64_t yrs = months / 12;
    int64_t mos = months % 12;
    if (yrs != 0)
    {
        out += std::to_string(yrs) + "Y";
    }
    if (mos != 0)
    {
        out += std::to_string(mos) + "M";
    }

    if (!totalSeconds.isZero())
    {
        BigInt wholeSecs = totalSeconds.toBigInt();
        DecimalValue frac = totalSeconds - DecimalValue::fromBigInt(wholeSecs);
        auto [days, remDay] = wholeSecs.divMod(BigInt(86400));
        if (!days.isZero())
        {
            out += days.toString() + "D";
        }
        int64_t rem = remDay.toInt64();
        int64_t hrs = rem / 3600;
        int64_t mins = (rem % 3600) / 60;
        int64_t secs = rem % 60;
        bool hasFrac = !frac.isZero();
        if (hrs != 0 || mins != 0 || secs != 0 || hasFrac)
        {
            out.push_back('T');
            if (hrs != 0)
            {
                out += std::to_string(hrs) + "H";
            }
            if (mins != 0)
            {
                out += std::to_string(mins) + "M";
            }
            if (secs != 0 || hasFrac)
            {
                if (!hasFrac)
                {
                    out += std::to_string(secs) + "S";
                }
                else
                {
                    DecimalValue secWithFrac = DecimalValue::fromInt64(secs) + frac;
                    out += secWithFrac.toString() + "S";
                }
            }
        }
    }
    return out;
}


// ============================================================================
// Temporal & Duration Arithmetic / Comparisons
// ============================================================================

XdmAtomicValue addDurationToDateTime(
    const XdmAtomicValue &dt,
    const XdmAtomicValue &dur,
    bool subtract)
{
    if (!dt.isTemporal())
    {
        throw lxml2::XPathTypeException("Expected temporal value", "XPTY0004");
    }
    if (dur.type() != AtomicType::YearMonthDuration && dur.type() != AtomicType::DayTimeDuration)
    {
        throw lxml2::XPathTypeException("Expected xs:yearMonthDuration or xs:dayTimeDuration", "XPTY0004");
    }
    if (dt.type() == AtomicType::Time && dur.type() == AtomicType::YearMonthDuration)
    {
        throw lxml2::XPathTypeException("Cannot combine xs:time with xs:yearMonthDuration", "XPTY0004");
    }

    DateTimeValue res = dt.asDateTime();
    const DurationValue &d = dur.asDuration();
    int sign = (d.negative != subtract) ? -1 : 1;

    // 1. Add months (with year-0 skip and day clamping)
    if (d.months != 0)
    {
        int64_t signedMonths = sign < 0 ? -d.months : d.months;
        int64_t astroYr = toAstroYear(res.year);
        if (astroYr > MAX_TEMPORAL_YEAR || astroYr < -MAX_TEMPORAL_YEAR)
        {
            throw lxml2::XPathTypeException("Temporal year overflow", "FODT0001");
        }
        int64_t curTotalMonths = astroYr * 12 + (res.month - 1);
        if ((signedMonths > 0 && curTotalMonths > std::numeric_limits<int64_t>::max() - signedMonths) ||
            (signedMonths < 0 && curTotalMonths < std::numeric_limits<int64_t>::min() - signedMonths))
        {
            throw lxml2::XPathTypeException("Month arithmetic overflow", "FODT0002");
        }
        int64_t newTotalMonths = curTotalMonths + signedMonths;
        int64_t newAstroYr = floorDiv64(newTotalMonths, 12);
        res.month = static_cast<int>(floorMod64(newTotalMonths, 12) + 1);
        res.year = fromAstroYear(newAstroYr);
        if (res.year > MAX_TEMPORAL_YEAR || res.year < -MAX_TEMPORAL_YEAR)
        {
            throw lxml2::XPathTypeException("Result year out of range", "FODT0001");
        }
        int maxD = daysInMonthXsd(res.year, res.month);
        if (res.day > maxD)
        {
            res.day = maxD;
        }
    }

    // 2. Add exact seconds
    if (!d.totalSeconds.isZero())
    {
        DecimalValue scaledNanos = d.totalSeconds * DecimalValue::fromInt64(1000000000LL);
        BigInt durNanos = scaledNanos.toBigInt(); // truncated to nanoseconds
        if (sign < 0)
        {
            durNanos = -durNanos;
        }

        if (dt.type() == AtomicType::Time)
        {
            static const BigInt kDayNanos = BigInt(86400LL) * BigInt(1000000000LL);
            int64_t curNanos = (static_cast<int64_t>(res.hour) * 3600 +
                                static_cast<int64_t>(res.minute) * 60 +
                                static_cast<int64_t>(res.second)) *
                                   1000000000LL +
                               res.nanosecond;
            BigInt total = BigInt(curNanos) + durNanos;
            auto [q, r] = total.divMod(kDayNanos);
            (void)q;
            if (r.isNegative())
            {
                r = r + kDayNanos;
            }
            int64_t remNanos = r.toInt64();
            int64_t remSecs = remNanos / 1000000000LL;
            res.nanosecond = static_cast<int32_t>(remNanos % 1000000000LL);
            res.hour = static_cast<int>(remSecs / 3600);
            res.minute = static_cast<int>((remSecs % 3600) / 60);
            res.second = static_cast<int>(remSecs % 60);
            return XdmAtomicValue(res, AtomicType::Time);
        }

        static const BigInt kDayNanos = BigInt(86400LL) * BigInt(1000000000LL);
        int64_t curJdn = dateToJdnXsd(res.year, res.month, res.day);
        int64_t curTimeNanos = (static_cast<int64_t>(res.hour) * 3600 +
                                static_cast<int64_t>(res.minute) * 60 +
                                static_cast<int64_t>(res.second)) *
                                   1000000000LL +
                               res.nanosecond;
        BigInt total = BigInt(curJdn) * kDayNanos + BigInt(curTimeNanos) + durNanos;
        auto [newJdnBig, remNanosBig] = total.divMod(kDayNanos);
        if (remNanosBig.isNegative())
        {
            remNanosBig = remNanosBig + kDayNanos;
            newJdnBig = newJdnBig - BigInt(1);
        }
        if (!newJdnBig.fitsInt64())
        {
            throw lxml2::XPathTypeException("Date/time arithmetic day overflow", "FODT0002");
        }
        jdnToDateXsd(newJdnBig.toInt64(), res.year, res.month, res.day);
        if (res.year > MAX_TEMPORAL_YEAR || res.year < -MAX_TEMPORAL_YEAR)
        {
            throw lxml2::XPathTypeException("Result year out of range", "FODT0001");
        }
        int64_t remNanos = remNanosBig.toInt64();
        int64_t remSecs = remNanos / 1000000000LL;
        res.nanosecond = static_cast<int32_t>(remNanos % 1000000000LL);
        res.hour = static_cast<int>(remSecs / 3600);
        res.minute = static_cast<int>((remSecs % 3600) / 60);
        res.second = static_cast<int>(remSecs % 60);
    }

    if (dt.type() == AtomicType::Date)
    {
        res.hour = 0;
        res.minute = 0;
        res.second = 0;
        res.nanosecond = 0;
        return XdmAtomicValue(res, AtomicType::Date);
    }
    return XdmAtomicValue(res, AtomicType::DateTime);
}

XdmAtomicValue subtractDateTimes(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    int implicitTzMins)
{
    if (!a.isTemporal() || !b.isTemporal())
    {
        throw lxml2::XPathTypeException("Expected temporal values", "XPTY0004");
    }
    auto normFamily = [](AtomicType t) {
        return (t == AtomicType::DateTimeStamp) ? AtomicType::DateTime : t;
    };
    if (normFamily(a.type()) != normFamily(b.type()))
    {
        throw lxml2::XPathTypeException("Cannot subtract different temporal types", "XPTY0004");
    }
    bool isTime = (a.type() == AtomicType::Time);
    UtcInstant ua = toUtcInstant(a.asDateTime(), isTime, implicitTzMins);
    UtcInstant ub = toUtcInstant(b.asDateTime(), isTime, implicitTzMins);

    BigInt dayDelta(ua.jdn - ub.jdn);
    BigInt secDelta = dayDelta * BigInt(86400) + BigInt(static_cast<int64_t>(ua.secondsInDay) - ub.secondsInDay);
    DecimalValue totalSecs = DecimalValue::fromBigInt(secDelta) +
                             DecimalValue(BigInt(static_cast<int64_t>(ua.nanosecond) - ub.nanosecond), 9);

    DurationValue res;
    res.negative = totalSecs.isNegative();
    res.totalSeconds = totalSecs.abs();
    if (res.isZero())
    {
        res.negative = false;
    }
    return XdmAtomicValue(std::move(res), AtomicType::DayTimeDuration);
}

XdmAtomicValue addDurations(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    bool subtract)
{
    if ((a.type() != AtomicType::YearMonthDuration && a.type() != AtomicType::DayTimeDuration) ||
        a.type() != b.type())
    {
        throw lxml2::XPathTypeException("Duration +/- requires two durations of the same subtype", "XPTY0004");
    }
    const DurationValue &da = a.asDuration();
    const DurationValue &db = b.asDuration();
    if (a.type() == AtomicType::YearMonthDuration)
    {
        BigInt ma = da.negative ? -BigInt(da.months) : BigInt(da.months);
        BigInt mb = db.negative ? -BigInt(db.months) : BigInt(db.months);
        BigInt resM = subtract ? (ma - mb) : (ma + mb);
        BigInt absM = resM.abs();
        if (!absM.fitsInt64())
        {
            throw lxml2::XPathTypeException("yearMonthDuration arithmetic overflow", "FODT0002");
        }
        DurationValue out;
        out.negative = resM.isNegative();
        out.months = absM.toInt64();
        return XdmAtomicValue(std::move(out), AtomicType::YearMonthDuration);
    }

    DecimalValue sa = da.negative ? -da.totalSeconds : da.totalSeconds;
    DecimalValue sb = db.negative ? -db.totalSeconds : db.totalSeconds;
    DecimalValue resS = subtract ? (sa - sb) : (sa + sb);
    DurationValue out;
    out.negative = resS.isNegative();
    out.totalSeconds = resS.abs();
    return XdmAtomicValue(std::move(out), AtomicType::DayTimeDuration);
}

XdmAtomicValue scaleDuration(
    const XdmAtomicValue &dur,
    const XdmAtomicValue &num,
    bool divide)
{
    if (dur.type() != AtomicType::YearMonthDuration && dur.type() != AtomicType::DayTimeDuration)
    {
        throw lxml2::XPathTypeException("Duration scaling requires xs:yearMonthDuration or xs:dayTimeDuration", "XPTY0004");
    }
    if (!num.isNumeric())
    {
        throw lxml2::XPathTypeException("Duration scaling requires numeric operand", "XPTY0004");
    }
    if (num.isNaN())
    {
        throw lxml2::XPathTypeException("NaN in duration arithmetic", "FOCA0005");
    }

    const DurationValue &d = dur.asDuration();

    // Exact path for finite numeric values
    bool isExactNum = (num.type() == AtomicType::Decimal || num.isIntegerDerived());
    double numDouble = isExactNum ? 0.0 : num.asDouble();

    if (!isExactNum && std::isinf(numDouble))
    {
        if (!divide)
        {
            throw lxml2::XPathTypeException("Duration multiplication by infinity overflows", "FODT0002");
        }
        // dur div +-INF -> zero duration
        return XdmAtomicValue(DurationValue{}, dur.type());
    }

    DecimalValue factor = isExactNum ? num.asDecimal() : DecimalValue::fromDouble(numDouble);
    if (divide && factor.isZero())
    {
        throw lxml2::XPathTypeException("Division of duration by zero", "FODT0002");
    }

    if (dur.type() == AtomicType::YearMonthDuration)
    {
        DecimalValue monthsDec = DecimalValue::fromInt64(d.negative ? -d.months : d.months);
        DecimalValue resDec = divide ? monthsDec.div(factor, 28) : (monthsDec * factor);
        // Round half towards +Infinity: floor(x + 0.5)
        static const DecimalValue kHalf = DecimalValue::parse("0.5");
        DecimalValue shifted = resDec + kHalf;
        BigInt trunc = shifted.toBigInt();
        DecimalValue rem = shifted - DecimalValue::fromBigInt(trunc);
        if (rem.isNegative())
        {
            trunc = trunc - BigInt(1);
        }
        BigInt absM = trunc.abs();
        if (!absM.fitsInt64())
        {
            throw lxml2::XPathTypeException("yearMonthDuration arithmetic overflow", "FODT0002");
        }
        DurationValue out;
        out.negative = trunc.isNegative();
        out.months = absM.toInt64();
        return XdmAtomicValue(std::move(out), AtomicType::YearMonthDuration);
    }

    DecimalValue secsDec = d.negative ? -d.totalSeconds : d.totalSeconds;
    DecimalValue resS = divide ? secsDec.div(factor, 28) : (secsDec * factor);
    DurationValue out;
    out.negative = resS.isNegative();
    out.totalSeconds = resS.abs();
    return XdmAtomicValue(std::move(out), AtomicType::DayTimeDuration);
}

XdmAtomicValue divideDurations(const XdmAtomicValue &a, const XdmAtomicValue &b)
{
    if ((a.type() != AtomicType::YearMonthDuration && a.type() != AtomicType::DayTimeDuration) ||
        a.type() != b.type())
    {
        throw lxml2::XPathTypeException("Duration division requires two durations of the same subtype", "XPTY0004");
    }
    const DurationValue &da = a.asDuration();
    const DurationValue &db = b.asDuration();
    if (db.isZero())
    {
        // W3C F&O 3.1 §8.4 specifies FODT0002
        throw lxml2::XPathTypeException("Division of duration by zero duration", "FODT0002");
    }
    if (a.type() == AtomicType::YearMonthDuration)
    {
        DecimalValue ma = DecimalValue::fromInt64(da.negative ? -da.months : da.months);
        DecimalValue mb = DecimalValue::fromInt64(db.negative ? -db.months : db.months);
        return XdmAtomicValue(ma.div(mb, 28), AtomicType::Decimal);
    }
    DecimalValue sa = da.negative ? -da.totalSeconds : da.totalSeconds;
    DecimalValue sb = db.negative ? -db.totalSeconds : db.totalSeconds;
    return XdmAtomicValue(sa.div(sb, 28), AtomicType::Decimal);
}

bool compareTemporal(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    AtomicCmpOp op,
    int implicitTzMins)
{
    if (isGregorianType(a.type()) && b.type() == a.type())
    {
        if (op != AtomicCmpOp::Eq && op != AtomicCmpOp::Ne)
        {
            throw lxml2::XPathTypeException("Gregorian partial types only support eq/ne", "XPTY0004");
        }
        UtcInstant ua = toUtcInstant(parseGregorianToDateTime(a.type(), a.asString()), false, implicitTzMins);
        UtcInstant ub = toUtcInstant(parseGregorianToDateTime(b.type(), b.asString()), false, implicitTzMins);
        return (op == AtomicCmpOp::Eq) ? (ua == ub) : !(ua == ub);
    }

    if (!a.isTemporal() || !b.isTemporal())
    {
        throw lxml2::XPathTypeException("Expected temporal values", "XPTY0004");
    }
    auto normFamily = [](AtomicType t) {
        return (t == AtomicType::DateTimeStamp) ? AtomicType::DateTime : t;
    };
    if (normFamily(a.type()) != normFamily(b.type()))
    {
        throw lxml2::XPathTypeException("Cannot compare different temporal types", "XPTY0004");
    }
    bool isTime = (a.type() == AtomicType::Time);
    UtcInstant ua = toUtcInstant(a.asDateTime(), isTime, implicitTzMins);
    UtcInstant ub = toUtcInstant(b.asDateTime(), isTime, implicitTzMins);
    int cmp = (ua < ub) ? -1 : ((ub < ua) ? 1 : 0);
    return applyCmpOp(op, cmp);
}

bool compareDurations(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    AtomicCmpOp op)
{
    if (!a.isDuration() || !b.isDuration())
    {
        throw lxml2::XPathTypeException("Expected duration values", "XPTY0004");
    }
    const DurationValue &da = a.asDuration();
    const DurationValue &db = b.asDuration();
    if (op == AtomicCmpOp::Eq || op == AtomicCmpOp::Ne)
    {
        bool eq = (da == db);
        return (op == AtomicCmpOp::Eq) ? eq : !eq;
    }
    if (a.type() == AtomicType::Duration || b.type() == AtomicType::Duration || a.type() != b.type())
    {
        throw lxml2::XPathTypeException("Ordering is only defined on matching duration subtypes", "XPTY0004");
    }
    if (a.type() == AtomicType::YearMonthDuration)
    {
        int64_t ma = da.negative ? -da.months : da.months;
        int64_t mb = db.negative ? -db.months : db.months;
        int cmp = (ma < mb) ? -1 : ((ma > mb) ? 1 : 0);
        return applyCmpOp(op, cmp);
    }
    DecimalValue sa = da.negative ? -da.totalSeconds : da.totalSeconds;
    DecimalValue sb = db.negative ? -db.totalSeconds : db.totalSeconds;
    return applyCmpOp(op, sa.compare(sb));
}


} // namespace lxml2::xpath

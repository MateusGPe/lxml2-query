#include "xpath/XPathTypes.h"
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

namespace
{

constexpr uint32_t BIGINT_BASE = 1000000000u; // 10^9
constexpr int64_t MAX_TEMPORAL_YEAR = 999999999LL;
constexpr int64_t YEAR_SHIFT_400 = 1200000000LL; // multiple of 400
constexpr int64_t DAYS_400_YEARS = 146097LL;
constexpr int64_t JDN_SHIFT = (YEAR_SHIFT_400 / 400LL) * DAYS_400_YEARS;

std::string_view trimAsciiView(std::string_view sv) noexcept
{
    std::size_t start = 0;
    while (start < sv.size() && isAsciiSpace(sv[start]))
    {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start && isAsciiSpace(sv[end - 1]))
    {
        --end;
    }
    return sv.substr(start, end - start);
}

std::string normalizeWhitespaceStr(std::string_view sv)
{
    std::string out;
    out.reserve(sv.size());
    for (char c : sv)
    {
        if (c == '\t' || c == '\n' || c == '\r')
        {
            out.push_back(' ');
        }
        else
        {
            out.push_back(c);
        }
    }
    return out;
}

std::string collapseWhitespaceStr(std::string_view sv)
{
    std::string out;
    out.reserve(sv.size());
    bool inSpace = true;
    for (char c : sv)
    {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
        {
            if (!inSpace)
            {
                out.push_back(' ');
                inSpace = true;
            }
        }
        else
        {
            out.push_back(c);
            inSpace = false;
        }
    }
    if (!out.empty() && out.back() == ' ')
    {
        out.pop_back();
    }
    return out;
}

bool isValidLanguageTag(std::string_view s) noexcept
{
    // [a-zA-Z]{1,8}(-[a-zA-Z0-9]{1,8})*
    if (s.empty())
    {
        return false;
    }
    std::size_t i = 0;
    std::size_t seg = 0;
    while (i < s.size() && isAsciiAlpha(s[i]))
    {
        ++i;
        ++seg;
    }
    if (seg < 1 || seg > 8)
    {
        return false;
    }
    while (i < s.size())
    {
        if (s[i] != '-')
        {
            return false;
        }
        ++i;
        seg = 0;
        while (i < s.size() && isAsciiAlnum(s[i]))
        {
            ++i;
            ++seg;
        }
        if (seg < 1 || seg > 8)
        {
            return false;
        }
    }
    return true;
}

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

bool isValidFloatDoubleLexical(std::string_view s) noexcept
{
    if (s.empty())
    {
        return false;
    }
    std::size_t i = 0;
    if (s[i] == '+' || s[i] == '-')
    {
        ++i;
    }
    if (i >= s.size())
    {
        return false;
    }
    bool hasIntDigits = false;
    while (i < s.size() && isAsciiDigit(s[i]))
    {
        hasIntDigits = true;
        ++i;
    }
    bool hasFracDigits = false;
    if (i < s.size() && s[i] == '.')
    {
        ++i;
        while (i < s.size() && isAsciiDigit(s[i]))
        {
            hasFracDigits = true;
            ++i;
        }
    }
    if (!hasIntDigits && !hasFracDigits)
    {
        return false;
    }
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E'))
    {
        ++i;
        if (i < s.size() && (s[i] == '+' || s[i] == '-'))
        {
            ++i;
        }
        std::size_t expStart = i;
        while (i < s.size() && isAsciiDigit(s[i]))
        {
            ++i;
        }
        if (i == expStart)
        {
            return false;
        }
    }
    return i == s.size();
}

double parseXsdDouble(std::string_view sv, const char *targetLabel = "xs:double")
{
    std::string_view s = trimAsciiView(sv);
    if (s == "INF" || s == "+INF")
    {
        return std::numeric_limits<double>::infinity();
    }
    if (s == "-INF")
    {
        return -std::numeric_limits<double>::infinity();
    }
    if (s == "NaN")
    {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (!isValidFloatDoubleLexical(s))
    {
        throw lxml2::XPathTypeException(
            std::string("Invalid ") + targetLabel + " lexical value: " + std::string(s),
            "FORG0001");
    }

    double val = 0.0;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    std::string tmp(s);
    if (!tmp.empty() && tmp[0] == '+')
    {
        tmp.erase(tmp.begin());
    }
    const char *begin = tmp.data();
    const char *end = begin + tmp.size();
    auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ptr != end || (ec != std::errc{} && ec != std::errc::result_out_of_range))
    {
        throw lxml2::XPathTypeException(
            std::string("Invalid ") + targetLabel + " lexical value: " + std::string(s),
            "FORG0001");
    }
#else
    std::istringstream iss{std::string(s)};
    iss.imbue(std::locale::classic());
    iss >> val;
    if (iss.fail() || !iss.eof())
    {
        throw lxml2::XPathTypeException(
            std::string("Invalid ") + targetLabel + " lexical value: " + std::string(s),
            "FORG0001");
    }
#endif
    return val;
}

float parseXsdFloat(std::string_view sv)
{
    std::string_view s = trimAsciiView(sv);
    if (s == "INF" || s == "+INF")
    {
        return std::numeric_limits<float>::infinity();
    }
    if (s == "-INF")
    {
        return -std::numeric_limits<float>::infinity();
    }
    if (s == "NaN")
    {
        return std::numeric_limits<float>::quiet_NaN();
    }
    if (!isValidFloatDoubleLexical(s))
    {
        throw lxml2::XPathTypeException(
            "Invalid xs:float lexical value: " + std::string(s),
            "FORG0001");
    }
    float val = 0.0f;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    std::string tmp(s);
    if (!tmp.empty() && tmp[0] == '+')
    {
        tmp.erase(tmp.begin());
    }
    const char *begin = tmp.data();
    const char *end = begin + tmp.size();
    auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ptr != end || (ec != std::errc{} && ec != std::errc::result_out_of_range))
    {
        throw lxml2::XPathTypeException(
            "Invalid xs:float lexical value: " + std::string(s),
            "FORG0001");
    }
#else
    double d = parseXsdDouble(s, "xs:float");
    val = static_cast<float>(d);
#endif
    return val;
}

struct DecimalSciParts
{
    bool negative{false};
    std::string digits; // no decimal point, no leading/trailing zeros (non-empty for non-zero)
    int exp10{0};       // value = (-1)^neg * (0.digits) * 10^(exp10 + 1) ? Wait: let's define:
                        // digits[0] is at 10^exp10! So "1.23" -> digits="123", exp10=0!
};

template <typename FloatT>
DecimalSciParts decomposeShortestFloat(FloatT v)
{
    DecimalSciParts out;
    out.negative = std::signbit(v);
    FloatT absV = out.negative ? -v : v;

    char buf[128];
    std::string repr;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), absV);
    if (ec == std::errc{})
    {
        repr.assign(buf, static_cast<std::size_t>(ptr - buf));
    }
#endif
    if (repr.empty())
    {
        std::ostringstream oss;
        oss.imbue(std::locale::classic());
        oss.precision(std::is_same_v<FloatT, float> ? 9 : 17);
        oss << absV;
        repr = oss.str();
    }

    // Parse repr like "1.23e+06", "0.00012", "1e-05", "999999"
    std::size_t ePos = repr.find_first_of("eE");
    std::string_view mantissa = (ePos == std::string::npos)
                                    ? std::string_view(repr)
                                    : std::string_view(repr).substr(0, ePos);
    int explicitExp = 0;
    if (ePos != std::string::npos)
    {
        std::string_view expSv = std::string_view(repr).substr(ePos + 1);
        bool expNeg = false;
        std::size_t k = 0;
        if (k < expSv.size() && (expSv[k] == '+' || expSv[k] == '-'))
        {
            expNeg = (expSv[k] == '-');
            ++k;
        }
        while (k < expSv.size() && isAsciiDigit(expSv[k]))
        {
            explicitExp = explicitExp * 10 + (expSv[k] - '0');
            ++k;
        }
        if (expNeg)
        {
            explicitExp = -explicitExp;
        }
    }

    std::size_t dotPos = mantissa.find('.');
    int firstNonZeroPos = -1;
    int intLen = (dotPos == std::string::npos) ? static_cast<int>(mantissa.size()) : static_cast<int>(dotPos);
    int digitIndex = 0;
    for (std::size_t i = 0; i < mantissa.size(); ++i)
    {
        if (mantissa[i] == '.')
        {
            continue;
        }
        if (firstNonZeroPos < 0 && mantissa[i] != '0')
        {
            firstNonZeroPos = digitIndex;
        }
        if (firstNonZeroPos >= 0)
        {
            out.digits.push_back(mantissa[i]);
        }
        ++digitIndex;
    }
    while (!out.digits.empty() && out.digits.back() == '0')
    {
        out.digits.pop_back();
    }
    if (firstNonZeroPos >= 0)
    {
        out.exp10 = (intLen - 1 - firstNonZeroPos) + explicitExp;
    }
    return out;
}

template <typename FloatT>
std::string formatFloatOrDoubleXPath(FloatT v)
{
    if (std::isnan(v))
    {
        return "NaN";
    }
    if (std::isinf(v))
    {
        return v < 0 ? "-INF" : "INF";
    }
    if (v == static_cast<FloatT>(0))
    {
        // Policy Decision #1: -0.0 serializes as "0"
        return "0";
    }

    DecimalSciParts p = decomposeShortestFloat(v);
    if (p.digits.empty())
    {
        return "0";
    }

    std::string out;
    if (p.negative)
    {
        out.push_back('-');
    }

    // XPath canonical rule: plain decimal for 1e-6 <= |v| < 1e6 (i.e. exp10 in [-6, 5])
    if (p.exp10 >= -6 && p.exp10 <= 5)
    {
        if (p.exp10 < 0)
        {
            out += "0.";
            out.append(static_cast<std::size_t>(-p.exp10 - 1), '0');
            out += p.digits;
        }
        else
        {
            std::size_t intDigits = static_cast<std::size_t>(p.exp10 + 1);
            if (intDigits >= p.digits.size())
            {
                out += p.digits;
                out.append(intDigits - p.digits.size(), '0');
            }
            else
            {
                out.append(p.digits.substr(0, intDigits));
                out.push_back('.');
                out.append(p.digits.substr(intDigits));
            }
        }
        return out;
    }

    // Scientific notation: d.dddEexp (integer mantissa gets ".0")
    out.push_back(p.digits[0]);
    out.push_back('.');
    if (p.digits.size() > 1)
    {
        out.append(p.digits.substr(1));
    }
    else
    {
        out.push_back('0');
    }
    out.push_back('E');
    out += std::to_string(p.exp10);
    return out;
}

// Dyadic rational representation of finite double: val = num / 2^denShift
struct DyadicRational
{
    BigInt num;
    uint32_t denShift{0};
};

DyadicRational doubleToDyadic(double f)
{
    if (f == 0.0)
    {
        return {BigInt(0), 0};
    }
    int exp = 0;
    double m = std::frexp(f, &exp); // 0.5 <= |m| < 1.0, f = m * 2^exp
    int64_t mantissa = static_cast<int64_t>(std::ldexp(m, 53));
    int netExp = exp - 53;
    if (netExp >= 0)
    {
        return {BigInt::fromInt64(mantissa).mulPow2(static_cast<uint32_t>(netExp)), 0};
    }
    return {BigInt::fromInt64(mantissa), static_cast<uint32_t>(-netExp)};
}

bool dyadicEqualsDecimal(const DyadicRational &dy, const DecimalValue &dec)
{
    if (dy.num.isZero() && dec.isZero())
    {
        return true;
    }
    if (dy.num.sign() != dec.sign())
    {
        return false;
    }
    BigInt lhs = dy.num.mulPow10(static_cast<uint32_t>(dec.scale));
    BigInt rhs = dec.coeff.mulPow2(dy.denShift);
    return lhs == rhs;
}

std::pair<BigInt, BigInt> integerBoundsForSubtype(AtomicType t)
{
    static const BigInt kMinLong = BigInt::fromInt64(std::numeric_limits<int64_t>::min());
    static const BigInt kMaxLong = BigInt::fromInt64(std::numeric_limits<int64_t>::max());
    static const BigInt kMaxULong = BigInt::fromUInt64(std::numeric_limits<uint64_t>::max());
    static const BigInt kZero(0);
    static const BigInt kOne(1);
    static const BigInt kNegOne(-1);

    switch (t)
    {
    case AtomicType::Long:
        return {kMinLong, kMaxLong};
    case AtomicType::Int:
        return {BigInt(-2147483648LL), BigInt(2147483647LL)};
    case AtomicType::Short:
        return {BigInt(-32768), BigInt(32767)};
    case AtomicType::Byte:
        return {BigInt(-128), BigInt(127)};
    case AtomicType::UnsignedLong:
        return {kZero, kMaxULong};
    case AtomicType::UnsignedInt:
        return {kZero, BigInt(4294967295LL)};
    case AtomicType::UnsignedShort:
        return {kZero, BigInt(65535)};
    case AtomicType::UnsignedByte:
        return {kZero, BigInt(255)};
    case AtomicType::NonNegativeInteger:
        return {kZero, BigInt()};
    case AtomicType::PositiveInteger:
        return {kOne, BigInt()};
    case AtomicType::NonPositiveInteger:
        return {BigInt(), kZero};
    case AtomicType::NegativeInteger:
        return {BigInt(), kNegOne};
    default:
        return {BigInt(), BigInt()};
    }
}

void validateIntegerSubtypeRange(const BigInt &n, AtomicType t)
{
    if (t == AtomicType::Integer)
    {
        return;
    }
    auto [minVal, maxVal] = integerBoundsForSubtype(t);
    bool hasMin = (t != AtomicType::NonPositiveInteger && t != AtomicType::NegativeInteger);
    bool hasMax = (t != AtomicType::NonNegativeInteger && t != AtomicType::PositiveInteger);
    if ((hasMin && n < minVal) || (hasMax && n > maxVal))
    {
        throw lxml2::XPathTypeException(
            "Value " + n.toString() + " out of range for " + std::string(atomicTypeName(t)),
            "FORG0001");
    }
}

std::vector<uint8_t> decodeHexBinary(std::string_view sv)
{
    std::string_view s = trimAsciiView(sv);
    if (s.size() % 2 != 0)
    {
        throw lxml2::XPathTypeException("Invalid xs:hexBinary odd length", "FORG0001");
    }
    auto hexDigit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        return -1;
    };
    std::vector<uint8_t> out;
    out.reserve(s.size() / 2);
    for (std::size_t i = 0; i < s.size(); i += 2)
    {
        int hi = hexDigit(s[i]);
        int lo = hexDigit(s[i + 1]);
        if (hi < 0 || lo < 0)
        {
            throw lxml2::XPathTypeException("Invalid xs:hexBinary character", "FORG0001");
        }
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return out;
}

std::string encodeHexBinary(const std::vector<uint8_t> &bytes)
{
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (uint8_t b : bytes)
    {
        out.push_back(kHex[(b >> 4) & 0x0Fu]);
        out.push_back(kHex[b & 0x0Fu]);
    }
    return out;
}

std::vector<uint8_t> decodeBase64Binary(std::string_view sv)
{
    std::string cleaned;
    cleaned.reserve(sv.size());
    for (char c : sv)
    {
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
        {
            cleaned.push_back(c);
        }
    }
    if (cleaned.empty())
    {
        return {};
    }
    if (cleaned.size() % 4 != 0)
    {
        throw lxml2::XPathTypeException("Invalid xs:base64Binary length", "FORG0001");
    }
    auto b64Val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return 26 + (c - 'a');
        if (c >= '0' && c <= '9') return 52 + (c - '0');
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };

    std::size_t padCount = 0;
    if (cleaned[cleaned.size() - 1] == '=')
    {
        ++padCount;
        if (cleaned[cleaned.size() - 2] == '=')
        {
            ++padCount;
        }
    }

    std::vector<uint8_t> out;
    out.reserve((cleaned.size() / 4) * 3 - padCount);

    for (std::size_t i = 0; i < cleaned.size(); i += 4)
    {
        bool isLast = (i + 4 == cleaned.size());
        int v0 = b64Val(cleaned[i]);
        int v1 = b64Val(cleaned[i + 1]);
        if (v0 < 0 || v1 < 0)
        {
            throw lxml2::XPathTypeException("Invalid xs:base64Binary character", "FORG0001");
        }
        if (isLast && padCount == 2)
        {
            // Strict XSD: low 4 bits of v1 must be 0
            if ((v1 & 0x0F) != 0)
            {
                throw lxml2::XPathTypeException("Non-zero padding bits in xs:base64Binary", "FORG0001");
            }
            out.push_back(static_cast<uint8_t>((v0 << 2) | (v1 >> 4)));
        }
        else if (isLast && padCount == 1)
        {
            int v2 = b64Val(cleaned[i + 2]);
            if (v2 < 0 || (v2 & 0x03) != 0)
            {
                throw lxml2::XPathTypeException("Invalid xs:base64Binary padding", "FORG0001");
            }
            out.push_back(static_cast<uint8_t>((v0 << 2) | (v1 >> 4)));
            out.push_back(static_cast<uint8_t>(((v1 & 0x0F) << 4) | (v2 >> 2)));
        }
        else
        {
            int v2 = b64Val(cleaned[i + 2]);
            int v3 = b64Val(cleaned[i + 3]);
            if (v2 < 0 || v3 < 0)
            {
                throw lxml2::XPathTypeException("Invalid xs:base64Binary character", "FORG0001");
            }
            out.push_back(static_cast<uint8_t>((v0 << 2) | (v1 >> 4)));
            out.push_back(static_cast<uint8_t>(((v1 & 0x0F) << 4) | (v2 >> 2)));
            out.push_back(static_cast<uint8_t>(((v2 & 0x03) << 6) | v3));
        }
    }
    return out;
}

std::string encodeBase64Binary(const std::vector<uint8_t> &bytes)
{
    static constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::size_t i = 0;
    while (i + 3 <= bytes.size())
    {
        uint32_t triple = (static_cast<uint32_t>(bytes[i]) << 16) |
                          (static_cast<uint32_t>(bytes[i + 1]) << 8) |
                          static_cast<uint32_t>(bytes[i + 2]);
        out.push_back(kB64[(triple >> 18) & 0x3Fu]);
        out.push_back(kB64[(triple >> 12) & 0x3Fu]);
        out.push_back(kB64[(triple >> 6) & 0x3Fu]);
        out.push_back(kB64[triple & 0x3Fu]);
        i += 3;
    }
    std::size_t rem = bytes.size() - i;
    if (rem == 1)
    {
        uint32_t triple = static_cast<uint32_t>(bytes[i]) << 16;
        out.push_back(kB64[(triple >> 18) & 0x3Fu]);
        out.push_back(kB64[(triple >> 12) & 0x3Fu]);
        out.push_back('=');
        out.push_back('=');
    }
    else if (rem == 2)
    {
        uint32_t triple = (static_cast<uint32_t>(bytes[i]) << 16) |
                          (static_cast<uint32_t>(bytes[i + 1]) << 8);
        out.push_back(kB64[(triple >> 18) & 0x3Fu]);
        out.push_back(kB64[(triple >> 12) & 0x3Fu]);
        out.push_back(kB64[(triple >> 6) & 0x3Fu]);
        out.push_back('=');
    }
    return out;
}

DateTimeValue parseGregorianToDateTime(AtomicType gType, std::string_view sv)
{
    std::string_view s = trimAsciiView(sv);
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

// Compute exact UTC instant as (jdn, secondsInDay, nanosecond) normalized to UTC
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

bool applyCmpOp(AtomicCmpOp op, int cmp) noexcept
{
    switch (op)
    {
    case AtomicCmpOp::Eq: return cmp == 0;
    case AtomicCmpOp::Ne: return cmp != 0;
    case AtomicCmpOp::Lt: return cmp < 0;
    case AtomicCmpOp::Le: return cmp <= 0;
    case AtomicCmpOp::Gt: return cmp > 0;
    case AtomicCmpOp::Ge: return cmp >= 0;
    }
    return false;
}

std::string_view normalizePrefixXsd(std::string_view name, std::string &scratch)
{
    if (name.size() > 4 && name.substr(0, 4) == "xsd:")
    {
        scratch = "xs:";
        scratch.append(name.substr(4));
        return scratch;
    }
    return name;
}

bool isAbstractTypeName(std::string_view name) noexcept
{
    return name == "xs:anyAtomicType" || name == "xs:anySimpleType" ||
           name == "xs:anyType" || name == "xs:NOTATION" ||
           name == "xsd:anyAtomicType" || name == "xsd:anySimpleType" ||
           name == "xsd:anyType" || name == "xsd:NOTATION";
}

std::vector<std::string_view> splitTopLevelComma(std::string_view s)
{
    std::vector<std::string_view> parts;
    int depth = 0;
    bool inQuote = false;
    char quoteChar = '\0';
    std::size_t start = 0;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        if (inQuote)
        {
            if (c == quoteChar)
            {
                inQuote = false;
            }
            continue;
        }
        if (c == '"' || c == '\'')
        {
            inQuote = true;
            quoteChar = c;
        }
        else if (c == '(' || c == '{' || c == '[')
        {
            ++depth;
        }
        else if (c == ')' || c == '}' || c == ']')
        {
            if (depth > 0) --depth;
        }
        else if (c == ',' && depth == 0)
        {
            parts.push_back(trimAsciiView(s.substr(start, i - start)));
            start = i + 1;
        }
    }
    std::string_view tail = trimAsciiView(s.substr(start));
    if (!tail.empty() || !parts.empty())
    {
        parts.push_back(tail);
    }
    return parts;
}

std::size_t findMatchingParen(std::string_view s, std::size_t openPos) noexcept
{
    int depth = 0;
    bool inQuote = false;
    char quoteChar = '\0';
    for (std::size_t i = openPos; i < s.size(); ++i)
    {
        char c = s[i];
        if (inQuote)
        {
            if (c == quoteChar) inQuote = false;
            continue;
        }
        if (c == '"' || c == '\'')
        {
            inQuote = true;
            quoteChar = c;
        }
        else if (c == '(')
        {
            ++depth;
        }
        else if (c == ')')
        {
            --depth;
            if (depth == 0)
            {
                return i;
            }
        }
    }
    return std::string_view::npos;
}

bool matchNodeQName(
    const NodeHandle &nh,
    std::string_view expectedName,
    std::string_view expectedUri,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    if (expectedName.empty() || expectedName == "*")
    {
        return true;
    }
    if (!expectedUri.empty())
    {
        return nh.localName() == expectedName && nh.namespaceUri() == expectedUri;
    }
    auto colon = expectedName.find(':');
    if (colon != std::string_view::npos)
    {
        std::string_view prefix = expectedName.substr(0, colon);
        std::string_view local = expectedName.substr(colon + 1);
        if (nsBindings != nullptr)
        {
            auto it = nsBindings->find(std::string(prefix));
            if (it != nsBindings->end())
            {
                return nh.localName() == local && nh.namespaceUri() == it->second;
            }
        }
        return nh.prefix() == prefix && nh.localName() == local;
    }
    if (nh.isHtml())
    {
        return toLower(nh.localName()) == toLower(expectedName) && nh.namespaceUri().empty();
    }
    return nh.localName() == expectedName && nh.namespaceUri().empty();
}

} // namespace

// ============================================================================
// AtomicType metadata & hierarchy
// ============================================================================

bool isIntegerDerived(AtomicType t) noexcept
{
    switch (t)
    {
    case AtomicType::Integer:
    case AtomicType::Long:
    case AtomicType::Int:
    case AtomicType::Short:
    case AtomicType::Byte:
    case AtomicType::UnsignedLong:
    case AtomicType::UnsignedInt:
    case AtomicType::UnsignedShort:
    case AtomicType::UnsignedByte:
    case AtomicType::NonNegativeInteger:
    case AtomicType::NonPositiveInteger:
    case AtomicType::PositiveInteger:
    case AtomicType::NegativeInteger:
        return true;
    default:
        return false;
    }
}

bool isStringDerived(AtomicType t) noexcept
{
    switch (t)
    {
    case AtomicType::String:
    case AtomicType::NormalizedString:
    case AtomicType::Token:
    case AtomicType::Language:
    case AtomicType::NMTOKEN:
    case AtomicType::Name:
    case AtomicType::NCName:
    case AtomicType::ID:
    case AtomicType::IDREF:
    case AtomicType::ENTITY:
        return true;
    default:
        return false;
    }
}

bool isNumericType(AtomicType t) noexcept
{
    return t == AtomicType::Double || t == AtomicType::Float ||
           t == AtomicType::Decimal || isIntegerDerived(t);
}

bool isDurationType(AtomicType t) noexcept
{
    return t == AtomicType::Duration ||
           t == AtomicType::YearMonthDuration ||
           t == AtomicType::DayTimeDuration;
}

bool isTemporalType(AtomicType t) noexcept
{
    return t == AtomicType::Date || t == AtomicType::DateTime ||
           t == AtomicType::DateTimeStamp || t == AtomicType::Time;
}

bool isGregorianType(AtomicType t) noexcept
{
    return t == AtomicType::GYear || t == AtomicType::GYearMonth ||
           t == AtomicType::GMonth || t == AtomicType::GMonthDay ||
           t == AtomicType::GDay;
}

bool isBinaryType(AtomicType t) noexcept
{
    return t == AtomicType::HexBinary || t == AtomicType::Base64Binary;
}

std::string_view atomicTypeName(AtomicType t) noexcept
{
    switch (t)
    {
    case AtomicType::UntypedAtomic: return "xs:untypedAtomic";
    case AtomicType::String: return "xs:string";
    case AtomicType::Boolean: return "xs:boolean";
    case AtomicType::Integer: return "xs:integer";
    case AtomicType::Double: return "xs:double";
    case AtomicType::Decimal: return "xs:decimal";
    case AtomicType::Float: return "xs:float";
    case AtomicType::AnyURI: return "xs:anyURI";
    case AtomicType::QName: return "xs:QName";
    case AtomicType::Date: return "xs:date";
    case AtomicType::DateTime: return "xs:dateTime";
    case AtomicType::DateTimeStamp: return "xs:dateTimeStamp";
    case AtomicType::Time: return "xs:time";
    case AtomicType::Duration: return "xs:duration";
    case AtomicType::YearMonthDuration: return "xs:yearMonthDuration";
    case AtomicType::DayTimeDuration: return "xs:dayTimeDuration";
    case AtomicType::GYear: return "xs:gYear";
    case AtomicType::GYearMonth: return "xs:gYearMonth";
    case AtomicType::GMonth: return "xs:gMonth";
    case AtomicType::GMonthDay: return "xs:gMonthDay";
    case AtomicType::GDay: return "xs:gDay";
    case AtomicType::HexBinary: return "xs:hexBinary";
    case AtomicType::Base64Binary: return "xs:base64Binary";
    case AtomicType::Long: return "xs:long";
    case AtomicType::Int: return "xs:int";
    case AtomicType::Short: return "xs:short";
    case AtomicType::Byte: return "xs:byte";
    case AtomicType::UnsignedLong: return "xs:unsignedLong";
    case AtomicType::UnsignedInt: return "xs:unsignedInt";
    case AtomicType::UnsignedShort: return "xs:unsignedShort";
    case AtomicType::UnsignedByte: return "xs:unsignedByte";
    case AtomicType::NonNegativeInteger: return "xs:nonNegativeInteger";
    case AtomicType::NonPositiveInteger: return "xs:nonPositiveInteger";
    case AtomicType::PositiveInteger: return "xs:positiveInteger";
    case AtomicType::NegativeInteger: return "xs:negativeInteger";
    case AtomicType::NormalizedString: return "xs:normalizedString";
    case AtomicType::Token: return "xs:token";
    case AtomicType::Language: return "xs:language";
    case AtomicType::NMTOKEN: return "xs:NMTOKEN";
    case AtomicType::Name: return "xs:Name";
    case AtomicType::NCName: return "xs:NCName";
    case AtomicType::ID: return "xs:ID";
    case AtomicType::IDREF: return "xs:IDREF";
    case AtomicType::ENTITY: return "xs:ENTITY";
    }
    return "xs:anyAtomicType";
}

std::optional<AtomicType> parseAtomicTypeName(std::string_view name) noexcept
{
    std::string_view local = name;
    if (local.size() > 3 && local.substr(0, 3) == "xs:")
    {
        local = local.substr(3);
    }
    else if (local.size() > 4 && local.substr(0, 4) == "xsd:")
    {
        local = local.substr(4);
    }
    else
    {
        return std::nullopt;
    }

    struct Entry
    {
        std::string_view name;
        AtomicType type;
    };
    static constexpr Entry kTable[] = {
        {"untypedAtomic", AtomicType::UntypedAtomic},
        {"string", AtomicType::String},
        {"boolean", AtomicType::Boolean},
        {"integer", AtomicType::Integer},
        {"double", AtomicType::Double},
        {"decimal", AtomicType::Decimal},
        {"float", AtomicType::Float},
        {"anyURI", AtomicType::AnyURI},
        {"QName", AtomicType::QName},
        {"date", AtomicType::Date},
        {"dateTime", AtomicType::DateTime},
        {"dateTimeStamp", AtomicType::DateTimeStamp},
        {"time", AtomicType::Time},
        {"duration", AtomicType::Duration},
        {"yearMonthDuration", AtomicType::YearMonthDuration},
        {"dayTimeDuration", AtomicType::DayTimeDuration},
        {"gYear", AtomicType::GYear},
        {"gYearMonth", AtomicType::GYearMonth},
        {"gMonth", AtomicType::GMonth},
        {"gMonthDay", AtomicType::GMonthDay},
        {"gDay", AtomicType::GDay},
        {"hexBinary", AtomicType::HexBinary},
        {"base64Binary", AtomicType::Base64Binary},
        {"long", AtomicType::Long},
        {"int", AtomicType::Int},
        {"short", AtomicType::Short},
        {"byte", AtomicType::Byte},
        {"unsignedLong", AtomicType::UnsignedLong},
        {"unsignedInt", AtomicType::UnsignedInt},
        {"unsignedShort", AtomicType::UnsignedShort},
        {"unsignedByte", AtomicType::UnsignedByte},
        {"nonNegativeInteger", AtomicType::NonNegativeInteger},
        {"nonPositiveInteger", AtomicType::NonPositiveInteger},
        {"positiveInteger", AtomicType::PositiveInteger},
        {"negativeInteger", AtomicType::NegativeInteger},
        {"normalizedString", AtomicType::NormalizedString},
        {"token", AtomicType::Token},
        {"language", AtomicType::Language},
        {"NMTOKEN", AtomicType::NMTOKEN},
        {"Name", AtomicType::Name},
        {"NCName", AtomicType::NCName},
        {"ID", AtomicType::ID},
        {"IDREF", AtomicType::IDREF},
        {"ENTITY", AtomicType::ENTITY},
    };
    for (const auto &e : kTable)
    {
        if (e.name == local)
        {
            return e.type;
        }
    }
    return std::nullopt;
}

namespace
{

std::optional<AtomicType> atomicParent(AtomicType t) noexcept
{
    switch (t)
    {
    case AtomicType::Byte: return AtomicType::Short;
    case AtomicType::Short: return AtomicType::Int;
    case AtomicType::Int: return AtomicType::Long;
    case AtomicType::Long: return AtomicType::Integer;
    case AtomicType::UnsignedByte: return AtomicType::UnsignedShort;
    case AtomicType::UnsignedShort: return AtomicType::UnsignedInt;
    case AtomicType::UnsignedInt: return AtomicType::UnsignedLong;
    case AtomicType::UnsignedLong: return AtomicType::NonNegativeInteger;
    case AtomicType::PositiveInteger: return AtomicType::NonNegativeInteger;
    case AtomicType::NonNegativeInteger: return AtomicType::Integer;
    case AtomicType::NegativeInteger: return AtomicType::NonPositiveInteger;
    case AtomicType::NonPositiveInteger: return AtomicType::Integer;
    case AtomicType::Integer: return AtomicType::Decimal;
    case AtomicType::YearMonthDuration:
    case AtomicType::DayTimeDuration: return AtomicType::Duration;
    case AtomicType::DateTimeStamp: return AtomicType::DateTime;
    case AtomicType::NormalizedString: return AtomicType::String;
    case AtomicType::Token: return AtomicType::NormalizedString;
    case AtomicType::Language:
    case AtomicType::NMTOKEN:
    case AtomicType::Name: return AtomicType::Token;
    case AtomicType::NCName: return AtomicType::Name;
    case AtomicType::ID:
    case AtomicType::IDREF:
    case AtomicType::ENTITY: return AtomicType::NCName;
    default: return std::nullopt;
    }
}

} // namespace

bool isAtomicSubtypeOf(AtomicType actual, AtomicType target) noexcept
{
    std::optional<AtomicType> cur = actual;
    while (cur.has_value())
    {
        if (*cur == target)
        {
            return true;
        }
        cur = atomicParent(*cur);
    }
    return false;
}

// ============================================================================
// BigInt
// ============================================================================

BigInt::BigInt(int64_t v)
{
    if (v == 0)
    {
        return;
    }
    uint64_t uv = 0;
    if (v < 0)
    {
        negative_ = true;
        uv = static_cast<uint64_t>(-(v + 1)) + 1ULL;
    }
    else
    {
        uv = static_cast<uint64_t>(v);
    }
    while (uv > 0)
    {
        limbs_.push_back(static_cast<uint32_t>(uv % BIGINT_BASE));
        uv /= BIGINT_BASE;
    }
}

BigInt BigInt::fromUInt64(uint64_t v)
{
    BigInt res;
    while (v > 0)
    {
        res.limbs_.push_back(static_cast<uint32_t>(v % BIGINT_BASE));
        v /= BIGINT_BASE;
    }
    return res;
}

void BigInt::normalize() noexcept
{
    while (!limbs_.empty() && limbs_.back() == 0)
    {
        limbs_.pop_back();
    }
    if (limbs_.empty())
    {
        negative_ = false;
    }
}

BigInt BigInt::parse(std::string_view sv)
{
    std::string_view s = trimAsciiView(sv);
    if (s.empty())
    {
        throw lxml2::XPathTypeException("Empty integer lexical value", "FORG0001");
    }
    std::size_t i = 0;
    bool neg = false;
    if (s[i] == '+' || s[i] == '-')
    {
        neg = (s[i] == '-');
        ++i;
    }
    if (i >= s.size())
    {
        throw lxml2::XPathTypeException("Invalid xs:integer lexical value: " + std::string(s), "FORG0001");
    }
    for (std::size_t j = i; j < s.size(); ++j)
    {
        if (!isAsciiDigit(s[j]))
        {
            throw lxml2::XPathTypeException("Invalid xs:integer lexical value: " + std::string(s), "FORG0001");
        }
    }
    while (i < s.size() && s[i] == '0')
    {
        ++i;
    }
    if (i == s.size())
    {
        return BigInt(0);
    }

    BigInt res;
    res.negative_ = neg;
    std::size_t end = s.size();
    while (end > i)
    {
        std::size_t start = (end >= i + 9) ? (end - 9) : i;
        uint32_t val = 0;
        for (std::size_t k = start; k < end; ++k)
        {
            val = val * 10u + static_cast<uint32_t>(s[k] - '0');
        }
        res.limbs_.push_back(val);
        end = start;
    }
    res.normalize();
    return res;
}

bool BigInt::fitsInt64() const noexcept
{
    static const BigInt kMin = BigInt::fromInt64(std::numeric_limits<int64_t>::min());
    static const BigInt kMax = BigInt::fromInt64(std::numeric_limits<int64_t>::max());
    return *this >= kMin && *this <= kMax;
}

int64_t BigInt::toInt64() const
{
    if (!fitsInt64())
    {
        throw lxml2::XPathTypeException("Integer value overflows int64_t: " + toString(), "FOAR0002");
    }
    if (limbs_.empty())
    {
        return 0;
    }
    uint64_t uv = 0;
    for (std::size_t i = limbs_.size(); i > 0; --i)
    {
        uv = uv * BIGINT_BASE + limbs_[i - 1];
    }
    if (!negative_)
    {
        return static_cast<int64_t>(uv);
    }
    if (uv == static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) + 1ULL)
    {
        return std::numeric_limits<int64_t>::min();
    }
    return -static_cast<int64_t>(uv);
}

bool BigInt::fitsUInt64() const noexcept
{
    static const BigInt kMax = BigInt::fromUInt64(std::numeric_limits<uint64_t>::max());
    return !negative_ && *this <= kMax;
}

uint64_t BigInt::toUInt64() const
{
    if (!fitsUInt64())
    {
        throw lxml2::XPathTypeException("Integer value out of uint64_t range: " + toString(), "FOAR0002");
    }
    uint64_t uv = 0;
    for (std::size_t i = limbs_.size(); i > 0; --i)
    {
        uv = uv * BIGINT_BASE + limbs_[i - 1];
    }
    return uv;
}

double BigInt::toDouble() const
{
    if (limbs_.empty())
    {
        return 0.0;
    }
    if (fitsInt64())
    {
        return static_cast<double>(toInt64());
    }
    return parseXsdDouble(toString(), "xs:double");
}

std::string BigInt::toString() const
{
    if (limbs_.empty())
    {
        return "0";
    }
    std::string out;
    if (negative_)
    {
        out.push_back('-');
    }
    out += std::to_string(limbs_.back());
    for (std::size_t i = limbs_.size() - 1; i > 0; --i)
    {
        std::string chunk = std::to_string(limbs_[i - 1]);
        if (chunk.size() < 9)
        {
            out.append(9 - chunk.size(), '0');
        }
        out += chunk;
    }
    return out;
}

int BigInt::compareAbs(const BigInt &a, const BigInt &b) noexcept
{
    if (a.limbs_.size() != b.limbs_.size())
    {
        return (a.limbs_.size() < b.limbs_.size()) ? -1 : 1;
    }
    for (std::size_t i = a.limbs_.size(); i > 0; --i)
    {
        if (a.limbs_[i - 1] != b.limbs_[i - 1])
        {
            return (a.limbs_[i - 1] < b.limbs_[i - 1]) ? -1 : 1;
        }
    }
    return 0;
}

BigInt BigInt::addAbs(const BigInt &a, const BigInt &b)
{
    BigInt res;
    std::size_t n = std::max(a.limbs_.size(), b.limbs_.size());
    res.limbs_.resize(n, 0);
    uint64_t carry = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        uint64_t av = (i < a.limbs_.size()) ? a.limbs_[i] : 0;
        uint64_t bv = (i < b.limbs_.size()) ? b.limbs_[i] : 0;
        uint64_t sum = av + bv + carry;
        res.limbs_[i] = static_cast<uint32_t>(sum % BIGINT_BASE);
        carry = sum / BIGINT_BASE;
    }
    if (carry > 0)
    {
        res.limbs_.push_back(static_cast<uint32_t>(carry));
    }
    res.normalize();
    return res;
}

BigInt BigInt::subAbs(const BigInt &a, const BigInt &b)
{
    BigInt res;
    res.limbs_.resize(a.limbs_.size(), 0);
    int64_t borrow = 0;
    for (std::size_t i = 0; i < a.limbs_.size(); ++i)
    {
        int64_t av = static_cast<int64_t>(a.limbs_[i]);
        int64_t bv = (i < b.limbs_.size()) ? static_cast<int64_t>(b.limbs_[i]) : 0;
        int64_t diff = av - bv - borrow;
        if (diff < 0)
        {
            diff += static_cast<int64_t>(BIGINT_BASE);
            borrow = 1;
        }
        else
        {
            borrow = 0;
        }
        res.limbs_[i] = static_cast<uint32_t>(diff);
    }
    res.normalize();
    return res;
}

int BigInt::compare(const BigInt &rhs) const noexcept
{
    if (isZero() && rhs.isZero())
    {
        return 0;
    }
    if (negative_ != rhs.negative_)
    {
        return negative_ ? -1 : 1;
    }
    int absCmp = compareAbs(*this, rhs);
    return negative_ ? -absCmp : absCmp;
}

BigInt BigInt::abs() const
{
    BigInt res = *this;
    res.negative_ = false;
    return res;
}

BigInt BigInt::operator-() const
{
    BigInt res = *this;
    if (!res.limbs_.empty())
    {
        res.negative_ = !res.negative_;
    }
    return res;
}

BigInt BigInt::operator+(const BigInt &rhs) const
{
    if (negative_ == rhs.negative_)
    {
        BigInt res = addAbs(*this, rhs);
        res.negative_ = negative_;
        res.normalize();
        return res;
    }
    int cmp = compareAbs(*this, rhs);
    if (cmp == 0)
    {
        return BigInt(0);
    }
    if (cmp > 0)
    {
        BigInt res = subAbs(*this, rhs);
        res.negative_ = negative_;
        res.normalize();
        return res;
    }
    BigInt res = subAbs(rhs, *this);
    res.negative_ = rhs.negative_;
    res.normalize();
    return res;
}

BigInt BigInt::operator-(const BigInt &rhs) const
{
    return *this + (-rhs);
}

BigInt BigInt::operator*(const BigInt &rhs) const
{
    if (isZero() || rhs.isZero())
    {
        return BigInt(0);
    }
    BigInt res;
    res.limbs_.assign(limbs_.size() + rhs.limbs_.size(), 0);
    for (std::size_t i = 0; i < limbs_.size(); ++i)
    {
        uint64_t carry = 0;
        for (std::size_t j = 0; j < rhs.limbs_.size(); ++j)
        {
            uint64_t cur = res.limbs_[i + j] +
                           static_cast<uint64_t>(limbs_[i]) * static_cast<uint64_t>(rhs.limbs_[j]) +
                           carry;
            res.limbs_[i + j] = static_cast<uint32_t>(cur % BIGINT_BASE);
            carry = cur / BIGINT_BASE;
        }
        if (carry > 0)
        {
            res.limbs_[i + rhs.limbs_.size()] += static_cast<uint32_t>(carry);
        }
    }
    res.negative_ = (negative_ != rhs.negative_);
    res.normalize();
    return res;
}

std::pair<BigInt, BigInt> BigInt::divMod(const BigInt &divisor) const
{
    if (divisor.isZero())
    {
        throw lxml2::XPathException("Division by zero", "FOAR0001");
    }
    if (isZero())
    {
        return {BigInt(0), BigInt(0)};
    }
    BigInt absDiv = divisor.abs();
    if (compareAbs(*this, absDiv) < 0)
    {
        return {BigInt(0), *this};
    }

    BigInt q;
    q.limbs_.assign(limbs_.size(), 0);
    BigInt rem;
    for (std::size_t i = limbs_.size(); i > 0; --i)
    {
        // rem = rem * BASE + limbs_[i - 1]
        if (!rem.limbs_.empty())
        {
            rem.limbs_.insert(rem.limbs_.begin(), limbs_[i - 1]);
        }
        else if (limbs_[i - 1] != 0)
        {
            rem.limbs_.push_back(limbs_[i - 1]);
        }
        rem.normalize();

        if (compareAbs(rem, absDiv) < 0)
        {
            q.limbs_[i - 1] = 0;
            continue;
        }

        uint32_t lo = 1;
        uint32_t hi = BIGINT_BASE - 1;
        uint32_t best = 0;
        while (lo <= hi)
        {
            uint32_t mid = lo + (hi - lo) / 2;
            BigInt prod = absDiv * BigInt(static_cast<int64_t>(mid));
            int cmp = compareAbs(prod, rem);
            if (cmp <= 0)
            {
                best = mid;
                lo = mid + 1;
            }
            else
            {
                hi = mid - 1;
            }
        }
        q.limbs_[i - 1] = best;
        if (best > 0)
        {
            rem = subAbs(rem, absDiv * BigInt(static_cast<int64_t>(best)));
        }
    }
    q.negative_ = (negative_ != divisor.negative_);
    q.normalize();
    rem.negative_ = negative_;
    rem.normalize();
    return {std::move(q), std::move(rem)};
}

BigInt BigInt::operator/(const BigInt &rhs) const
{
    return divMod(rhs).first;
}

BigInt BigInt::operator%(const BigInt &rhs) const
{
    return divMod(rhs).second;
}

BigInt BigInt::mulPow10(uint32_t k) const
{
    if (isZero() || k == 0)
    {
        return *this;
    }
    uint32_t wholeLimbs = k / 9;
    uint32_t remPow = k % 9;
    uint32_t factor = 1;
    for (uint32_t i = 0; i < remPow; ++i)
    {
        factor *= 10u;
    }
    BigInt res = *this;
    if (factor > 1)
    {
        res = res * BigInt(static_cast<int64_t>(factor));
    }
    if (wholeLimbs > 0 && !res.isZero())
    {
        res.limbs_.insert(res.limbs_.begin(), wholeLimbs, 0u);
    }
    return res;
}

BigInt BigInt::mulPow2(uint32_t k) const
{
    if (isZero() || k == 0)
    {
        return *this;
    }
    BigInt res = *this;
    uint32_t rem = k;
    while (rem >= 29)
    {
        res = res * BigInt(static_cast<int64_t>(1u << 29));
        rem -= 29;
    }
    if (rem > 0)
    {
        res = res * BigInt(static_cast<int64_t>(1u << rem));
    }
    return res;
}

// ============================================================================
// DecimalValue
// ============================================================================

DecimalValue::DecimalValue(BigInt c, int32_t s)
    : coeff(std::move(c)), scale(s < 0 ? 0 : s)
{
    if (s < 0)
    {
        coeff = coeff.mulPow10(static_cast<uint32_t>(-s));
    }
    normalize();
}

void DecimalValue::normalize()
{
    if (coeff.isZero())
    {
        scale = 0;
        return;
    }
    if (scale <= 0)
    {
        return;
    }
    static const BigInt kTen(10);
    while (scale > 0)
    {
        auto [q, r] = coeff.divMod(kTen);
        if (!r.isZero())
        {
            break;
        }
        coeff = std::move(q);
        --scale;
    }
}

DecimalValue DecimalValue::parse(std::string_view sv)
{
    std::string_view s = trimAsciiView(sv);
    if (s.empty())
    {
        throw lxml2::XPathTypeException("Empty xs:decimal lexical value", "FORG0001");
    }
    std::size_t i = 0;
    bool neg = false;
    if (s[i] == '+' || s[i] == '-')
    {
        neg = (s[i] == '-');
        ++i;
    }
    std::string digits;
    digits.reserve(s.size());
    bool hasDigit = false;
    bool seenDot = false;
    int32_t fracDigits = 0;

    for (; i < s.size(); ++i)
    {
        char c = s[i];
        if (isAsciiDigit(c))
        {
            hasDigit = true;
            digits.push_back(c);
            if (seenDot)
            {
                ++fracDigits;
            }
        }
        else if (c == '.' && !seenDot)
        {
            seenDot = true;
        }
        else
        {
            throw lxml2::XPathTypeException("Invalid xs:decimal lexical value: " + std::string(s), "FORG0001");
        }
    }
    if (!hasDigit)
    {
        throw lxml2::XPathTypeException("Invalid xs:decimal lexical value: " + std::string(s), "FORG0001");
    }
    BigInt c = BigInt::parse(digits);
    if (neg && !c.isZero())
    {
        c = -c;
    }
    return DecimalValue(std::move(c), fracDigits);
}

DecimalValue DecimalValue::fromDouble(double d)
{
    if (std::isnan(d) || std::isinf(d))
    {
        throw lxml2::XPathTypeException("Cannot convert non-finite number to xs:decimal", "FOCA0002");
    }
    if (d == 0.0)
    {
        return DecimalValue();
    }
    DecimalSciParts p = decomposeShortestFloat(d);
    if (p.digits.empty())
    {
        return DecimalValue();
    }
    BigInt c = BigInt::parse(p.digits);
    if (p.negative)
    {
        c = -c;
    }
    // value = c * 10^(exp10 - (digits.size() - 1))
    int32_t pow10 = static_cast<int32_t>(p.exp10) - static_cast<int32_t>(p.digits.size() - 1);
    if (pow10 >= 0)
    {
        return DecimalValue(c.mulPow10(static_cast<uint32_t>(pow10)), 0);
    }
    return DecimalValue(std::move(c), -pow10);
}

BigInt DecimalValue::toBigInt() const
{
    if (scale == 0 || coeff.isZero())
    {
        return coeff;
    }
    return coeff / BigInt(1).mulPow10(static_cast<uint32_t>(scale));
}

double DecimalValue::toDouble() const
{
    if (coeff.isZero())
    {
        return 0.0;
    }
    return parseXsdDouble(toString(), "xs:double");
}

std::string DecimalValue::toString() const
{
    if (coeff.isZero())
    {
        return "0";
    }
    if (scale == 0)
    {
        return coeff.toString();
    }
    std::string raw = coeff.abs().toString();
    std::string out;
    if (coeff.isNegative())
    {
        out.push_back('-');
    }
    std::size_t sc = static_cast<std::size_t>(scale);
    if (raw.size() <= sc)
    {
        out += "0.";
        out.append(sc - raw.size(), '0');
        out += raw;
    }
    else
    {
        std::size_t split = raw.size() - sc;
        out.append(raw.substr(0, split));
        out.push_back('.');
        out.append(raw.substr(split));
    }
    return out;
}

DecimalValue DecimalValue::abs() const
{
    return DecimalValue(coeff.abs(), scale);
}

DecimalValue DecimalValue::operator-() const
{
    return DecimalValue(-coeff, scale);
}

DecimalValue DecimalValue::operator+(const DecimalValue &rhs) const
{
    if (scale == rhs.scale)
    {
        return DecimalValue(coeff + rhs.coeff, scale);
    }
    if (scale < rhs.scale)
    {
        return DecimalValue(coeff.mulPow10(static_cast<uint32_t>(rhs.scale - scale)) + rhs.coeff, rhs.scale);
    }
    return DecimalValue(coeff + rhs.coeff.mulPow10(static_cast<uint32_t>(scale - rhs.scale)), scale);
}

DecimalValue DecimalValue::operator-(const DecimalValue &rhs) const
{
    return *this + (-rhs);
}

DecimalValue DecimalValue::operator*(const DecimalValue &rhs) const
{
    return DecimalValue(coeff * rhs.coeff, scale + rhs.scale);
}

DecimalValue DecimalValue::div(const DecimalValue &rhs, int32_t maxFracDigits) const
{
    if (rhs.isZero())
    {
        throw lxml2::XPathException("Division by zero", "FOAR0001");
    }
    if (isZero())
    {
        return DecimalValue();
    }
    int32_t frac = std::max<int32_t>(0, maxFracDigits);
    BigInt num = coeff.abs().mulPow10(static_cast<uint32_t>(rhs.scale + frac));
    BigInt den = rhs.coeff.abs().mulPow10(static_cast<uint32_t>(scale));
    auto [q, rem] = num.divMod(den);
    if (!rem.isZero())
    {
        BigInt twiceRem = rem * BigInt(2);
        int cmp = twiceRem.compare(den);
        if (cmp > 0 || (cmp == 0 && (q % BigInt(2)) != BigInt(0)))
        {
            q = q + BigInt(1);
        }
    }
    if (isNegative() != rhs.isNegative())
    {
        q = -q;
    }
    return DecimalValue(std::move(q), frac);
}

int DecimalValue::compare(const DecimalValue &rhs) const
{
    if (scale == rhs.scale)
    {
        return coeff.compare(rhs.coeff);
    }
    if (scale < rhs.scale)
    {
        return coeff.mulPow10(static_cast<uint32_t>(rhs.scale - scale)).compare(rhs.coeff);
    }
    return coeff.compare(rhs.coeff.mulPow10(static_cast<uint32_t>(scale - rhs.scale)));
}

// ============================================================================
// DateTimeValue
// ============================================================================

DateTimeValue DateTimeValue::parseDate(std::string_view sv)
{
    std::string_view s = trimAsciiView(sv);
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
    std::string_view s = trimAsciiView(sv);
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
    std::string_view s = trimAsciiView(sv);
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
    std::string_view s = trimAsciiView(sv);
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
    std::string_view s = trimAsciiView(sv);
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
    std::string_view s = trimAsciiView(sv);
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
// XdmAtomicValue
// ============================================================================

XdmAtomicValue::XdmAtomicValue(const XdmAtomicValue &) = default;
XdmAtomicValue::XdmAtomicValue(XdmAtomicValue &&) noexcept = default;
XdmAtomicValue &XdmAtomicValue::operator=(const XdmAtomicValue &) = default;
XdmAtomicValue &XdmAtomicValue::operator=(XdmAtomicValue &&) noexcept = default;
XdmAtomicValue::~XdmAtomicValue() = default;

XdmAtomicValue::XdmAtomicValue(int64_t i, AtomicType t)
    : type_(t), data_(i)
{
    if (t != AtomicType::Integer && lxml2::xpath::isIntegerDerived(t))
    {
        validateIntegerSubtypeRange(BigInt(i), t);
    }
}

XdmAtomicValue::XdmAtomicValue(double d, AtomicType t)
    : type_(t)
{
    if (t == AtomicType::Float)
    {
        data_ = static_cast<double>(static_cast<float>(d));
    }
    else if (t == AtomicType::Decimal)
    {
        data_ = DecimalValue::fromDouble(d);
    }
    else
    {
        data_ = d;
    }
}

XdmAtomicValue::XdmAtomicValue(BigInt bi, AtomicType t)
    : type_(t)
{
    if (lxml2::xpath::isIntegerDerived(t))
    {
        validateIntegerSubtypeRange(bi, t);
    }
    if (bi.fitsInt64())
    {
        data_ = bi.toInt64();
    }
    else
    {
        data_ = std::move(bi);
    }
}

XdmAtomicValue::XdmAtomicValue(DecimalValue dec, AtomicType t)
    : type_(t), data_(std::move(dec))
{
}

XdmAtomicValue::XdmAtomicValue(DateTimeValue dt, AtomicType t)
    : type_(t), data_(dt)
{
}

XdmAtomicValue::XdmAtomicValue(DurationValue dur, AtomicType t)
    : type_(t), data_(std::move(dur))
{
}

XdmAtomicValue::XdmAtomicValue(QNameValue qn, AtomicType t)
    : type_(t), data_(std::move(qn))
{
}

XdmAtomicValue::XdmAtomicValue(std::vector<uint8_t> bytes, AtomicType t)
    : type_(t), data_(std::move(bytes))
{
}

XdmAtomicValue XdmAtomicValue::integer(std::string_view s, AtomicType t)
{
    return XdmAtomicValue(BigInt::parse(s), t);
}

XdmAtomicValue XdmAtomicValue::integer(BigInt bi, AtomicType t)
{
    return XdmAtomicValue(std::move(bi), t);
}

XdmAtomicValue XdmAtomicValue::decimal(std::string_view s)
{
    return XdmAtomicValue(DecimalValue::parse(s), AtomicType::Decimal);
}

XdmAtomicValue XdmAtomicValue::decimal(DecimalValue dec)
{
    return XdmAtomicValue(std::move(dec), AtomicType::Decimal);
}

XdmAtomicValue XdmAtomicValue::date(std::string_view s)
{
    return XdmAtomicValue(DateTimeValue::parseDate(s), AtomicType::Date);
}

XdmAtomicValue XdmAtomicValue::dateTime(std::string_view s)
{
    return XdmAtomicValue(DateTimeValue::parseDateTime(s), AtomicType::DateTime);
}

XdmAtomicValue XdmAtomicValue::dateTimeStamp(std::string_view s)
{
    return XdmAtomicValue(DateTimeValue::parseDateTimeStamp(s), AtomicType::DateTimeStamp);
}

XdmAtomicValue XdmAtomicValue::time(std::string_view s)
{
    return XdmAtomicValue(DateTimeValue::parseTime(s), AtomicType::Time);
}

XdmAtomicValue XdmAtomicValue::duration(std::string_view s)
{
    return XdmAtomicValue(DurationValue::parseDuration(s), AtomicType::Duration);
}

XdmAtomicValue XdmAtomicValue::yearMonthDuration(std::string_view s)
{
    return XdmAtomicValue(DurationValue::parseYearMonthDuration(s), AtomicType::YearMonthDuration);
}

XdmAtomicValue XdmAtomicValue::dayTimeDuration(std::string_view s)
{
    return XdmAtomicValue(DurationValue::parseDayTimeDuration(s), AtomicType::DayTimeDuration);
}

XdmAtomicValue XdmAtomicValue::qname(std::string prefix, std::string uri, std::string local)
{
    return XdmAtomicValue(QNameValue{std::move(prefix), std::move(uri), std::move(local)}, AtomicType::QName);
}

XdmAtomicValue XdmAtomicValue::hexBinary(std::vector<uint8_t> bytes)
{
    return XdmAtomicValue(std::move(bytes), AtomicType::HexBinary);
}

XdmAtomicValue XdmAtomicValue::base64Binary(std::vector<uint8_t> bytes)
{
    return XdmAtomicValue(std::move(bytes), AtomicType::Base64Binary);
}

bool XdmAtomicValue::isNaN() const noexcept
{
    if ((type_ == AtomicType::Double || type_ == AtomicType::Float) &&
        std::holds_alternative<double>(data_))
    {
        return std::isnan(std::get<double>(data_));
    }
    return false;
}

bool XdmAtomicValue::asBoolean() const
{
    if (type_ == AtomicType::Boolean)
    {
        return std::get<bool>(data_);
    }
    if (isIntegerDerived())
    {
        if (std::holds_alternative<int64_t>(data_))
        {
            return std::get<int64_t>(data_) != 0;
        }
        return !std::get<BigInt>(data_).isZero();
    }
    if (type_ == AtomicType::Decimal)
    {
        return !std::get<DecimalValue>(data_).isZero();
    }
    if (type_ == AtomicType::Double || type_ == AtomicType::Float)
    {
        double d = std::get<double>(data_);
        return !std::isnan(d) && d != 0.0;
    }
    if (isStringLike())
    {
        return !std::get<std::string>(data_).empty();
    }
    throw lxml2::XPathTypeException(
        "Effective boolean value is not defined for type " + std::string(atomicTypeName(type_)),
        "FORG0006");
}

BigInt XdmAtomicValue::asBigInt() const
{
    if (std::holds_alternative<int64_t>(data_))
    {
        return BigInt(std::get<int64_t>(data_));
    }
    if (std::holds_alternative<BigInt>(data_))
    {
        return std::get<BigInt>(data_);
    }
    if (std::holds_alternative<DecimalValue>(data_))
    {
        return std::get<DecimalValue>(data_).toBigInt();
    }
    if (std::holds_alternative<bool>(data_))
    {
        return BigInt(std::get<bool>(data_) ? 1 : 0);
    }
    if (std::holds_alternative<double>(data_))
    {
        double d = std::get<double>(data_);
        if (std::isnan(d) || std::isinf(d))
        {
            throw lxml2::XPathTypeException("Cannot convert non-finite number to xs:integer", "FOCA0002");
        }
        return DecimalValue::fromDouble(d).toBigInt();
    }
    if (std::holds_alternative<std::string>(data_) && isStringLike())
    {
        return BigInt::parse(std::get<std::string>(data_));
    }
    throw lxml2::XPathTypeException(
        "Cannot convert " + std::string(atomicTypeName(type_)) + " to xs:integer",
        "XPTY0004");
}

int64_t XdmAtomicValue::asInteger() const
{
    if (std::holds_alternative<int64_t>(data_))
    {
        return std::get<int64_t>(data_);
    }
    return asBigInt().toInt64();
}

DecimalValue XdmAtomicValue::asDecimal() const
{
    if (std::holds_alternative<DecimalValue>(data_))
    {
        return std::get<DecimalValue>(data_);
    }
    if (std::holds_alternative<int64_t>(data_))
    {
        return DecimalValue::fromInt64(std::get<int64_t>(data_));
    }
    if (std::holds_alternative<BigInt>(data_))
    {
        return DecimalValue::fromBigInt(std::get<BigInt>(data_));
    }
    if (std::holds_alternative<bool>(data_))
    {
        return DecimalValue::fromInt64(std::get<bool>(data_) ? 1 : 0);
    }
    if (std::holds_alternative<double>(data_))
    {
        return DecimalValue::fromDouble(std::get<double>(data_));
    }
    if (std::holds_alternative<std::string>(data_) && isStringLike())
    {
        return DecimalValue::parse(std::get<std::string>(data_));
    }
    throw lxml2::XPathTypeException(
        "Cannot convert " + std::string(atomicTypeName(type_)) + " to xs:decimal",
        "XPTY0004");
}

double XdmAtomicValue::asDouble() const
{
    if (std::holds_alternative<double>(data_))
    {
        return std::get<double>(data_);
    }
    if (std::holds_alternative<int64_t>(data_))
    {
        return static_cast<double>(std::get<int64_t>(data_));
    }
    if (std::holds_alternative<BigInt>(data_))
    {
        return std::get<BigInt>(data_).toDouble();
    }
    if (std::holds_alternative<DecimalValue>(data_))
    {
        return std::get<DecimalValue>(data_).toDouble();
    }
    if (std::holds_alternative<bool>(data_))
    {
        return std::get<bool>(data_) ? 1.0 : 0.0;
    }
    if (std::holds_alternative<std::string>(data_) && isStringLike())
    {
        return parseXsdDouble(std::get<std::string>(data_), "xs:double");
    }
    throw lxml2::XPathTypeException(
        "Cannot convert " + std::string(atomicTypeName(type_)) + " to xs:double",
        "XPTY0004");
}

float XdmAtomicValue::asFloat() const
{
    if (std::holds_alternative<std::string>(data_) && isStringLike())
    {
        return parseXsdFloat(std::get<std::string>(data_));
    }
    return static_cast<float>(asDouble());
}

std::string XdmAtomicValue::asString() const
{
    if (std::holds_alternative<std::string>(data_))
    {
        return std::get<std::string>(data_);
    }
    if (std::holds_alternative<bool>(data_))
    {
        return std::get<bool>(data_) ? "true" : "false";
    }
    if (std::holds_alternative<int64_t>(data_))
    {
        return std::to_string(std::get<int64_t>(data_));
    }
    if (std::holds_alternative<BigInt>(data_))
    {
        return std::get<BigInt>(data_).toString();
    }
    if (std::holds_alternative<DecimalValue>(data_))
    {
        return std::get<DecimalValue>(data_).toString();
    }
    if (std::holds_alternative<double>(data_))
    {
        if (type_ == AtomicType::Float)
        {
            return formatFloatXPath(static_cast<float>(std::get<double>(data_)));
        }
        return formatDoubleXPath(std::get<double>(data_));
    }
    if (std::holds_alternative<DateTimeValue>(data_))
    {
        const auto &dt = std::get<DateTimeValue>(data_);
        switch (type_)
        {
        case AtomicType::Date: return dt.formatDate();
        case AtomicType::Time: return dt.formatTime();
        case AtomicType::DateTime:
        case AtomicType::DateTimeStamp: return dt.formatDateTime();
        default: return dt.formatDateTime();
        }
    }
    if (std::holds_alternative<DurationValue>(data_))
    {
        return std::get<DurationValue>(data_).format(type_);
    }
    if (std::holds_alternative<QNameValue>(data_))
    {
        return std::get<QNameValue>(data_).toString();
    }
    if (std::holds_alternative<std::vector<uint8_t>>(data_))
    {
        const auto &bytes = std::get<std::vector<uint8_t>>(data_);
        if (type_ == AtomicType::Base64Binary)
        {
            return encodeBase64Binary(bytes);
        }
        return encodeHexBinary(bytes);
    }
    return "";
}

const DateTimeValue &XdmAtomicValue::asDateTime() const
{
    if (!std::holds_alternative<DateTimeValue>(data_))
    {
        throw lxml2::XPathTypeException("Expected temporal value", "XPTY0004");
    }
    return std::get<DateTimeValue>(data_);
}

const DurationValue &XdmAtomicValue::asDuration() const
{
    if (!std::holds_alternative<DurationValue>(data_))
    {
        throw lxml2::XPathTypeException("Expected duration value", "XPTY0004");
    }
    return std::get<DurationValue>(data_);
}

const QNameValue &XdmAtomicValue::asQName() const
{
    if (!std::holds_alternative<QNameValue>(data_))
    {
        throw lxml2::XPathTypeException("Expected xs:QName value", "XPTY0004");
    }
    return std::get<QNameValue>(data_);
}

const std::vector<uint8_t> &XdmAtomicValue::asBytes() const
{
    if (!std::holds_alternative<std::vector<uint8_t>>(data_))
    {
        throw lxml2::XPathTypeException("Expected binary value", "XPTY0004");
    }
    return std::get<std::vector<uint8_t>>(data_);
}

bool XdmAtomicValue::sameKey(const XdmAtomicValue &other, const XPathContext *) const
{
    // 1. String-like (String, UntypedAtomic, AnyURI, all string subtypes)
    if (isStringLike() && other.isStringLike())
    {
        return std::get<std::string>(data_) == std::get<std::string>(other.data_);
    }

    // 2. Numerics
    if (isNumeric() && other.isNumeric())
    {
        bool aNan = isNaN();
        bool bNan = other.isNaN();
        if (aNan && bNan)
        {
            return true;
        }
        if (aNan || bNan)
        {
            return false;
        }

        // Exact integer/decimal path (never overflows to double Inf)
        bool aExact = (type_ == AtomicType::Decimal || isIntegerDerived());
        bool bExact = (other.type_ == AtomicType::Decimal || other.isIntegerDerived());
        if (aExact && bExact)
        {
            if (isIntegerDerived() && other.isIntegerDerived())
            {
                return asBigInt() == other.asBigInt();
            }
            return asDecimal() == other.asDecimal();
        }

        auto getFloatDouble = [](const XdmAtomicValue &v) -> double {
            double d = std::get<double>(v.data_);
            return (v.type_ == AtomicType::Float) ? static_cast<double>(static_cast<float>(d)) : d;
        };

        if (!aExact && !bExact)
        {
            return getFloatDouble(*this) == getFloatDouble(other);
        }

        // One exact (integer/decimal), one float/double
        const XdmAtomicValue &exactVal = aExact ? *this : other;
        const XdmAtomicValue &fltVal = aExact ? other : *this;
        double f = getFloatDouble(fltVal);
        if (std::isinf(f))
        {
            return false; // finite integer/decimal never equals +-Inf
        }
        return dyadicEqualsDecimal(doubleToDyadic(f), exactVal.asDecimal());
    }

    // 3. Durations
    if (isDuration() && other.isDuration())
    {
        return asDuration() == other.asDuration();
    }

    // 4. Temporal (DateTime & DateTimeStamp share family; Date; Time)
    if (isTemporal() && other.isTemporal())
    {
        auto normFamily = [](AtomicType t) {
            return (t == AtomicType::DateTimeStamp) ? AtomicType::DateTime : t;
        };
        if (normFamily(type_) != normFamily(other.type_))
        {
            return false;
        }
        const auto &da = asDateTime();
        const auto &db = other.asDateTime();
        if (da.hasTz != db.hasTz)
        {
            return false; // Zoned vs unzoned distinct in same-key!
        }
        if (!da.hasTz)
        {
            return da == db;
        }
        bool isTime = (type_ == AtomicType::Time);
        return toUtcInstant(da, isTime, 0) == toUtcInstant(db, isTime, 0);
    }

    // 5. Gregorian (must match same type; zoned vs unzoned distinct)
    if (isGregorianType(type_) && other.type_ == type_)
    {
        DateTimeValue da = parseGregorianToDateTime(type_, asString());
        DateTimeValue db = parseGregorianToDateTime(type_, other.asString());
        if (da.hasTz != db.hasTz)
        {
            return false;
        }
        if (!da.hasTz)
        {
            return da == db;
        }
        return toUtcInstant(da, false, 0) == toUtcInstant(db, false, 0);
    }

    // 6. QName
    if (type_ == AtomicType::QName && other.type_ == AtomicType::QName)
    {
        return asQName() == other.asQName();
    }

    // 7. Binary (HexBinary vs Base64Binary are distinct primitive types)
    if (isBinaryType(type_) && other.type_ == type_)
    {
        return asBytes() == other.asBytes();
    }

    // 8. Boolean
    if (type_ == AtomicType::Boolean && other.type_ == AtomicType::Boolean)
    {
        return std::get<bool>(data_) == std::get<bool>(other.data_);
    }

    return false;
}

bool XdmAtomicValue::deepEqual(const XdmAtomicValue &other, int implicitTzMins) const
{
    // UntypedAtomic promotes to xs:string for fn:deep-equal
    if (type_ == AtomicType::UntypedAtomic || other.type_ == AtomicType::UntypedAtomic)
    {
        if (isStringLike() && other.isStringLike())
        {
            return asString() == other.asString();
        }
        return false;
    }

    if (isStringLike() && other.isStringLike())
    {
        return asString() == other.asString();
    }

    if (isNumeric() && other.isNumeric())
    {
        return sameKey(other);
    }

    if (type_ == AtomicType::Boolean && other.type_ == AtomicType::Boolean)
    {
        return std::get<bool>(data_) == std::get<bool>(other.data_);
    }

    if (isDuration() && other.isDuration())
    {
        return compareDurations(*this, other, AtomicCmpOp::Eq);
    }

    if ((isTemporal() && other.isTemporal()) ||
        (isGregorianType(type_) && other.type_ == type_))
    {
        try
        {
            return compareTemporal(*this, other, AtomicCmpOp::Eq, implicitTzMins);
        }
        catch (const lxml2::XPathException &)
        {
            return false;
        }
    }

    if (type_ == AtomicType::QName && other.type_ == AtomicType::QName)
    {
        return asQName() == other.asQName();
    }

    if (isBinaryType(type_) && other.type_ == type_)
    {
        return asBytes() == other.asBytes();
    }

    return false;
}

bool XdmAtomicValue::operator==(const XdmAtomicValue &other) const
{
    return sameKey(other);
}

// ============================================================================
// Formatting
// ============================================================================

std::string formatDoubleXPath(double d)
{
    return formatFloatOrDoubleXPath(d);
}

std::string formatFloatXPath(float f)
{
    return formatFloatOrDoubleXPath(f);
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

// ============================================================================
// Casting Matrix
// ============================================================================

XdmAtomicValue castAtomic(
    const XdmAtomicValue &val,
    std::string_view targetType,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    std::string normScratch;
    std::string_view normTarget = normalizePrefixXsd(targetType, normScratch);

    if (isAbstractTypeName(normTarget))
    {
        throw lxml2::XPathException("Cannot cast to abstract type: " + std::string(targetType), "XPST0080");
    }
    auto optTarget = parseAtomicTypeName(normTarget);
    if (!optTarget.has_value())
    {
        throw lxml2::XPathException("Unknown cast target type: " + std::string(targetType), "XPST0051");
    }
    AtomicType t = *optTarget;

    // Validate xs:dateTimeStamp invariant even on identity
    if (t == AtomicType::DateTimeStamp && val.type() == AtomicType::DateTimeStamp)
    {
        if (!val.asDateTime().hasTz)
        {
            throw lxml2::XPathTypeException("xs:dateTimeStamp requires a timezone", "FORG0001");
        }
        return val;
    }
    if (val.type() == t)
    {
        return val;
    }

    // String-derived, String, and UntypedAtomic sources cast from lexical string
    if (val.type() == AtomicType::UntypedAtomic || isStringDerived(val.type()))
    {
        std::string s = val.asString();
        if (t == AtomicType::String)
        {
            return XdmAtomicValue(std::move(s), AtomicType::String);
        }
        if (t == AtomicType::UntypedAtomic)
        {
            return XdmAtomicValue::untyped(std::move(s));
        }
        if (t == AtomicType::NormalizedString)
        {
            return XdmAtomicValue(normalizeWhitespaceStr(s), AtomicType::NormalizedString);
        }
        if (isStringDerived(t))
        {
            std::string collapsed = collapseWhitespaceStr(s);
            switch (t)
            {
            case AtomicType::Token:
                break;
            case AtomicType::Language:
                if (!isValidLanguageTag(collapsed))
                {
                    throw lxml2::XPathTypeException("Invalid xs:language: " + collapsed, "FORG0001");
                }
                break;
            case AtomicType::NMTOKEN:
                if (!lxml2::isValidNMTOKEN(collapsed))
                {
                    throw lxml2::XPathTypeException("Invalid xs:NMTOKEN: " + collapsed, "FORG0001");
                }
                break;
            case AtomicType::Name:
                if (!lxml2::isValidXmlName(collapsed))
                {
                    throw lxml2::XPathTypeException("Invalid xs:Name: " + collapsed, "FORG0001");
                }
                break;
            case AtomicType::NCName:
            case AtomicType::ID:
            case AtomicType::IDREF:
            case AtomicType::ENTITY:
                if (!lxml2::isValidNCName(collapsed))
                {
                    throw lxml2::XPathTypeException("Invalid " + std::string(atomicTypeName(t)) + ": " + collapsed, "FORG0001");
                }
                break;
            default:
                break;
            }
            return XdmAtomicValue(std::move(collapsed), t);
        }
        if (t == AtomicType::AnyURI)
        {
            return XdmAtomicValue(collapseWhitespaceStr(s), AtomicType::AnyURI);
        }
        if (t == AtomicType::Boolean)
        {
            std::string_view ts = trimAsciiView(s);
            if (ts == "true" || ts == "1") return XdmAtomicValue(true);
            if (ts == "false" || ts == "0") return XdmAtomicValue(false);
            throw lxml2::XPathTypeException("Invalid xs:boolean lexical value: " + std::string(ts), "FORG0001");
        }
        if (isIntegerDerived(t))
        {
            return XdmAtomicValue::integer(s, t);
        }
        if (t == AtomicType::Decimal)
        {
            return XdmAtomicValue::decimal(s);
        }
        if (t == AtomicType::Double)
        {
            return XdmAtomicValue(parseXsdDouble(s, "xs:double"), AtomicType::Double);
        }
        if (t == AtomicType::Float)
        {
            return XdmAtomicValue::xsFloat(parseXsdFloat(s));
        }
        if (t == AtomicType::Date) return XdmAtomicValue::date(s);
        if (t == AtomicType::DateTime) return XdmAtomicValue::dateTime(s);
        if (t == AtomicType::DateTimeStamp) return XdmAtomicValue::dateTimeStamp(s);
        if (t == AtomicType::Time) return XdmAtomicValue::time(s);
        if (t == AtomicType::Duration) return XdmAtomicValue::duration(s);
        if (t == AtomicType::YearMonthDuration) return XdmAtomicValue::yearMonthDuration(s);
        if (t == AtomicType::DayTimeDuration) return XdmAtomicValue::dayTimeDuration(s);
        if (isGregorianType(t))
        {
            DateTimeValue gdt = parseGregorianToDateTime(t, s);
            return XdmAtomicValue(formatGregorianFromDateTime(t, gdt), t);
        }
        if (t == AtomicType::HexBinary)
        {
            return XdmAtomicValue::hexBinary(decodeHexBinary(s));
        }
        if (t == AtomicType::Base64Binary)
        {
            return XdmAtomicValue::base64Binary(decodeBase64Binary(s));
        }
        if (t == AtomicType::QName)
        {
            std::string_view ts = trimAsciiView(s);
            if (!lxml2::isValidQName(ts))
            {
                throw lxml2::XPathTypeException("Invalid xs:QName lexical value: " + std::string(ts), "FORG0001");
            }
            auto colon = ts.find(':');
            if (colon == std::string_view::npos)
            {
                std::string uri;
                if (nsBindings != nullptr)
                {
                    auto it = nsBindings->find("");
                    if (it != nsBindings->end()) uri = it->second;
                }
                return XdmAtomicValue::qname("", std::move(uri), std::string(ts));
            }
            std::string prefix(ts.substr(0, colon));
            std::string local(ts.substr(colon + 1));
            std::string uri;
            if (prefix == "xml")
            {
                uri = "http://www.w3.org/XML/1998/namespace";
            }
            else if (nsBindings != nullptr)
            {
                auto it = nsBindings->find(prefix);
                if (it == nsBindings->end())
                {
                    throw lxml2::XPathException("Unbound QName prefix: " + prefix, "FONS0004");
                }
                uri = it->second;
            }
            else
            {
                throw lxml2::XPathException("Unbound QName prefix: " + prefix, "FONS0004");
            }
            return XdmAtomicValue::qname(std::move(prefix), std::move(uri), std::move(local));
        }
    }

    // Cast ANY atomic to String, UntypedAtomic, or String-derived subtypes
    if (t == AtomicType::String)
    {
        return XdmAtomicValue(val.asString(), AtomicType::String);
    }
    if (t == AtomicType::UntypedAtomic)
    {
        return XdmAtomicValue::untyped(val.asString());
    }
    if (isStringDerived(t))
    {
        return castAtomic(XdmAtomicValue(val.asString(), AtomicType::String), normTarget, nsBindings);
    }

    // AnyURI -> AnyURI
    if (val.type() == AtomicType::AnyURI && t == AtomicType::AnyURI)
    {
        return val;
    }

    // Numeric & Boolean casts
    if (val.isNumeric() || val.type() == AtomicType::Boolean)
    {
        if (t == AtomicType::Boolean)
        {
            return XdmAtomicValue(val.asBoolean());
        }
        if (isIntegerDerived(t))
        {
            return XdmAtomicValue(val.asBigInt(), t);
        }
        if (t == AtomicType::Decimal)
        {
            return XdmAtomicValue::decimal(val.asDecimal());
        }
        if (t == AtomicType::Double)
        {
            return XdmAtomicValue(val.asDouble(), AtomicType::Double);
        }
        if (t == AtomicType::Float)
        {
            return XdmAtomicValue::xsFloat(static_cast<float>(val.asDouble()));
        }
    }

    // Temporal casts
    if (val.isTemporal())
    {
        const DateTimeValue &dt = val.asDateTime();
        if (val.type() == AtomicType::DateTime || val.type() == AtomicType::DateTimeStamp)
        {
            if (t == AtomicType::DateTime)
            {
                return XdmAtomicValue(dt, AtomicType::DateTime);
            }
            if (t == AtomicType::DateTimeStamp)
            {
                if (!dt.hasTz)
                {
                    throw lxml2::XPathTypeException("xs:dateTimeStamp requires a timezone", "FORG0001");
                }
                return XdmAtomicValue(dt, AtomicType::DateTimeStamp);
            }
            if (t == AtomicType::Date)
            {
                DateTimeValue d = dt;
                d.hour = 0;
                d.minute = 0;
                d.second = 0;
                d.nanosecond = 0;
                return XdmAtomicValue(d, AtomicType::Date);
            }
            if (t == AtomicType::Time)
            {
                DateTimeValue tm = dt;
                tm.year = 1972;
                tm.month = 12;
                tm.day = 31;
                return XdmAtomicValue(tm, AtomicType::Time);
            }
            if (isGregorianType(t))
            {
                return XdmAtomicValue(formatGregorianFromDateTime(t, dt), t);
            }
        }
        else if (val.type() == AtomicType::Date)
        {
            if (t == AtomicType::DateTime)
            {
                DateTimeValue out = dt;
                out.hour = 0;
                out.minute = 0;
                out.second = 0;
                out.nanosecond = 0;
                return XdmAtomicValue(out, AtomicType::DateTime);
            }
            if (t == AtomicType::DateTimeStamp)
            {
                if (!dt.hasTz)
                {
                    throw lxml2::XPathTypeException("xs:dateTimeStamp requires a timezone", "FORG0001");
                }
                DateTimeValue out = dt;
                out.hour = 0;
                out.minute = 0;
                out.second = 0;
                out.nanosecond = 0;
                return XdmAtomicValue(out, AtomicType::DateTimeStamp);
            }
            if (isGregorianType(t))
            {
                return XdmAtomicValue(formatGregorianFromDateTime(t, dt), t);
            }
        }
    }

    // Duration casts
    if (val.isDuration() && isDurationType(t))
    {
        const DurationValue &d = val.asDuration();
        if (t == AtomicType::Duration)
        {
            return XdmAtomicValue(d, AtomicType::Duration);
        }
        if (t == AtomicType::YearMonthDuration)
        {
            DurationValue out;
            out.negative = (d.months == 0) ? false : d.negative;
            out.months = d.months;
            return XdmAtomicValue(std::move(out), AtomicType::YearMonthDuration);
        }
        if (t == AtomicType::DayTimeDuration)
        {
            DurationValue out;
            out.negative = d.totalSeconds.isZero() ? false : d.negative;
            out.totalSeconds = d.totalSeconds;
            return XdmAtomicValue(std::move(out), AtomicType::DayTimeDuration);
        }
    }

    // Binary casts
    if (isBinaryType(val.type()) && isBinaryType(t))
    {
        return XdmAtomicValue(val.asBytes(), t);
    }

    throw lxml2::XPathTypeException(
        "Cannot cast " + std::string(atomicTypeName(val.type())) + " to " + std::string(targetType),
        "XPTY0004");
}

bool castableTo(
    const XdmAtomicValue &val,
    std::string_view targetType,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    std::string normScratch;
    std::string_view normTarget = normalizePrefixXsd(targetType, normScratch);

    if (isAbstractTypeName(normTarget))
    {
        throw lxml2::XPathException("Cannot test castable to abstract type: " + std::string(targetType), "XPST0080");
    }
    if (!parseAtomicTypeName(normTarget).has_value())
    {
        throw lxml2::XPathException("Unknown castable target type: " + std::string(targetType), "XPST0051");
    }
    try
    {
        (void)castAtomic(val, normTarget, nsBindings);
        return true;
    }
    catch (const lxml2::XPathException &)
    {
        return false;
    }
}

bool matchesAtomicType(const XdmAtomicValue &v, std::string_view typeName)
{
    std::string normScratch;
    std::string_view norm = normalizePrefixXsd(typeName, normScratch);
    if (norm == "xs:anyAtomicType" || norm == "xs:anySimpleType" || norm == "xs:anyType" || norm == "item()")
    {
        return true;
    }
    if (norm == "xs:numeric")
    {
        return v.isNumeric();
    }
    auto opt = parseAtomicTypeName(norm);
    if (!opt.has_value())
    {
        return false;
    }
    return isAtomicSubtypeOf(v.type(), *opt);
}

// ============================================================================
// SequenceType
// ============================================================================

SequenceType SequenceType::parse(std::string_view spec, bool allowEmptyFallback)
{
    std::string_view s = trimAsciiView(spec);
    if (s.empty())
    {
        throw lxml2::ParseException("Empty SequenceType", 0);
    }

    SequenceType st;
    if (s == "empty-sequence()")
    {
        st.itemKind = ItemKind::EmptySequence;
        st.occurrence = Occurrence::ZeroOrOne;
        return st;
    }

    // Extract trailing occurrence indicator outside parentheses (unless it belongs to a function's `as ReturnType`)
    bool isFunctionWithAs = false;
    if (s.rfind("function(", 0) == 0)
    {
        std::size_t closeParen = findMatchingParen(s, 8);
        if (closeParen != std::string_view::npos)
        {
            std::string_view afterParen = trimAsciiView(s.substr(closeParen + 1));
            if (afterParen.size() >= 2 && afterParen.substr(0, 2) == "as" &&
                (afterParen.size() == 2 || isAsciiSpace(afterParen[2]) || afterParen[2] == '('))
            {
                isFunctionWithAs = true;
            }
        }
    }

    char last = s.back();
    if (!isFunctionWithAs && (last == '?' || last == '*' || last == '+'))
    {
        std::string_view prefix = trimAsciiView(s.substr(0, s.size() - 1));
        if (prefix == "empty-sequence()")
        {
            throw lxml2::ParseException("Occurrence indicator not allowed on empty-sequence()", 0);
        }
        if (last == '?') st.occurrence = Occurrence::ZeroOrOne;
        else if (last == '*') st.occurrence = Occurrence::ZeroOrMore;
        else st.occurrence = Occurrence::OneOrMore;
        s = prefix;
    }
    else if (allowEmptyFallback)
    {
        st.occurrence = Occurrence::ZeroOrOne;
    }

    if (s == "item()")
    {
        st.itemKind = ItemKind::AnyItem;
        return st;
    }
    if (s == "node()")
    {
        st.itemKind = ItemKind::Node;
        return st;
    }
    if (s == "text()")
    {
        st.itemKind = ItemKind::Text;
        return st;
    }
    if (s == "comment()")
    {
        st.itemKind = ItemKind::Comment;
        return st;
    }
    if (s == "namespace-node()")
    {
        st.itemKind = ItemKind::NamespaceNode;
        return st;
    }

    auto parseKindTestArgs = [&](std::string_view prefix, ItemKind kind) -> bool {
        if (s.size() > prefix.size() && s.substr(0, prefix.size()) == prefix && s.back() == ')')
        {
            std::string_view inner = trimAsciiView(s.substr(prefix.size(), s.size() - prefix.size() - 1));
            st.itemKind = kind;
            if (kind == ItemKind::ProcessingInstruction)
            {
                if (!inner.empty())
                {
                    if ((inner.front() == '"' && inner.back() == '"') ||
                        (inner.front() == '\'' && inner.back() == '\''))
                    {
                        inner = trimAsciiView(inner.substr(1, inner.size() - 2));
                    }
                    st.nodeName = std::string(inner);
                }
                return true;
            }
            if (kind == ItemKind::Document)
            {
                if (!inner.empty())
                {
                    st.innerNodeTest = std::make_shared<const SequenceType>(SequenceType::parse(inner));
                }
                return true;
            }
            if (!inner.empty())
            {
                auto args = splitTopLevelComma(inner);
                if (!args.empty())
                {
                    if (args[0] == "*")
                    {
                        st.wildcardName = true;
                    }
                    else
                    {
                        st.nodeName = std::string(args[0]);
                    }
                }
                if (args.size() >= 2)
                {
                    std::string_view ta = args[1];
                    if (!ta.empty() && ta.back() == '?')
                    {
                        st.nillable = true;
                        ta = trimAsciiView(ta.substr(0, ta.size() - 1));
                    }
                    st.typeAnnotation = std::string(ta);
                }
            }
            return true;
        }
        return false;
    };

    if (parseKindTestArgs("processing-instruction(", ItemKind::ProcessingInstruction) ||
        parseKindTestArgs("document-node(", ItemKind::Document) ||
        parseKindTestArgs("element(", ItemKind::Element) ||
        parseKindTestArgs("attribute(", ItemKind::Attribute) ||
        parseKindTestArgs("schema-element(", ItemKind::SchemaElement) ||
        parseKindTestArgs("schema-attribute(", ItemKind::SchemaAttribute))
    {
        return st;
    }

    if (s.size() >= 4 && s.substr(0, 4) == "map(" && s.back() == ')')
    {
        st.itemKind = ItemKind::Map;
        std::string_view inner = trimAsciiView(s.substr(4, s.size() - 5));
        if (inner == "*")
        {
            st.anyMap = true;
            return st;
        }
        auto args = splitTopLevelComma(inner);
        if (args.size() != 2)
        {
            throw lxml2::ParseException("Expected map(K, V) with 2 type arguments", 0);
        }
        st.anyMap = false;
        st.keyType = std::make_shared<const SequenceType>(SequenceType::parse(args[0]));
        st.valueType = std::make_shared<const SequenceType>(SequenceType::parse(args[1]));
        return st;
    }

    if (s.size() >= 6 && s.substr(0, 6) == "array(" && s.back() == ')')
    {
        st.itemKind = ItemKind::Array;
        std::string_view inner = trimAsciiView(s.substr(6, s.size() - 7));
        if (inner == "*")
        {
            st.anyArray = true;
            return st;
        }
        st.anyArray = false;
        st.memberType = std::make_shared<const SequenceType>(SequenceType::parse(inner));
        return st;
    }

    if (s.size() >= 9 && s.substr(0, 9) == "function(")
    {
        std::size_t closeParen = findMatchingParen(s, 8);
        if (closeParen == std::string_view::npos)
        {
            throw lxml2::ParseException("Unterminated function(...) SequenceType", 0);
        }
        st.itemKind = ItemKind::Function;
        std::string_view paramsInner = trimAsciiView(s.substr(9, closeParen - 9));
        std::string_view rest = trimAsciiView(s.substr(closeParen + 1));
        if (paramsInner == "*" && rest.empty())
        {
            st.anyFunction = true;
            return st;
        }
        st.anyFunction = false;
        if (!paramsInner.empty())
        {
            auto params = splitTopLevelComma(paramsInner);
            for (auto p : params)
            {
                st.paramTypes.push_back(std::make_shared<const SequenceType>(SequenceType::parse(p)));
            }
        }
        if (rest.size() >= 2 && rest.substr(0, 2) == "as")
        {
            std::string_view retSpec = trimAsciiView(rest.substr(2));
            st.returnType = std::make_shared<const SequenceType>(SequenceType::parse(retSpec));
        }
        else if (rest.empty())
        {
            st.returnType = std::make_shared<const SequenceType>(SequenceType::parse("item()*"));
        }
        else
        {
            throw lxml2::ParseException("Invalid function(...) SequenceType suffix", 0);
        }
        return st;
    }

    // Atomic or synthetic union (xs:numeric, xs:anyAtomicType)
    st.itemKind = ItemKind::Atomic;
    std::string normScratch;
    std::string_view norm = normalizePrefixXsd(s, normScratch);
    st.atomicTypeName = std::string(norm);
    st.atomicType = parseAtomicTypeName(norm);
    return st;
}

bool SequenceType::matches(
    const XdmValue &val,
    const std::unordered_map<std::string, std::string> *nsBindings) const
{
    if (itemKind == ItemKind::EmptySequence)
    {
        return val.empty();
    }
    switch (occurrence)
    {
    case Occurrence::ExactlyOne:
        if (val.size() != 1) return false;
        break;
    case Occurrence::ZeroOrOne:
        if (val.size() > 1) return false;
        break;
    case Occurrence::OneOrMore:
        if (val.empty()) return false;
        break;
    case Occurrence::ZeroOrMore:
        break;
    }
    for (const auto &item : val.items())
    {
        if (!matchesItem(item, nsBindings))
        {
            return false;
        }
    }
    return true;
}

bool SequenceType::matchesItem(
    const XdmItem &item,
    const std::unordered_map<std::string, std::string> *nsBindings) const
{
    switch (itemKind)
    {
    case ItemKind::EmptySequence:
        return false;
    case ItemKind::AnyItem:
        return true;
    case ItemKind::Atomic:
        if (!item.isAtomic()) return false;
        return matchesAtomicType(item.asAtomic(), atomicTypeName);
    case ItemKind::Node:
        return item.isNode();
    case ItemKind::Text:
        return item.isNode() && item.asNode().kind == NodeHandle::Kind::Text;
    case ItemKind::Comment:
        return item.isNode() && item.asNode().kind == NodeHandle::Kind::Comment;
    case ItemKind::NamespaceNode:
        return item.isNode() && item.asNode().kind == NodeHandle::Kind::Namespace;
    case ItemKind::ProcessingInstruction:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::ProcessingInstruction)
        {
            return false;
        }
        if (nodeName.empty())
        {
            return true;
        }
        return item.asNode().localName() == nodeName;
    case ItemKind::Document:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::Document)
        {
            return false;
        }
        if (!innerNodeTest)
        {
            return true;
        }
        {
            xmlNodePtr docNode = item.asNode().node;
            if (docNode == nullptr) return false;
            xmlNodePtr singleElem = nullptr;
            int elemCount = 0;
            for (xmlNodePtr ch = docNode->children; ch != nullptr; ch = ch->next)
            {
                if (ch->type == XML_ELEMENT_NODE)
                {
                    singleElem = ch;
                    ++elemCount;
                }
            }
            if (elemCount != 1)
            {
                return false;
            }
            return innerNodeTest->matchesItem(XdmItem(NodeHandle::fromNode(singleElem)), nsBindings);
        }
    case ItemKind::Element:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::Element)
        {
            return false;
        }
        if (!wildcardName && !nodeName.empty() && !matchNodeQName(item.asNode(), nodeName, nodeNsUri, nsBindings))
        {
            return false;
        }
        if (!typeAnnotation.empty())
        {
            std::string scratch;
            std::string_view ta = normalizePrefixXsd(typeAnnotation, scratch);
            if (ta != "xs:anyType" && ta != "xs:untyped")
            {
                return false;
            }
        }
        return true;
    case ItemKind::Attribute:
        if (!item.isNode() || item.asNode().kind != NodeHandle::Kind::Attribute)
        {
            return false;
        }
        if (!wildcardName && !nodeName.empty() && !matchNodeQName(item.asNode(), nodeName, nodeNsUri, nsBindings))
        {
            return false;
        }
        if (!typeAnnotation.empty())
        {
            std::string scratch;
            std::string_view ta = normalizePrefixXsd(typeAnnotation, scratch);
            if (ta != "xs:anySimpleType" && ta != "xs:anyAtomicType" && ta != "xs:untypedAtomic" && ta != "xs:anyType")
            {
                return false;
            }
        }
        return true;
    case ItemKind::SchemaElement:
    case ItemKind::SchemaAttribute:
        return false; // Non-schema-aware baseline
    case ItemKind::Map:
        if (!item.isMap()) return false;
        if (anyMap) return true;
        for (const auto &entry : item.asMap()->entries())
        {
            if (keyType && !keyType->matchesItem(XdmItem(entry.first), nsBindings))
            {
                return false;
            }
            if (valueType && !valueType->matches(entry.second, nsBindings))
            {
                return false;
            }
        }
        return true;
    case ItemKind::Array:
        if (!item.isArray()) return false;
        if (anyArray) return true;
        for (const auto &member : item.asArray()->members())
        {
            if (memberType && !memberType->matches(member, nsBindings))
            {
                return false;
            }
        }
        return true;
    case ItemKind::Function:
        if (anyFunction)
        {
            return item.isFunction() || item.isMap() || item.isArray();
        }
        if (item.isFunction())
        {
            const auto &fn = item.asFunction();
            if (fn->arity() != paramTypes.size())
            {
                return false;
            }
            if (!fn->paramTypes().empty())
            {
                if (fn->paramTypes().size() != paramTypes.size())
                {
                    return false;
                }
                for (std::size_t i = 0; i < paramTypes.size(); ++i)
                {
                    // Contravariant in parameters: testParam <: fnParam
                    if (!paramTypes[i]->isSubtypeOf(*fn->paramTypes()[i]))
                    {
                        return false;
                    }
                }
            }
            if (fn->returnType() && returnType)
            {
                // Covariant in return type: fnReturn <: testReturn
                if (!fn->returnType()->isSubtypeOf(*returnType))
                {
                    return false;
                }
            }
            return true;
        }
        if (item.isMap())
        {
            if (paramTypes.size() != 1 || !returnType) return false;
            if (returnType->itemKind != ItemKind::EmptySequence &&
                returnType->occurrence != Occurrence::ZeroOrOne &&
                returnType->occurrence != Occurrence::ZeroOrMore)
            {
                return false; // Missing key yields ()
            }
            for (const auto &entry : item.asMap()->entries())
            {
                if (paramTypes[0]->matchesItem(XdmItem(entry.first), nsBindings))
                {
                    if (!returnType->matches(entry.second, nsBindings))
                    {
                        return false;
                    }
                }
            }
            return true;
        }
        if (item.isArray())
        {
            if (paramTypes.size() != 1 || !returnType) return false;
            auto stInt = SequenceType::parse("xs:integer");
            if (!paramTypes[0]->isSubtypeOf(stInt))
            {
                return false;
            }
            for (const auto &member : item.asArray()->members())
            {
                if (!returnType->matches(member, nsBindings))
                {
                    return false;
                }
            }
            return true;
        }
        return false;
    }
    return false;
}

namespace
{

bool occurrenceIsSubtype(Occurrence a, Occurrence b) noexcept
{
    switch (b)
    {
    case Occurrence::ZeroOrMore: return true;
    case Occurrence::OneOrMore: return a == Occurrence::ExactlyOne || a == Occurrence::OneOrMore;
    case Occurrence::ZeroOrOne: return a == Occurrence::ExactlyOne || a == Occurrence::ZeroOrOne;
    case Occurrence::ExactlyOne: return a == Occurrence::ExactlyOne;
    }
    return false;
}

bool isNodeKind(SequenceType::ItemKind k) noexcept
{
    return k == SequenceType::ItemKind::Node || k == SequenceType::ItemKind::Text ||
           k == SequenceType::ItemKind::Comment || k == SequenceType::ItemKind::NamespaceNode ||
           k == SequenceType::ItemKind::ProcessingInstruction || k == SequenceType::ItemKind::Document ||
           k == SequenceType::ItemKind::Element || k == SequenceType::ItemKind::Attribute ||
           k == SequenceType::ItemKind::SchemaElement || k == SequenceType::ItemKind::SchemaAttribute;
}

bool itemTypeIsSubtype(const SequenceType &a, const SequenceType &b)
{
    if (b.itemKind == SequenceType::ItemKind::AnyItem)
    {
        return true;
    }
    if (a.itemKind == SequenceType::ItemKind::AnyItem)
    {
        return false;
    }
    if (b.itemKind == SequenceType::ItemKind::Node)
    {
        return isNodeKind(a.itemKind);
    }
    if (a.itemKind == SequenceType::ItemKind::Atomic && b.itemKind == SequenceType::ItemKind::Atomic)
    {
        if (b.atomicTypeName == "xs:anyAtomicType" || b.atomicTypeName == "xs:anySimpleType" || b.atomicTypeName == "xs:anyType")
        {
            return true;
        }
        if (b.atomicTypeName == "xs:numeric")
        {
            return a.atomicTypeName == "xs:numeric" ||
                   (a.atomicType.has_value() && isNumericType(*a.atomicType));
        }
        if (a.atomicType.has_value() && b.atomicType.has_value())
        {
            return isAtomicSubtypeOf(*a.atomicType, *b.atomicType);
        }
        return a.atomicTypeName == b.atomicTypeName;
    }
    if (b.itemKind == SequenceType::ItemKind::Function)
    {
        if (b.anyFunction)
        {
            return a.itemKind == SequenceType::ItemKind::Function ||
                   a.itemKind == SequenceType::ItemKind::Map ||
                   a.itemKind == SequenceType::ItemKind::Array;
        }
        if (a.itemKind == SequenceType::ItemKind::Function && !a.anyFunction)
        {
            if (a.paramTypes.size() != b.paramTypes.size())
            {
                return false;
            }
            for (std::size_t i = 0; i < a.paramTypes.size(); ++i)
            {
                // Contravariant parameters: b.param <: a.param
                if (!b.paramTypes[i]->isSubtypeOf(*a.paramTypes[i]))
                {
                    return false;
                }
            }
            if (a.returnType && b.returnType)
            {
                return a.returnType->isSubtypeOf(*b.returnType);
            }
            return true;
        }
        return false;
    }
    if (a.itemKind == SequenceType::ItemKind::Map && b.itemKind == SequenceType::ItemKind::Map)
    {
        if (b.anyMap) return true;
        if (a.anyMap) return false;
        return a.keyType && b.keyType && a.valueType && b.valueType &&
               a.keyType->isSubtypeOf(*b.keyType) &&
               a.valueType->isSubtypeOf(*b.valueType);
    }
    if (a.itemKind == SequenceType::ItemKind::Array && b.itemKind == SequenceType::ItemKind::Array)
    {
        if (b.anyArray) return true;
        if (a.anyArray) return false;
        return a.memberType && b.memberType && a.memberType->isSubtypeOf(*b.memberType);
    }
    if (a.itemKind != b.itemKind)
    {
        return false;
    }
    if (a.itemKind == SequenceType::ItemKind::Element || a.itemKind == SequenceType::ItemKind::Attribute)
    {
        if (!b.wildcardName && !b.nodeName.empty() && a.nodeName != b.nodeName)
        {
            return false;
        }
        if (!b.typeAnnotation.empty() && a.typeAnnotation != b.typeAnnotation)
        {
            return false;
        }
        return true;
    }
    if (a.itemKind == SequenceType::ItemKind::Document)
    {
        if (!b.innerNodeTest) return true;
        if (!a.innerNodeTest) return false;
        return a.innerNodeTest->isSubtypeOf(*b.innerNodeTest);
    }
    if (a.itemKind == SequenceType::ItemKind::ProcessingInstruction)
    {
        return b.nodeName.empty() || a.nodeName == b.nodeName;
    }
    return true;
}

} // namespace

bool SequenceType::isSubtypeOf(const SequenceType &other) const
{
    if (itemKind == ItemKind::EmptySequence)
    {
        return other.itemKind == ItemKind::EmptySequence ||
               other.occurrence == Occurrence::ZeroOrOne ||
               other.occurrence == Occurrence::ZeroOrMore;
    }
    if (other.itemKind == ItemKind::EmptySequence)
    {
        return false;
    }
    if (!occurrenceIsSubtype(occurrence, other.occurrence))
    {
        return false;
    }
    return itemTypeIsSubtype(*this, other);
}

bool matchesSequenceType(
    const XdmValue &val,
    const SequenceType &st,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    return st.matches(val, nsBindings);
}

bool matchesSequenceType(
    const XdmValue &val,
    std::string_view typeName,
    bool allowEmpty,
    const std::unordered_map<std::string, std::string> *nsBindings)
{
    SequenceType st = SequenceType::parse(typeName, allowEmpty);
    return st.matches(val, nsBindings);
}

// ============================================================================
// deepEqual (XdmItem / XdmValue)
// ============================================================================

bool deepEqual(const XdmItem &a, const XdmItem &b, int implicitTzMins)
{
    if (a.isAtomic() && b.isAtomic())
    {
        return a.asAtomic().deepEqual(b.asAtomic(), implicitTzMins);
    }
    if (a.isNode() && b.isNode())
    {
        const NodeHandle &na = a.asNode();
        const NodeHandle &nb = b.asNode();
        if (na == nb)
        {
            return true;
        }
        if (na.kind != nb.kind)
        {
            return false;
        }
        if (na.kind == NodeHandle::Kind::Text || na.kind == NodeHandle::Kind::Comment)
        {
            return na.stringValue() == nb.stringValue();
        }
        if (na.kind == NodeHandle::Kind::ProcessingInstruction || na.kind == NodeHandle::Kind::Namespace)
        {
            return na.localName() == nb.localName() && na.stringValue() == nb.stringValue();
        }
        if (na.kind == NodeHandle::Kind::Attribute)
        {
            return na.localName() == nb.localName() &&
                   na.namespaceUri() == nb.namespaceUri() &&
                   na.stringValue() == nb.stringValue();
        }
        return na.stringValue() == nb.stringValue() &&
               na.localName() == nb.localName() &&
               na.namespaceUri() == nb.namespaceUri();
    }
    if (a.isMap() && b.isMap())
    {
        const auto &ma = a.asMap();
        const auto &mb = b.asMap();
        if (ma->size() != mb->size())
        {
            return false;
        }
        for (const auto &entry : ma->entries())
        {
            auto otherVal = mb->get(entry.first);
            if (!otherVal.has_value() || !deepEqual(entry.second, *otherVal, implicitTzMins))
            {
                return false;
            }
        }
        return true;
    }
    if (a.isArray() && b.isArray())
    {
        const auto &aa = a.asArray();
        const auto &ab = b.asArray();
        if (aa->size() != ab->size())
        {
            return false;
        }
        for (std::size_t i = 0; i < aa->size(); ++i)
        {
            if (!deepEqual(aa->members()[i], ab->members()[i], implicitTzMins))
            {
                return false;
            }
        }
        return true;
    }
    if (a.isFunction() && b.isFunction())
    {
        throw lxml2::XPathTypeException("Cannot compare function items with fn:deep-equal", "FOTY0015");
    }
    return false;
}

bool deepEqual(const XdmValue &a, const XdmValue &b, int implicitTzMins)
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (!deepEqual(a[i], b[i], implicitTzMins))
        {
            return false;
        }
    }
    return true;
}

// ============================================================================
// NodeHandle
// ============================================================================

NodeHandle NodeHandle::fromNode(xmlNodePtr n) noexcept
{
    if (n == nullptr)
    {
        return {};
    }
    NodeHandle h;
    switch (n->type)
    {
    case XML_DOCUMENT_NODE:
    case XML_HTML_DOCUMENT_NODE:
        h.kind = Kind::Document;
        h.node = n;
        break;
    case XML_ELEMENT_NODE:
        h.kind = Kind::Element;
        h.node = n;
        break;
    case XML_ATTRIBUTE_NODE:
        h.kind = Kind::Attribute;
        h.attr = reinterpret_cast<xmlAttrPtr>(n);
        h.node = n->parent;
        break;
    case XML_TEXT_NODE:
    case XML_CDATA_SECTION_NODE:
        h.kind = Kind::Text;
        h.node = n;
        break;
    case XML_COMMENT_NODE:
        h.kind = Kind::Comment;
        h.node = n;
        break;
    case XML_PI_NODE:
        h.kind = Kind::ProcessingInstruction;
        h.node = n;
        break;
    case XML_NAMESPACE_DECL:
        h.kind = Kind::Namespace;
        h.ns = reinterpret_cast<xmlNsPtr>(n);
        break;
    default:
        break;
    }
    return h;
}

NodeHandle NodeHandle::fromDoc(xmlDocPtr d) noexcept
{
    if (d == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Document;
    h.node = reinterpret_cast<xmlNodePtr>(d);
    return h;
}

NodeHandle NodeHandle::fromAttr(xmlAttrPtr a) noexcept
{
    if (a == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Attribute;
    h.attr = a;
    h.node = a->parent;
    return h;
}

NodeHandle NodeHandle::fromNs(xmlNsPtr n, xmlNodePtr owner) noexcept
{
    if (n == nullptr || owner == nullptr)
    {
        return {};
    }
    NodeHandle h;
    h.kind = Kind::Namespace;
    h.ns = n;
    h.node = owner;
    return h;
}

bool NodeHandle::isHtml() const noexcept
{
    xmlDocPtr d = ownerDocument();
    return d != nullptr && d->type == XML_HTML_DOCUMENT_NODE;
}

std::string NodeHandle::localName() const
{
    switch (kind)
    {
    case Kind::Element:
    case Kind::ProcessingInstruction:
        return (node != nullptr && node->name != nullptr) ? reinterpret_cast<const char *>(node->name) : "";
    case Kind::Attribute:
        return (attr != nullptr && attr->name != nullptr) ? reinterpret_cast<const char *>(attr->name) : "";
    case Kind::Namespace:
        return (ns != nullptr && ns->prefix != nullptr) ? reinterpret_cast<const char *>(ns->prefix) : "";
    default:
        return "";
    }
}

std::string NodeHandle::namespaceUri() const
{
    switch (kind)
    {
    case Kind::Element:
        return (node != nullptr && node->ns != nullptr && node->ns->href != nullptr)
                   ? reinterpret_cast<const char *>(node->ns->href)
                   : "";
    case Kind::Attribute:
        return (attr != nullptr && attr->ns != nullptr && attr->ns->href != nullptr)
                   ? reinterpret_cast<const char *>(attr->ns->href)
                   : "";
    default:
        return "";
    }
}

std::string NodeHandle::prefix() const
{
    switch (kind)
    {
    case Kind::Element:
        return (node != nullptr && node->ns != nullptr && node->ns->prefix != nullptr)
                   ? reinterpret_cast<const char *>(node->ns->prefix)
                   : "";
    case Kind::Attribute:
        return (attr != nullptr && attr->ns != nullptr && attr->ns->prefix != nullptr)
                   ? reinterpret_cast<const char *>(attr->ns->prefix)
                   : "";
    default:
        return "";
    }
}

std::string NodeHandle::nodeName() const
{
    std::string p = prefix();
    std::string l = localName();
    if (p.empty())
    {
        return l;
    }
    return p + ":" + l;
}

std::string NodeHandle::stringValue() const
{
    switch (kind)
    {
    case Kind::Invalid:
        return "";
    case Kind::Namespace:
        return (ns != nullptr && ns->href != nullptr) ? reinterpret_cast<const char *>(ns->href) : "";
    case Kind::Attribute:
    {
        if (attr == nullptr)
        {
            return "";
        }
        xmlChar *val = xmlNodeListGetString(attr->doc, attr->children, 1);
        if (val == nullptr)
        {
            return "";
        }
        std::string res(reinterpret_cast<const char *>(val));
        xmlFree(val);
        return res;
    }
    case Kind::Document:
    case Kind::Element:
    case Kind::Text:
    case Kind::Comment:
    case Kind::ProcessingInstruction:
    {
        if (node == nullptr)
        {
            return "";
        }
        xmlChar *val = xmlNodeGetContent(node);
        if (val == nullptr)
        {
            return "";
        }
        std::string res(reinterpret_cast<const char *>(val));
        xmlFree(val);
        return res;
    }
    }
    return "";
}

xmlDocPtr NodeHandle::ownerDocument() const noexcept
{
    if (kind == Kind::Attribute && attr != nullptr)
    {
        return attr->doc;
    }
    if (node != nullptr)
    {
        if (node->type == XML_DOCUMENT_NODE || node->type == XML_HTML_DOCUMENT_NODE)
        {
            return reinterpret_cast<xmlDocPtr>(node);
        }
        return node->doc;
    }
    return nullptr;
}

NodeHandle NodeHandle::parent() const noexcept
{
    switch (kind)
    {
    case Kind::Attribute:
        return (attr != nullptr && attr->parent != nullptr) ? fromNode(attr->parent) : NodeHandle{};
    case Kind::Namespace:
        return (node != nullptr) ? fromNode(node) : NodeHandle{};
    case Kind::Element:
    case Kind::Text:
    case Kind::Comment:
    case Kind::ProcessingInstruction:
        return (node != nullptr && node->parent != nullptr) ? fromNode(node->parent) : NodeHandle{};
    default:
        return {};
    }
}

bool NodeHandle::operator==(const NodeHandle &other) const noexcept
{
    if (kind != other.kind)
    {
        return false;
    }
    switch (kind)
    {
    case Kind::Invalid:
        return true;
    case Kind::Attribute:
        return attr == other.attr;
    case Kind::Namespace:
    {
        if (node != other.node)
        {
            return false;
        }
        if (ns == other.ns)
        {
            return true;
        }
        if (ns == nullptr || other.ns == nullptr)
        {
            return false;
        }
        const char *p1 = ns->prefix ? reinterpret_cast<const char *>(ns->prefix) : "";
        const char *p2 = other.ns->prefix ? reinterpret_cast<const char *>(other.ns->prefix) : "";
        return std::strcmp(p1, p2) == 0;
    }
    default:
        return node == other.node;
    }
}

// ============================================================================
// XdmItem, XdmValue, XdmArray, XdmMap, XdmFunction
// ============================================================================

const XdmAtomicValue &XdmItem::asAtomic() const
{
    if (!isAtomic())
    {
        throw lxml2::XPathTypeException("Expected atomic value");
    }
    return std::get<XdmAtomicValue>(value_);
}

const NodeHandle &XdmItem::asNode() const
{
    if (!isNode())
    {
        throw lxml2::XPathTypeException("Expected node");
    }
    return std::get<NodeHandle>(value_);
}

const std::shared_ptr<const XdmArray> &XdmItem::asArray() const
{
    if (!isArray())
    {
        throw lxml2::XPathTypeException("Expected array");
    }
    return std::get<std::shared_ptr<const XdmArray>>(value_);
}

const std::shared_ptr<const XdmMap> &XdmItem::asMap() const
{
    if (!isMap())
    {
        throw lxml2::XPathTypeException("Expected map");
    }
    return std::get<std::shared_ptr<const XdmMap>>(value_);
}

const std::shared_ptr<const XdmFunction> &XdmItem::asFunction() const
{
    if (!isFunction())
    {
        throw lxml2::XPathTypeException("Expected function item");
    }
    return std::get<std::shared_ptr<const XdmFunction>>(value_);
}

std::string XdmItem::stringValue() const
{
    if (isAtomic())
    {
        return asAtomic().asString();
    }
    if (isNode())
    {
        return asNode().stringValue();
    }
    throw lxml2::XPathTypeException("Cannot convert map, array, or function item to string", "FOTY0014");
}

bool XdmValue::effectiveBooleanValue() const
{
    if (items_.empty())
    {
        return false;
    }
    if (items_[0].isNode())
    {
        return true;
    }
    if (items_.size() > 1)
    {
        throw lxml2::XPathTypeException("Effective boolean value is not defined for a sequence of two or more items starting with an atomic value", "FORG0006");
    }
    if (items_[0].isAtomic())
    {
        return items_[0].asAtomic().asBoolean();
    }
    throw lxml2::XPathTypeException("Effective boolean value is not defined for maps, arrays, or functions", "FORG0006");
}

std::vector<XdmAtomicValue> XdmValue::atomize() const
{
    std::vector<XdmAtomicValue> out;
    out.reserve(items_.size());
    for (const auto &item : items_)
    {
        if (item.isAtomic())
        {
            out.push_back(item.asAtomic());
        }
        else if (item.isNode())
        {
            out.push_back(XdmAtomicValue::untyped(item.asNode().stringValue()));
        }
        else if (item.isArray())
        {
            for (const auto &member : item.asArray()->members())
            {
                auto sub = member.atomize();
                out.insert(out.end(), sub.begin(), sub.end());
            }
        }
        else
        {
            throw lxml2::XPathTypeException("Cannot atomize map or function item", "FOTY0013");
        }
    }
    return out;
}

std::string XdmValue::stringValue() const
{
    if (items_.empty())
    {
        return "";
    }
    if (items_.size() > 1)
    {
        throw lxml2::XPathTypeException("A sequence of more than one item is not allowed as string value");
    }
    return items_[0].stringValue();
}

QueryResult XdmValue::toQueryResult() const
{
    QueryResult::NodeList list;
    list.reserve(items_.size());
    for (const auto &item : items_)
    {
        if (!item.isNode())
        {
            throw lxml2::XPathTypeException("FindXPath requires element nodes, but expression returned a non-node item");
        }
        const NodeHandle &nh = item.asNode();
        if (!nh.isElement())
        {
            throw lxml2::XPathTypeException("FindXPath requires element nodes, but expression returned a non-element node");
        }
        list.push_back(nh.node);
    }
    return QueryResult(list);
}

const XdmValue &XdmArray::get(std::size_t oneBasedIndex) const
{
    if (oneBasedIndex == 0 || oneBasedIndex > members_.size())
    {
        throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    }
    return members_[oneBasedIndex - 1];
}

XdmMap::XdmMap(std::vector<Entry> entries)
{
    for (auto &entry : entries)
    {
        bool replaced = false;
        for (auto &existing : entries_)
        {
            if (existing.first.sameKey(entry.first))
            {
                existing.second = std::move(entry.second);
                replaced = true;
                break;
            }
        }
        if (!replaced)
        {
            entries_.push_back(std::move(entry));
        }
    }
}

bool XdmMap::contains(const XdmAtomicValue &key) const
{
    for (const auto &e : entries_)
    {
        if (e.first.sameKey(key))
        {
            return true;
        }
    }
    return false;
}

std::optional<XdmValue> XdmMap::get(const XdmAtomicValue &key) const
{
    for (const auto &e : entries_)
    {
        if (e.first.sameKey(key))
        {
            return e.second;
        }
    }
    return std::nullopt;
}

XdmValue XdmMap::keys() const
{
    std::vector<XdmItem> out;
    out.reserve(entries_.size());
    for (const auto &e : entries_)
    {
        out.emplace_back(e.first);
    }
    return XdmValue(std::move(out));
}

XdmValue XdmFunction::call(const std::vector<XdmValue> &args, XPathContext &ctx) const
{
    if (args.size() != arity_)
    {
        throw lxml2::XPathTypeException("Function arity mismatch", "XPTY0004");
    }
    return fn_(args, ctx);
}

} // namespace lxml2::xpath

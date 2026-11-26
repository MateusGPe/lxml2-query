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

} // namespace detail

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
    std::string_view s = trimAscii(sv);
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
    std::string_view s = trimAscii(sv);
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
    DecimalSciParts p = decomposeShortestDouble(d);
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


} // namespace lxml2::xpath

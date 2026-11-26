#include "xpath/XPathTypes.h"
#include "xpath/detail/XPathTypesInternal.h"
#include "QueryResult.h"
#include "Helpers.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <locale>
#include <sstream>

namespace lxml2::xpath
{
using namespace detail;
namespace {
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

} // namespace

namespace detail
{
double parseXsdDouble(std::string_view sv, const char *targetLabel)
{
    std::string_view s = trimAscii(sv);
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
} // namespace detail

namespace
{
float parseXsdFloat(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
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

struct SmallBigInt
{
    static constexpr std::size_t kMaxLimbs = 48;
    std::array<std::uint32_t, kMaxLimbs> limbs{};
    std::size_t len = 0;

    static SmallBigInt fromUint64(std::uint64_t v) noexcept
    {
        SmallBigInt r;
        if (v == 0)
        {
            return r;
        }
        r.limbs[0] = static_cast<std::uint32_t>(v & 0xFFFFFFFFu);
        const std::uint32_t hi = static_cast<std::uint32_t>(v >> 32);
        if (hi != 0)
        {
            r.limbs[1] = hi;
            r.len = 2;
        }
        else
        {
            r.len = 1;
        }
        return r;
    }

    void trim() noexcept
    {
        while (len > 0 && limbs[len - 1] == 0)
        {
            --len;
        }
    }

    void shiftLeft(unsigned bits) noexcept
    {
        if (len == 0 || bits == 0)
        {
            return;
        }
        const unsigned wordShift = bits / 32;
        const unsigned bitShift = bits % 32;
        if (bitShift == 0)
        {
            for (std::size_t i = len; i > 0; --i)
            {
                limbs[i - 1 + wordShift] = limbs[i - 1];
            }
            for (std::size_t i = 0; i < wordShift; ++i)
            {
                limbs[i] = 0;
            }
            len += wordShift;
        }
        else
        {
            std::uint32_t carry = 0;
            for (std::size_t i = 0; i < len; ++i)
            {
                const std::uint32_t cur = limbs[i];
                limbs[i] = (cur << bitShift) | carry;
                carry = cur >> (32 - bitShift);
            }
            if (carry != 0)
            {
                limbs[len] = carry;
                ++len;
            }
            if (wordShift > 0)
            {
                for (std::size_t i = len; i > 0; --i)
                {
                    limbs[i - 1 + wordShift] = limbs[i - 1];
                }
                for (std::size_t i = 0; i < wordShift; ++i)
                {
                    limbs[i] = 0;
                }
                len += wordShift;
            }
        }
    }

    void mulUint32(std::uint32_t m) noexcept
    {
        if (len == 0 || m == 0)
        {
            len = 0;
            return;
        }
        std::uint64_t carry = 0;
        for (std::size_t i = 0; i < len; ++i)
        {
            const std::uint64_t prod = static_cast<std::uint64_t>(limbs[i]) * m + carry;
            limbs[i] = static_cast<std::uint32_t>(prod & 0xFFFFFFFFu);
            carry = prod >> 32;
        }
        if (carry != 0)
        {
            limbs[len] = static_cast<std::uint32_t>(carry);
            ++len;
        }
    }

    void mulPow5(unsigned exp) noexcept
    {
        while (exp >= 13)
        {
            mulUint32(1220703125u); // 5^13
            exp -= 13;
        }
        if (exp > 0)
        {
            std::uint32_t p = 1;
            for (unsigned i = 0; i < exp; ++i)
            {
                p *= 5u;
            }
            mulUint32(p);
        }
    }

    void addAssign(const SmallBigInt &rhs) noexcept
    {
        const std::size_t maxLen = std::max(len, rhs.len);
        std::uint64_t carry = 0;
        for (std::size_t i = 0; i < maxLen; ++i)
        {
            const std::uint64_t a = (i < len) ? limbs[i] : 0;
            const std::uint64_t b = (i < rhs.len) ? rhs.limbs[i] : 0;
            const std::uint64_t sum = a + b + carry;
            limbs[i] = static_cast<std::uint32_t>(sum & 0xFFFFFFFFu);
            carry = sum >> 32;
        }
        len = maxLen;
        if (carry != 0)
        {
            limbs[len] = static_cast<std::uint32_t>(carry);
            ++len;
        }
    }

    void subAssign(const SmallBigInt &rhs) noexcept
    {
        std::int64_t borrow = 0;
        for (std::size_t i = 0; i < len; ++i)
        {
            const std::int64_t a = limbs[i];
            const std::int64_t b = (i < rhs.len) ? rhs.limbs[i] : 0;
            std::int64_t diff = a - b - borrow;
            if (diff < 0)
            {
                diff += (static_cast<std::int64_t>(1) << 32);
                borrow = 1;
            }
            else
            {
                borrow = 0;
            }
            limbs[i] = static_cast<std::uint32_t>(diff);
        }
        trim();
    }

    [[nodiscard]] int compare(const SmallBigInt &rhs) const noexcept
    {
        if (len != rhs.len)
        {
            return len < rhs.len ? -1 : 1;
        }
        for (std::size_t i = len; i > 0; --i)
        {
            if (limbs[i - 1] != rhs.limbs[i - 1])
            {
                return limbs[i - 1] < rhs.limbs[i - 1] ? -1 : 1;
            }
        }
        return 0;
    }

    [[nodiscard]] int compareSum(const SmallBigInt &addend, const SmallBigInt &rhs) const noexcept
    {
        SmallBigInt sum = *this;
        sum.addAssign(addend);
        return sum.compare(rhs);
    }

    std::uint32_t divModSmall(const SmallBigInt &divisor) noexcept
    {
        std::uint32_t q = 0;
        while (compare(divisor) >= 0)
        {
            subAssign(divisor);
            ++q;
        }
        return q;
    }
};

template <typename FloatT>
void decomposeShortestFloatDragon4(FloatT absV, DecimalSciParts &out)
{
    static_assert(std::is_same_v<FloatT, float> || std::is_same_v<FloatT, double>);
    int rawExp = 0;
    std::uint64_t rawMant = 0;
    constexpr int mantBits = std::is_same_v<FloatT, float> ? 23 : 52;
    constexpr int bias = std::is_same_v<FloatT, float> ? 127 : 1023;
    if constexpr (std::is_same_v<FloatT, float>)
    {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &absV, sizeof(bits));
        rawExp = static_cast<int>((bits >> 23) & 0xFFu);
        rawMant = bits & 0x7FFFFFu;
    }
    else
    {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &absV, sizeof(bits));
        rawExp = static_cast<int>((bits >> 52) & 0x7FFu);
        rawMant = bits & 0xFFFFFFFFFFFFFULL;
    }

    std::uint64_t m = rawMant;
    int e = 0;
    bool hasUnevenMargins = false;
    if (rawExp == 0)
    {
        if (rawMant == 0)
        {
            return;
        }
        e = 1 - bias - mantBits;
    }
    else
    {
        m |= (std::uint64_t{1} << mantBits);
        e = rawExp - bias - mantBits;
        hasUnevenMargins = (rawMant == 0 && rawExp > 1);
    }

    const bool acceptBounds = ((m & 1u) == 0);
    SmallBigInt r = SmallBigInt::fromUint64(m);
    SmallBigInt s = SmallBigInt::fromUint64(hasUnevenMargins ? 4u : 2u);
    SmallBigInt mMinus = SmallBigInt::fromUint64(1u);
    SmallBigInt mPlus = SmallBigInt::fromUint64(hasUnevenMargins ? 2u : 1u);
    r.shiftLeft(hasUnevenMargins ? 2u : 1u);

    if (e >= 0)
    {
        const unsigned ue = static_cast<unsigned>(e);
        r.shiftLeft(ue);
        mMinus.shiftLeft(ue);
        mPlus.shiftLeft(ue);
    }
    else
    {
        s.shiftLeft(static_cast<unsigned>(-e));
    }

    int k = static_cast<int>(std::ceil(std::log10(static_cast<double>(absV))));
    if (k > 0)
    {
        const unsigned uk = static_cast<unsigned>(k);
        s.mulPow5(uk);
        s.shiftLeft(uk);
    }
    else if (k < 0)
    {
        const unsigned uk = static_cast<unsigned>(-k);
        r.mulPow5(uk);
        r.shiftLeft(uk);
        mMinus.mulPow5(uk);
        mMinus.shiftLeft(uk);
        mPlus.mulPow5(uk);
        mPlus.shiftLeft(uk);
    }

    for (;;)
    {
        const int cmp = r.compareSum(mPlus, s);
        if (acceptBounds ? (cmp >= 0) : (cmp > 0))
        {
            s.mulUint32(10);
            ++k;
        }
        else
        {
            break;
        }
    }
    for (;;)
    {
        SmallBigInt rPlus = r;
        rPlus.addAssign(mPlus);
        rPlus.mulUint32(10);
        const int cmp = rPlus.compare(s);
        if (acceptBounds ? (cmp < 0) : (cmp <= 0))
        {
            r.mulUint32(10);
            mMinus.mulUint32(10);
            mPlus.mulUint32(10);
            --k;
        }
        else
        {
            break;
        }
    }

    out.exp10 = k - 1;
    for (;;)
    {
        r.mulUint32(10);
        mMinus.mulUint32(10);
        mPlus.mulUint32(10);
        const std::uint32_t digit = r.divModSmall(s);
        const int cmpLow = r.compare(mMinus);
        const bool low = acceptBounds ? (cmpLow <= 0) : (cmpLow < 0);
        const int cmpHigh = r.compareSum(mPlus, s);
        const bool high = acceptBounds ? (cmpHigh >= 0) : (cmpHigh > 0);
        if (!low && !high)
        {
            out.digits.push_back(static_cast<char>('0' + digit));
        }
        else if (low && !high)
        {
            out.digits.push_back(static_cast<char>('0' + digit));
            break;
        }
        else if (high && !low)
        {
            out.digits.push_back(static_cast<char>('0' + digit + 1));
            break;
        }
        else
        {
            SmallBigInt twoR = r;
            twoR.shiftLeft(1);
            const int cmpMid = twoR.compare(s);
            if (cmpMid < 0 || (cmpMid == 0 && (digit & 1u) == 0))
            {
                out.digits.push_back(static_cast<char>('0' + digit));
            }
            else
            {
                out.digits.push_back(static_cast<char>('0' + digit + 1));
            }
            break;
        }
    }
}

template <typename FloatT>
DecimalSciParts decomposeShortestFloat(FloatT v)
{
    DecimalSciParts out;
    out.negative = std::signbit(v);
    FloatT absV = out.negative ? -v : v;

    std::string repr;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L && !defined(LXML2_FORCE_DRAGON4)
    char buf[128];
    auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), absV);
    if (ec == std::errc{})
    {
        repr.assign(buf, static_cast<std::size_t>(ptr - buf));
    }
#endif
    if (repr.empty())
    {
        decomposeShortestFloatDragon4(absV, out);
        return out;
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

} // namespace

// Explicit non-template wrapper for XPathNumeric.cpp
namespace detail
{
DecimalSciParts decomposeShortestDouble(double v)
{
    return decomposeShortestFloat(v);
}
} // namespace detail

namespace
{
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
std::vector<uint8_t> decodeHexBinary(std::string_view sv)
{
    std::string_view s = trimAscii(sv);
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

} // namespace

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
            std::string_view ts = trimAscii(s);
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
            std::string_view ts = trimAscii(s);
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


} // namespace lxml2::xpath

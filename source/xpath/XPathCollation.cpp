#include "xpath/XPathCollation.h"
#include "Exceptions.h"
#include "Helpers.h"

#include <cstdlib>
#include <utf8proc.h>

namespace lxml2::xpath
{

namespace
{

constexpr std::string_view UCA_PREFIX = "http://www.w3.org/2013/collation/UCA";

std::string utf8CaseFold(std::string_view s)
{
    if (s.empty())
    {
        return {};
    }
    utf8proc_uint8_t *folded = nullptr;
    utf8proc_ssize_t len = utf8proc_map(
        reinterpret_cast<const utf8proc_uint8_t *>(s.data()),
        static_cast<utf8proc_ssize_t>(s.size()),
        &folded,
        static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_CASEFOLD));
    if (len < 0 || folded == nullptr)
    {
        std::free(folded);
        return std::string(s);
    }
    std::string out(reinterpret_cast<const char *>(folded), static_cast<std::size_t>(len));
    std::free(folded);
    return out;
}

bool asciiEqualCaseInsensitive(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (asciiToLower(a[i]) != asciiToLower(b[i])) return false;
    }
    return true;
}

} // namespace

XPathCollation XPathCollation::fromUri(std::string_view uri)
{
    if (uri.empty() || uri == CODEPOINT_URI)
    {
        return XPathCollation(Kind::Codepoint, std::string(CODEPOINT_URI));
    }
    if (uri == HTML_ASCII_CI_URI)
    {
        return XPathCollation(Kind::HtmlAsciiCaseInsensitive, std::string(HTML_ASCII_CI_URI));
    }
    if (uri == UNICODE_CASEFOLD_URI)
    {
        return XPathCollation(Kind::UnicodeCaseFold, std::string(UNICODE_CASEFOLD_URI));
    }
    if (uri.rfind(UCA_PREFIX, 0) == 0)
    {
        if (uri.find("fallback=yes") != std::string_view::npos)
        {
            return XPathCollation(Kind::Codepoint, std::string(CODEPOINT_URI));
        }
        throw lxml2::XPathException("Unsupported UCA collation URI without fallback=yes: " + std::string(uri), "FOCH0002");
    }
    throw lxml2::XPathException("Unknown collation URI: " + std::string(uri), "FOCH0002");
}

std::string XPathCollation::collationKey(std::string_view str) const
{
    switch (kind_)
    {
    case Kind::Codepoint:
        return std::string(str);
    case Kind::HtmlAsciiCaseInsensitive:
        return toLower(str);
    case Kind::UnicodeCaseFold:
        return utf8CaseFold(str);
    }
    return std::string(str);
}

int XPathCollation::compare(std::string_view a, std::string_view b) const
{
    std::string ka = collationKey(a);
    std::string kb = collationKey(b);
    if (ka < kb) return -1;
    if (ka > kb) return 1;
    return 0;
}

bool XPathCollation::contains(std::string_view haystack, std::string_view needle) const
{
    if (needle.empty()) return true;
    switch (kind_)
    {
    case Kind::Codepoint:
        return haystack.find(needle) != std::string_view::npos;
    case Kind::HtmlAsciiCaseInsensitive:
        return toLower(haystack).find(toLower(needle)) != std::string::npos;
    case Kind::UnicodeCaseFold:
        return utf8CaseFold(haystack).find(utf8CaseFold(needle)) != std::string::npos;
    }
    return false;
}

bool XPathCollation::startsWith(std::string_view str, std::string_view prefix) const
{
    if (prefix.empty()) return true;
    switch (kind_)
    {
    case Kind::Codepoint:
        return str.size() >= prefix.size() && str.substr(0, prefix.size()) == prefix;
    case Kind::HtmlAsciiCaseInsensitive:
        return str.size() >= prefix.size() && asciiEqualCaseInsensitive(str.substr(0, prefix.size()), prefix);
    case Kind::UnicodeCaseFold:
    {
        std::string ks = utf8CaseFold(str);
        std::string kp = utf8CaseFold(prefix);
        return ks.size() >= kp.size() && ks.compare(0, kp.size(), kp) == 0;
    }
    }
    return false;
}

bool XPathCollation::endsWith(std::string_view str, std::string_view suffix) const
{
    if (suffix.empty()) return true;
    switch (kind_)
    {
    case Kind::Codepoint:
        return str.size() >= suffix.size() && str.substr(str.size() - suffix.size()) == suffix;
    case Kind::HtmlAsciiCaseInsensitive:
        return str.size() >= suffix.size() &&
               asciiEqualCaseInsensitive(str.substr(str.size() - suffix.size()), suffix);
    case Kind::UnicodeCaseFold:
    {
        std::string ks = utf8CaseFold(str);
        std::string kp = utf8CaseFold(suffix);
        return ks.size() >= kp.size() && ks.compare(ks.size() - kp.size(), kp.size(), kp) == 0;
    }
    }
    return false;
}

std::string XPathCollation::substringBefore(std::string_view str, std::string_view sep) const
{
    if (sep.empty()) return {};
    if (kind_ == Kind::Codepoint)
    {
        auto pos = str.find(sep);
        return pos == std::string_view::npos ? std::string{} : std::string(str.substr(0, pos));
    }
    if (kind_ == Kind::HtmlAsciiCaseInsensitive)
    {
        std::string lowS = toLower(str);
        std::string lowSep = toLower(sep);
        auto pos = lowS.find(lowSep);
        return pos == std::string::npos ? std::string{} : std::string(str.substr(0, pos));
    }
    // UnicodeCaseFold: scan UTF-8 codepoint boundaries
    std::string foldedSep = utf8CaseFold(sep);
    for (std::size_t i = 0; i < str.size();)
    {
        for (std::size_t j = i + 1; j <= str.size(); ++j)
        {
            if ((j == str.size() || (static_cast<unsigned char>(str[j]) & 0xC0) != 0x80) &&
                utf8CaseFold(str.substr(i, j - i)) == foldedSep)
            {
                return std::string(str.substr(0, i));
            }
        }
        ++i;
        while (i < str.size() && (static_cast<unsigned char>(str[i]) & 0xC0) == 0x80) ++i;
    }
    return {};
}

std::string XPathCollation::substringAfter(std::string_view str, std::string_view sep) const
{
    if (sep.empty()) return std::string(str);
    if (kind_ == Kind::Codepoint)
    {
        auto pos = str.find(sep);
        return pos == std::string_view::npos ? std::string{} : std::string(str.substr(pos + sep.size()));
    }
    if (kind_ == Kind::HtmlAsciiCaseInsensitive)
    {
        std::string lowS = toLower(str);
        std::string lowSep = toLower(sep);
        auto pos = lowS.find(lowSep);
        return pos == std::string::npos ? std::string{} : std::string(str.substr(pos + sep.size()));
    }
    std::string foldedSep = utf8CaseFold(sep);
    for (std::size_t i = 0; i < str.size();)
    {
        for (std::size_t j = i + 1; j <= str.size(); ++j)
        {
            if ((j == str.size() || (static_cast<unsigned char>(str[j]) & 0xC0) != 0x80) &&
                utf8CaseFold(str.substr(i, j - i)) == foldedSep)
            {
                return std::string(str.substr(j));
            }
        }
        ++i;
        while (i < str.size() && (static_cast<unsigned char>(str[i]) & 0xC0) == 0x80) ++i;
    }
    return {};
}

} // namespace lxml2::xpath

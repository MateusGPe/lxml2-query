#pragma once

#include "Platform.h"
#include "Exceptions.h"
#include <string>
#include <string_view>
#include <functional>
#include <locale>
#include <optional>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <utility>
#include <vector>

#include <cstring>
#include <libxml/tree.h>
#include <libxml/HTMLparser.h>

[[nodiscard]] constexpr char asciiToLower(char c) noexcept
{
    auto uc = static_cast<unsigned char>(c);
    return (uc >= 'A' && uc <= 'Z') ? static_cast<char>(uc + ('a' - 'A')) : c;
}

[[nodiscard]] constexpr char asciiToUpper(char c) noexcept
{
    auto uc = static_cast<unsigned char>(c);
    return (uc >= 'a' && uc <= 'z') ? static_cast<char>(uc - ('a' - 'A')) : c;
}

[[nodiscard]] constexpr bool isAsciiSpace(char c) noexcept
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

[[nodiscard]] constexpr bool isAsciiAlpha(char c) noexcept
{
    auto uc = static_cast<unsigned char>(c);
    return (uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z');
}

[[nodiscard]] constexpr bool isAsciiDigit(char c) noexcept
{
    auto uc = static_cast<unsigned char>(c);
    return uc >= '0' && uc <= '9';
}

[[nodiscard]] constexpr bool isAsciiAlnum(char c) noexcept
{
    return isAsciiAlpha(c) || isAsciiDigit(c);
}

[[nodiscard]] inline std::string_view trimAscii(std::string_view sv) noexcept
{
    while (!sv.empty() && isAsciiSpace(sv.front()))
    {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && isAsciiSpace(sv.back()))
    {
        sv.remove_suffix(1);
    }
    return sv;
}

[[nodiscard]] inline bool asciiEqualCaseInsensitive(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (asciiToLower(a[i]) != asciiToLower(b[i]))
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline std::string toLower(std::string_view s)
{
    std::string result(s);
    std::transform(result.begin(), result.end(), result.begin(), [](char c) -> char
                   { return asciiToLower(c); });
    return result;
}

[[nodiscard]] inline std::string toUpper(std::string_view s)
{
    std::string result(s);
    std::transform(result.begin(), result.end(), result.begin(), [](char c) -> char
                   { return asciiToUpper(c); });
    return result;
}

[[nodiscard]] inline std::string normalizeHtmlText(std::string_view text)
{
    if (text.empty())
    {
        return "";
    }

    std::size_t lastNonSpace = text.find_last_not_of(" \t\n\r\f\v");
    if (lastNonSpace == std::string_view::npos)
    {
        return "";
    }

    auto end = text.begin() + lastNonSpace + 1;
    auto it = text.begin();

    while (it != end && isAsciiSpace(*it))
    {
        ++it;
    }

    auto size = end - it;
    if (size < 1)
    {
        return "";
    }

    std::string normalized;
    normalized.reserve(static_cast<std::size_t>(size));
    bool inWhitespace = false;

    for (; it != end; ++it)
    {
        char c = *it;
        if (isAsciiSpace(c))
        {
            if (!inWhitespace)
            {
                normalized += ' ';
                inWhitespace = true;
            }
        }
        else
        {
            normalized += c;
            inWhitespace = false;
        }
    }

    return normalized;
}

[[nodiscard]] inline bool NodeIsEmpty(xmlNodePtr node)
{
    if (node == nullptr)
    {
        return true;
    }
    if (node->type != XML_ELEMENT_NODE)
    {
        return false;
    }
    for (xmlNodePtr child = node->children; child != nullptr; child = child->next)
    {
        if (child->type == XML_ELEMENT_NODE || (!xmlIsBlankNode(child) && child->type != XML_COMMENT_NODE))
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline std::string getLowerElementName(xmlNodePtr node)
{
    if (node == nullptr || node->name == nullptr)
    {
        return "";
    }
    std::string nodeName(reinterpret_cast<const char *>(node->name));
    std::transform(nodeName.begin(), nodeName.end(), nodeName.begin(), [](char c) -> char
                   { return asciiToLower(c); });
    return nodeName;
}

[[nodiscard]] inline bool IsEqualElement(xmlNodePtr node1, xmlNodePtr node2)
{
    if (!node1 || !node2 || node1->name == nullptr || node2->name == nullptr)
    {
        return false;
    }
    return asciiEqualCaseInsensitive(
        reinterpret_cast<const char *>(node1->name),
        reinterpret_cast<const char *>(node2->name));
}

[[nodiscard]] inline bool IsEqualElement(xmlNodePtr node1, std::string_view name)
{
    if (!node1 || node1->name == nullptr)
    {
        return false;
    }
    return asciiEqualCaseInsensitive(reinterpret_cast<const char *>(node1->name), name);
}

[[nodiscard]] inline bool NodeIsOnlyChild(xmlNodePtr node, bool ofType)
{
    if (node == nullptr || node->type != XML_ELEMENT_NODE)
    {
        return false;
    }

    xmlNodePtr parent = node->parent;
    if (parent == nullptr)
    {
        return true;
    }

    unsigned int count = 0;

    for (xmlNodePtr child = parent->children; child != nullptr; child = child->next)
    {
        if ((child->type != XML_ELEMENT_NODE) ||
            (ofType && !IsEqualElement(node, child)))
        {
            continue;
        }

        count++;

        if (count > 1)
        {
            return false;
        }
    }

    return true;
}

[[nodiscard]] inline std::pair<int, int> NodeSiblingsCount(xmlNodePtr node, bool ofType, bool last)
{
    if (node == nullptr || node->type != XML_ELEMENT_NODE)
    {
        return std::make_pair(0, 0);
    }

    xmlNodePtr parent = node->parent;
    if (parent == nullptr)
    {
        return std::make_pair(0, 0);
    }

    int npos = -1;
    int count = 0;

    for (xmlNodePtr child = parent->children; child != nullptr; child = child->next)
    {
        if (child->type != XML_ELEMENT_NODE)
        {
            continue;
        }
        if (ofType && !IsEqualElement(node, child))
        {
            continue;
        }

        count++;

        if (node == child)
        {
            npos = count;
            if (!last)
            {
                break;
            }
        }
    }
    return std::make_pair(count, npos);
}

[[nodiscard]] inline std::string GetPropNodeValue(xmlDocPtr doc, xmlNodePtr node)
{
    std::string value;
    if (node == nullptr)
    {
        return value;
    }

    xmlChar *txt = xmlNodeListGetString(doc, node, 1);
    if (txt != nullptr)
    {
        value.assign(reinterpret_cast<const char *>(txt));
        xmlFree(txt);
    }
    return value;
}

[[nodiscard]] inline std::optional<std::string> GetAttributeValue(xmlNodePtr node, std::string_view key)
{
    if (node == nullptr)
    {
        return std::nullopt;
    }

    std::string key_str(key);
    xmlChar *txt = xmlGetProp(node, reinterpret_cast<const xmlChar *>(key_str.c_str()));
    if (txt != nullptr)
    {
        std::string value(reinterpret_cast<const char *>(txt));
        xmlFree(txt);
        return value;
    }
    return std::nullopt;
}

[[nodiscard]] inline std::string NodeText(xmlNodePtr node)
{
    std::string text;
    if (node == nullptr || node->type != XML_ELEMENT_NODE)
    {
        return text;
    }
    xmlChar *content = xmlNodeGetContent(node);

    if (content != nullptr)
    {
        text.assign(reinterpret_cast<const char *>(content));
        xmlFree(content);
    }

    return text;
}

[[nodiscard]] inline std::string NodeOwnText(xmlNodePtr node)
{
    std::string text;
    if (node == nullptr)
    {
        return text;
    }

    for (xmlNodePtr child = node->children; child != nullptr; child = child->next)
    {
        if (child->type == XML_TEXT_NODE)
        {
            xmlChar *content = xmlNodeGetContent(child);
            if (content != nullptr)
            {
                text.append(reinterpret_cast<const char *>(content));
                xmlFree(content);
            }
        }
    }

    return text;
}

[[nodiscard]] inline bool isHtmlDocument(xmlDocPtr doc) noexcept
{
    return doc != nullptr && doc->type == XML_HTML_DOCUMENT_NODE;
}

[[nodiscard]] inline bool hasAttribute(xmlNodePtr node, std::string_view name) noexcept
{
    if (node == nullptr || node->type != XML_ELEMENT_NODE)
    {
        return false;
    }
    std::string key(name);
    return xmlHasProp(node, reinterpret_cast<const xmlChar *>(key.c_str())) != nullptr;
}

template <typename Fn>
inline void forEachAsciiToken(std::string_view text, Fn &&fn)
{
    std::size_t start = 0;
    std::size_t end = 0;

    while (end < text.length())
    {
        while (start < text.length() && isAsciiSpace(text[start]))
        {
            ++start;
        }

        end = start;

        while (end < text.length() && !isAsciiSpace(text[end]))
        {
            ++end;
        }

        if (end > start)
        {
            if (!fn(text.substr(start, end - start)))
            {
                return;
            }
        }
        start = end;
    }
}

[[nodiscard]] inline std::vector<std::string> splitAsciiWhitespace(std::string_view text)
{
    std::vector<std::string> tokens;
    forEachAsciiToken(text, [&tokens](std::string_view tok)
                      {
                          tokens.emplace_back(tok);
                          return true;
                      });
    return tokens;
}

[[nodiscard]] inline bool Includes(std::string_view text, std::string_view value)
{
    bool found = false;
    forEachAsciiToken(text, [&found, value](std::string_view tok)
                      {
                          if (tok == value)
                          {
                              found = true;
                              return false;
                          }
                          return true;
                      });
    return found;
}

namespace lxml2
{

/**
 * RAII recursion guard shared across CSS and XPath parsers.
 * Throws ParseException on overflow without leaving depth incremented.
 */
struct DepthGuard
{
    std::size_t &depth;

    DepthGuard(std::size_t &d, std::size_t maxDepth, const std::string &message, std::size_t offset = 0)
        : depth(d)
    {
        if (depth >= maxDepth)
        {
            throw ParseException(message, offset);
        }
        ++depth;
    }

    ~DepthGuard()
    {
        if (depth > 0)
        {
            --depth;
        }
    }

    DepthGuard(const DepthGuard &) = delete;
    DepthGuard &operator=(const DepthGuard &) = delete;
};

/**
 * RAII recursion guard for runtime XPath evaluation.
 * Throws XPathException (default code FOER0000) without leaving depth incremented.
 */
struct EvalDepthGuard
{
    std::size_t &depth;

    EvalDepthGuard(std::size_t &d, std::size_t maxDepth, const std::string &message, std::string code = "FOER0000")
        : depth(d)
    {
        if (depth >= maxDepth)
        {
            throw XPathException(message, std::move(code));
        }
        ++depth;
    }

    ~EvalDepthGuard()
    {
        if (depth > 0)
        {
            --depth;
        }
    }

    EvalDepthGuard(const EvalDepthGuard &) = delete;
    EvalDepthGuard &operator=(const EvalDepthGuard &) = delete;
};

/**
 * Strict RFC 3629 UTF-8 single-codepoint decoder.
 * Rejects overlong encodings, UTF-16 surrogates (U+D800..U+DFFF), codepoints > U+10FFFF,
 * and truncated/malformed continuation bytes. On failure returns false without advancing pos.
 */
[[nodiscard]] inline bool utf8DecodeOne(std::string_view s, std::size_t &pos, char32_t &cp) noexcept
{
    if (pos >= s.size())
    {
        return false;
    }
    const auto b0 = static_cast<unsigned char>(s[pos]);
    if (b0 <= 0x7Fu)
    {
        cp = static_cast<char32_t>(b0);
        ++pos;
        return true;
    }
    if (b0 >= 0xC2u && b0 <= 0xDFu)
    {
        if (pos + 1 >= s.size())
        {
            return false;
        }
        const auto b1 = static_cast<unsigned char>(s[pos + 1]);
        if (b1 < 0x80u || b1 > 0xBFu)
        {
            return false;
        }
        cp = (static_cast<char32_t>(b0 & 0x1Fu) << 6) | static_cast<char32_t>(b1 & 0x3Fu);
        pos += 2;
        return true;
    }
    if (b0 >= 0xE0u && b0 <= 0xEFu)
    {
        if (pos + 2 >= s.size())
        {
            return false;
        }
        const auto b1 = static_cast<unsigned char>(s[pos + 1]);
        const auto b2 = static_cast<unsigned char>(s[pos + 2]);
        if (b0 == 0xE0u)
        {
            if (b1 < 0xA0u || b1 > 0xBFu)
            {
                return false;
            }
        }
        else if (b0 == 0xEDu)
        {
            if (b1 < 0x80u || b1 > 0x9Fu)
            {
                return false;
            }
        }
        else if (b1 < 0x80u || b1 > 0xBFu)
        {
            return false;
        }
        if (b2 < 0x80u || b2 > 0xBFu)
        {
            return false;
        }
        cp = (static_cast<char32_t>(b0 & 0x0Fu) << 12) |
             (static_cast<char32_t>(b1 & 0x3Fu) << 6) |
             static_cast<char32_t>(b2 & 0x3Fu);
        pos += 3;
        return true;
    }
    if (b0 >= 0xF0u && b0 <= 0xF4u)
    {
        if (pos + 3 >= s.size())
        {
            return false;
        }
        const auto b1 = static_cast<unsigned char>(s[pos + 1]);
        const auto b2 = static_cast<unsigned char>(s[pos + 2]);
        const auto b3 = static_cast<unsigned char>(s[pos + 3]);
        if (b0 == 0xF0u)
        {
            if (b1 < 0x90u || b1 > 0xBFu)
            {
                return false;
            }
        }
        else if (b0 == 0xF4u)
        {
            if (b1 < 0x80u || b1 > 0x8Fu)
            {
                return false;
            }
        }
        else if (b1 < 0x80u || b1 > 0xBFu)
        {
            return false;
        }
        if (b2 < 0x80u || b2 > 0xBFu || b3 < 0x80u || b3 > 0xBFu)
        {
            return false;
        }
        cp = (static_cast<char32_t>(b0 & 0x07u) << 18) |
             (static_cast<char32_t>(b1 & 0x3Fu) << 12) |
             (static_cast<char32_t>(b2 & 0x3Fu) << 6) |
             static_cast<char32_t>(b3 & 0x3Fu);
        pos += 4;
        return true;
    }
    return false;
}

[[nodiscard]] inline bool utf8Valid(std::string_view s) noexcept
{
    std::size_t pos = 0;
    char32_t cp = 0;
    while (pos < s.size())
    {
        if (!utf8DecodeOne(s, pos, cp))
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline std::size_t utf8Length(std::string_view s) noexcept
{
    std::size_t pos = 0;
    std::size_t count = 0;
    char32_t cp = 0;
    while (pos < s.size())
    {
        if (!utf8DecodeOne(s, pos, cp))
        {
            ++pos;
        }
        ++count;
    }
    return count;
}

[[nodiscard]] inline std::vector<char32_t> utf8ToCodepoints(std::string_view s)
{
    std::vector<char32_t> out;
    out.reserve(s.size());
    std::size_t pos = 0;
    char32_t cp = 0;
    while (pos < s.size())
    {
        if (utf8DecodeOne(s, pos, cp))
        {
            out.push_back(cp);
        }
        else
        {
            out.push_back(0xFFFDu);
            ++pos;
        }
    }
    return out;
}

[[nodiscard]] inline std::string_view utf8Slice(
    std::string_view s,
    std::size_t startCp,
    std::size_t countCp = std::string_view::npos) noexcept
{
    std::size_t pos = 0;
    char32_t cp = 0;
    for (std::size_t i = 0; i < startCp && pos < s.size(); ++i)
    {
        if (!utf8DecodeOne(s, pos, cp))
        {
            ++pos;
        }
    }
    const std::size_t startByte = pos;
    if (countCp == std::string_view::npos)
    {
        return s.substr(startByte);
    }
    for (std::size_t i = 0; i < countCp && pos < s.size(); ++i)
    {
        if (!utf8DecodeOne(s, pos, cp))
        {
            ++pos;
        }
    }
    return s.substr(startByte, pos - startByte);
}

[[nodiscard]] inline std::string codepointToUtf8(char32_t cp)
{
    std::string out;
    if (cp <= 0x7Fu)
    {
        out.push_back(static_cast<char>(cp));
    }
    else if (cp <= 0x7FFu)
    {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
    else if (cp <= 0xFFFFu)
    {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
    else if (cp <= 0x10FFFFu)
    {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
    return out;
}

[[nodiscard]] constexpr bool isXmlChar(char32_t cp) noexcept
{
    return cp == 0x9u || cp == 0xAu || cp == 0xDu ||
           (cp >= 0x20u && cp <= 0xD7FFu) ||
           (cp >= 0xE000u && cp <= 0xFFFDu) ||
           (cp >= 0x10000u && cp <= 0x10FFFFu);
}

[[nodiscard]] constexpr bool isXmlNCNameStart(char32_t cp) noexcept
{
    return (cp >= U'A' && cp <= U'Z') ||
           cp == U'_' ||
           (cp >= U'a' && cp <= U'z') ||
           (cp >= 0xC0u && cp <= 0xD6u) ||
           (cp >= 0xD8u && cp <= 0xF6u) ||
           (cp >= 0xF8u && cp <= 0x2FFu) ||
           (cp >= 0x370u && cp <= 0x37Du) ||
           (cp >= 0x37Fu && cp <= 0x1FFFu) ||
           (cp >= 0x200Cu && cp <= 0x200Du) ||
           (cp >= 0x2070u && cp <= 0x218Fu) ||
           (cp >= 0x2C00u && cp <= 0x2FEFu) ||
           (cp >= 0x3001u && cp <= 0xD7FFu) ||
           (cp >= 0xF900u && cp <= 0xFDCFu) ||
           (cp >= 0xFDF0u && cp <= 0xFFFDu) ||
           (cp >= 0x10000u && cp <= 0xEFFFFu);
}

[[nodiscard]] constexpr bool isXmlNCNameChar(char32_t cp) noexcept
{
    return isXmlNCNameStart(cp) ||
           cp == U'-' ||
           cp == U'.' ||
           (cp >= U'0' && cp <= U'9') ||
           cp == 0xB7u ||
           (cp >= 0x0300u && cp <= 0x036Fu) ||
           (cp >= 0x203Fu && cp <= 0x2040u);
}

[[nodiscard]] constexpr bool isXmlNameStart(char32_t cp) noexcept
{
    return cp == U':' || isXmlNCNameStart(cp);
}

[[nodiscard]] constexpr bool isXmlNameChar(char32_t cp) noexcept
{
    return cp == U':' || isXmlNCNameChar(cp);
}

[[nodiscard]] inline bool isValidNCName(std::string_view s) noexcept
{
    if (s.empty())
    {
        return false;
    }
    std::size_t pos = 0;
    char32_t cp = 0;
    if (!utf8DecodeOne(s, pos, cp) || !isXmlNCNameStart(cp))
    {
        return false;
    }
    while (pos < s.size())
    {
        if (!utf8DecodeOne(s, pos, cp) || !isXmlNCNameChar(cp))
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline bool isValidXmlName(std::string_view s) noexcept
{
    if (s.empty())
    {
        return false;
    }
    std::size_t pos = 0;
    char32_t cp = 0;
    if (!utf8DecodeOne(s, pos, cp) || !isXmlNameStart(cp))
    {
        return false;
    }
    while (pos < s.size())
    {
        if (!utf8DecodeOne(s, pos, cp) || !isXmlNameChar(cp))
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline bool isValidQName(std::string_view s) noexcept
{
    if (s.empty())
    {
        return false;
    }
    std::size_t colon = s.find(':');
    if (colon == std::string_view::npos)
    {
        return isValidNCName(s);
    }
    return isValidNCName(s.substr(0, colon)) && isValidNCName(s.substr(colon + 1));
}

[[nodiscard]] inline bool isValidNMTOKEN(std::string_view s) noexcept
{
    if (s.empty())
    {
        return false;
    }
    std::size_t pos = 0;
    char32_t cp = 0;
    while (pos < s.size())
    {
        if (!utf8DecodeOne(s, pos, cp) || !isXmlNameChar(cp))
        {
            return false;
        }
    }
    return true;
}

[[nodiscard]] inline bool isValidPITarget(std::string_view s) noexcept
{
    if (s.size() == 3 &&
        asciiToLower(s[0]) == 'x' &&
        asciiToLower(s[1]) == 'm' &&
        asciiToLower(s[2]) == 'l')
    {
        return false;
    }
    return isValidNCName(s);
}

} // namespace lxml2

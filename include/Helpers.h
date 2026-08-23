#pragma once

#include "Platform.h"
#include <string>
#include <string_view>
#include <functional>
#include <locale>
#include <optional>
#include <algorithm>
#include <cctype>
#include <utility>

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

[[nodiscard]] static inline std::string toLower(std::string_view s)
{
    std::string result(s);
    std::transform(result.begin(), result.end(), result.begin(), [](char c) -> char
                   { return asciiToLower(c); });
    return result;
}

[[nodiscard]] static inline std::string toUpper(std::string_view s)
{
    std::string result(s);
    std::transform(result.begin(), result.end(), result.begin(), [](char c) -> char
                   { return asciiToUpper(c); });
    return result;
}

[[nodiscard]] static inline std::string normalizeHtmlText(std::string_view text)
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

[[nodiscard]] static inline bool NodeIsEmpty(xmlNodePtr node)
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

[[nodiscard]] static inline std::string getLowerElementName(xmlNodePtr node)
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

[[nodiscard]] static inline bool IsEqualElement(xmlNodePtr node1, xmlNodePtr node2)
{
    if (!node1 || !node2)
    {
        return false;
    }
    if (node1->name == nullptr || node2->name == nullptr)
    {
        return false;
    }
    return getLowerElementName(node1) == getLowerElementName(node2);
}

[[nodiscard]] static inline bool IsEqualElement(xmlNodePtr node1, std::string_view name)
{
    if (!node1 || node1->name == nullptr)
    {
        return false;
    }
    return toLower(normalizeHtmlText(reinterpret_cast<const char *>(node1->name))) == name;
}

[[nodiscard]] static inline bool NodeIsOnlyChild(xmlNodePtr node, bool ofType)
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

[[nodiscard]] static inline std::pair<int, int> NodeSiblingsCount(xmlNodePtr node, bool ofType, bool last)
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

[[nodiscard]] static inline std::string GetPropNodeValue(xmlDocPtr doc, xmlNodePtr node)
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

[[nodiscard]] static inline std::optional<std::string> GetAttributeValue(xmlNodePtr node, std::string_view key)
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

[[nodiscard]] static inline std::string NodeText(xmlNodePtr node)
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

[[nodiscard]] static inline std::string NodeOwnText(xmlNodePtr node)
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

[[nodiscard]] static inline bool Includes(std::string_view text, std::string_view value)
{
    std::size_t start = 0;
    std::size_t end = 0;

    while (end < text.length())
    {
        while (start < text.length() && isAsciiSpace(text[start]))
        {
            start++;
        }

        end = start;

        while (end < text.length() && !isAsciiSpace(text[end]))
        {
            end++;
        }

        if (end > start)
        {
            if (text.substr(start, end - start) == value)
            {
                return true;
            }
        }
        start = end;
    }
    return false;
}

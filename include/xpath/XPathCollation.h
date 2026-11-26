#pragma once

#include "Platform.h"

#include <string>
#include <string_view>

namespace lxml2::xpath
{

class LXQ_API XPathCollation
{
public:
    enum class Kind
    {
        Codepoint,
        HtmlAsciiCaseInsensitive,
        UnicodeCaseFold
    };

    static constexpr std::string_view CODEPOINT_URI =
        "http://www.w3.org/2005/xpath-functions/collation/codepoint";
    static constexpr std::string_view HTML_ASCII_CI_URI =
        "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive";
    static constexpr std::string_view UNICODE_CASEFOLD_URI =
        "http://www.w3.org/2010/09/qt-fots-catalog/collation/caseblind";

    XPathCollation() = default;
    explicit XPathCollation(Kind kind, std::string uri)
        : kind_(kind), uri_(std::move(uri)) {}

    [[nodiscard]] static XPathCollation fromUri(std::string_view uri);

    [[nodiscard]] Kind kind() const noexcept { return kind_; }
    [[nodiscard]] std::string_view uri() const noexcept { return uri_; }

    [[nodiscard]] int compare(std::string_view a, std::string_view b) const;
    [[nodiscard]] bool contains(std::string_view haystack, std::string_view needle) const;
    [[nodiscard]] bool startsWith(std::string_view str, std::string_view prefix) const;
    [[nodiscard]] bool endsWith(std::string_view str, std::string_view suffix) const;
    [[nodiscard]] std::string substringBefore(std::string_view str, std::string_view sep) const;
    [[nodiscard]] std::string substringAfter(std::string_view str, std::string_view sep) const;
    [[nodiscard]] std::string collationKey(std::string_view str) const;

private:
    Kind kind_{Kind::Codepoint};
    std::string uri_{CODEPOINT_URI};
};

} // namespace lxml2::xpath

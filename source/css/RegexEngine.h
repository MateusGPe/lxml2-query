#pragma once

#include <memory>
#include <string_view>

#ifdef LXQ_CSS_USE_RE2
namespace re2
{
class RE2;
}
#else
#include <regex>
#endif

namespace lxml2::css
{

inline constexpr std::size_t MAX_REGEX_LENGTH = 512;

#ifdef LXQ_CSS_USE_RE2
using CompiledRegex = std::unique_ptr<re2::RE2>;

/**
 * Compiles a CSS regex pattern using Google RE2.
 * Autodetects exclusive ECMAScript features and runs a preprocessor if present;
 * otherwise passes the pattern directly to RE2.
 */
CompiledRegex compileRegex(std::string_view pattern, bool icase);

/** Returns true if @p text partially matches @p regex. */
bool matchRegex(const re2::RE2 &regex, std::string_view text);

template <typename RegexHolder>
inline bool matchOptionalRegex(const RegexHolder &regex, std::string_view text)
{
    return regex ? matchRegex(*regex, text) : false;
}
#else
using CompiledRegex = std::regex;

/** Compiles a CSS regex pattern using std::regex (ECMAScript flavor). */
CompiledRegex compileRegex(std::string_view pattern, bool icase);

/** Returns true if @p text partially matches @p regex. */
bool matchRegex(const std::regex &regex, std::string_view text);

template <typename RegexHolder>
inline bool matchOptionalRegex(const RegexHolder &regex, std::string_view text)
{
    return regex.has_value() ? matchRegex(*regex, text) : false;
}
#endif

} // namespace lxml2::css

#include "RegexEngine.h"
#include "Exceptions.h"

#ifdef LXQ_CSS_USE_RE2
#include <re2/re2.h>
#include <cstdio>
#endif

namespace lxml2::css
{

#ifdef LXQ_CSS_USE_RE2
namespace
{

bool isHexDigit(char c) noexcept
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool isAsciiAlpha(char c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isIdentChar(char c) noexcept
{
    return isAsciiAlpha(c) || (c >= '0' && c <= '9') || c == '_';
}

bool hasExclusiveEcmascriptFeatures(std::string_view pattern)
{
    bool inCharClass = false;
    bool charClassStart = false;

    for (std::size_t i = 0; i < pattern.size(); ++i)
    {
        char c = pattern[i];
        if (c == '\\' && i + 1 < pattern.size())
        {
            char next = pattern[++i];
            if (next == 'u' || next == 'c')
            {
                return true;
            }
            if (!inCharClass && next >= '1' && next <= '9')
            {
                return true;
            }
            charClassStart = false;
            continue;
        }

        if (!inCharClass)
        {
            if (c == '[')
            {
                inCharClass = true;
                charClassStart = true;
                if (i + 1 < pattern.size() && pattern[i + 1] == ']')
                {
                    return true;
                }
                if (i + 2 < pattern.size() && pattern[i + 1] == '^' && pattern[i + 2] == ']')
                {
                    return true;
                }
                continue;
            }
            if (c == '(' && i + 2 < pattern.size() && pattern[i + 1] == '?')
            {
                char afterQ = pattern[i + 2];
                if (afterQ == '=' || afterQ == '!' || afterQ == '<')
                {
                    return true;
                }
            }
        }
        else
        {
            if (charClassStart && c == '^')
            {
                charClassStart = false;
                continue;
            }
            charClassStart = false;
            if (c == ']')
            {
                inCharClass = false;
            }
        }
    }

    return false;
}

std::string preprocessEcmascriptToRe2(std::string_view pattern)
{
    std::string out;
    out.reserve(pattern.size() + 16);

    bool inCharClass = false;
    bool charClassStart = false;

    for (std::size_t i = 0; i < pattern.size(); ++i)
    {
        char c = pattern[i];
        if (c == '\\' && i + 1 < pattern.size())
        {
            char next = pattern[++i];
            if (!inCharClass && next >= '1' && next <= '9')
            {
                throw lxml2::InvalidSelectorException(
                    std::string("Invalid regular expression '") + std::string(pattern) +
                    "': backreferences are not supported with RE2");
            }
            if (next == 'u')
            {
                // \u{X...}
                if (i + 1 < pattern.size() && pattern[i + 1] == '{')
                {
                    std::size_t closeBrace = pattern.find('}', i + 2);
                    if (closeBrace != std::string_view::npos && closeBrace > i + 2)
                    {
                        bool allHex = true;
                        for (std::size_t k = i + 2; k < closeBrace; ++k)
                        {
                            if (!isHexDigit(pattern[k]))
                            {
                                allHex = false;
                                break;
                            }
                        }
                        if (allHex)
                        {
                            out += "\\x{";
                            out.append(pattern.substr(i + 2, closeBrace - (i + 2)));
                            out.push_back('}');
                            i = closeBrace;
                            charClassStart = false;
                            continue;
                        }
                    }
                }
                // \uXXXX
                if (i + 4 < pattern.size() &&
                    isHexDigit(pattern[i + 1]) && isHexDigit(pattern[i + 2]) &&
                    isHexDigit(pattern[i + 3]) && isHexDigit(pattern[i + 4]))
                {
                    out += "\\x{";
                    out.append(pattern.substr(i + 1, 4));
                    out.push_back('}');
                    i += 4;
                    charClassStart = false;
                    continue;
                }
            }
            if (next == 'c' && i + 1 < pattern.size() && isAsciiAlpha(pattern[i + 1]))
            {
                char ctrl = static_cast<char>(pattern[++i] & 0x1F);
                char buf[5];
                std::snprintf(buf, sizeof(buf), "\\x%02X", static_cast<unsigned char>(ctrl));
                out += buf;
                charClassStart = false;
                continue;
            }

            out.push_back('\\');
            out.push_back(next);
            charClassStart = false;
            continue;
        }

        if (!inCharClass)
        {
            if (c == '[')
            {
                if (i + 1 < pattern.size() && pattern[i + 1] == ']')
                {
                    out += "[^\\s\\S]";
                    ++i;
                    continue;
                }
                if (i + 2 < pattern.size() && pattern[i + 1] == '^' && pattern[i + 2] == ']')
                {
                    out += "[\\s\\S]";
                    i += 2;
                    continue;
                }
                inCharClass = true;
                charClassStart = true;
                out.push_back(c);
                continue;
            }

            if (c == '(' && i + 2 < pattern.size() && pattern[i + 1] == '?')
            {
                char afterQ = pattern[i + 2];
                if (afterQ == '=' || afterQ == '!')
                {
                    throw lxml2::InvalidSelectorException(
                        std::string("Invalid regular expression '") + std::string(pattern) +
                        "': lookahead assertions are not supported with RE2");
                }
                if (afterQ == '<')
                {
                    if (i + 3 < pattern.size() && (pattern[i + 3] == '=' || pattern[i + 3] == '!'))
                    {
                        throw lxml2::InvalidSelectorException(
                            std::string("Invalid regular expression '") + std::string(pattern) +
                            "': lookbehind assertions are not supported with RE2");
                    }
                    // Named capturing group (?<name>...) -> (?P<name>...)
                    std::size_t gtPos = pattern.find('>', i + 3);
                    if (gtPos != std::string_view::npos && gtPos > i + 3)
                    {
                        bool validName = true;
                        for (std::size_t k = i + 3; k < gtPos; ++k)
                        {
                            if (!isIdentChar(pattern[k]))
                            {
                                validName = false;
                                break;
                            }
                        }
                        if (validName)
                        {
                            out += "(?P<";
                            out.append(pattern.substr(i + 3, gtPos - (i + 3) + 1));
                            i = gtPos;
                            continue;
                        }
                    }
                }
            }
            out.push_back(c);
        }
        else
        {
            if (charClassStart && c == '^')
            {
                charClassStart = false;
                out.push_back(c);
                continue;
            }
            charClassStart = false;
            if (c == ']')
            {
                inCharClass = false;
            }
            out.push_back(c);
        }
    }

    return out;
}

} // namespace

CompiledRegex compileRegex(std::string_view pattern, bool icase)
{
    if (pattern.length() > MAX_REGEX_LENGTH)
    {
        throw lxml2::InvalidSelectorException("Regex pattern exceeds maximum allowed length of 512 characters");
    }

    re2::RE2::Options opts;
    opts.set_log_errors(false);
    opts.set_case_sensitive(!icase);

    std::string preprocessed;
    re2::StringPiece sp(pattern.data(), pattern.size());
    if (hasExclusiveEcmascriptFeatures(pattern))
    {
        preprocessed = preprocessEcmascriptToRe2(pattern);
        sp = re2::StringPiece(preprocessed.data(), preprocessed.size());
    }

    auto re = std::make_unique<re2::RE2>(sp, opts);
    if (!re->ok())
    {
        throw lxml2::InvalidSelectorException(
            std::string("Invalid regular expression '") + std::string(pattern) + "': " + re->error());
    }
    return re;
}

bool matchRegex(const re2::RE2 &regex, std::string_view text)
{
    return re2::RE2::PartialMatch(re2::StringPiece(text.data(), text.size()), regex);
}

#else

CompiledRegex compileRegex(std::string_view pattern, bool icase)
{
    if (pattern.length() > MAX_REGEX_LENGTH)
    {
        throw lxml2::InvalidSelectorException("Regex pattern exceeds maximum allowed length of 512 characters");
    }
    try
    {
        auto flags = std::regex::ECMAScript;
        if (icase)
        {
            flags |= std::regex::icase;
        }
        return std::regex(std::string(pattern), flags);
    }
    catch (const std::regex_error &e)
    {
        throw lxml2::InvalidSelectorException(
            std::string("Invalid regular expression '") + std::string(pattern) + "': " + e.what());
    }
}

bool matchRegex(const std::regex &regex, std::string_view text)
{
    return std::regex_search(text.begin(), text.end(), regex);
}

#endif

} // namespace lxml2::css

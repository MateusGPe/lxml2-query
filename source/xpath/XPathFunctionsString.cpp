#include "xpath/detail/XPathFunctionsInternal.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <re2/re2.h>
#include <sstream>
#include <utf8proc.h>
#include <vector>

namespace lxml2::xpath::detail
{
// --- String & Unicode ---

XdmValue fnString(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    if (args.empty())
    {
        if (!ctx.contextItem().has_value()) throw lxml2::XPathException("Context item absent", "XPDY0002");
        return XdmValue::fromString(ctx.contextItem()->stringValue());
    }
    return XdmValue::fromString(args[0].stringValue());
}

XdmValue fnConcat(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string out;
    for (const auto &a : args) out += a.stringValue();
    return XdmValue::fromString(std::move(out));
}

XdmValue fnStringJoin(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string sep = (args.size() > 1) ? requireSingleString(args[1]) : "";
    auto atoms = args[0].atomize();
    std::string out;
    for (std::size_t i = 0; i < atoms.size(); ++i)
    {
        if (i > 0) out += sep;
        out += atoms[i].asString();
    }
    return XdmValue::fromString(std::move(out));
}

XdmValue fnNormalizeSpace(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    std::string s = args.empty() ? fnString({}, ctx).stringValue() : requireSingleString(args[0]);
    return XdmValue::fromString(normalizeHtmlText(s));
}

XdmValue fnUpperCase(const std::vector<XdmValue> &args, XPathContext &)
{
    return XdmValue::fromString(toUpper(requireSingleString(args[0])));
}

XdmValue fnLowerCase(const std::vector<XdmValue> &args, XPathContext &)
{
    return XdmValue::fromString(toLower(requireSingleString(args[0])));
}

XdmValue fnStringLength(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    std::string s = args.empty() ? fnString({}, ctx).stringValue() : requireSingleString(args[0]);
    return XdmValue::fromInteger(static_cast<int64_t>(utf8Length(s)));
}

XdmValue fnSubstring(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    if (s.empty()) return XdmValue::fromString("");
    double startD = roundHalfToPosInf(requireSingleAtom(args[1]).asDouble());
    if (std::isnan(startD)) return XdmValue::fromString("");

    std::size_t cpLen = utf8Length(s);
    double dCpLen = static_cast<double>(cpLen);

    double endD = std::numeric_limits<double>::infinity();
    if (args.size() > 2)
    {
        double lenD = roundHalfToPosInf(requireSingleAtom(args[2]).asDouble());
        if (std::isnan(lenD)) return XdmValue::fromString("");
        endD = startD + lenD;
        if (std::isnan(endD)) return XdmValue::fromString("");
    }

    // 1-based inclusive start, exclusive end
    double clampedStart = std::max(1.0, startD);
    double clampedEnd = std::min(dCpLen + 1.0, endD);
    if (clampedStart >= clampedEnd || clampedStart > dCpLen)
    {
        return XdmValue::fromString("");
    }
    std::size_t zeroStart = static_cast<std::size_t>(clampedStart - 1.0);
    std::size_t count = static_cast<std::size_t>(clampedEnd - clampedStart);
    return XdmValue::fromString(std::string(utf8Slice(s, zeroStart, count)));
}

XdmValue fnTranslate(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    std::string mapFrom = requireSingleString(args[1]);
    std::string mapTo = requireSingleString(args[2]);

    auto srcCps = utf8ToCodepoints(s);
    auto fromCps = utf8ToCodepoints(mapFrom);
    auto toCps = utf8ToCodepoints(mapTo);

    std::string out;
    out.reserve(s.size());
    for (char32_t cp : srcCps)
    {
        auto it = std::find(fromCps.begin(), fromCps.end(), cp);
        if (it == fromCps.end())
        {
            out += codepointToUtf8(cp);
        }
        else
        {
            auto idx = static_cast<std::size_t>(it - fromCps.begin());
            if (idx < toCps.size())
            {
                out += codepointToUtf8(toCps[idx]);
            }
        }
    }
    return XdmValue::fromString(std::move(out));
}

XdmValue fnNormalizeUnicode(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string s = requireSingleString(args[0]);
    std::string form = args.size() > 1 ? toUpper(normalizeHtmlText(requireSingleString(args[1]))) : "NFC";
    if (form.empty()) return XdmValue::fromString(std::move(s));

    int opts = 0;
    if (form == "NFC") opts = UTF8PROC_STABLE | UTF8PROC_COMPOSE;
    else if (form == "NFD") opts = UTF8PROC_STABLE | UTF8PROC_DECOMPOSE;
    else if (form == "NFKC") opts = UTF8PROC_STABLE | UTF8PROC_COMPOSE | UTF8PROC_COMPAT;
    else if (form == "NFKD") opts = UTF8PROC_STABLE | UTF8PROC_DECOMPOSE | UTF8PROC_COMPAT;
    else throw lxml2::XPathException("Unsupported normalization form: " + form, "FOCH0003");

    if (s.empty()) return XdmValue::fromString("");
    utf8proc_uint8_t *mapped = nullptr;
    utf8proc_ssize_t len = utf8proc_map(
        reinterpret_cast<const utf8proc_uint8_t *>(s.data()),
        static_cast<utf8proc_ssize_t>(s.size()),
        &mapped,
        static_cast<utf8proc_option_t>(opts));
    if (len < 0 || mapped == nullptr)
    {
        std::free(mapped);
        throw lxml2::XPathException("Unicode normalization failed", "FOCH0003");
    }
    std::string out(reinterpret_cast<const char *>(mapped), static_cast<std::size_t>(len));
    std::free(mapped);
    return XdmValue::fromString(std::move(out));
}

XdmValue fnCompare(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    if (args[0].empty() || args[1].empty()) return {};
    XPathCollation col = resolveCollation(args, 2, ctx);
    int cmp = col.compare(requireSingleString(args[0]), requireSingleString(args[1]));
    return XdmValue::fromInteger(cmp < 0 ? -1 : (cmp > 0 ? 1 : 0));
}

XdmValue fnContains(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 2, ctx);
    return XdmValue::fromBoolean(col.contains(requireSingleString(args[0]), requireSingleString(args[1])));
}

XdmValue fnStartsWith(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 2, ctx);
    return XdmValue::fromBoolean(col.startsWith(requireSingleString(args[0]), requireSingleString(args[1])));
}

XdmValue fnEndsWith(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 2, ctx);
    return XdmValue::fromBoolean(col.endsWith(requireSingleString(args[0]), requireSingleString(args[1])));
}

XdmValue fnSubstringBefore(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 2, ctx);
    return XdmValue::fromString(col.substringBefore(requireSingleString(args[0]), requireSingleString(args[1])));
}

XdmValue fnSubstringAfter(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 2, ctx);
    return XdmValue::fromString(col.substringAfter(requireSingleString(args[0]), requireSingleString(args[1])));
}

// --- Regex Engine (RE2) ---

static std::string expandCharClassContent(std::string_view spec)
{
    std::string chars;
    for (std::size_t i = 0; i < spec.size(); ++i)
    {
        if (spec[i] == '\\' && i + 1 < spec.size())
        {
            chars.push_back(spec[++i]);
        }
        else if (i + 2 < spec.size() && spec[i + 1] == '-')
        {
            unsigned char lo = static_cast<unsigned char>(spec[i]);
            unsigned char hi = static_cast<unsigned char>(spec[i + 2]);
            for (unsigned int c = lo; c <= hi; ++c) chars.push_back(static_cast<char>(c));
            i += 2;
        }
        else
        {
            chars.push_back(spec[i]);
        }
    }
    return chars;
}

static std::string translateXsdPatternToRe2(std::string_view pat, bool stripWs)
{
    std::string out;
    out.reserve(pat.size() * 2);
    int classDepth = 0;

    for (std::size_t i = 0; i < pat.size(); ++i)
    {
        char c = pat[i];
        if (stripWs && classDepth == 0 && isAsciiSpace(c))
        {
            continue;
        }
        if (c == '\\' && i + 1 < pat.size())
        {
            char next = pat[++i];
            if (next == 'i') out += (classDepth > 0) ? "_:A-Za-z" : "[_:A-Za-z]";
            else if (next == 'I') out += (classDepth > 0) ? "^_:A-Za-z" : "[^_:A-Za-z]";
            else if (next == 'c') out += (classDepth > 0) ? "-._:A-Za-z0-9" : "[-._:A-Za-z0-9]";
            else if (next == 'C') out += (classDepth > 0) ? "^-._:A-Za-z0-9" : "[^-._:A-Za-z0-9]";
            else if (next >= '1' && next <= '9' && classDepth == 0)
            {
                throw lxml2::XPathException("Backreferences are not supported in XPath RE2 patterns", "FORX0002");
            }
            else
            {
                out.push_back('\\');
                out.push_back(next);
            }
            continue;
        }
        if (c == '[')
        {
            // Check for XSD character class subtraction: [base-[sub]]
            if (classDepth == 0)
            {
                std::size_t closePos = std::string_view::npos;
                int d = 0;
                for (std::size_t j = i; j < pat.size(); ++j)
                {
                    if (pat[j] == '\\' && j + 1 < pat.size()) { ++j; continue; }
                    if (pat[j] == '[') ++d;
                    else if (pat[j] == ']') { --d; if (d == 0) { closePos = j; break; } }
                }
                if (closePos != std::string_view::npos)
                {
                    std::string_view fullClass = pat.substr(i + 1, closePos - i - 1);
                    auto subPos = fullClass.find("-[");
                    if (subPos != std::string_view::npos && fullClass.back() == ']')
                    {
                        std::string baseChars = expandCharClassContent(fullClass.substr(0, subPos));
                        std::string subChars = expandCharClassContent(fullClass.substr(subPos + 2, fullClass.size() - subPos - 3));
                        out.push_back('[');
                        for (char bc : baseChars)
                        {
                            if (subChars.find(bc) == std::string::npos)
                            {
                                if (bc == '\\' || bc == ']' || bc == '-' || bc == '^') out.push_back('\\');
                                out.push_back(bc);
                            }
                        }
                        out.push_back(']');
                        i = closePos;
                        continue;
                    }
                }
            }
            ++classDepth;
            out.push_back(c);
            continue;
        }
        if (c == ']' && classDepth > 0)
        {
            --classDepth;
            out.push_back(c);
            continue;
        }
        out.push_back(c);
    }
    return out;
}

static std::unique_ptr<re2::RE2> compileXPathRegex(std::string_view pattern, std::string_view flags)
{
    bool flagI = false, flagM = false, flagS = false, flagX = false, flagQ = false;
    for (char f : flags)
    {
        switch (f)
        {
        case 'i': flagI = true; break;
        case 'm': flagM = true; break;
        case 's': flagS = true; break;
        case 'x': flagX = true; break;
        case 'q': flagQ = true; break;
        default:
            throw lxml2::XPathException(std::string("Invalid regex flag '") + f + "'", "FORX0001");
        }
    }

    re2::RE2::Options opts;
    opts.set_log_errors(false);
    opts.set_case_sensitive(!flagI);
    opts.set_dot_nl(flagS);
    opts.set_one_line(!flagM);
    if (flagQ)
    {
        opts.set_literal(true);
    }

    std::string translated = flagQ ? std::string(pattern) : translateXsdPatternToRe2(pattern, flagX);
    if (flagM && !flagQ)
    {
        translated = "(?m)" + translated;
    }
    auto re = std::make_unique<re2::RE2>(translated, opts);
    if (!re->ok())
    {
        throw lxml2::XPathException("Invalid regex pattern: " + re->error(), "FORX0002");
    }
    return re;
}

static std::string translateXPathReplacement(std::string_view repl)
{
    std::string out;
    out.reserve(repl.size());
    for (std::size_t i = 0; i < repl.size(); ++i)
    {
        char c = repl[i];
        if (c == '\\')
        {
            if (i + 1 >= repl.size())
            {
                throw lxml2::XPathException("Trailing backslash in replacement string", "FORX0004");
            }
            char next = repl[++i];
            if (next != '\\' && next != '$')
            {
                throw lxml2::XPathException("Invalid escape in replacement string", "FORX0004");
            }
            out.push_back('\\');
            out.push_back(next);
        }
        else if (c == '$')
        {
            if (i + 1 >= repl.size() || !isAsciiDigit(repl[i + 1]))
            {
                throw lxml2::XPathException("Invalid '$' in replacement string", "FORX0004");
            }
            out.push_back('\\');
            out.push_back(repl[++i]);
        }
        else
        {
            out.push_back(c);
        }
    }
    return out;
}

XdmValue fnMatches(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string input = requireSingleString(args[0]);
    std::string pat = requireSingleString(args[1]);
    std::string flags = args.size() > 2 ? requireSingleString(args[2]) : "";
    auto re = compileXPathRegex(pat, flags);
    return XdmValue::fromBoolean(re2::RE2::PartialMatch(input, *re));
}

XdmValue fnReplace(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string input = requireSingleString(args[0]);
    std::string pat = requireSingleString(args[1]);
    std::string repl = requireSingleString(args[2]);
    std::string flags = args.size() > 3 ? requireSingleString(args[3]) : "";

    auto re = compileXPathRegex(pat, flags);
    if (re2::RE2::PartialMatch("", *re))
    {
        throw lxml2::XPathException("Pattern matches zero-length string in fn:replace", "FORX0003");
    }
    std::string re2Repl = translateXPathReplacement(repl);
    re2::RE2::GlobalReplace(&input, *re, re2Repl);
    return XdmValue::fromString(std::move(input));
}

XdmValue fnTokenize(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string input = requireSingleString(args[0]);
    if (args.size() == 1)
    {
        std::size_t start = 0;
        while (start < input.size() && isAsciiSpace(input[start])) ++start;
        std::size_t end = input.size();
        while (end > start && isAsciiSpace(input[end - 1])) --end;
        input = input.substr(start, end - start);
    }
    if (input.empty()) return {};
    std::string pat = args.size() > 1 ? requireSingleString(args[1]) : "\\s+";
    std::string flags = args.size() > 2 ? requireSingleString(args[2]) : "";

    auto re = compileXPathRegex(pat, flags);
    if (re2::RE2::PartialMatch("", *re))
    {
        throw lxml2::XPathException("Pattern matches zero-length string in fn:tokenize", "FORX0003");
    }

    std::vector<XdmItem> out;
    re2::StringPiece sp(input);
    re2::StringPiece match;
    std::size_t pos = 0;
    while (re->Match(sp, pos, sp.size(), re2::RE2::UNANCHORED, &match, 1))
    {
        std::size_t matchStart = static_cast<std::size_t>(match.data() - sp.data());
        out.emplace_back(XdmAtomicValue(input.substr(pos, matchStart - pos)));
        pos = matchStart + match.size();
    }
    out.emplace_back(XdmAtomicValue(input.substr(pos)));
    return XdmValue(std::move(out));
}


} // namespace lxml2::xpath::detail

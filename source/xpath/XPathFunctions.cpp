#include "xpath/XPathFunctions.h"
#include "xpath/XPathCollation.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathNodeAdapter.h"
#include "Helpers.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fast_float/fast_float.h>
#include <jsoncons/json.hpp>
#include <limits>
#include <memory>
#include <numeric>
#include <re2/re2.h>
#include <sstream>
#include <unordered_map>
#include <utf8proc.h>

namespace lxml2::xpath
{

namespace
{

// --- Common Argument Helpers ---

std::string requireSingleString(const XdmValue &v)
{
    if (v.empty()) return "";
    if (v.size() > 1) throw lxml2::XPathTypeException("Expected single string item", "XPTY0004");
    return v[0].stringValue();
}

XdmAtomicValue requireSingleAtom(const XdmValue &v)
{
    auto atoms = v.atomize();
    if (atoms.size() != 1) throw lxml2::XPathTypeException("Expected single atomic value", "XPTY0004");
    return atoms[0];
}

NodeHandle requireSingleNode(const XdmValue &v)
{
    if (v.size() != 1 || !v[0].isNode())
    {
        throw lxml2::XPathTypeException("Expected single node", "XPTY0004");
    }
    return v[0].asNode();
}

NodeHandle contextNodeOrThrow(XPathContext &ctx)
{
    if (!ctx.contextItem().has_value() || !ctx.contextItem()->isNode())
    {
        throw lxml2::XPathException("Context item is not a node", "XPDY0002");
    }
    return ctx.contextItem()->asNode();
}

std::shared_ptr<const XdmFunction> requireFunction(const XdmValue &v)
{
    if (v.size() != 1 || !v[0].isFunction())
    {
        throw lxml2::XPathTypeException("Expected function item", "XPTY0004");
    }
    return v[0].asFunction();
}

std::shared_ptr<const XdmMap> requireMap(const XdmValue &v)
{
    if (v.size() != 1 || !v[0].isMap()) throw lxml2::XPathTypeException("Expected map(*)", "XPTY0004");
    return v[0].asMap();
}

std::shared_ptr<const XdmArray> requireArray(const XdmValue &v)
{
    if (v.size() != 1 || !v[0].isArray()) throw lxml2::XPathTypeException("Expected array(*)", "XPTY0004");
    return v[0].asArray();
}

XPathCollation resolveCollation(const std::vector<XdmValue> &args, std::size_t idx, XPathContext &ctx)
{
    if (idx < args.size())
    {
        return XPathCollation::fromUri(requireSingleString(args[idx]));
    }
    return XPathCollation::fromUri(ctx.defaultCollation());
}

std::string encodeUtf8(char32_t cp)
{
    utf8proc_uint8_t buf[4];
    utf8proc_ssize_t n = utf8proc_encode_char(static_cast<utf8proc_int32_t>(cp), buf);
    if (n <= 0) return {};
    return std::string(reinterpret_cast<const char *>(buf), static_cast<std::size_t>(n));
}

double roundHalfToPosInf(double d) noexcept
{
    if (std::isnan(d) || std::isinf(d) || d == 0.0) return d;
    double r = std::floor(d + 0.5);
    if (r == 0.0 && std::signbit(d)) return -0.0;
    return r;
}

using BuiltinImpl = XdmValue (*)(const std::vector<XdmValue> &, XPathContext &);

// --- Node & Context ---

XdmValue fnPosition(const std::vector<XdmValue> &, XPathContext &ctx)
{
    if (!ctx.contextItem().has_value())
    {
        throw lxml2::XPathException("Context item is absent", "XPDY0002");
    }
    return XdmValue::fromInteger(static_cast<int64_t>(ctx.position()));
}

XdmValue fnLast(const std::vector<XdmValue> &, XPathContext &ctx)
{
    if (!ctx.contextItem().has_value())
    {
        throw lxml2::XPathException("Context item is absent", "XPDY0002");
    }
    return XdmValue::fromInteger(static_cast<int64_t>(ctx.size()));
}

XdmValue fnName(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    return XdmValue::fromString(n.isValid() ? n.nodeName() : "");
}

XdmValue fnLocalName(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    return XdmValue::fromString(n.isValid() ? n.localName() : "");
}

XdmValue fnNamespaceUri(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    return XdmValue::fromString(n.isValid() ? n.namespaceUri() : "");
}

XdmValue fnRoot(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    if (!n.isValid()) return {};
    xmlDocPtr doc = n.ownerDocument();
    return doc ? XdmValue::fromNode(NodeHandle::fromDoc(doc)) : XdmValue::fromNode(n);
}

XdmValue fnHasChildren(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    if (!n.isValid() || (n.kind != NodeHandle::Kind::Element && n.kind != NodeHandle::Kind::Document))
    {
        return XdmValue::fromBoolean(false);
    }
    return XdmValue::fromBoolean(n.node != nullptr && n.node->children != nullptr);
}

XdmValue fnGenerateId(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    NodeHandle n = args.empty() ? contextNodeOrThrow(ctx)
                                : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
    if (!n.isValid()) return XdmValue::fromString("");
    char buf[64];
    std::snprintf(buf, sizeof(buf), "id_%zx_%zx",
                  reinterpret_cast<std::uintptr_t>(n.node),
                  reinterpret_cast<std::uintptr_t>(n.ns));
    return XdmValue::fromString(buf);
}

// --- QName Functions ---

XdmValue fnQName(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string uri = requireSingleString(args[0]);
    std::string qname = requireSingleString(args[1]);
    std::string prefix;
    std::string local = qname;
    if (auto colon = qname.find(':'); colon != std::string::npos)
    {
        prefix = qname.substr(0, colon);
        local = qname.substr(colon + 1);
    }
    if (!isValidNCName(local) || (!prefix.empty() && !isValidNCName(prefix)))
    {
        throw lxml2::XPathException("Invalid QName lexical form: " + qname, "FOCA0002");
    }
    if (!prefix.empty() && uri.empty())
    {
        throw lxml2::XPathException("Prefixed QName requires non-empty namespace URI", "FOCA0002");
    }
    return XdmValue(XdmItem(XdmAtomicValue(QNameValue{std::move(prefix), std::move(uri), std::move(local)})));
}

XdmValue fnLocalNameFromQName(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    auto a = requireSingleAtom(args[0]);
    if (a.type() != AtomicType::QName) throw lxml2::XPathTypeException("Expected xs:QName", "XPTY0004");
    return XdmValue(XdmItem(XdmAtomicValue(a.asQName().local, AtomicType::NCName)));
}

XdmValue fnNamespaceUriFromQName(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    auto a = requireSingleAtom(args[0]);
    if (a.type() != AtomicType::QName) throw lxml2::XPathTypeException("Expected xs:QName", "XPTY0004");
    return XdmValue(XdmItem(XdmAtomicValue(a.asQName().uri, AtomicType::AnyURI)));
}

XdmValue fnPrefixFromQName(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    auto a = requireSingleAtom(args[0]);
    if (a.type() != AtomicType::QName) throw lxml2::XPathTypeException("Expected xs:QName", "XPTY0004");
    const auto &p = a.asQName().prefix;
    if (p.empty()) return {};
    return XdmValue(XdmItem(XdmAtomicValue(p, AtomicType::NCName)));
}

// --- Boolean ---

XdmValue fnTrue(const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromBoolean(true); }
XdmValue fnFalse(const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromBoolean(false); }
XdmValue fnNot(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(!args[0].effectiveBooleanValue()); }
XdmValue fnBoolean(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(args[0].effectiveBooleanValue()); }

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
            out += encodeUtf8(cp);
        }
        else
        {
            auto idx = static_cast<std::size_t>(it - fromCps.begin());
            if (idx < toCps.size())
            {
                out += encodeUtf8(toCps[idx]);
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

std::string expandCharClassContent(std::string_view spec)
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

std::string translateXsdPatternToRe2(std::string_view pat, bool stripWs)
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

std::unique_ptr<re2::RE2> compileXPathRegex(std::string_view pattern, std::string_view flags)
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

std::string translateXPathReplacement(std::string_view repl)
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

// --- JSON (jsoncons) ---

XdmValue fnParseJson(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    std::string input = requireSingleString(args[0]);

    std::string duplicates = "reject";
    bool hasEscape = false;
    bool escapeVal = false;
    bool hasFallback = false;
    if (args.size() > 1)
    {
        auto opts = requireMap(args[1]);
        if (auto dup = opts->get(XdmAtomicValue("duplicates")))
        {
            duplicates = requireSingleString(*dup);
            if (duplicates != "reject" && duplicates != "use-first" && duplicates != "use-last")
            {
                throw lxml2::XPathException("Invalid 'duplicates' option: " + duplicates, "FOJS0005");
            }
        }
        if (auto lib = opts->get(XdmAtomicValue("liberal")))
        {
            if (lib->size() != 1 || !lib->items()[0].isAtomic() || lib->items()[0].asAtomic().type() != AtomicType::Boolean)
            {
                throw lxml2::XPathException("Invalid 'liberal' option", "FOJS0005");
            }
        }
        if (auto esc = opts->get(XdmAtomicValue("escape")))
        {
            if (esc->size() != 1 || !esc->items()[0].isAtomic() || esc->items()[0].asAtomic().type() != AtomicType::Boolean)
            {
                throw lxml2::XPathException("Invalid 'escape' option", "FOJS0005");
            }
            hasEscape = true;
            escapeVal = esc->items()[0].asAtomic().asBoolean();
        }
        if (auto fb = opts->get(XdmAtomicValue("fallback")))
        {
            if (fb->size() != 1 || !fb->items()[0].isFunction())
            {
                throw lxml2::XPathException("Invalid 'fallback' option", "FOJS0005");
            }
            hasFallback = true;
        }
        if (hasEscape && escapeVal && hasFallback)
        {
            throw lxml2::XPathException("'escape' and 'fallback' options are mutually exclusive", "FOJS0005");
        }
    }

    try
    {
        struct XdmJsonBuilder : public jsoncons::default_json_visitor
        {
            enum class FrameKind { Object, Array };
            struct Frame
            {
                FrameKind kind;
                std::vector<XdmMap::Entry> entries;
                std::vector<XdmValue> members;
                std::string pendingKey;
            };
            std::string duplicates;
            std::vector<Frame> stack;
            XdmValue root;

            explicit XdmJsonBuilder(std::string dup) : duplicates(std::move(dup)) {}

            void emitValue(XdmValue v)
            {
                if (stack.empty())
                {
                    root = std::move(v);
                    return;
                }
                Frame &top = stack.back();
                if (top.kind == FrameKind::Array)
                {
                    top.members.push_back(std::move(v));
                }
                else
                {
                    XdmAtomicValue key(top.pendingKey);
                    auto it = std::find_if(top.entries.begin(), top.entries.end(), [&](const XdmMap::Entry &e) {
                        return e.first.sameKey(key);
                    });
                    if (it == top.entries.end())
                    {
                        top.entries.emplace_back(std::move(key), std::move(v));
                    }
                    else if (duplicates == "reject")
                    {
                        throw lxml2::XPathException("Duplicate JSON key: " + top.pendingKey, "FOJS0003");
                    }
                    else if (duplicates == "use-last")
                    {
                        it->second = std::move(v);
                    }
                }
            }

            bool visit_begin_object(jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                stack.push_back({FrameKind::Object, {}, {}, {}});
                return true;
            }
            bool visit_end_object(const jsoncons::ser_context &, std::error_code &) override
            {
                auto entries = std::move(stack.back().entries);
                stack.pop_back();
                emitValue(XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries)))));
                return true;
            }
            bool visit_begin_array(jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                stack.push_back({FrameKind::Array, {}, {}, {}});
                return true;
            }
            bool visit_end_array(const jsoncons::ser_context &, std::error_code &) override
            {
                auto members = std::move(stack.back().members);
                stack.pop_back();
                emitValue(XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members)))));
                return true;
            }
            bool visit_key(const std::string_view &name, const jsoncons::ser_context &, std::error_code &) override
            {
                if (!stack.empty()) stack.back().pendingKey = std::string(name);
                return true;
            }
            bool visit_null(jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue{});
                return true;
            }
            bool visit_bool(bool value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromBoolean(value));
                return true;
            }
            bool visit_string(const std::string_view &value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromString(std::string(value)));
                return true;
            }
            bool visit_int64(int64_t value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromDouble(static_cast<double>(value)));
                return true;
            }
            bool visit_uint64(uint64_t value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromDouble(static_cast<double>(value)));
                return true;
            }
            bool visit_double(double value, jsoncons::semantic_tag, const jsoncons::ser_context &, std::error_code &) override
            {
                emitValue(XdmValue::fromDouble(value));
                return true;
            }
        } builder(duplicates);

        jsoncons::json_string_reader reader(input, builder);
        reader.read();
        return builder.root;
    }
    catch (const lxml2::XPathException &)
    {
        throw;
    }
    catch (const std::exception &e)
    {
        throw lxml2::XPathException(std::string("Invalid JSON: ") + e.what(), "FOJS0001");
    }
}

jsoncons::ojson xmlNodeToJson(xmlNodePtr node)
{
    if (!node || node->type != XML_ELEMENT_NODE)
    {
        throw lxml2::XPathException("Expected element node in fn:xml-to-json", "FOJS0006");
    }
    std::string_view local(reinterpret_cast<const char *>(node->name));
    auto getText = [node]() -> std::string {
        xmlChar *c = xmlNodeGetContent(node);
        std::string s = c ? reinterpret_cast<const char *>(c) : "";
        if (c) xmlFree(c);
        return s;
    };

    if (local == "null") return jsoncons::ojson::null();
    if (local == "string") return jsoncons::ojson(getText());
    if (local == "boolean")
    {
        std::string t = normalizeHtmlText(getText());
        if (t == "true" || t == "1") return jsoncons::ojson(true);
        if (t == "false" || t == "0") return jsoncons::ojson(false);
        throw lxml2::XPathException("Invalid boolean in fn:xml-to-json: " + t, "FOJS0006");
    }
    if (local == "number")
    {
        std::string t = normalizeHtmlText(getText());
        int64_t iv = 0;
        auto [iptr, iec] = std::from_chars(t.data(), t.data() + t.size(), iv);
        if (iec == std::errc{} && iptr == t.data() + t.size())
        {
            return jsoncons::ojson(iv);
        }
        double d = 0.0;
        auto [ptr, ec] = fast_float::from_chars(t.data(), t.data() + t.size(), d);
        if (ec != std::errc{} || ptr != t.data() + t.size() || !std::isfinite(d))
        {
            throw lxml2::XPathException("Invalid number in fn:xml-to-json: " + t, "FOJS0006");
        }
        return jsoncons::ojson(d);
    }
    if (local == "array")
    {
        jsoncons::ojson arr = jsoncons::ojson::make_array();
        for (xmlNodePtr ch = node->children; ch != nullptr; ch = ch->next)
        {
            if (ch->type == XML_ELEMENT_NODE) arr.push_back(xmlNodeToJson(ch));
        }
        return arr;
    }
    if (local == "map")
    {
        jsoncons::ojson obj = jsoncons::ojson::object();
        for (xmlNodePtr ch = node->children; ch != nullptr; ch = ch->next)
        {
            if (ch->type == XML_ELEMENT_NODE)
            {
                xmlChar *k = xmlGetProp(ch, reinterpret_cast<const xmlChar *>("key"));
                if (!k) throw lxml2::XPathException("Missing @key in fn:xml-to-json map entry", "FOJS0006");
                std::string keyStr(reinterpret_cast<const char *>(k));
                xmlFree(k);
                obj.insert_or_assign(std::move(keyStr), xmlNodeToJson(ch));
            }
        }
        return obj;
    }
    throw lxml2::XPathException("Unexpected element in fn:xml-to-json: " + std::string(local), "FOJS0006");
}

XdmValue fnXmlToJson(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    bool indent = false;
    if (args.size() > 1)
    {
        auto opts = requireMap(args[1]);
        if (auto ind = opts->get(XdmAtomicValue("indent")))
        {
            if (ind->size() != 1 || !ind->items()[0].isAtomic() || ind->items()[0].asAtomic().type() != AtomicType::Boolean)
            {
                throw lxml2::XPathException("Invalid 'indent' option in fn:xml-to-json", "FOJS0005");
            }
            indent = ind->items()[0].asAtomic().asBoolean();
        }
    }
    NodeHandle n = requireSingleNode(args[0]);
    xmlNodePtr target = n.node;
    if (n.kind == NodeHandle::Kind::Document && target != nullptr)
    {
        target = xmlDocGetRootElement(reinterpret_cast<xmlDocPtr>(target));
    }
    jsoncons::ojson j = xmlNodeToJson(target);
    std::string out;
    j.dump(out, indent ? jsoncons::indenting::indent : jsoncons::indenting::no_indent);
    return XdmValue::fromString(std::move(out));
}

// --- Numeric, Math & Aggregate ---

XdmValue fnNumber(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XdmValue v = args.empty() ? fnString({}, ctx) : args[0];
    if (v.empty()) return XdmValue::fromDouble(std::numeric_limits<double>::quiet_NaN());
    try
    {
        return XdmValue::fromDouble(requireSingleAtom(v).asDouble());
    }
    catch (...)
    {
        return XdmValue::fromDouble(std::numeric_limits<double>::quiet_NaN());
    }
}

XdmValue fnAbs(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    auto a = requireSingleAtom(args[0]);
    if (a.type() == AtomicType::Integer) return XdmValue::fromInteger(std::abs(a.asInteger()));
    if (a.type() == AtomicType::Decimal) return XdmValue(XdmItem(XdmAtomicValue(std::abs(a.asDouble()), AtomicType::Decimal)));
    return XdmValue::fromDouble(std::abs(a.asDouble()));
}

XdmValue fnCeiling(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    return XdmValue::fromDouble(std::ceil(requireSingleAtom(args[0]).asDouble()));
}

XdmValue fnFloor(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    return XdmValue::fromDouble(std::floor(requireSingleAtom(args[0]).asDouble()));
}

XdmValue fnRound(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) return {};
    auto a = requireSingleAtom(args[0]);
    double d = a.asDouble();
    if (args.size() > 1)
    {
        int64_t prec = requireSingleAtom(args[1]).asInteger();
        double scale = std::pow(10.0, static_cast<double>(prec));
        double r = roundHalfToPosInf(d * scale) / scale;
        return XdmValue::fromDouble(r);
    }
    return XdmValue::fromDouble(roundHalfToPosInf(d));
}

XdmValue fnCount(const std::vector<XdmValue> &args, XPathContext &)
{
    return XdmValue::fromInteger(static_cast<int64_t>(args[0].size()));
}

XdmValue fnSum(const std::vector<XdmValue> &args, XPathContext &)
{
    auto atoms = args[0].atomize();
    if (atoms.empty()) return args.size() > 1 ? args[1] : XdmValue::fromInteger(0);

    bool allInt = true;
    bool allDecOrInt = true;
    for (const auto &a : atoms)
    {
        if (a.type() != AtomicType::Integer) allInt = false;
        if (a.type() != AtomicType::Integer && a.type() != AtomicType::Decimal) allDecOrInt = false;
    }

    if (allInt)
    {
        int64_t total = 0;
        for (const auto &a : atoms) total += a.asInteger();
        return XdmValue::fromInteger(total);
    }
    double total = 0.0;
    for (const auto &a : atoms) total += a.asDouble();
    if (allDecOrInt) return XdmValue(XdmItem(XdmAtomicValue(total, AtomicType::Decimal)));
    return XdmValue::fromDouble(total);
}

XdmValue fnAvg(const std::vector<XdmValue> &args, XPathContext &)
{
    auto atoms = args[0].atomize();
    if (atoms.empty()) return {};
    double total = 0.0;
    for (const auto &a : atoms) total += a.asDouble();
    return XdmValue::fromDouble(total / static_cast<double>(atoms.size()));
}

XdmValue fnMinMax(const std::vector<XdmValue> &args, XPathContext &ctx, bool isMax)
{
    auto atoms = args[0].atomize();
    if (atoms.empty()) return {};

    bool hasString = false;
    for (const auto &a : atoms)
    {
        if (a.type() == AtomicType::String || a.type() == AtomicType::AnyURI) { hasString = true; break; }
    }
    if (hasString)
    {
        XPathCollation col = resolveCollation(args, 1, ctx);
        std::string best = atoms[0].asString();
        for (std::size_t i = 1; i < atoms.size(); ++i)
        {
            std::string cur = atoms[i].asString();
            int c = col.compare(cur, best);
            if (isMax ? (c > 0) : (c < 0)) best = std::move(cur);
        }
        return XdmValue::fromString(std::move(best));
    }

    double best = atoms[0].asDouble();
    if (std::isnan(best)) return XdmValue::fromDouble(best);
    for (std::size_t i = 1; i < atoms.size(); ++i)
    {
        double cur = atoms[i].asDouble();
        if (std::isnan(cur)) return XdmValue::fromDouble(cur);
        if (isMax ? (cur > best) : (cur < best)) best = cur;
    }
    return XdmValue::fromDouble(best);
}

XdmValue fnMin(const std::vector<XdmValue> &args, XPathContext &ctx) { return fnMinMax(args, ctx, false); }
XdmValue fnMax(const std::vector<XdmValue> &args, XPathContext &ctx) { return fnMinMax(args, ctx, true); }

// --- math:* ---

XdmValue mathPi(const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromDouble(3.14159265358979323846); }
XdmValue mathExp(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::exp(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathExp10(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::pow(10.0, requireSingleAtom(a[0]).asDouble())); }
XdmValue mathLog(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::log(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathLog10(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::log10(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathSqrt(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::sqrt(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathSin(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::sin(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathCos(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::cos(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathTan(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::tan(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathAsin(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::asin(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathAcos(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::acos(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathAtan(const std::vector<XdmValue> &a, XPathContext &) { return a[0].empty() ? XdmValue{} : XdmValue::fromDouble(std::atan(requireSingleAtom(a[0]).asDouble())); }
XdmValue mathPow(const std::vector<XdmValue> &a, XPathContext &)
{
    if (a[0].empty()) return {};
    return XdmValue::fromDouble(std::pow(requireSingleAtom(a[0]).asDouble(), requireSingleAtom(a[1]).asDouble()));
}
XdmValue mathAtan2(const std::vector<XdmValue> &a, XPathContext &)
{
    return XdmValue::fromDouble(std::atan2(requireSingleAtom(a[0]).asDouble(), requireSingleAtom(a[1]).asDouble()));
}

// --- Sequence & Deep Equal ---

XdmValue fnEmpty(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(args[0].empty()); }
XdmValue fnExists(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(!args[0].empty()); }
XdmValue fnHead(const std::vector<XdmValue> &args, XPathContext &) { return args[0].empty() ? XdmValue{} : XdmValue(args[0][0]); }

XdmValue fnTail(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].size() <= 1) return {};
    return XdmValue(std::vector<XdmItem>(args[0].items().begin() + 1, args[0].items().end()));
}

XdmValue fnReverse(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmItem> out = args[0].items();
    std::reverse(out.begin(), out.end());
    return XdmValue(std::move(out));
}

XdmValue fnDistinctValues(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 1, ctx);
    auto atoms = args[0].atomize();
    std::vector<XdmItem> out;
    for (const auto &a : atoms)
    {
        bool seen = false;
        for (const auto &existing : out)
        {
            const auto &ea = existing.asAtomic();
            if (a.isStringLike() && ea.isStringLike() && col.kind() != XPathCollation::Kind::Codepoint)
            {
                if (col.compare(ea.asString(), a.asString()) == 0) { seen = true; break; }
            }
            else if (ea.sameKey(a))
            {
                seen = true;
                break;
            }
        }
        if (!seen) out.emplace_back(a);
    }
    return XdmValue(std::move(out));
}

XdmValue fnIndexOf(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 2, ctx);
    auto atoms = args[0].atomize();
    XdmAtomicValue target = requireSingleAtom(args[1]);
    std::vector<XdmItem> out;
    for (std::size_t i = 0; i < atoms.size(); ++i)
    {
        bool match = false;
        if (atoms[i].isStringLike() && target.isStringLike())
        {
            match = (col.compare(atoms[i].asString(), target.asString()) == 0);
        }
        else
        {
            match = atoms[i].sameKey(target);
        }
        if (match) out.emplace_back(XdmAtomicValue(static_cast<int64_t>(i + 1)));
    }
    return XdmValue(std::move(out));
}

bool deepEqualItems(const XdmItem &a, const XdmItem &b, const XPathCollation &col);

bool deepEqualValues(const XdmValue &a, const XdmValue &b, const XPathCollation &col)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (!deepEqualItems(a[i], b[i], col)) return false;
    }
    return true;
}

bool deepEqualItems(const XdmItem &a, const XdmItem &b, const XPathCollation &col)
{
    if (a.isAtomic() && b.isAtomic())
    {
        if (a.asAtomic().isStringLike() && b.asAtomic().isStringLike())
        {
            return col.compare(a.asAtomic().asString(), b.asAtomic().asString()) == 0;
        }
        return a.asAtomic().sameKey(b.asAtomic());
    }
    if (a.isArray() && b.isArray())
    {
        const auto &aa = a.asArray()->members();
        const auto &ba = b.asArray()->members();
        if (aa.size() != ba.size()) return false;
        for (std::size_t i = 0; i < aa.size(); ++i)
        {
            if (!deepEqualValues(aa[i], ba[i], col)) return false;
        }
        return true;
    }
    if (a.isMap() && b.isMap())
    {
        const auto &ma = a.asMap();
        const auto &mb = b.asMap();
        if (ma->size() != mb->size()) return false;
        for (const auto &[k, v] : ma->entries())
        {
            auto ov = mb->get(k);
            if (!ov.has_value() || !deepEqualValues(v, *ov, col)) return false;
        }
        return true;
    }
    if (a.isNode() && b.isNode())
    {
        return a.asNode().kind == b.asNode().kind &&
               a.asNode().nodeName() == b.asNode().nodeName() &&
               a.asNode().stringValue() == b.asNode().stringValue();
    }
    return false;
}

XdmValue fnDeepEqual(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = resolveCollation(args, 2, ctx);
    return XdmValue::fromBoolean(deepEqualValues(args[0], args[1], col));
}

XdmValue fnData(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XdmValue v = args.empty() ? XdmValue(*ctx.contextItem()) : args[0];
    auto atoms = v.atomize();
    std::vector<XdmItem> out;
    out.reserve(atoms.size());
    for (auto &a : atoms) out.emplace_back(std::move(a));
    return XdmValue(std::move(out));
}

XdmValue fnExactlyOne(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].size() != 1) throw lxml2::XPathTypeException("fn:exactly-one called with sequence of length != 1", "FORG0005");
    return args[0];
}

XdmValue fnZeroOrOne(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].size() > 1) throw lxml2::XPathTypeException("fn:zero-or-one called with sequence of length > 1", "FORG0003");
    return args[0];
}

XdmValue fnOneOrMore(const std::vector<XdmValue> &args, XPathContext &)
{
    if (args[0].empty()) throw lxml2::XPathTypeException("fn:one-or-more called with empty sequence", "FORG0004");
    return args[0];
}

XdmValue fnError(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string code = "FOER0000";
    if (!args.empty() && !args[0].empty() && args[0][0].isAtomic() && args[0][0].asAtomic().type() == AtomicType::QName)
    {
        code = args[0][0].asAtomic().asQName().local;
    }
    std::string msg = args.size() > 1 ? args[1].stringValue() : "XPath fn:error() raised";
    throw lxml2::XPathException(msg, code);
}

// --- Higher-Order Functions ---

XdmValue fnForEach(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = requireFunction(args[1]);
    XdmValue out;
    for (const auto &item : args[0].items()) out.append(fn->call({XdmValue(item)}, ctx));
    return out;
}

XdmValue fnFilter(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = requireFunction(args[1]);
    XdmValue out;
    for (const auto &item : args[0].items())
    {
        if (fn->call({XdmValue(item)}, ctx).effectiveBooleanValue()) out.append(item);
    }
    return out;
}

XdmValue fnFoldLeft(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = requireFunction(args[2]);
    XdmValue acc = args[1];
    for (const auto &item : args[0].items()) acc = fn->call({acc, XdmValue(item)}, ctx);
    return acc;
}

XdmValue fnFoldRight(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = requireFunction(args[2]);
    XdmValue acc = args[1];
    const auto &items = args[0].items();
    for (auto it = items.rbegin(); it != items.rend(); ++it)
    {
        acc = fn->call({XdmValue(*it), acc}, ctx);
    }
    return acc;
}

XdmValue fnForEachPair(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = requireFunction(args[2]);
    std::size_t n = std::min(args[0].size(), args[1].size());
    XdmValue out;
    for (std::size_t i = 0; i < n; ++i)
    {
        out.append(fn->call({XdmValue(args[0][i]), XdmValue(args[1][i])}, ctx));
    }
    return out;
}

XdmValue fnApply(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto fn = requireFunction(args[0]);
    auto arr = requireArray(args[1]);
    return fn->call(arr->members(), ctx);
}

int compareSortKeys(const std::vector<XdmAtomicValue> &ka, const std::vector<XdmAtomicValue> &kb, const XPathCollation &col)
{
    std::size_t n = std::min(ka.size(), kb.size());
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto &a = ka[i];
        const auto &b = kb[i];
        bool aNan = a.isNumeric() && std::isnan(a.asDouble());
        bool bNan = b.isNumeric() && std::isnan(b.asDouble());
        if (aNan && bNan) continue;
        if (aNan) return -1;
        if (bNan) return 1;
        if (a.isNumeric() && b.isNumeric())
        {
            double da = a.asDouble(), db = b.asDouble();
            if (da < db) return -1;
            if (da > db) return 1;
            continue;
        }
        int c = col.compare(a.asString(), b.asString());
        if (c != 0) return c;
    }
    if (ka.size() < kb.size()) return -1;
    if (ka.size() > kb.size()) return 1;
    return 0;
}

XdmValue fnSort(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    XPathCollation col = (args.size() > 1 && !args[1].empty())
                             ? XPathCollation::fromUri(requireSingleString(args[1]))
                             : XPathCollation::fromUri(ctx.defaultCollation());
    std::shared_ptr<const XdmFunction> keyFn = (args.size() > 2) ? requireFunction(args[2]) : nullptr;

    struct SortEntry
    {
        XdmItem item;
        std::vector<XdmAtomicValue> key;
    };
    std::vector<SortEntry> entries;
    entries.reserve(args[0].size());
    for (const auto &it : args[0].items())
    {
        XdmValue kv = keyFn ? keyFn->call({XdmValue(it)}, ctx) : XdmValue(it);
        entries.push_back({it, kv.atomize()});
    }
    std::stable_sort(entries.begin(), entries.end(), [&col](const SortEntry &a, const SortEntry &b) {
        return compareSortKeys(a.key, b.key, col) < 0;
    });
    std::vector<XdmItem> out;
    out.reserve(entries.size());
    for (auto &e : entries) out.push_back(std::move(e.item));
    return XdmValue(std::move(out));
}

// --- map:* ---

XdmValue mapSize(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromInteger(static_cast<int64_t>(requireMap(args[0])->size())); }
XdmValue mapKeys(const std::vector<XdmValue> &args, XPathContext &) { return requireMap(args[0])->keys(); }
XdmValue mapContains(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromBoolean(requireMap(args[0])->contains(requireSingleAtom(args[1]))); }
XdmValue mapGet(const std::vector<XdmValue> &args, XPathContext &) { return requireMap(args[0])->get(requireSingleAtom(args[1])).value_or(XdmValue{}); }

XdmValue mapEntry(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmMap::Entry> entries;
    entries.emplace_back(requireSingleAtom(args[0]), args[1]);
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue mapPut(const std::vector<XdmValue> &args, XPathContext &)
{
    auto m = requireMap(args[0]);
    XdmAtomicValue key = requireSingleAtom(args[1]);
    std::vector<XdmMap::Entry> entries;
    for (const auto &e : m->entries())
    {
        if (!e.first.sameKey(key)) entries.push_back(e);
    }
    entries.emplace_back(std::move(key), args[2]);
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue mapRemove(const std::vector<XdmValue> &args, XPathContext &)
{
    auto m = requireMap(args[0]);
    auto keys = args[1].atomize();
    std::vector<XdmMap::Entry> entries;
    for (const auto &e : m->entries())
    {
        bool drop = false;
        for (const auto &k : keys)
        {
            if (e.first.sameKey(k)) { drop = true; break; }
        }
        if (!drop) entries.push_back(e);
    }
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

XdmValue mapMerge(const std::vector<XdmValue> &args, XPathContext &)
{
    std::string policy = "use-first";
    if (args.size() > 1)
    {
        auto opts = requireMap(args[1]);
        if (auto dup = opts->get(XdmAtomicValue("duplicates")))
        {
            policy = requireSingleString(*dup);
            if (policy != "use-first" && policy != "use-any" && policy != "use-last" &&
                policy != "combine" && policy != "reject")
            {
                throw lxml2::XPathException("Invalid 'duplicates' option in map:merge: " + policy, "FOJS0005");
            }
        }
    }
    std::vector<XdmMap::Entry> merged;
    for (const auto &it : args[0].items())
    {
        if (!it.isMap()) throw lxml2::XPathTypeException("map:merge requires sequence of maps", "XPTY0004");
        for (const auto &[k, v] : it.asMap()->entries())
        {
            auto existing = std::find_if(merged.begin(), merged.end(), [&](const XdmMap::Entry &e) { return e.first.sameKey(k); });
            if (existing == merged.end())
            {
                merged.emplace_back(k, v);
            }
            else if (policy == "reject")
            {
                throw lxml2::XPathException("Duplicate key in map:merge", "FOJS0003");
            }
            else if (policy == "use-last" || policy == "use-any")
            {
                existing->second = v;
            }
            else if (policy == "combine")
            {
                existing->second.append(v);
            }
        }
    }
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(merged))));
}

XdmValue mapForEach(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto m = requireMap(args[0]);
    auto fn = requireFunction(args[1]);
    XdmValue out;
    for (const auto &[k, v] : m->entries())
    {
        out.append(fn->call({XdmValue(XdmItem(k)), v}, ctx));
    }
    return out;
}

void mapFindRec(const XdmValue &v, const XdmAtomicValue &key, std::vector<XdmValue> &out)
{
    for (const auto &it : v.items())
    {
        if (it.isMap())
        {
            if (auto found = it.asMap()->get(key)) out.push_back(*found);
            for (const auto &e : it.asMap()->entries()) mapFindRec(e.second, key, out);
        }
        else if (it.isArray())
        {
            for (const auto &m : it.asArray()->members()) mapFindRec(m, key, out);
        }
    }
}

XdmValue mapFind(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmValue> found;
    mapFindRec(args[0], requireSingleAtom(args[1]), found);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(found))));
}

// --- array:* ---

XdmValue arraySize(const std::vector<XdmValue> &args, XPathContext &) { return XdmValue::fromInteger(static_cast<int64_t>(requireArray(args[0])->size())); }

XdmValue arrayGet(const std::vector<XdmValue> &args, XPathContext &)
{
    int64_t idx = requireSingleAtom(args[1]).asInteger();
    if (idx < 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    return requireArray(args[0])->get(static_cast<std::size_t>(idx));
}

XdmValue arrayPut(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    int64_t idx = requireSingleAtom(args[1]).asInteger();
    if (idx < 1 || static_cast<std::size_t>(idx) > members.size()) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    members[static_cast<std::size_t>(idx - 1)] = args[2];
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arrayAppend(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    members.push_back(args[1]);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arraySubarray(const std::vector<XdmValue> &args, XPathContext &)
{
    const auto &members = requireArray(args[0])->members();
    int64_t start = requireSingleAtom(args[1]).asInteger();
    if (start < 1 || static_cast<std::size_t>(start) > members.size() + 1)
    {
        throw lxml2::XPathException("array:subarray start out of bounds", "FOAY0001");
    }
    std::size_t zeroStart = static_cast<std::size_t>(start - 1);
    std::size_t len = members.size() - zeroStart;
    if (args.size() > 2)
    {
        int64_t reqLen = requireSingleAtom(args[2]).asInteger();
        if (reqLen < 0) throw lxml2::XPathException("array:subarray negative length", "FOAY0002");
        if (zeroStart + static_cast<std::size_t>(reqLen) > members.size())
        {
            throw lxml2::XPathException("array:subarray length out of bounds", "FOAY0001");
        }
        len = static_cast<std::size_t>(reqLen);
    }
    std::vector<XdmValue> sub(members.begin() + zeroStart, members.begin() + zeroStart + len);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(sub))));
}

XdmValue arrayRemove(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    std::vector<std::size_t> toRemove;
    for (const auto &a : args[1].atomize())
    {
        int64_t idx = a.asInteger();
        if (idx < 1 || static_cast<std::size_t>(idx) > members.size()) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
        toRemove.push_back(static_cast<std::size_t>(idx - 1));
    }
    std::vector<XdmValue> out;
    for (std::size_t i = 0; i < members.size(); ++i)
    {
        if (std::find(toRemove.begin(), toRemove.end(), i) == toRemove.end()) out.push_back(members[i]);
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arrayInsertBefore(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    int64_t pos = requireSingleAtom(args[1]).asInteger();
    if (pos < 1 || static_cast<std::size_t>(pos) > members.size() + 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
    members.insert(members.begin() + static_cast<std::ptrdiff_t>(pos - 1), args[2]);
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arrayHead(const std::vector<XdmValue> &args, XPathContext &)
{
    auto arr = requireArray(args[0]);
    if (arr->size() == 0) throw lxml2::XPathException("array:head on empty array", "FOAY0001");
    return arr->get(1);
}

XdmValue arrayTail(const std::vector<XdmValue> &args, XPathContext &)
{
    const auto &members = requireArray(args[0])->members();
    if (members.empty()) throw lxml2::XPathException("array:tail on empty array", "FOAY0001");
    std::vector<XdmValue> sub(members.begin() + 1, members.end());
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(sub))));
}

XdmValue arrayReverse(const std::vector<XdmValue> &args, XPathContext &)
{
    auto members = requireArray(args[0])->members();
    std::reverse(members.begin(), members.end());
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

XdmValue arrayJoin(const std::vector<XdmValue> &args, XPathContext &)
{
    std::vector<XdmValue> out;
    for (const auto &it : args[0].items())
    {
        if (!it.isArray()) throw lxml2::XPathTypeException("array:join requires sequence of arrays", "XPTY0004");
        const auto &m = it.asArray()->members();
        out.insert(out.end(), m.begin(), m.end());
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

void flattenArrayInto(const XdmValue &v, XdmValue &out)
{
    for (const auto &it : v.items())
    {
        if (it.isArray())
        {
            for (const auto &m : it.asArray()->members()) flattenArrayInto(m, out);
        }
        else out.append(it);
    }
}

XdmValue arrayFlatten(const std::vector<XdmValue> &args, XPathContext &)
{
    XdmValue out;
    flattenArrayInto(args[0], out);
    return out;
}

XdmValue arrayFilter(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[1]);
    std::vector<XdmValue> out;
    for (const auto &m : arr->members())
    {
        if (fn->call({m}, ctx).effectiveBooleanValue()) out.push_back(m);
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arrayFoldLeft(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[2]);
    XdmValue acc = args[1];
    for (const auto &m : arr->members()) acc = fn->call({acc, m}, ctx);
    return acc;
}

XdmValue arrayFoldRight(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[2]);
    XdmValue acc = args[1];
    const auto &members = arr->members();
    for (auto it = members.rbegin(); it != members.rend(); ++it) acc = fn->call({*it, acc}, ctx);
    return acc;
}

XdmValue arrayForEach(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    auto fn = requireFunction(args[1]);
    std::vector<XdmValue> out;
    out.reserve(arr->size());
    for (const auto &m : arr->members()) out.push_back(fn->call({m}, ctx));
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arrayForEachPair(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto a1 = requireArray(args[0]);
    auto a2 = requireArray(args[1]);
    auto fn = requireFunction(args[2]);
    std::size_t n = std::min(a1->size(), a2->size());
    std::vector<XdmValue> out;
    out.reserve(n);
    for (std::size_t i = 0; i < n; ++i)
    {
        out.push_back(fn->call({a1->members()[i], a2->members()[i]}, ctx));
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

XdmValue arraySort(const std::vector<XdmValue> &args, XPathContext &ctx)
{
    auto arr = requireArray(args[0]);
    XPathCollation col = (args.size() > 1 && !args[1].empty())
                             ? XPathCollation::fromUri(requireSingleString(args[1]))
                             : XPathCollation::fromUri(ctx.defaultCollation());
    std::shared_ptr<const XdmFunction> keyFn = (args.size() > 2) ? requireFunction(args[2]) : nullptr;

    struct Entry { XdmValue val; std::vector<XdmAtomicValue> key; };
    std::vector<Entry> entries;
    entries.reserve(arr->size());
    for (const auto &m : arr->members())
    {
        XdmValue kv = keyFn ? keyFn->call({m}, ctx) : m;
        entries.push_back({m, kv.atomize()});
    }
    std::stable_sort(entries.begin(), entries.end(), [&col](const Entry &a, const Entry &b) {
        return compareSortKeys(a.key, b.key, col) < 0;
    });
    std::vector<XdmValue> out;
    out.reserve(entries.size());
    for (auto &e : entries) out.push_back(std::move(e.val));
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(out))));
}

} // namespace

std::shared_ptr<const XdmFunction> findBuiltinFunction(std::string_view name, std::size_t arity)
{
    if (name.size() > 3 && name.substr(0, 3) == "fn:")
    {
        name = name.substr(3);
    }

    if (name == "concat" && arity >= 2)
    {
        return std::make_shared<XdmFunction>(std::string(name), arity, fnConcat);
    }

    // xs:* constructors (all arity-1)
    if (arity == 1 && name.size() > 3 && name.substr(0, 3) == "xs:")
    {
        std::string typeStr(name);
        return std::make_shared<XdmFunction>(
            typeStr,
            1,
            [typeStr](const std::vector<XdmValue> &args, XPathContext &ctx) -> XdmValue {
                if (args[0].empty()) return {};
                return XdmValue(XdmItem(castAtomic(requireSingleAtom(args[0]), typeStr, &ctx.namespaces())));
            });
    }

    struct Entry
    {
        std::string_view name;
        std::size_t arity;
        BuiltinImpl fn;
    };

    static const Entry table[] = {
        {"position", 0, fnPosition},
        {"last", 0, fnLast},
        {"name", 0, fnName},
        {"name", 1, fnName},
        {"local-name", 0, fnLocalName},
        {"local-name", 1, fnLocalName},
        {"namespace-uri", 0, fnNamespaceUri},
        {"namespace-uri", 1, fnNamespaceUri},
        {"root", 0, fnRoot},
        {"root", 1, fnRoot},
        {"has-children", 0, fnHasChildren},
        {"has-children", 1, fnHasChildren},
        {"generate-id", 0, fnGenerateId},
        {"generate-id", 1, fnGenerateId},
        {"QName", 2, fnQName},
        {"local-name-from-QName", 1, fnLocalNameFromQName},
        {"namespace-uri-from-QName", 1, fnNamespaceUriFromQName},
        {"prefix-from-QName", 1, fnPrefixFromQName},
        {"true", 0, fnTrue},
        {"false", 0, fnFalse},
        {"not", 1, fnNot},
        {"boolean", 1, fnBoolean},
        {"string", 0, fnString},
        {"string", 1, fnString},
        {"string-join", 1, fnStringJoin},
        {"string-join", 2, fnStringJoin},
        {"normalize-space", 0, fnNormalizeSpace},
        {"normalize-space", 1, fnNormalizeSpace},
        {"normalize-unicode", 1, fnNormalizeUnicode},
        {"normalize-unicode", 2, fnNormalizeUnicode},
        {"upper-case", 1, fnUpperCase},
        {"lower-case", 1, fnLowerCase},
        {"string-length", 0, fnStringLength},
        {"string-length", 1, fnStringLength},
        {"substring", 2, fnSubstring},
        {"substring", 3, fnSubstring},
        {"compare", 2, fnCompare},
        {"compare", 3, fnCompare},
        {"contains", 2, fnContains},
        {"contains", 3, fnContains},
        {"starts-with", 2, fnStartsWith},
        {"starts-with", 3, fnStartsWith},
        {"ends-with", 2, fnEndsWith},
        {"ends-with", 3, fnEndsWith},
        {"substring-before", 2, fnSubstringBefore},
        {"substring-before", 3, fnSubstringBefore},
        {"substring-after", 2, fnSubstringAfter},
        {"substring-after", 3, fnSubstringAfter},
        {"translate", 3, fnTranslate},
        {"matches", 2, fnMatches},
        {"matches", 3, fnMatches},
        {"replace", 3, fnReplace},
        {"replace", 4, fnReplace},
        {"tokenize", 1, fnTokenize},
        {"tokenize", 2, fnTokenize},
        {"tokenize", 3, fnTokenize},
        {"parse-json", 1, fnParseJson},
        {"parse-json", 2, fnParseJson},
        {"xml-to-json", 1, fnXmlToJson},
        {"xml-to-json", 2, fnXmlToJson},
        {"number", 0, fnNumber},
        {"number", 1, fnNumber},
        {"abs", 1, fnAbs},
        {"ceiling", 1, fnCeiling},
        {"floor", 1, fnFloor},
        {"round", 1, fnRound},
        {"round", 2, fnRound},
        {"count", 1, fnCount},
        {"sum", 1, fnSum},
        {"sum", 2, fnSum},
        {"avg", 1, fnAvg},
        {"min", 1, fnMin},
        {"min", 2, fnMin},
        {"max", 1, fnMax},
        {"max", 2, fnMax},
        {"math:pi", 0, mathPi},
        {"math:exp", 1, mathExp},
        {"math:exp10", 1, mathExp10},
        {"math:log", 1, mathLog},
        {"math:log10", 1, mathLog10},
        {"math:sqrt", 1, mathSqrt},
        {"math:sin", 1, mathSin},
        {"math:cos", 1, mathCos},
        {"math:tan", 1, mathTan},
        {"math:asin", 1, mathAsin},
        {"math:acos", 1, mathAcos},
        {"math:atan", 1, mathAtan},
        {"math:pow", 2, mathPow},
        {"math:atan2", 2, mathAtan2},
        {"empty", 1, fnEmpty},
        {"exists", 1, fnExists},
        {"head", 1, fnHead},
        {"tail", 1, fnTail},
        {"reverse", 1, fnReverse},
        {"distinct-values", 1, fnDistinctValues},
        {"distinct-values", 2, fnDistinctValues},
        {"index-of", 2, fnIndexOf},
        {"index-of", 3, fnIndexOf},
        {"deep-equal", 2, fnDeepEqual},
        {"deep-equal", 3, fnDeepEqual},
        {"sort", 1, fnSort},
        {"sort", 2, fnSort},
        {"sort", 3, fnSort},
        {"data", 0, fnData},
        {"data", 1, fnData},
        {"exactly-one", 1, fnExactlyOne},
        {"zero-or-one", 1, fnZeroOrOne},
        {"one-or-more", 1, fnOneOrMore},
        {"error", 0, fnError},
        {"error", 1, fnError},
        {"error", 2, fnError},
        {"for-each", 2, fnForEach},
        {"filter", 2, fnFilter},
        {"fold-left", 3, fnFoldLeft},
        {"fold-right", 3, fnFoldRight},
        {"for-each-pair", 3, fnForEachPair},
        {"apply", 2, fnApply},
        {"map:merge", 1, mapMerge},
        {"map:merge", 2, mapMerge},
        {"map:size", 1, mapSize},
        {"map:keys", 1, mapKeys},
        {"map:contains", 2, mapContains},
        {"map:get", 2, mapGet},
        {"map:put", 3, mapPut},
        {"map:entry", 2, mapEntry},
        {"map:remove", 2, mapRemove},
        {"map:for-each", 2, mapForEach},
        {"map:find", 2, mapFind},
        {"array:size", 1, arraySize},
        {"array:get", 2, arrayGet},
        {"array:put", 3, arrayPut},
        {"array:append", 2, arrayAppend},
        {"array:subarray", 2, arraySubarray},
        {"array:subarray", 3, arraySubarray},
        {"array:remove", 2, arrayRemove},
        {"array:insert-before", 3, arrayInsertBefore},
        {"array:head", 1, arrayHead},
        {"array:tail", 1, arrayTail},
        {"array:reverse", 1, arrayReverse},
        {"array:join", 1, arrayJoin},
        {"array:flatten", 1, arrayFlatten},
        {"array:filter", 2, arrayFilter},
        {"array:fold-left", 3, arrayFoldLeft},
        {"array:fold-right", 3, arrayFoldRight},
        {"array:for-each", 2, arrayForEach},
        {"array:for-each-pair", 3, arrayForEachPair},
        {"array:sort", 1, arraySort},
        {"array:sort", 2, arraySort},
        {"array:sort", 3, arraySort}};

    for (const auto &e : table)
    {
        if (e.name == name && e.arity == arity)
        {
            return std::make_shared<XdmFunction>(std::string(name), arity, e.fn);
        }
    }
    return nullptr;
}

} // namespace lxml2::xpath

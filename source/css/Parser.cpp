#include "css/Parser.h"
#include "Helpers.h"
#include "Exceptions.h"

#include "css/AttributeSelector.h"
#include "css/BinarySelector.h"
#include "css/TagSelector.h"
#include "css/TextSelector.h"
#include "css/UnarySelector.h"
#include <unordered_map>
#include <sstream>

SelectorParser::~SelectorParser() = default;

namespace
{
    enum class SelectorType
    {
        Not,
        Is,
        Where,
        Has,
        HasChild,
        Contains,
        ContainsOwn,
        Matches,
        MatchesOwn,
        NthChild,
        NthLastChild,
        NthOfType,
        NthLastOfType,
        FirstChild,
        LastChild,
        FirstOfType,
        LastOfType,
        OnlyChild,
        OnlyOfType,
        Empty,
        Root,
        Scope,
        Link,
        Lang,
        Dir,
        Enabled,
        Disabled,
        Checked,
        Required,
        Optional,
        ReadOnly,
        ReadWrite,
        PlaceholderShown,
        Default,
        Indeterminate,
        Blank,
        Open,
        Closed,
        Heading
    };

    static const std::unordered_map<std::string_view, SelectorType> selectorNames = {
        {"not", SelectorType::Not},
        {"is", SelectorType::Is},
        {"where", SelectorType::Where},
        {"has", SelectorType::Has},
        {"has-child", SelectorType::HasChild},
        {"contains", SelectorType::Contains},
        {"contains-own", SelectorType::ContainsOwn},
        {"matches", SelectorType::Matches},
        {"matches-own", SelectorType::MatchesOwn},
        {"nth-child", SelectorType::NthChild},
        {"nth-last-child", SelectorType::NthLastChild},
        {"nth-of-type", SelectorType::NthOfType},
        {"nth-last-of-type", SelectorType::NthLastOfType},
        {"first-child", SelectorType::FirstChild},
        {"last-child", SelectorType::LastChild},
        {"first-of-type", SelectorType::FirstOfType},
        {"last-of-type", SelectorType::LastOfType},
        {"only-child", SelectorType::OnlyChild},
        {"only-of-type", SelectorType::OnlyOfType},
        {"empty", SelectorType::Empty},
        {"root", SelectorType::Root},
        {"scope", SelectorType::Scope},
        {"link", SelectorType::Link},
        {"any-link", SelectorType::Link},
        {"lang", SelectorType::Lang},
        {"dir", SelectorType::Dir},
        {"enabled", SelectorType::Enabled},
        {"disabled", SelectorType::Disabled},
        {"checked", SelectorType::Checked},
        {"required", SelectorType::Required},
        {"optional", SelectorType::Optional},
        {"read-only", SelectorType::ReadOnly},
        {"read-write", SelectorType::ReadWrite},
        {"placeholder-shown", SelectorType::PlaceholderShown},
        {"default", SelectorType::Default},
        {"indeterminate", SelectorType::Indeterminate},
        {"blank", SelectorType::Blank},
        {"open", SelectorType::Open},
        {"closed", SelectorType::Closed},
        {"heading", SelectorType::Heading}};

    std::vector<std::string_view> splitTopLevelCommas(std::string_view content)
    {
        std::vector<std::string_view> parts;
        int parenDepth = 0;
        int bracketDepth = 0;
        char quote = 0;
        std::size_t start = 0;

        for (std::size_t i = 0; i < content.size(); ++i)
        {
            char c = content[i];
            if (quote != 0)
            {
                if (c == '\\' && i + 1 < content.size())
                {
                    ++i;
                }
                else if (c == quote)
                {
                    quote = 0;
                }
                continue;
            }
            if (c == '\'' || c == '"')
            {
                quote = c;
            }
            else if (c == '\\' && i + 1 < content.size())
            {
                ++i;
            }
            else if (c == '(')
            {
                ++parenDepth;
            }
            else if (c == ')')
            {
                if (parenDepth > 0)
                    --parenDepth;
            }
            else if (c == '[')
            {
                ++bracketDepth;
            }
            else if (c == ']')
            {
                if (bracketDepth > 0)
                    --bracketDepth;
            }
            else if (c == ',' && parenDepth == 0 && bracketDepth == 0)
            {
                parts.push_back(content.substr(start, i - start));
                start = i + 1;
            }
        }
        parts.push_back(content.substr(start));
        return parts;
    }

    void expectOpenParen(SelectorLexer &lx, const char *ctx)
    {
        if (!lx.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException(std::string("PseudoClass (") + ctx + "): expected '(' but didn't find it", lx.GetOffset());
        }
    }

    void expectCloseParen(SelectorLexer &lx, const char *ctx)
    {
        if (!lx.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException(std::string("PseudoClass (") + ctx + "): expected ')' but didn't find it", lx.GetOffset());
        }
    }

    void consumeOptionalEmptyParens(SelectorLexer &lx, const char *ctx)
    {
        if (lx.TryConsumeSpaced<true>('('))
        {
            expectCloseParen(lx, ctx);
        }
    }

    struct SimpleTagPseudoEntry
    {
        SelectorType type;
        const char *name;
        TagSelector::Operator op;
    };

    const SimpleTagPseudoEntry *lookupSimpleTagPseudo(SelectorType type) noexcept
    {
        static constexpr SimpleTagPseudoEntry table[] = {
            {SelectorType::Empty, "Empty", TagSelector::Operator::Empty},
            {SelectorType::Root, "Root", TagSelector::Operator::Root},
            {SelectorType::Scope, "Scope", TagSelector::Operator::Scope},
            {SelectorType::Link, "Link", TagSelector::Operator::Link},
            {SelectorType::Enabled, "Enabled", TagSelector::Operator::Enabled},
            {SelectorType::Disabled, "Disabled", TagSelector::Operator::Disabled},
            {SelectorType::Checked, "Checked", TagSelector::Operator::Checked},
            {SelectorType::Required, "Required", TagSelector::Operator::Required},
            {SelectorType::Optional, "Optional", TagSelector::Operator::Optional},
            {SelectorType::ReadOnly, "ReadOnly", TagSelector::Operator::ReadOnly},
            {SelectorType::ReadWrite, "ReadWrite", TagSelector::Operator::ReadWrite},
            {SelectorType::PlaceholderShown, "PlaceholderShown", TagSelector::Operator::PlaceholderShown},
            {SelectorType::Default, "Default", TagSelector::Operator::Default},
            {SelectorType::Indeterminate, "Indeterminate", TagSelector::Operator::Indeterminate},
            {SelectorType::Blank, "Blank", TagSelector::Operator::Blank},
            {SelectorType::Open, "Open", TagSelector::Operator::Open},
            {SelectorType::Closed, "Closed", TagSelector::Operator::Closed},
        };
        for (const auto &entry : table)
        {
            if (entry.type == type)
            {
                return &entry;
            }
        }
        return nullptr;
    }

    void consumeQuotedOrEscaped(SelectorLexer &lx, char quote)
    {
        lx.ConsumeChar();
        while (lx.HasRemaining())
        {
            char c = lx.CurrentChar();
            lx.ConsumeChar();
            if (c == '\\' && lx.HasRemaining())
            {
                lx.ConsumeChar();
            }
            else if (c == quote)
            {
                return;
            }
        }
    }

    bool parseNthCoefficient(SelectorLexer &lx, int &a, int &b)
    {
        char c = lx.CurrentChar();
        if (c == '+' || c == '-')
        {
            auto peek = lx.PeekSubstring(2);
            if (peek.size() >= 2 && (peek[1] == 'n' || peek[1] == 'N'))
            {
                a = (c == '-') ? -1 : 1;
                lx.Advance(2);
                return true;
            }
        }
        if (c == 'n' || c == 'N')
        {
            a = 1;
            lx.ConsumeChar();
            return true;
        }
        if (isAsciiDigit(c) || c == '+' || c == '-')
        {
            int num = lx.ReadInteger();
            if (!lx.EndOfFile() && (lx.CurrentChar() == 'n' || lx.CurrentChar() == 'N'))
            {
                a = num;
                lx.ConsumeChar();
                return true;
            }
            b = num;
            return false;
        }
        throw lxml2::ParseException("expected integer, but didn't find it", lx.GetOffset());
    }

    int parseNthOffset(SelectorLexer &lx)
    {
        lx.SkipSpaceCmts();
        if (lx.EndOfFile() || lx.CurrentChar() == ')')
        {
            return 0;
        }
        auto rem = lx.PeekSubstring(2);
        if (rem.size() == 2 && asciiToLower(rem[0]) == 'o' && asciiToLower(rem[1]) == 'f')
        {
            return 0;
        }
        char signChar = lx.CurrentChar();
        if (signChar != '+' && signChar != '-')
        {
            throw lxml2::ParseException("expected '+' or '-' after 'n'", lx.GetOffset());
        }
        int sign = (signChar == '-') ? -1 : 1;
        lx.ConsumeChar();
        lx.SkipSpaceCmts();
        if (lx.EndOfFile())
        {
            throw lxml2::ParseException("unexpected EOF while attempting to parse expression of form an+b", lx.GetOffset());
        }
        if (!isAsciiDigit(lx.CurrentChar()))
        {
            throw lxml2::ParseException("expected integer, but didn't find it", lx.GetOffset());
        }
        return sign * lx.ReadInteger();
    }

    std::string parseLangToken(SelectorLexer &lx)
    {
        std::string lang;
        if (lx.IsAnyOf('\'', '"'))
        {
            lang = lx.ReadString();
        }
        else if (lx.IsAnyOf('*'))
        {
            lx.ConsumeChar();
            lang = "*";
            if (lx.HasRemaining() && (lx.CurrentChar() == '-' || SelectorLexer::IsIdentifierChar(lx.CurrentChar())))
            {
                lang += lx.ReadIdentifier();
            }
        }
        else
        {
            lang = lx.ReadIdentifier();
            if (lx.IsAnyOf('*'))
            {
                lx.ConsumeChar();
                lang += '*';
            }
        }
        if (lang.empty())
        {
            throw lxml2::ParseException("PseudoClass (Lang): expected language but didn't find it", lx.GetOffset());
        }
        return lang;
    }

    SelectorPtr parseTextPseudo(SelectorLexer &lx, SelectorType type)
    {
        const bool isContains = (type == SelectorType::Contains || type == SelectorType::ContainsOwn);
        const char *ctx = isContains ? "Contains,ContainsOwn" : "Matches,MatchesOwn";
        expectOpenParen(lx, ctx);
        std::string value;
        if (isContains)
        {
            char c = lx.CurrentChar();
            value = toLower((c == '\'' || c == '"') ? lx.ReadString() : lx.ReadIdentifier());
            lx.SkipSpaceCmts();
            expectCloseParen(lx, ctx);
            auto op = (type == SelectorType::Contains) ? TextSelector::Operator::Contains : TextSelector::Operator::OwnContains;
            return std::make_shared<TextSelector>(op, value);
        }
        lx.SkipSpaceCmts();
        value = std::string(lx.ReadString());
        lx.SkipSpaceCmts();
        if (value.length() > SelectorParser::MAX_REGEX_LENGTH)
        {
            throw lxml2::ParseException("Regex pattern exceeds maximum allowed length", lx.GetOffset());
        }
        expectCloseParen(lx, ctx);
        auto op = (type == SelectorType::Matches) ? TextSelector::Operator::Matches : TextSelector::Operator::MatchesOwn;
        return std::make_shared<TextSelector>(op, value);
    }

    SelectorPtr parseHeadingPseudo(SelectorLexer &lx)
    {
        if (!lx.TryConsumeSpaced<true>('('))
        {
            return std::make_shared<TagSelector>(TagSelector::Operator::Heading);
        }
        std::vector<int> levels;
        do
        {
            lx.SkipSpaceCmts();
            levels.push_back(lx.ReadInteger());
            lx.SkipSpaceCmts();
        } while (lx.TryMatch(','));
        expectCloseParen(lx, "Heading");
        return std::make_shared<TagSelector>(TagSelector::Operator::Heading, std::move(levels));
    }

    SelectorPtr parseDirPseudo(SelectorLexer &lx)
    {
        expectOpenParen(lx, "Dir");
        std::string dir = toLower(lx.ReadIdentifier());
        if (dir != "ltr" && dir != "rtl")
        {
            throw lxml2::ParseException("PseudoClass (Dir): expected 'ltr' or 'rtl'", lx.GetOffset());
        }
        expectCloseParen(lx, "Dir");
        return std::make_shared<TagSelector>(TagSelector::Operator::Dir, dir);
    }

    SelectorPtr parseLangPseudo(SelectorLexer &lx)
    {
        expectOpenParen(lx, "Lang");
        std::vector<std::string> langs;
        do
        {
            lx.SkipSpaceCmts();
            langs.push_back(parseLangToken(lx));
            lx.SkipSpaceCmts();
        } while (lx.TryMatch(','));
        expectCloseParen(lx, "Lang");
        return std::make_shared<TagSelector>(TagSelector::Operator::Lang, std::move(langs));
    }

    std::string parseAttributeName(SelectorLexer &lx, Selector::NsMode &nsMode, std::string &nsPrefix)
    {
        if (lx.IsAnyOf('*'))
        {
            lx.ConsumeChar();
            if (!lx.TryMatch('|'))
            {
                throw lxml2::ParseException("expected '|' after '*' in attribute selector", lx.GetOffset());
            }
            nsMode = Selector::NsMode::Any;
            return lx.ReadIdentifier();
        }
        if (lx.IsAnyOf('|'))
        {
            lx.ConsumeChar();
            nsMode = Selector::NsMode::None;
            return lx.ReadIdentifier();
        }
        std::string key = lx.ReadIdentifier();
        if (lx.CurrentChar() == '|' && lx.PeekSubstring(2) != "|=")
        {
            lx.ConsumeChar();
            nsMode = Selector::NsMode::Prefix;
            nsPrefix = std::move(key);
            return lx.ReadIdentifier();
        }
        return key;
    }

    std::string parseAttributeOperator(SelectorLexer &lx, const std::string &key)
    {
        std::string op(lx.PeekSubstring(2));
        lx.Advance(2);
        if (op.empty())
        {
            throw lxml2::ParseException("unexpected EOF in attribute selector", lx.GetOffset());
        }
        if (op[0] == '=')
        {
            lx.Advance(-1);
            return "=";
        }
        if (op.size() < 2 || op[1] != '=')
        {
            std::stringstream ss;
            lx.Advance(-static_cast<int>(op.size()) - 1);
            ss << "expected equality operator, found invalid char '" << lx.PeekSubstring(10) << "' key: '" << key << "' ";
            throw lxml2::ParseException(ss.str(), lx.GetOffset());
        }
        return op;
    }

    std::string parseAttributeValue(SelectorLexer &lx, std::string_view op)
    {
        if (op == "#=")
        {
            if (lx.CurrentChar() != '/')
            {
                throw lxml2::ParseException("expected regex, found invalid char", lx.GetOffset());
            }
            lx.ConsumeChar();
            std::string value = lx.ReadRegex();
            if (value.length() > SelectorParser::MAX_REGEX_LENGTH)
            {
                throw lxml2::ParseException("Regex pattern exceeds maximum allowed length", lx.GetOffset());
            }
            return value;
        }
        char c = lx.CurrentChar();
        return (c == '\'' || c == '"') ? lx.ReadString() : lx.ReadIdentifier();
    }

    AttributeSelector::Operator mapAttributeOperator(const std::string &op, std::size_t offset)
    {
        switch (op[0])
        {
        case '=': return AttributeSelector::Operator::Equals;
        case '~': return AttributeSelector::Operator::Includes;
        case '|': return AttributeSelector::Operator::DashMatch;
        case '^': return AttributeSelector::Operator::Prefix;
        case '$': return AttributeSelector::Operator::Suffix;
        case '*': return AttributeSelector::Operator::SubString;
        case '#': return AttributeSelector::Operator::Regex;
        default: throw lxml2::ParseException("unsupported _operator:" + op, offset);
        }
    }

    SelectorPtr makeCombinatorSelector(char combinator, SelectorPtr lhs, SelectorPtr rhs, std::size_t offset)
    {
        switch (combinator)
        {
        case ' ':
            return std::make_shared<BinarySelector>(BinarySelector::Operator::Descendant, lhs, rhs);
        case '>':
            return std::make_shared<BinarySelector>(BinarySelector::Operator::Child, lhs, rhs);
        case '+':
            return std::make_shared<BinarySelector>(lhs, rhs, true);
        case '~':
            return std::make_shared<BinarySelector>(lhs, rhs, false);
        default:
            throw lxml2::ParseException("invalid combinator", offset);
        }
    }
} // namespace

SelectorPtr SelectorParser::Create(std::string_view selectorString)
{
    if (selectorString.length() > MAX_SELECTOR_LENGTH)
    {
        throw lxml2::ParseException("Selector string exceeds maximum allowed length", 0);
    }
    SelectorParser parser(selectorString);
    SelectorPtr selector = parser.ParseSelectorGroup();
    parser.lx_.SkipSpaceCmts();
    if (parser.lx_.HasRemaining())
    {
        throw lxml2::ParseException("Unexpected trailing tokens in selector", parser.lx_.GetOffset());
    }
    return selector;
}

SelectorPtr SelectorParser::ParseSelectorGroup()
{
    DepthGuard guard(depth_, lx_.GetOffset());
    SelectorPtr selector = ParseSelector();
    std::size_t chainDepth = 0;
    while (lx_.HasRemaining())
    {
        if (!lx_.TryMatch(','))
        {
            return selector;
        }
        if (depth_ + (++chainDepth) > MAX_RECURSION_DEPTH)
        {
            throw lxml2::ParseException("Maximum selector nesting depth exceeded", lx_.GetOffset());
        }
        SelectorPtr rselector = ParseSelector();
        selector =
            std::make_shared<BinarySelector>(BinarySelector::Operator::Union, selector, rselector);
    }

    return selector;
}

SelectorPtr SelectorParser::ParseSelector()
{
    lx_.SkipSpaceCmts();
    SelectorPtr selector = ParseSimpleSelectorSequence();
    return ParseSelectorChain(selector);
}

SelectorPtr SelectorParser::ParseSelectorChain(SelectorPtr selector)
{
    std::size_t chainDepth = 0;
    while (true)
    {
        char combinator = 0;
        if (lx_.SkipSpaceCmts())
        {
            combinator = ' ';
        }

        if (!lx_.HasRemaining())
        {
            return selector;
        }

        if (lx_.IsAnyOf('+', '>', '~'))
        {
            combinator = lx_.CurrentChar();
            lx_.ConsumeChar();
            lx_.SkipSpaceCmts();
        }
        else if (lx_.IsAnyOf(')', ','))
        {
            return selector;
        }

        if (combinator == 0)
        {
            return selector;
        }

        if (depth_ + (++chainDepth) > MAX_RECURSION_DEPTH)
        {
            throw lxml2::ParseException("Maximum selector nesting depth exceeded", lx_.GetOffset());
        }

        SelectorPtr prev_selector = selector;
        SelectorPtr rselector = ParseSimpleSelectorSequence();
        selector = makeCombinatorSelector(combinator, prev_selector, rselector, lx_.GetOffset());
    }
}

std::string_view SelectorParser::ReadParenthesizedContent()
{
    std::size_t start = lx_.GetOffset();
    int parenDepth = 1;

    while (lx_.HasRemaining())
    {
        char c = lx_.CurrentChar();
        if (c == '\'' || c == '"')
        {
            consumeQuotedOrEscaped(lx_, c);
            continue;
        }
        if (c == '\\')
        {
            lx_.ConsumeChar();
            if (lx_.HasRemaining())
            {
                lx_.ConsumeChar();
            }
            continue;
        }
        if (c == '(')
        {
            ++parenDepth;
        }
        else if (c == ')')
        {
            --parenDepth;
            if (parenDepth == 0)
            {
                std::size_t end = lx_.GetOffset();
                const char *endPtr = lx_.PeekSubstring(0).data();
                return std::string_view(endPtr - (end - start), end - start);
            }
        }
        lx_.ConsumeChar();
    }

    throw lxml2::ParseException("expected ')' but reached EOF", lx_.GetOffset());
}

SelectorPtr SelectorParser::ParseForgivingSelectorList()
{
    std::string_view raw = ReadParenthesizedContent();
    auto parts = splitTopLevelCommas(raw);
    SelectorPtr combined = nullptr;

    for (std::string_view part : parts)
    {
        std::string_view trimmed = trimAscii(part);
        if (trimmed.empty())
        {
            continue;
        }
        try
        {
            SelectorParser sub(trimmed, depth_);
            SelectorPtr item = sub.ParseSelector();
            sub.lx_.SkipSpaceCmts();
            if (sub.lx_.HasRemaining())
            {
                continue;
            }
            combined = combined
                           ? std::make_shared<BinarySelector>(BinarySelector::Operator::Union, combined, item)
                           : item;
        }
        catch (const lxml2::ParseException &)
        {
            // Forgiving selector list: ignore invalid items
        }
    }

    return combined;
}

SelectorPtr SelectorParser::ParseRelativeSelectorList()
{
    std::string_view raw = ReadParenthesizedContent();
    auto parts = splitTopLevelCommas(raw);
    std::vector<UnarySelector::HasBranch> branches;

    for (std::string_view part : parts)
    {
        std::string_view trimmed = trimAscii(part);
        if (trimmed.empty())
        {
            throw lxml2::ParseException("PseudoClass (Has): empty selector in relative selector list", lx_.GetOffset());
        }

        SelectorParser sub(trimmed, depth_);
        sub.lx_.SkipSpaceCmts();

        char comb = ' ';
        if (sub.lx_.IsAnyOf('>', '+', '~'))
        {
            comb = sub.lx_.CurrentChar();
            sub.lx_.ConsumeChar();
            sub.lx_.SkipSpaceCmts();
        }

        SelectorPtr scopeSel = std::make_shared<TagSelector>(TagSelector::Operator::Scope);
        SelectorPtr anchorFirst = sub.ParseSimpleSelectorSequence();
        SelectorPtr anchoredRoot = makeCombinatorSelector(comb, scopeSel, anchorFirst, lx_.GetOffset());
        SelectorPtr anchoredFull = sub.ParseSelectorChain(anchoredRoot);
        sub.lx_.SkipSpaceCmts();
        if (sub.lx_.HasRemaining())
        {
            throw lxml2::ParseException("Unexpected trailing tokens in :has() selector", lx_.GetOffset());
        }

        branches.push_back(UnarySelector::HasBranch{comb, std::move(anchoredFull), std::string(trimmed)});
    }

    return std::make_shared<UnarySelector>(std::move(branches));
}

SelectorPtr SelectorParser::ParseSimpleSelectorSequence()
{
    SelectorPtr selector = nullptr;
    if (lx_.EndOfFile())
    {
        throw lxml2::ParseException("ParseSimpleSelectorSequence: expected selector, found EOF instead", lx_.GetOffset());
    }

    if (lx_.IsAnyOf('*'))
    {
        lx_.ConsumeChar();
        if (lx_.IsAnyOf('|'))
        {
            lx_.ConsumeChar();
            if (lx_.IsAnyOf('*'))
            {
                lx_.ConsumeChar();
            }
            else
            {
                selector = std::make_shared<TagSelector>(lx_.ReadIdentifier(), Selector::NsMode::Any);
            }
        }
    }
    else if (lx_.IsAnyOf('|'))
    {
        lx_.ConsumeChar();
        if (lx_.IsAnyOf('*'))
        {
            lx_.ConsumeChar();
            selector = std::make_shared<TagSelector>("*", Selector::NsMode::None);
        }
        else
        {
            selector = std::make_shared<TagSelector>(lx_.ReadIdentifier(), Selector::NsMode::None);
        }
    }
    else if (lx_.IsNotAnyOf('#', '.', '[', ':'))
    {
        selector = ParseTypeSelector();
    }

    std::size_t chainDepth = 0;
    while (lx_.HasRemaining())
    {
        SelectorPtr rselector = nullptr;
        bool breakloop = false;

        switch (lx_.CurrentChar())
        {
        case '#':
            rselector = ParseIdSelector();
            break;
        case '.':
            rselector = ParseClassSelector();
            break;
        case '[':
            rselector = ParseAttributeSelector();
            break;
        case ':':
            rselector = ParsePseudoclassSelector();
            break;
        default:
            breakloop = true;
            break;
        }

        if (breakloop)
        {
            break;
        }

        if (selector != nullptr && depth_ + (++chainDepth) > MAX_RECURSION_DEPTH)
        {
            throw lxml2::ParseException("Maximum selector nesting depth exceeded", lx_.GetOffset());
        }

        selector = (selector == nullptr) ? rselector : std::make_shared<BinarySelector>(BinarySelector::Operator::Intersection, selector, rselector);
    }
    return (selector == nullptr) ? std::make_shared<Selector>() : selector;
}

void SelectorParser::ParseNth(int &a, int &b)
{
    a = 0;
    b = 0;

    lx_.SkipSpaceCmts();
    if (lx_.EndOfFile())
    {
        throw lxml2::ParseException("unexpected EOF while attempting to parse expression of form an+b", lx_.GetOffset());
    }

    if (!parseNthCoefficient(lx_, a, b))
    {
        return;
    }

    b = parseNthOffset(lx_);
}

SelectorPtr SelectorParser::ParsePseudoclassSelector()
{
    if (!lx_.TryMatch(':'))
    {
        throw lxml2::ParseException("expected pseudoclass selector (:pseudoclass), found invalid char", lx_.GetOffset());
    }

    std::string name = toLower(lx_.ReadIdentifier());
    auto it = selectorNames.find(name);
    if (it == selectorNames.end())
    {
        throw lxml2::ParseException("unsupported pseudoclass: " + name, lx_.GetOffset());
    }

    SelectorType type = it->second;
    if (const auto *simple = lookupSimpleTagPseudo(type))
    {
        consumeOptionalEmptyParens(lx_, simple->name);
        return std::make_shared<TagSelector>(simple->op);
    }

    switch (type)
    {
    case SelectorType::Is:
    case SelectorType::Where:
    {
        DepthGuard guard(depth_, lx_.GetOffset());
        expectOpenParen(lx_, "Is,Where");
        SelectorPtr sel = ParseForgivingSelectorList();
        expectCloseParen(lx_, "Is,Where");
        return std::make_shared<UnarySelector>(
            type == SelectorType::Is ? UnarySelector::Operator::Is : UnarySelector::Operator::Where,
            sel);
    }
    case SelectorType::Has:
    {
        DepthGuard guard(depth_, lx_.GetOffset());
        expectOpenParen(lx_, "Has");
        SelectorPtr sel = ParseRelativeSelectorList();
        expectCloseParen(lx_, "Has");
        return sel;
    }
    case SelectorType::Not:
    case SelectorType::HasChild:
    {
        expectOpenParen(lx_, "Not,HasChild");
        SelectorPtr sel = ParseSelectorGroup();
        expectCloseParen(lx_, "Not,HasChild");
        auto op = (type == SelectorType::Not) ? UnarySelector::Operator::Not : UnarySelector::Operator::HasChild;
        return std::make_shared<UnarySelector>(op, sel);
    }
    case SelectorType::Contains:
    case SelectorType::ContainsOwn:
    case SelectorType::Matches:
    case SelectorType::MatchesOwn:
        return parseTextPseudo(lx_, type);
    case SelectorType::NthChild:
    case SelectorType::NthLastChild:
    case SelectorType::NthOfType:
    case SelectorType::NthLastOfType:
    {
        expectOpenParen(lx_, "Nth's");
        int a = 0;
        int b = 0;
        if (toLower(lx_.PeekSubstring(3)) == "odd")
        {
            lx_.Advance(3);
            a = 2;
            b = 1;
        }
        else if (toLower(lx_.PeekSubstring(4)) == "even")
        {
            lx_.Advance(4);
            a = 2;
            b = 0;
        }
        else
        {
            ParseNth(a, b);
        }

        SelectorPtr filterSelector = nullptr;
        if (type == SelectorType::NthChild || type == SelectorType::NthLastChild)
        {
            lx_.SkipSpaceCmts();
            auto peekOf = lx_.PeekSubstring(3);
            if (peekOf.size() >= 3 && toLower(peekOf.substr(0, 2)) == "of" &&
                (isAsciiSpace(peekOf[2]) || peekOf[2] == '/'))
            {
                lx_.Advance(2);
                lx_.SkipSpaceCmts();
                filterSelector = ParseSelectorGroup();
            }
        }
        expectCloseParen(lx_, "Nth's");
        bool last = (type == SelectorType::NthLastChild || type == SelectorType::NthLastOfType);
        bool ofType = (type == SelectorType::NthOfType || type == SelectorType::NthLastOfType);
        return std::make_shared<TagSelector>(a, b, last, ofType, filterSelector);
    }
    case SelectorType::FirstChild:
        consumeOptionalEmptyParens(lx_, "FirstChild");
        return std::make_shared<TagSelector>(0, 1, false, false);
    case SelectorType::LastChild:
        consumeOptionalEmptyParens(lx_, "LastChild");
        return std::make_shared<TagSelector>(0, 1, true, false);
    case SelectorType::FirstOfType:
        consumeOptionalEmptyParens(lx_, "FirstOfType");
        return std::make_shared<TagSelector>(0, 1, false, true);
    case SelectorType::LastOfType:
        consumeOptionalEmptyParens(lx_, "LastOfType");
        return std::make_shared<TagSelector>(0, 1, true, true);
    case SelectorType::OnlyChild:
        consumeOptionalEmptyParens(lx_, "OnlyChild");
        return std::make_shared<TagSelector>(false);
    case SelectorType::OnlyOfType:
        consumeOptionalEmptyParens(lx_, "OnlyOfType");
        return std::make_shared<TagSelector>(true);
    case SelectorType::Heading:
        return parseHeadingPseudo(lx_);
    case SelectorType::Dir:
        return parseDirPseudo(lx_);
    case SelectorType::Lang:
        return parseLangPseudo(lx_);
    default:
        throw lxml2::ParseException("Internal error, _operator:" + name, lx_.GetOffset());
    }
}

SelectorPtr SelectorParser::ParseAttributeSelector()
{
    if (!lx_.TryMatch('['))
    {
        throw lxml2::ParseException("expected attribute selector ([attribute]), found invalid char", lx_.GetOffset());
    }

    lx_.SkipSpaceCmts();
    Selector::NsMode nsMode = Selector::NsMode::None;
    std::string nsPrefix;
    std::string key = parseAttributeName(lx_, nsMode, nsPrefix);
    lx_.SkipSpaceCmts();

    if (lx_.EndOfFile())
    {
        throw lxml2::ParseException("unexpected EOF in attribute selector", lx_.GetOffset());
    }

    if (lx_.CurrentChar() == ']')
    {
        lx_.ConsumeChar();
        return std::make_shared<AttributeSelector>(AttributeSelector::Operator::Exists, key, "", false, nsMode, nsPrefix);
    }

    std::string op = parseAttributeOperator(lx_, key);
    lx_.SkipSpaceCmts();
    if (lx_.EndOfFile())
    {
        throw lxml2::ParseException("unexpected EOF in attribute selector", lx_.GetOffset());
    }

    std::string value = parseAttributeValue(lx_, op);

    bool icase = false;
    if (lx_.TryConsumeSpaced<false>('i') || lx_.TryConsumeSpaced<false>('I'))
    {
        icase = true;
    }
    else
    {
        (void)(lx_.TryConsumeSpaced<false>('s') || lx_.TryConsumeSpaced<false>('S'));
    }
    lx_.SkipSpaceCmts();

    if (lx_.EndOfFile() || lx_.CurrentChar() != ']')
    {
        throw lxml2::ParseException("expected attribute selector ([attribute]), found invalid char", lx_.GetOffset());
    }

    lx_.ConsumeChar();
    return std::make_shared<AttributeSelector>(mapAttributeOperator(op, lx_.GetOffset()), key, value, icase, nsMode, nsPrefix);
}

SelectorPtr SelectorParser::ParseClassSelector()
{
    if (!lx_.TryMatch('.'))
    {
        throw lxml2::ParseException("expected class selector (.class), found invalid char", lx_.GetOffset());
    }
    return std::make_shared<AttributeSelector>(AttributeSelector::Operator::Includes, "class", lx_.ReadIdentifier(), false);
}

SelectorPtr SelectorParser::ParseIdSelector()
{
    if (!lx_.TryMatch('#'))
    {
        throw lxml2::ParseException("expected id selector (#id), found invalid char", lx_.GetOffset());
    }
    return std::make_shared<AttributeSelector>(AttributeSelector::Operator::Equals, "id", lx_.ReadName(), false);
}

SelectorPtr SelectorParser::ParseTypeSelector()
{
    std::string ident = lx_.ReadIdentifier();
    if (lx_.IsAnyOf('|'))
    {
        lx_.ConsumeChar();
        if (lx_.IsAnyOf('*'))
        {
            lx_.ConsumeChar();
            return std::make_shared<TagSelector>("*", Selector::NsMode::Prefix, ident);
        }
        return std::make_shared<TagSelector>(lx_.ReadIdentifier(), Selector::NsMode::Prefix, ident);
    }
    return std::make_shared<TagSelector>(ident);
}
#include "Parser.h"
#include "Helpers.h"
#include "Exceptions.h"

#include "AttributeSelector.h"
#include "BinarySelector.h"
#include "TagSelector.h"
#include "TextSelector.h"
#include "UnarySelector.h"
#include <unordered_map>
#include <sstream>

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

    std::string_view trimAscii(std::string_view sv)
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
    int bracketDepth = 0;
    char quote = 0;

    while (lx_.HasRemaining())
    {
        char c = lx_.CurrentChar();
        if (quote != 0)
        {
            lx_.ConsumeChar();
            if (c == '\\' && lx_.HasRemaining())
            {
                lx_.ConsumeChar();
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
            lx_.ConsumeChar();
        }
        else if (c == '\\')
        {
            lx_.ConsumeChar();
            if (lx_.HasRemaining())
            {
                lx_.ConsumeChar();
            }
        }
        else if (c == '(')
        {
            ++parenDepth;
            lx_.ConsumeChar();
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
            lx_.ConsumeChar();
        }
        else if (c == '[')
        {
            ++bracketDepth;
            lx_.ConsumeChar();
        }
        else if (c == ']')
        {
            if (bracketDepth > 0)
            {
                --bracketDepth;
            }
            lx_.ConsumeChar();
        }
        else
        {
            lx_.ConsumeChar();
        }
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
    bool allSimpleDescendant = true;
    SelectorPtr simpleCombined = nullptr;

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
            allSimpleDescendant = false;
        }

        SelectorPtr first = sub.ParseSimpleSelectorSequence();
        SelectorPtr full = sub.ParseSelectorChain(first);
        sub.lx_.SkipSpaceCmts();
        if (sub.lx_.HasRemaining())
        {
            throw lxml2::ParseException("Unexpected trailing tokens in :has() selector", lx_.GetOffset());
        }

        SelectorPtr scopeSel = std::make_shared<TagSelector>(TagSelector::Operator::Scope);
        SelectorParser anchorSub(trimmed, depth_);
        anchorSub.lx_.SkipSpaceCmts();
        if (anchorSub.lx_.IsAnyOf('>', '+', '~'))
        {
            anchorSub.lx_.ConsumeChar();
            anchorSub.lx_.SkipSpaceCmts();
        }
        SelectorPtr anchorFirst = anchorSub.ParseSimpleSelectorSequence();
        SelectorPtr anchoredRoot = makeCombinatorSelector(comb, scopeSel, anchorFirst, lx_.GetOffset());
        SelectorPtr anchoredFull = anchorSub.ParseSelectorChain(anchoredRoot);

        branches.push_back(UnarySelector::HasBranch{comb, anchoredFull, std::string(trimmed)});
        simpleCombined = simpleCombined
                             ? std::make_shared<BinarySelector>(BinarySelector::Operator::Union, simpleCombined, full)
                             : full;
    }

    if (allSimpleDescendant && branches.size() == 1 && branches[0].selector)
    {
        return std::make_shared<UnarySelector>(std::move(branches));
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

    char c = lx_.CurrentChar();
    bool has_n = false;

    if (c == '+' || c == '-')
    {
        auto peek = lx_.PeekSubstring(2);
        if (peek.size() >= 2 && (peek[1] == 'n' || peek[1] == 'N'))
        {
            has_n = true;
            a = (c == '-') ? -1 : 1;
            lx_.Advance(2);
        }
    }

    if (!has_n)
    {
        if (c == 'n' || c == 'N')
        {
            has_n = true;
            a = 1;
            lx_.ConsumeChar();
        }
        else if (isAsciiDigit(c) || c == '+' || c == '-')
        {
            int num = lx_.ReadInteger();
            if (!lx_.EndOfFile() && (lx_.CurrentChar() == 'n' || lx_.CurrentChar() == 'N'))
            {
                has_n = true;
                a = num;
                lx_.ConsumeChar();
            }
            else
            {
                b = num;
                return;
            }
        }
        else
        {
            throw lxml2::ParseException("expected integer, but didn't find it", lx_.GetOffset());
        }
    }

    lx_.SkipSpaceCmts();
    if (lx_.EndOfFile() || lx_.CurrentChar() == ')')
    {
        b = 0;
        return;
    }

    char signChar = lx_.CurrentChar();
    if (signChar == '+' || signChar == '-')
    {
        int sign = (signChar == '-') ? -1 : 1;
        lx_.ConsumeChar();
        lx_.SkipSpaceCmts();
        if (lx_.EndOfFile())
        {
            throw lxml2::ParseException("unexpected EOF while attempting to parse expression of form an+b", lx_.GetOffset());
        }
        if (!isAsciiDigit(lx_.CurrentChar()))
        {
            throw lxml2::ParseException("expected integer, but didn't find it", lx_.GetOffset());
        }
        b = sign * lx_.ReadInteger();
    }
    else
    {
        throw lxml2::ParseException("expected '+' or '-' after 'n'", lx_.GetOffset());
    }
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

#define CONSUME_PARENS_AND_CHECK(T)                                                                      \
    do {                                                                                                 \
        if (lx_.TryConsumeSpaced<true>('('))                                                             \
        {                                                                                                \
            if (!lx_.TryConsumeSpaced<false>(')'))                                                       \
            {                                                                                            \
                throw lxml2::ParseException("PseudoClass (" #T "): expected ')' but didn't find it", lx_.GetOffset()); \
            }                                                                                            \
        }                                                                                                \
    } while (0)

    switch (type)
    {
    case SelectorType::Is:
    case SelectorType::Where:
    {
        DepthGuard guard(depth_, lx_.GetOffset());
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Is,Where): expected '(' but didn't find it", lx_.GetOffset());
        }

        SelectorPtr sel = ParseForgivingSelectorList();
        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Is,Where): expected ')' but didn't find it", lx_.GetOffset());
        }

        return std::make_shared<UnarySelector>(
            type == SelectorType::Is ? UnarySelector::Operator::Is : UnarySelector::Operator::Where,
            sel);
    }
    case SelectorType::Has:
    {
        DepthGuard guard(depth_, lx_.GetOffset());
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Has): expected '(' but didn't find it", lx_.GetOffset());
        }

        SelectorPtr sel = ParseRelativeSelectorList();
        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Has): expected ')' but didn't find it", lx_.GetOffset());
        }

        return sel;
    }
    case SelectorType::Not:
    case SelectorType::HasChild:
    {
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Not,HasChild): expected '(' but didn't find it", lx_.GetOffset());
        }

        SelectorPtr sel = ParseSelectorGroup();
        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Not,HasChild): expected ')' but didn't find it", lx_.GetOffset());
        }

        UnarySelector::Operator _operator = (type == SelectorType::Not)
                                                ? UnarySelector::Operator::Not
                                                : UnarySelector::Operator::HasChild;

        return std::make_shared<UnarySelector>(_operator, sel);
    }
    case SelectorType::Contains:
    case SelectorType::ContainsOwn:
    {
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Contains,ContainsOwn): expected '(' but didn't find it", lx_.GetOffset());
        }

        std::string value;
        char c = lx_.CurrentChar();
        if (c == '\'' || c == '"')
        {
            value = lx_.ReadString();
        }
        else
        {
            value = lx_.ReadIdentifier();
        }
        value = toLower(value);
        lx_.SkipSpaceCmts();

        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Contains,ContainsOwn): expected ')' but didn't find it", lx_.GetOffset());
        }

        TextSelector::Operator _operator = (type == SelectorType::Contains)
            ? TextSelector::Operator::Contains
            : TextSelector::Operator::OwnContains;
        return std::make_shared<TextSelector>(_operator, value);
    }
    case SelectorType::Matches:
    case SelectorType::MatchesOwn:
    {
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Matches,MatchesOwn): expected '(' but didn't find it", lx_.GetOffset());
        }

        lx_.SkipSpaceCmts();
        std::string value(lx_.ReadString());
        lx_.SkipSpaceCmts();

        if (value.length() > MAX_REGEX_LENGTH)
        {
            throw lxml2::ParseException("Regex pattern exceeds maximum allowed length", lx_.GetOffset());
        }

        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Matches,MatchesOwn): expected ')' but didn't find it", lx_.GetOffset());
        }

        TextSelector::Operator _operator = (type == SelectorType::Matches)
            ? TextSelector::Operator::Matches
            : TextSelector::Operator::MatchesOwn;
        return std::make_shared<TextSelector>(_operator, value);
    }
    case SelectorType::NthChild:
    case SelectorType::NthLastChild:
    case SelectorType::NthOfType:
    case SelectorType::NthLastOfType:
    {
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Nth's): expected '(' but didn't find it", lx_.GetOffset());
        }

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

        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Nth's): expected ')' but didn't find it", lx_.GetOffset());
        }

        bool Last = (type == SelectorType::NthLastChild || type == SelectorType::NthLastOfType);
        bool OfType = (type == SelectorType::NthOfType || type == SelectorType::NthLastOfType);

        return std::make_shared<TagSelector>(a, b, Last, OfType, filterSelector);
    }
    case SelectorType::FirstChild:
        CONSUME_PARENS_AND_CHECK(FirstChild);
        return std::make_shared<TagSelector>(0, 1, false, false);
    case SelectorType::LastChild:
        CONSUME_PARENS_AND_CHECK(LastChild);
        return std::make_shared<TagSelector>(0, 1, true, false);
    case SelectorType::FirstOfType:
        CONSUME_PARENS_AND_CHECK(FirstOfType);
        return std::make_shared<TagSelector>(0, 1, false, true);
    case SelectorType::LastOfType:
        CONSUME_PARENS_AND_CHECK(LastOfType);
        return std::make_shared<TagSelector>(0, 1, true, true);
    case SelectorType::OnlyChild:
        CONSUME_PARENS_AND_CHECK(OnlyChild);
        return std::make_shared<TagSelector>(false);
    case SelectorType::OnlyOfType:
        CONSUME_PARENS_AND_CHECK(OnlyOfType);
        return std::make_shared<TagSelector>(true);
    case SelectorType::Empty:
        CONSUME_PARENS_AND_CHECK(Empty);
        return std::make_shared<TagSelector>(TagSelector::Operator::Empty);
    case SelectorType::Root:
        CONSUME_PARENS_AND_CHECK(Root);
        return std::make_shared<TagSelector>(TagSelector::Operator::Root);
    case SelectorType::Scope:
        CONSUME_PARENS_AND_CHECK(Scope);
        return std::make_shared<TagSelector>(TagSelector::Operator::Scope);
    case SelectorType::Link:
        CONSUME_PARENS_AND_CHECK(Link);
        return std::make_shared<TagSelector>(TagSelector::Operator::Link);
    case SelectorType::Enabled:
        CONSUME_PARENS_AND_CHECK(Enabled);
        return std::make_shared<TagSelector>(TagSelector::Operator::Enabled);
    case SelectorType::Disabled:
        CONSUME_PARENS_AND_CHECK(Disabled);
        return std::make_shared<TagSelector>(TagSelector::Operator::Disabled);
    case SelectorType::Checked:
        CONSUME_PARENS_AND_CHECK(Checked);
        return std::make_shared<TagSelector>(TagSelector::Operator::Checked);
    case SelectorType::Required:
        CONSUME_PARENS_AND_CHECK(Required);
        return std::make_shared<TagSelector>(TagSelector::Operator::Required);
    case SelectorType::Optional:
        CONSUME_PARENS_AND_CHECK(Optional);
        return std::make_shared<TagSelector>(TagSelector::Operator::Optional);
    case SelectorType::ReadOnly:
        CONSUME_PARENS_AND_CHECK(ReadOnly);
        return std::make_shared<TagSelector>(TagSelector::Operator::ReadOnly);
    case SelectorType::ReadWrite:
        CONSUME_PARENS_AND_CHECK(ReadWrite);
        return std::make_shared<TagSelector>(TagSelector::Operator::ReadWrite);
    case SelectorType::PlaceholderShown:
        CONSUME_PARENS_AND_CHECK(PlaceholderShown);
        return std::make_shared<TagSelector>(TagSelector::Operator::PlaceholderShown);
    case SelectorType::Default:
        CONSUME_PARENS_AND_CHECK(Default);
        return std::make_shared<TagSelector>(TagSelector::Operator::Default);
    case SelectorType::Indeterminate:
        CONSUME_PARENS_AND_CHECK(Indeterminate);
        return std::make_shared<TagSelector>(TagSelector::Operator::Indeterminate);
    case SelectorType::Blank:
        CONSUME_PARENS_AND_CHECK(Blank);
        return std::make_shared<TagSelector>(TagSelector::Operator::Blank);
    case SelectorType::Open:
        CONSUME_PARENS_AND_CHECK(Open);
        return std::make_shared<TagSelector>(TagSelector::Operator::Open);
    case SelectorType::Closed:
        CONSUME_PARENS_AND_CHECK(Closed);
        return std::make_shared<TagSelector>(TagSelector::Operator::Closed);
    case SelectorType::Heading:
    {
        if (lx_.TryConsumeSpaced<true>('('))
        {
            std::vector<int> levels;
            while (true)
            {
                lx_.SkipSpaceCmts();
                levels.push_back(lx_.ReadInteger());
                lx_.SkipSpaceCmts();
                if (lx_.TryMatch(','))
                {
                    continue;
                }
                break;
            }
            if (!lx_.TryConsumeSpaced<false>(')'))
            {
                throw lxml2::ParseException("PseudoClass (Heading): expected ')' but didn't find it", lx_.GetOffset());
            }
            return std::make_shared<TagSelector>(TagSelector::Operator::Heading, std::move(levels));
        }
        return std::make_shared<TagSelector>(TagSelector::Operator::Heading);
    }
    case SelectorType::Dir:
    {
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Dir): expected '(' but didn't find it", lx_.GetOffset());
        }
        std::string dir = toLower(lx_.ReadIdentifier());
        if (dir != "ltr" && dir != "rtl")
        {
            throw lxml2::ParseException("PseudoClass (Dir): expected 'ltr' or 'rtl'", lx_.GetOffset());
        }
        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Dir): expected ')' but didn't find it", lx_.GetOffset());
        }
        return std::make_shared<TagSelector>(TagSelector::Operator::Dir, dir);
    }
    case SelectorType::Lang:
    {
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Lang): expected '(' but didn't find it", lx_.GetOffset());
        }
        std::vector<std::string> langs;
        while (true)
        {
            lx_.SkipSpaceCmts();
            std::string lang;
            if (lx_.IsAnyOf('\'', '"'))
            {
                lang = lx_.ReadString();
            }
            else if (lx_.IsAnyOf('*'))
            {
                lx_.ConsumeChar();
                lang = "*";
                if (lx_.HasRemaining() && (lx_.CurrentChar() == '-' || SelectorLexer::IsIdentifierChar(lx_.CurrentChar())))
                {
                    lang += lx_.ReadIdentifier();
                }
            }
            else
            {
                lang = lx_.ReadIdentifier();
                if (lx_.IsAnyOf('*'))
                {
                    lx_.ConsumeChar();
                    lang += '*';
                }
            }
            if (lang.empty())
            {
                throw lxml2::ParseException("PseudoClass (Lang): expected language but didn't find it", lx_.GetOffset());
            }
            langs.push_back(std::move(lang));
            lx_.SkipSpaceCmts();
            if (lx_.TryMatch(','))
            {
                continue;
            }
            break;
        }
        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Lang): expected ')' but didn't find it", lx_.GetOffset());
        }
        return std::make_shared<TagSelector>(TagSelector::Operator::Lang, std::move(langs));
    }
    default:
        throw lxml2::ParseException("Internal error, _operator:" + name, lx_.GetOffset());
    }
#undef CONSUME_PARENS_AND_CHECK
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
    std::string key;

    if (lx_.IsAnyOf('*'))
    {
        lx_.ConsumeChar();
        if (!lx_.TryMatch('|'))
        {
            throw lxml2::ParseException("expected '|' after '*' in attribute selector", lx_.GetOffset());
        }
        nsMode = Selector::NsMode::Any;
        key = lx_.ReadIdentifier();
    }
    else if (lx_.IsAnyOf('|'))
    {
        lx_.ConsumeChar();
        nsMode = Selector::NsMode::None;
        key = lx_.ReadIdentifier();
    }
    else
    {
        key = lx_.ReadIdentifier();
        if (lx_.CurrentChar() == '|' && lx_.PeekSubstring(2) != "|=")
        {
            lx_.ConsumeChar();
            nsMode = Selector::NsMode::Prefix;
            nsPrefix = std::move(key);
            key = lx_.ReadIdentifier();
        }
    }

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

    std::string _operator(lx_.PeekSubstring(2));
    lx_.Advance(2);

    if (_operator.empty())
    {
        throw lxml2::ParseException("unexpected EOF in attribute selector", lx_.GetOffset());
    }

    if (_operator[0] == '=')
    {
        _operator = "=";
        lx_.Advance(-1);
    }
    else if (_operator.size() < 2 || _operator[1] != '=')
    {
        std::stringstream ss;
        lx_.Advance(-static_cast<int>(_operator.size()) - 1);
        ss << "expected equality operator, found invalid char '" << lx_.PeekSubstring(10) << "' key: '" << key << "' ";
        throw lxml2::ParseException(ss.str(), lx_.GetOffset());
    }

    lx_.SkipSpaceCmts();

    if (lx_.EndOfFile())
    {
        throw lxml2::ParseException("unexpected EOF in attribute selector", lx_.GetOffset());
    }

    std::string value;
    if (_operator == "#=")
    {
        if (lx_.CurrentChar() != '/')
        {
            throw lxml2::ParseException("expected regex, found invalid char", lx_.GetOffset());
        }
        lx_.ConsumeChar();
        value = lx_.ReadRegex();
        if (value.length() > MAX_REGEX_LENGTH)
        {
            throw lxml2::ParseException("Regex pattern exceeds maximum allowed length", lx_.GetOffset());
        }
    }
    else
    {
        char c = lx_.CurrentChar();
        if (c == '\'' || c == '"')
        {
            value = lx_.ReadString();
        }
        else
        {
            value = lx_.ReadIdentifier();
        }
    }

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

#define OPERATOR_CASE(c, op)                       \
    case c:                                        \
        attr_op = AttributeSelector::Operator::op; \
        break;

    AttributeSelector::Operator attr_op;
    switch (_operator[0])
    {
        OPERATOR_CASE('=', Equals)
        OPERATOR_CASE('~', Includes)
        OPERATOR_CASE('|', DashMatch)
        OPERATOR_CASE('^', Prefix)
        OPERATOR_CASE('$', Suffix)
        OPERATOR_CASE('*', SubString)
        OPERATOR_CASE('#', Regex)
    default:
        throw lxml2::ParseException("unsupported _operator:" + _operator, lx_.GetOffset());
    }
#undef OPERATOR_CASE
    return std::make_shared<AttributeSelector>(attr_op, key, value, icase, nsMode, nsPrefix);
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
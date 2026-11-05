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
        Link,
        Lang,
        Enabled,
        Disabled,
        Checked
    };

    static const std::unordered_map<std::string_view, SelectorType> selectorNames = {
        {"not", SelectorType::Not},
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
        {"link", SelectorType::Link},
        {"any-link", SelectorType::Link},
        {"lang", SelectorType::Lang},
        {"enabled", SelectorType::Enabled},
        {"disabled", SelectorType::Disabled},
        {"checked", SelectorType::Checked}};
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

        bool success = true;
        switch (combinator)
        {
        case ' ':
            selector = std::make_shared<BinarySelector>(BinarySelector::Operator::Descendant, prev_selector, rselector);
            break;
        case '>':
            selector = std::make_shared<BinarySelector>(BinarySelector::Operator::Child, prev_selector, rselector);
            break;
        case '+':
            selector = std::make_shared<BinarySelector>(prev_selector, rselector, true);
            break;
        case '~':
            selector = std::make_shared<BinarySelector>(prev_selector, rselector, false);
            break;
        default:
            success = false;
            break;
        }
        if (!success)
        {
            throw lxml2::ParseException("invalid combinator", lx_.GetOffset());
        }
    }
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
    case SelectorType::Not:
    case SelectorType::Has:
    case SelectorType::HasChild:
    {
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Not,Has,HasChild): expected '(' but didn't find it", lx_.GetOffset());
        }

        SelectorPtr sel = ParseSelectorGroup();
        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Not,Has,HasChild): expected ')' but didn't find it", lx_.GetOffset());
        }

        UnarySelector::Operator _operator;
        switch (type)
        {
        case SelectorType::Not:
            _operator = UnarySelector::Operator::Not;
            break;
        case SelectorType::Has:
            _operator = UnarySelector::Operator::HasDescendant;
            break;
        case SelectorType::HasChild:
            _operator = UnarySelector::Operator::HasChild;
            break;
        default:
            throw lxml2::ParseException("Internal error, _operator:" + name, lx_.GetOffset());
        }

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

        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Nth's): expected ')' but didn't find it", lx_.GetOffset());
        }

        bool Last = (type == SelectorType::NthLastChild || type == SelectorType::NthLastOfType);
        bool OfType = (type == SelectorType::NthOfType || type == SelectorType::NthLastOfType);

        return std::make_shared<TagSelector>(a, b, Last, OfType);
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
    case SelectorType::Lang:
    {
        std::string lang;
        if (!lx_.TryConsumeSpaced<true>('('))
        {
            throw lxml2::ParseException("PseudoClass (Lang): expected '(' but didn't find it", lx_.GetOffset());
        }
        if (lx_.IsAnyOf('\'', '"'))
        {
            lang = lx_.ReadString();
        }
        else
        {
            lang = lx_.ReadIdentifier();
        }
        if (lang.empty())
        {
            throw lxml2::ParseException("PseudoClass (Lang): expected language but didn't find it", lx_.GetOffset());
        }
        if (!lx_.TryConsumeSpaced<false>(')'))
        {
            throw lxml2::ParseException("PseudoClass (Lang): expected ')' but didn't find it", lx_.GetOffset());
        }
        return std::make_shared<TagSelector>(TagSelector::Operator::Lang, lang);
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
    std::string key = lx_.ReadIdentifier();
    lx_.SkipSpaceCmts();

    if (lx_.EndOfFile())
    {
        throw lxml2::ParseException("unexpected EOF in attribute selector", lx_.GetOffset());
    }

    if (lx_.CurrentChar() == ']')
    {
        lx_.ConsumeChar();
        return std::make_shared<AttributeSelector>(AttributeSelector::Operator::Exists, key, "", false);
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

    bool icase = true;
    if (lx_.TryConsumeSpaced<false>('s') || lx_.TryConsumeSpaced<false>('S'))
    {
        icase = false;
    }
    else
    {
        (void)(lx_.TryConsumeSpaced<false>('i') || lx_.TryConsumeSpaced<false>('I'));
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
    return std::make_shared<AttributeSelector>(attr_op, key, value, icase);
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
    return std::make_shared<TagSelector>(lx_.ReadIdentifier());
}
#include "xpath/XPathLexer.h"
#include "Helpers.h"

namespace lxml2::xpath
{

namespace
{

bool isNCNameStart(unsigned char c) noexcept
{
    return isAsciiAlpha(static_cast<char>(c)) || c == '_' || c >= 0x80;
}

bool isNCNameChar(unsigned char c) noexcept
{
    return isNCNameStart(c) || isAsciiDigit(static_cast<char>(c)) || c == '-' || c == '.';
}

} // namespace

XPathLexer::XPathLexer(std::string_view input) : input_(input)
{
    if (input_.size() > MAX_XPATH_LENGTH)
    {
        throw lxml2::ParseException("XPath expression exceeds maximum length", MAX_XPATH_LENGTH);
    }
}

void XPathLexer::skipWhitespaceAndComments()
{
    while (pos_ < input_.size())
    {
        if (isAsciiSpace(input_[pos_]))
        {
            ++pos_;
            continue;
        }
        if (pos_ + 1 < input_.size() && input_[pos_] == '(' && input_[pos_ + 1] == ':')
        {
            std::size_t commentStart = pos_;
            pos_ += 2;
            int depth = 1;
            while (pos_ < input_.size() && depth > 0)
            {
                if (pos_ + 1 < input_.size() && input_[pos_] == '(' && input_[pos_ + 1] == ':')
                {
                    ++depth;
                    pos_ += 2;
                }
                else if (pos_ + 1 < input_.size() && input_[pos_] == ':' && input_[pos_ + 1] == ')')
                {
                    --depth;
                    pos_ += 2;
                }
                else
                {
                    ++pos_;
                }
            }
            if (depth > 0)
            {
                throw lxml2::ParseException("Unterminated XPath comment", commentStart);
            }
            continue;
        }
        break;
    }
}

Token XPathLexer::readString(char quote)
{
    std::size_t startOffset = pos_;
    ++pos_; // skip opening quote
    std::string value;
    while (pos_ < input_.size())
    {
        char c = input_[pos_++];
        if (c == quote)
        {
            if (pos_ < input_.size() && input_[pos_] == quote)
            {
                value.push_back(quote);
                ++pos_;
                continue;
            }
            return Token{TokenType::String, std::move(value), startOffset};
        }
        value.push_back(c);
    }
    throw lxml2::ParseException("Unterminated string literal", startOffset);
}

Token XPathLexer::readNumber()
{
    std::size_t startOffset = pos_;
    bool hasDot = false;
    bool hasExp = false;

    if (input_[pos_] == '.')
    {
        hasDot = true;
        ++pos_;
    }

    while (pos_ < input_.size() && isAsciiDigit(input_[pos_]))
    {
        ++pos_;
    }

    if (!hasDot && pos_ < input_.size() && input_[pos_] == '.')
    {
        // Only consume '.' as decimal point if not '..'
        if (pos_ + 1 >= input_.size() || input_[pos_ + 1] != '.')
        {
            hasDot = true;
            ++pos_;
            while (pos_ < input_.size() && isAsciiDigit(input_[pos_]))
            {
                ++pos_;
            }
        }
    }

    if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E'))
    {
        hasExp = true;
        ++pos_;
        if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-'))
        {
            ++pos_;
        }
        if (pos_ >= input_.size() || !isAsciiDigit(input_[pos_]))
        {
            throw lxml2::ParseException("Invalid exponent in numeric literal", startOffset);
        }
        while (pos_ < input_.size() && isAsciiDigit(input_[pos_]))
        {
            ++pos_;
        }
    }

    TokenType tt = hasExp ? TokenType::Double : (hasDot ? TokenType::Decimal : TokenType::Integer);
    return Token{tt, std::string(input_.substr(startOffset, pos_ - startOffset)), startOffset};
}

Token XPathLexer::readEQName(std::size_t startOffset)
{
    // input_[pos_] == '{' after 'Q'
    ++pos_; // skip '{'
    while (pos_ < input_.size() && input_[pos_] != '}')
    {
        if (input_[pos_] == '{')
        {
            throw lxml2::ParseException("Unexpected '{' inside EQName URI", pos_);
        }
        ++pos_;
    }
    if (pos_ >= input_.size())
    {
        throw lxml2::ParseException("Unterminated EQName brace", startOffset);
    }
    ++pos_; // skip '}'
    if (pos_ < input_.size() && input_[pos_] == '*')
    {
        ++pos_;
    }
    else if (pos_ < input_.size() && isNCNameStart(static_cast<unsigned char>(input_[pos_])))
    {
        while (pos_ < input_.size() && isNCNameChar(static_cast<unsigned char>(input_[pos_])))
        {
            ++pos_;
        }
    }
    else
    {
        throw lxml2::ParseException("Expected local name or '*' after EQName '}'", pos_);
    }
    return Token{TokenType::EQName, std::string(input_.substr(startOffset, pos_ - startOffset)), startOffset};
}

Token XPathLexer::readNameOrKeyword()
{
    std::size_t startOffset = pos_;
    if (input_[pos_] == 'Q' && pos_ + 1 < input_.size() && input_[pos_ + 1] == '{')
    {
        ++pos_;
        return readEQName(startOffset);
    }

    while (pos_ < input_.size() && isNCNameChar(static_cast<unsigned char>(input_[pos_])))
    {
        ++pos_;
    }

    // Check for prefix:local (only if ':' is followed by NCNameStart, not '::' or ':=')
    if (pos_ + 1 < input_.size() && input_[pos_] == ':' &&
        isNCNameStart(static_cast<unsigned char>(input_[pos_ + 1])))
    {
        ++pos_;
        while (pos_ < input_.size() && isNCNameChar(static_cast<unsigned char>(input_[pos_])))
        {
            ++pos_;
        }
    }

    return Token{TokenType::QName, std::string(input_.substr(startOffset, pos_ - startOffset)), startOffset};
}

std::vector<Token> XPathLexer::tokenize()
{
    std::vector<Token> tokens;
    while (true)
    {
        skipWhitespaceAndComments();
        if (pos_ >= input_.size())
        {
            tokens.push_back(Token{TokenType::Eof, "", pos_});
            break;
        }

        std::size_t start = pos_;
        char c = input_[pos_];

        if (c == '\'' || c == '"')
        {
            tokens.push_back(readString(c));
            continue;
        }

        if (isAsciiDigit(c) || (c == '.' && pos_ + 1 < input_.size() && isAsciiDigit(input_[pos_ + 1])))
        {
            tokens.push_back(readNumber());
            continue;
        }

        if (c == '$')
        {
            ++pos_;
            if (pos_ >= input_.size())
            {
                throw lxml2::ParseException("Expected variable name after '$'", start);
            }
            if (input_[pos_] == 'Q' && pos_ + 1 < input_.size() && input_[pos_ + 1] == '{')
            {
                ++pos_;
                Token eq = readEQName(start + 1);
                tokens.push_back(Token{TokenType::VarName, std::move(eq.text), start});
                continue;
            }
            if (!isNCNameStart(static_cast<unsigned char>(input_[pos_])))
            {
                throw lxml2::ParseException("Invalid variable name after '$'", start);
            }
            Token q = readNameOrKeyword();
            tokens.push_back(Token{TokenType::VarName, std::move(q.text), start});
            continue;
        }

        if (isNCNameStart(static_cast<unsigned char>(c)))
        {
            tokens.push_back(readNameOrKeyword());
            continue;
        }

        // Multi-character operators
        if (pos_ + 1 < input_.size())
        {
            char next = input_[pos_ + 1];
            if (c == ':' && next == ':') { pos_ += 2; tokens.push_back({TokenType::AxisSep, "::", start}); continue; }
            if (c == ':' && next == '=') { pos_ += 2; tokens.push_back({TokenType::Assign, ":=", start}); continue; }
            if (c == '/' && next == '/') { pos_ += 2; tokens.push_back({TokenType::DoubleSlash, "//", start}); continue; }
            if (c == '|' && next == '|') { pos_ += 2; tokens.push_back({TokenType::Concat, "||", start}); continue; }
            if (c == '=' && next == '>') { pos_ += 2; tokens.push_back({TokenType::Arrow, "=>", start}); continue; }
            if (c == '!' && next == '=') { pos_ += 2; tokens.push_back({TokenType::Ne, "!=", start}); continue; }
            if (c == '<' && next == '=') { pos_ += 2; tokens.push_back({TokenType::Le, "<=", start}); continue; }
            if (c == '<' && next == '<') { pos_ += 2; tokens.push_back({TokenType::NodeBefore, "<<", start}); continue; }
            if (c == '>' && next == '=') { pos_ += 2; tokens.push_back({TokenType::Ge, ">=", start}); continue; }
            if (c == '>' && next == '>') { pos_ += 2; tokens.push_back({TokenType::NodeAfter, ">>", start}); continue; }
            if (c == '.' && next == '.') { pos_ += 2; tokens.push_back({TokenType::DotDot, "..", start}); continue; }
        }

        ++pos_;
        switch (c)
        {
        case '/': tokens.push_back({TokenType::Slash, "/", start}); break;
        case '|': tokens.push_back({TokenType::Pipe, "|", start}); break;
        case '!': tokens.push_back({TokenType::Bang, "!", start}); break;
        case '.': tokens.push_back({TokenType::Dot, ".", start}); break;
        case '@': tokens.push_back({TokenType::At, "@", start}); break;
        case '*': tokens.push_back({TokenType::Star, "*", start}); break;
        case '+': tokens.push_back({TokenType::Plus, "+", start}); break;
        case '-': tokens.push_back({TokenType::Minus, "-", start}); break;
        case '=': tokens.push_back({TokenType::Eq, "=", start}); break;
        case '<': tokens.push_back({TokenType::Lt, "<", start}); break;
        case '>': tokens.push_back({TokenType::Gt, ">", start}); break;
        case ':': tokens.push_back({TokenType::Colon, ":", start}); break;
        case '?': tokens.push_back({TokenType::Question, "?", start}); break;
        case '#': tokens.push_back({TokenType::Hash, "#", start}); break;
        case ',': tokens.push_back({TokenType::Comma, ",", start}); break;
        case '(': tokens.push_back({TokenType::OpenParen, "(", start}); break;
        case ')': tokens.push_back({TokenType::CloseParen, ")", start}); break;
        case '[': tokens.push_back({TokenType::OpenBracket, "[", start}); break;
        case ']': tokens.push_back({TokenType::CloseBracket, "]", start}); break;
        case '{': tokens.push_back({TokenType::OpenBrace, "{", start}); break;
        case '}': tokens.push_back({TokenType::CloseBrace, "}", start}); break;
        default:
            throw lxml2::ParseException(std::string("Unexpected character '") + c + "'", start);
        }
    }
    return tokens;
}

} // namespace lxml2::xpath

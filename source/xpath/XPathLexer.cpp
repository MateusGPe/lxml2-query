#include "xpath/XPathLexer.h"
#include "Helpers.h"

#include <utf8proc.h>

namespace lxml2::xpath
{

namespace
{

bool isNCNameStartCodepoint(utf8proc_int32_t cp) noexcept
{
    if (cp < 0x80)
    {
        return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || cp == '_';
    }
    if ((cp >= 0xC0 && cp <= 0xD6) || (cp >= 0xD8 && cp <= 0xF6) || (cp >= 0xF8 && cp <= 0x2FF) ||
        (cp >= 0x370 && cp <= 0x37D) || (cp >= 0x37F && cp <= 0x1FFF) ||
        (cp >= 0x200C && cp <= 0x200D) || (cp >= 0x2070 && cp <= 0x218F) ||
        (cp >= 0x2C00 && cp <= 0x2FEF) || (cp >= 0x3001 && cp <= 0xD7FF) ||
        (cp >= 0xF900 && cp <= 0xFDCF) || (cp >= 0xFDF0 && cp <= 0xFFFD) ||
        (cp >= 0x10000 && cp <= 0xEFFFF))
    {
        auto cat = utf8proc_category(cp);
        return cat == UTF8PROC_CATEGORY_LU || cat == UTF8PROC_CATEGORY_LL ||
               cat == UTF8PROC_CATEGORY_LT || cat == UTF8PROC_CATEGORY_LM ||
               cat == UTF8PROC_CATEGORY_LO || cat == UTF8PROC_CATEGORY_NL ||
               cat == UTF8PROC_CATEGORY_PC || cp == 0x200C || cp == 0x200D;
    }
    return false;
}

bool isNCNameCharCodepoint(utf8proc_int32_t cp) noexcept
{
    if (cp < 0x80)
    {
        return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
               (cp >= '0' && cp <= '9') || cp == '_' || cp == '-' || cp == '.';
    }
    if (isNCNameStartCodepoint(cp) || cp == 0x00B7)
    {
        return true;
    }
    auto cat = utf8proc_category(cp);
    return cat == UTF8PROC_CATEGORY_MN || cat == UTF8PROC_CATEGORY_MC ||
           cat == UTF8PROC_CATEGORY_ND || cat == UTF8PROC_CATEGORY_PC;
}

std::size_t peekNCNameStart(std::string_view input, std::size_t pos) noexcept
{
    if (pos >= input.size()) return 0;
    auto b = static_cast<unsigned char>(input[pos]);
    if (b < 0x80)
    {
        return isNCNameStartCodepoint(static_cast<utf8proc_int32_t>(b)) ? 1 : 0;
    }
    utf8proc_int32_t cp = -1;
    utf8proc_ssize_t len = utf8proc_iterate(
        reinterpret_cast<const utf8proc_uint8_t *>(input.data() + pos),
        static_cast<utf8proc_ssize_t>(input.size() - pos),
        &cp);
    if (len <= 0 || cp < 0) return 0;
    return isNCNameStartCodepoint(cp) ? static_cast<std::size_t>(len) : 0;
}

std::size_t peekNCNameChar(std::string_view input, std::size_t pos) noexcept
{
    if (pos >= input.size()) return 0;
    auto b = static_cast<unsigned char>(input[pos]);
    if (b < 0x80)
    {
        return isNCNameCharCodepoint(static_cast<utf8proc_int32_t>(b)) ? 1 : 0;
    }
    utf8proc_int32_t cp = -1;
    utf8proc_ssize_t len = utf8proc_iterate(
        reinterpret_cast<const utf8proc_uint8_t *>(input.data() + pos),
        static_cast<utf8proc_ssize_t>(input.size() - pos),
        &cp);
    if (len <= 0 || cp < 0) return 0;
    return isNCNameCharCodepoint(cp) ? static_cast<std::size_t>(len) : 0;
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

    if (pos_ < input_.size() && peekNCNameStart(input_, pos_) > 0)
    {
        throw lxml2::ParseException("Numeric literal cannot be immediately followed by NCName", pos_);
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
    else if (std::size_t len = peekNCNameStart(input_, pos_); len > 0)
    {
        pos_ += len;
        while (std::size_t clen = peekNCNameChar(input_, pos_))
        {
            pos_ += clen;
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

    std::size_t startLen = peekNCNameStart(input_, pos_);
    if (startLen == 0)
    {
        throw lxml2::ParseException("Invalid NCName start character", pos_);
    }
    pos_ += startLen;
    while (std::size_t clen = peekNCNameChar(input_, pos_))
    {
        pos_ += clen;
    }

    // Check for prefix:local (only if ':' is followed by NCNameStart, not '::' or ':=')
    if (pos_ + 1 < input_.size() && input_[pos_] == ':' &&
        peekNCNameStart(input_, pos_ + 1) > 0)
    {
        ++pos_;
        while (std::size_t clen = peekNCNameChar(input_, pos_))
        {
            pos_ += clen;
        }
    }

    return Token{TokenType::QName, std::string(input_.substr(startOffset, pos_ - startOffset)), startOffset};
}

std::vector<Token> XPathLexer::tokenize()
{
    std::vector<Token> tokens;
    auto pushToken = [&](Token tok, bool hadSpaceBefore) {
        tok.spaceBefore = hadSpaceBefore;
        if (!tokens.empty() && hadSpaceBefore)
        {
            tokens.back().spaceAfter = true;
        }
        tokens.push_back(std::move(tok));
    };

    while (true)
    {
        std::size_t beforeSkip = pos_;
        skipWhitespaceAndComments();
        bool hadSpaceBefore = (pos_ > beforeSkip);

        if (pos_ >= input_.size())
        {
            if (!tokens.empty() && hadSpaceBefore)
            {
                tokens.back().spaceAfter = true;
            }
            tokens.push_back(Token{TokenType::Eof, "", pos_, hadSpaceBefore, false});
            break;
        }

        std::size_t start = pos_;
        char c = input_[pos_];

        if (c == '\'' || c == '"')
        {
            pushToken(readString(c), hadSpaceBefore);
            continue;
        }

        if (isAsciiDigit(c) || (c == '.' && pos_ + 1 < input_.size() && isAsciiDigit(input_[pos_ + 1])))
        {
            pushToken(readNumber(), hadSpaceBefore);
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
                pushToken(Token{TokenType::VarName, std::move(eq.text), start}, hadSpaceBefore);
                continue;
            }
            if (peekNCNameStart(input_, pos_) == 0)
            {
                throw lxml2::ParseException("Invalid variable name after '$'", start);
            }
            Token q = readNameOrKeyword();
            pushToken(Token{TokenType::VarName, std::move(q.text), start}, hadSpaceBefore);
            continue;
        }

        if (peekNCNameStart(input_, pos_) > 0)
        {
            pushToken(readNameOrKeyword(), hadSpaceBefore);
            continue;
        }

        // Multi-character operators
        if (pos_ + 1 < input_.size())
        {
            char next = input_[pos_ + 1];
            if (c == ':' && next == ':') { pos_ += 2; pushToken({TokenType::AxisSep, "::", start}, hadSpaceBefore); continue; }
            if (c == ':' && next == '=') { pos_ += 2; pushToken({TokenType::Assign, ":=", start}, hadSpaceBefore); continue; }
            if (c == '/' && next == '/') { pos_ += 2; pushToken({TokenType::DoubleSlash, "//", start}, hadSpaceBefore); continue; }
            if (c == '|' && next == '|') { pos_ += 2; pushToken({TokenType::Concat, "||", start}, hadSpaceBefore); continue; }
            if (c == '=' && next == '>') { pos_ += 2; pushToken({TokenType::Arrow, "=>", start}, hadSpaceBefore); continue; }
            if (c == '!' && next == '=') { pos_ += 2; pushToken({TokenType::Ne, "!=", start}, hadSpaceBefore); continue; }
            if (c == '<' && next == '=') { pos_ += 2; pushToken({TokenType::Le, "<=", start}, hadSpaceBefore); continue; }
            if (c == '<' && next == '<') { pos_ += 2; pushToken({TokenType::NodeBefore, "<<", start}, hadSpaceBefore); continue; }
            if (c == '>' && next == '=') { pos_ += 2; pushToken({TokenType::Ge, ">=", start}, hadSpaceBefore); continue; }
            if (c == '>' && next == '>') { pos_ += 2; pushToken({TokenType::NodeAfter, ">>", start}, hadSpaceBefore); continue; }
            if (c == '.' && next == '.') { pos_ += 2; pushToken({TokenType::DotDot, "..", start}, hadSpaceBefore); continue; }
        }

        ++pos_;
        switch (c)
        {
        case '/': pushToken({TokenType::Slash, "/", start}, hadSpaceBefore); break;
        case '|': pushToken({TokenType::Pipe, "|", start}, hadSpaceBefore); break;
        case '!': pushToken({TokenType::Bang, "!", start}, hadSpaceBefore); break;
        case '.': pushToken({TokenType::Dot, ".", start}, hadSpaceBefore); break;
        case '@': pushToken({TokenType::At, "@", start}, hadSpaceBefore); break;
        case '*': pushToken({TokenType::Star, "*", start}, hadSpaceBefore); break;
        case '+': pushToken({TokenType::Plus, "+", start}, hadSpaceBefore); break;
        case '-': pushToken({TokenType::Minus, "-", start}, hadSpaceBefore); break;
        case '=': pushToken({TokenType::Eq, "=", start}, hadSpaceBefore); break;
        case '<': pushToken({TokenType::Lt, "<", start}, hadSpaceBefore); break;
        case '>': pushToken({TokenType::Gt, ">", start}, hadSpaceBefore); break;
        case ':': pushToken({TokenType::Colon, ":", start}, hadSpaceBefore); break;
        case '?': pushToken({TokenType::Question, "?", start}, hadSpaceBefore); break;
        case '#': pushToken({TokenType::Hash, "#", start}, hadSpaceBefore); break;
        case ',': pushToken({TokenType::Comma, ",", start}, hadSpaceBefore); break;
        case '(': pushToken({TokenType::OpenParen, "(", start}, hadSpaceBefore); break;
        case ')': pushToken({TokenType::CloseParen, ")", start}, hadSpaceBefore); break;
        case '[': pushToken({TokenType::OpenBracket, "[", start}, hadSpaceBefore); break;
        case ']': pushToken({TokenType::CloseBracket, "]", start}, hadSpaceBefore); break;
        case '{': pushToken({TokenType::OpenBrace, "{", start}, hadSpaceBefore); break;
        case '}': pushToken({TokenType::CloseBrace, "}", start}, hadSpaceBefore); break;
        default:
            throw lxml2::ParseException(std::string("Unexpected character '") + c + "'", start);
        }
    }
    return tokens;
}

} // namespace lxml2::xpath

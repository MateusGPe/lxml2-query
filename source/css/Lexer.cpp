#include "css/Lexer.h"
#include "Helpers.h"
#include "Exceptions.h"
#include <charconv>

char SelectorLexer::CurrentChar() const noexcept
{
    if (offset_ >= length_)
    {
        return '\0';
    }
    return input_[offset_];
}

bool SelectorLexer::HasRemaining() const noexcept
{
    return offset_ < length_;
}

bool SelectorLexer::EndOfFile() const noexcept
{
    return offset_ >= length_;
}

std::string_view SelectorLexer::PeekSubstring(size_t size) noexcept
{
    if (offset_ >= length_)
    {
        return "";
    }
    if (offset_ + size > length_)
    {
        size = length_ - offset_;
    }
    return input_.substr(offset_, size);
}

void SelectorLexer::Advance(int i) noexcept
{
    long long offset = static_cast<long long>(offset_) + i;
    if (offset < 0)
    {
        offset_ = 0;
        return;
    }
    if (static_cast<size_t>(offset) >= length_)
    {
        offset_ = length_;
        return;
    }
    offset_ = static_cast<size_t>(offset);
}

char SelectorLexer::ConsumeChar() noexcept
{
    if (offset_ >= length_)
    {
        return '\0';
    }

    char ch = input_[offset_];
    offset_++;
    return ch;
}

char SelectorLexer::PeekChar() const noexcept
{
    if (offset_ >= length_)
    {
        return '\0';
    }
    return input_[offset_];
}

void SelectorLexer::SkipComments() noexcept
{
    while (offset_ + 1 < length_ && input_[offset_] == '/' && input_[offset_ + 1] == '*')
    {
        std::size_t pos = input_.find("*/", offset_ + 2);
        if (pos == std::string_view::npos)
        {
            offset_ = length_;
            break; // Unclosed comment
        }
        offset_ = pos + 2;
    }
}

bool SelectorLexer::SkipSpaceCmts(bool *sawSpace) noexcept
{
    const std::size_t startOffset = offset_;

    while (offset_ < length_)
    {
        char ch_ = input_[offset_];
        if (isAsciiSpace(ch_))
        {
            if (sawSpace != nullptr)
            {
                *sawSpace = true;
            }
            offset_++;
        }
        else if (ch_ == '/' && length_ > (offset_ + 1) && input_[offset_ + 1] == '*')
        {
            SkipComments();
        }
        else
        {
            break;
        }
    }
    return offset_ > startOffset;
}

int SelectorLexer::ReadInteger()
{
    if (offset_ >= length_)
    {
        throw lxml2::ParseException("expected integer, found EOF instead", offset_);
    }

    const char *begin = input_.data() + offset_;
    const char *end = input_.data() + length_;
    std::size_t prefixLen = 0;

    if (begin < end && *begin == '+')
    {
        begin++;
        prefixLen = 1;
    }

    if (begin >= end)
    {
        throw lxml2::ParseException("expected integer, but didn't find it", offset_);
    }

    int i = 0;
    auto [ptr, ec] = std::from_chars(begin, end, i);

    if (ec == std::errc::invalid_argument || ptr == begin)
    {
        throw lxml2::ParseException("expected integer, but didn't find it", offset_);
    }
    if (ec == std::errc::result_out_of_range)
    {
        throw lxml2::ParseException("integer out of range", offset_);
    }

    offset_ += prefixLen + static_cast<std::size_t>(ptr - begin);
    return i;
}

std::string SelectorLexer::ReadString()
{
    const std::size_t length = input_.size();
    std::size_t offset = offset_;
    if (length < offset + 2)
    {
        throw lxml2::ParseException("expected string, found EOF instead", offset_);
    }

    char quote = input_[offset];
    offset++;

    std::string _string;

    while (offset < length)
    {
        char c = input_[offset];
        if (c == '\\')
        {
            if (length > offset + 1)
            {
                c = input_[offset + 1];
                if (c == '\r')
                {
                    if (length > offset + 2 && input_[offset + 2] == '\n')
                    {
                        offset += 3;
                        continue;
                    }
                }

                if (c == '\r' || c == '\n' || c == '\f')
                {
                    offset += 2;
                    continue;
                }
            }
            offset_ = offset;
            _string += ReadEscapeSequence();
            offset = offset_;
        }
        else if (c == quote)
        {
            break;
        }
        else if (c == '\r' || c == '\n' || c == '\f')
        {
            throw lxml2::ParseException("unexpected end of line in string", offset);
        }
        else
        {
            std::size_t start = offset;
            while (offset < input_.size())
            {
                c = input_[offset];
                if (c == quote || c == '\\' || c == '\r' || c == '\n' || c == '\f')
                {
                    break;
                }
                offset++;
            }
            _string.append(input_.substr(start, offset - start));
        }
    }

    if (offset >= length)
    {
        throw lxml2::ParseException("EOF in string", offset_);
    }

    offset++;
    offset_ = offset;

    return _string;
}

std::string SelectorLexer::ReadName()
{
    const std::size_t length = input_.size();
    std::size_t offset = offset_;
    std::string name;
    while (offset < length)
    {
        char c = input_[offset];

        if (IsIdentifierChar(c))
        {
            std::size_t start = offset;
            while (offset < length && IsIdentifierChar(input_[offset]))
            {
                offset++;
            }
            name.append(input_.substr(start, offset - start));
            continue;
        }

        if (c == '\\')
        {
            offset_ = offset;
            name += ReadEscapeSequence();
            offset = offset_;
            continue;
        }

        break;
    }

    if (name.empty())
    {
        throw lxml2::ParseException("expected name, found EOF instead", offset_);
    }

    offset_ = offset;
    return name;
}

std::string SelectorLexer::ReadRegex()
{
    std::string rgex;

    while (offset_ < input_.size())
    {
        if (input_[offset_] == '\\')
        {
            offset_++;
            if (offset_ < input_.size() && input_[offset_] == '/')
            {
                rgex += input_[offset_];
                offset_++;
                continue;
            }
            rgex += '\\';
            continue;
        }
        if (input_[offset_] == '/')
        {
            break;
        }
        rgex += input_[offset_];
        offset_++;
    }

    if (offset_ >= input_.size())
    {
        throw lxml2::ParseException("expected regex, found EOF instead", offset_);
    }

    if (input_[offset_] != '/')
    {
        throw lxml2::ParseException("expected regex end (/), found invalid char", offset_);
    }
    offset_++;
    return rgex;
}

std::string SelectorLexer::ReadIdentifier()
{
    bool startingDash = false;
    if (input_.size() > offset_ && input_[offset_] == '-')
    {
        startingDash = true;
        offset_++;
    }

    if (input_.size() <= offset_)
    {
        throw lxml2::ParseException("expected identifier, found EOF instead", offset_);
    }

    char c = input_[offset_];
    if (!IsIdentifierStartChar(c) && c != '\\')
    {
        throw lxml2::ParseException("expected identifier, found invalid char", offset_);
    }

    std::string name = ReadName();
    if (startingDash)
    {
        name = "-" + name;
    }

    return name;
}

bool SelectorLexer::IsIdentifierChar(char c) noexcept
{
    auto uc = static_cast<unsigned char>(c);
    return isAsciiAlnum(c) || (c == '_') || (c == '-') || (uc > 0x7F);
}

bool SelectorLexer::IsIdentifierStartChar(char c) noexcept
{
    auto uc = static_cast<unsigned char>(c);
    return isAsciiAlpha(c) || (c == '_') || (uc > 0x7F);
}

int SelectorLexer::HexDigitValue(char c) noexcept
{
    c = asciiToLower(c);

    if (c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }
    return -1;
}

std::string SelectorLexer::ReadEscapeSequence()
{
    if (input_.size() < offset_ + 2 || input_[offset_] != '\\')
    {
        throw lxml2::ParseException("invalid escape sequence", offset_);
    }

    offset_++;

    char c = input_[offset_];
    if (c == '\0')
    {
        throw lxml2::ParseException("invalid escape sequence", offset_);
    }
    if (c == '\r' || c == '\n' || c == '\f')
    {
        throw lxml2::ParseException("escaped line ending outside string", offset_);
    }

    int d = HexDigitValue(c);

    if (d < 0)
    {
        offset_++;
        return std::string(1, c);
    }

    std::string sequence;
    unsigned int codePoint = 0;
    std::size_t hexDigits = 0;
    const std::size_t maxOffset = std::min(offset_ + 6, input_.size());
    while (offset_ < maxOffset)
    {
        int hexValue = HexDigitValue(input_[offset_]);
        if (hexValue < 0)
        {
            break;
        }
        codePoint = (codePoint << 4) | static_cast<unsigned>(hexValue);
        hexDigits++;
        offset_++;
    }

    if (hexDigits == 0)
    {
        throw lxml2::ParseException("invalid hex escape sequence", offset_);
    }

    if (offset_ < input_.size())
    {
        char nextChar = input_[offset_];
        if (nextChar == ' ' || nextChar == '\t' || nextChar == '\n' || nextChar == '\f' || nextChar == '\r')
        {
            offset_++;
            if (nextChar == '\r' && offset_ < input_.size() && input_[offset_] == '\n')
            {
                offset_++;
            }
        }
    }

    if (codePoint == 0 || (codePoint >= 0xD800 && codePoint <= 0xDFFF) || codePoint > 0x10FFFF)
    {
        throw lxml2::ParseException("invalid Unicode code point", offset_);
    }

    if (codePoint <= 0x7F)
    {
        sequence.push_back(static_cast<char>(codePoint));
    }
    else if (codePoint <= 0x7FF)
    {
        sequence.push_back(static_cast<char>(0xC0 | ((codePoint >> 6) & 0x1F)));
        sequence.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    }
    else if (codePoint <= 0xFFFF)
    {
        sequence.push_back(static_cast<char>(0xE0 | ((codePoint >> 12) & 0x0F)));
        sequence.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        sequence.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    }
    else
    {
        sequence.push_back(static_cast<char>(0xF0 | ((codePoint >> 18) & 0x07)));
        sequence.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
        sequence.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        sequence.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    }

    return sequence;
}

size_t SelectorLexer::GetOffset() const noexcept
{
    return offset_;
}

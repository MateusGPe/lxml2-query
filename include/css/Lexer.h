#pragma once

#include "../Platform.h"
#include <string>
#include <string_view>
#include <cstddef>
#include <cctype>
#include "../Exceptions.h"

class LXQ_API SelectorLexer
{
public:
    SelectorLexer() = delete;
    explicit SelectorLexer(std::string_view input) noexcept
        : input_(input), length_(input.length()), offset_(0) {}

    [[nodiscard]] char CurrentChar() const noexcept;
    [[nodiscard]] bool HasRemaining() const noexcept;
    [[nodiscard]] bool EndOfFile() const noexcept;
    [[nodiscard]] std::string_view PeekSubstring(size_t size) noexcept;
    void Advance(int i) noexcept;
    [[nodiscard]] size_t GetOffset() const noexcept;
    char ConsumeChar() noexcept;
    [[nodiscard]] char PeekChar() const noexcept;

    template <typename... Args>
    bool TryMatch(Args... args) noexcept;

    template <typename T, typename... Args>
    [[nodiscard]] bool IsAnyOf(T value, Args... args) const noexcept;

    template <typename T, typename... Args>
    [[nodiscard]] bool IsNotAnyOf(T value, Args... args) const noexcept;

    bool SkipSpaceCmts(bool *sawSpace = nullptr) noexcept;
    void SkipComments() noexcept;
    int ReadInteger();
    std::string ReadString();
    std::string ReadName();
    std::string ReadRegex();
    std::string ReadIdentifier();

    template <bool skip_after>
    bool TryConsumeSpaced(const char c) noexcept;

    [[nodiscard]] static bool IsIdentifierChar(char c) noexcept;
    [[nodiscard]] static bool IsIdentifierStartChar(char c) noexcept;
    [[nodiscard]] static int HexDigitValue(char c) noexcept;
    std::string ReadEscapeSequence();

protected:
    const std::string_view input_;
    const std::size_t length_;
    std::size_t offset_;
};

template <typename... Args>
inline bool SelectorLexer::TryMatch(Args... args) noexcept
{
    if (offset_ < length_ && IsAnyOf(args...))
    {
        offset_++;
        return true;
    }
    return false;
}

template <typename T, typename... Args>
inline bool SelectorLexer::IsAnyOf(T value, Args... args) const noexcept
{
    if (offset_ >= length_)
    {
        return false;
    }
    if constexpr (sizeof...(args) > 0)
    {
        return value == input_[offset_] || IsAnyOf(args...);
    }
    return value == input_[offset_];
}

template <typename T, typename... Args>
inline bool SelectorLexer::IsNotAnyOf(T value, Args... args) const noexcept
{
    if (offset_ >= length_)
    {
        return false;
    }
    if constexpr (sizeof...(args) > 0)
    {
        return value != input_[offset_] && IsNotAnyOf(args...);
    }
    return value != input_[offset_];
}

template <bool skip_after>
inline bool SelectorLexer::TryConsumeSpaced(const char c) noexcept
{
    size_t offset = offset_;
    SkipSpaceCmts();
    if (offset_ >= length_ || input_[offset_] != c)
    {
        offset_ = offset;
        return false;
    }
    offset_++;
    if constexpr (skip_after)
    {
        SkipSpaceCmts();
    }
    return true;
}

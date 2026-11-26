#pragma once

#include "Platform.h"
#include "Exceptions.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace lxml2::xpath
{

enum class TokenType
{
    Eof,
    String,
    Integer,
    Decimal,
    Double,
    VarName,
    QName,
    EQName,
    AxisSep,      // ::
    Slash,        // /
    DoubleSlash,  // //
    Pipe,         // |
    Concat,       // ||
    Bang,         // !
    Arrow,        // =>
    Assign,       // :=
    Dot,          // .
    DotDot,       // ..
    At,           // @
    Star,         // *
    Plus,         // +
    Minus,        // -
    Eq,           // =
    Ne,           // !=
    Lt,           // <
    Le,           // <=
    Gt,           // >
    Ge,           // >=
    NodeBefore,   // <<
    NodeAfter,    // >>
    Colon,        // :
    Question,     // ?
    Hash,         // #
    Comma,        // ,
    OpenParen,    // (
    CloseParen,   // )
    OpenBracket,  // [
    CloseBracket, // ]
    OpenBrace,    // {
    CloseBrace    // }
};

struct LXQ_API Token
{
    TokenType type{TokenType::Eof};
    std::string text;
    std::size_t offset{0};
    bool spaceBefore{false};
    bool spaceAfter{false};
};

class LXQ_API XPathLexer
{
public:
    static constexpr std::size_t MAX_XPATH_LENGTH = 16384;

    explicit XPathLexer(std::string_view input);

    [[nodiscard]] std::vector<Token> tokenize();

private:
    void skipWhitespaceAndComments();
    Token readString(char quote);
    Token readNumber();
    Token readNameOrKeyword();
    Token readEQName(std::size_t startOffset);

    std::string_view input_;
    std::size_t pos_{0};
};

} // namespace lxml2::xpath

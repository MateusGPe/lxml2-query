#pragma once

#include "Platform.h"
#include "xpath/XPathAst.h"
#include "xpath/XPathLexer.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace lxml2::xpath
{

class LXQ_API XPathParser
{
public:
    static constexpr std::size_t MAX_XPATH_LENGTH = XPathLexer::MAX_XPATH_LENGTH;
    static constexpr std::size_t MAX_RECURSION_DEPTH = 128;

    [[nodiscard]] static XPathExprPtr Create(std::string_view input);

private:
    explicit XPathParser(std::vector<Token> tokens) noexcept
        : tokens_(std::move(tokens)) {}

    [[nodiscard]] const Token &peek(std::size_t lookahead = 0) const noexcept;
    const Token &advance() noexcept;
    [[nodiscard]] bool atEnd() const noexcept;
    [[nodiscard]] bool match(TokenType type) noexcept;
    [[nodiscard]] bool checkKeyword(std::string_view kw) const noexcept;
    bool matchKeyword(std::string_view kw) noexcept;
    const Token &expect(TokenType type, std::string_view msg);

    [[nodiscard]] XPathExprPtr parseExpr();
    [[nodiscard]] XPathExprPtr parseExprSingle();
    [[nodiscard]] XPathExprPtr parseFlworExpr();
    [[nodiscard]] XPathExprPtr parseTryCatchExpr();
    [[nodiscard]] XPathExprPtr parseQuantifiedExpr(bool isEvery);
    [[nodiscard]] XPathExprPtr parseIfExpr();
    [[nodiscard]] XPathExprPtr parseOrExpr();
    [[nodiscard]] XPathExprPtr parseAndExpr();
    [[nodiscard]] XPathExprPtr parseComparisonExpr();
    [[nodiscard]] XPathExprPtr parseStringConcatExpr();
    [[nodiscard]] XPathExprPtr parseRangeExpr();
    [[nodiscard]] XPathExprPtr parseAdditiveExpr();
    [[nodiscard]] XPathExprPtr parseMultiplicativeExpr();
    [[nodiscard]] XPathExprPtr parseUnionExpr();
    [[nodiscard]] XPathExprPtr parseIntersectExceptExpr();
    [[nodiscard]] XPathExprPtr parseInstanceOfExpr();
    [[nodiscard]] XPathExprPtr parseTreatExpr();
    [[nodiscard]] XPathExprPtr parseCastableExpr();
    [[nodiscard]] XPathExprPtr parseCastExpr();
    [[nodiscard]] XPathExprPtr parseArrowExpr();
    [[nodiscard]] XPathExprPtr parseUnaryExpr();
    [[nodiscard]] XPathExprPtr parseSimpleMapExpr();
    [[nodiscard]] XPathExprPtr parsePathExpr();
    [[nodiscard]] PathStep parseStepExpr();
    [[nodiscard]] NodeTest parseNodeTest(Axis axis);
    [[nodiscard]] XPathExprPtr parsePostfixExpr();
    [[nodiscard]] XPathExprPtr parsePrimaryExpr();
    [[nodiscard]] XPathExprPtr parseMapConstructor();
    [[nodiscard]] XPathExprPtr parseArrayConstructor(bool isCurly);
    [[nodiscard]] XPathExprPtr parseInlineFunction();
    [[nodiscard]] XPathExprPtr parseUnaryLookupExpr();
    [[nodiscard]] std::vector<XPathExprPtr> parseArgList();
    [[nodiscard]] SequenceType parseSequenceType(bool allowMultiOccurrence = true);
    [[nodiscard]] SequenceType parseItemType();

    void parseForClauses(std::vector<FlworClause> &clauses);
    void parseLetClauses(std::vector<FlworClause> &clauses);
    [[nodiscard]] SequenceType parseFunctionItemType();
    [[nodiscard]] SequenceType parseMapItemType();
    [[nodiscard]] SequenceType parseArrayItemType();
    [[nodiscard]] bool canStartPathStep() const;
    [[nodiscard]] NodeTest parseKindTest();
    void parseElementOrAttributeKindTest(NodeTest &test, bool isElement);

    std::vector<Token> tokens_;
    std::size_t pos_{0};
    std::size_t depth_{0};
};

} // namespace lxml2::xpath

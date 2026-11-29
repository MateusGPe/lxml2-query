#include "xpath/XPathParser.h"
#include "Helpers.h"

#include <charconv>
#include <cstdlib>
#include <fast_float/fast_float.h>
#include <optional>
#include <unordered_map>

namespace lxml2::xpath
{

namespace
{

struct ParserDepthGuard : lxml2::DepthGuard
{
    explicit ParserDepthGuard(std::size_t &d, std::size_t offset)
        : lxml2::DepthGuard(d, XPathParser::MAX_RECURSION_DEPTH, "Maximum XPath nesting depth exceeded", offset) {}
};

std::optional<Axis> parseAxisName(std::string_view name) noexcept
{
    static const std::unordered_map<std::string_view, Axis> axisMap = {
        {"child", Axis::Child},
        {"descendant", Axis::Descendant},
        {"parent", Axis::Parent},
        {"ancestor", Axis::Ancestor},
        {"following-sibling", Axis::FollowingSibling},
        {"preceding-sibling", Axis::PrecedingSibling},
        {"following", Axis::Following},
        {"preceding", Axis::Preceding},
        {"attribute", Axis::Attribute},
        {"namespace", Axis::Namespace},
        {"self", Axis::Self},
        {"descendant-or-self", Axis::DescendantOrSelf},
        {"ancestor-or-self", Axis::AncestorOrSelf}};
    auto it = axisMap.find(name);
    return it != axisMap.end() ? std::optional<Axis>(it->second) : std::nullopt;
}

bool isKindTestName(std::string_view name) noexcept
{
    return name == "node" || name == "text" || name == "comment" ||
           name == "processing-instruction" || name == "element" ||
           name == "attribute" || name == "document-node" ||
           name == "namespace-node";
}

bool isReservedFunctionName(std::string_view name) noexcept
{
    return name == "if" || name == "switch" || name == "typeswitch" ||
           name == "node" || name == "text" || name == "comment" ||
           name == "processing-instruction" || name == "element" ||
           name == "attribute" || name == "document-node" ||
           name == "namespace-node" || name == "function" ||
           name == "array" || name == "map";
}

std::pair<std::string, std::string> splitQName(std::string_view qname)
{
    auto colon = qname.find(':');
    if (colon == std::string_view::npos)
    {
        return {"", std::string(qname)};
    }
    return {std::string(qname.substr(0, colon)), std::string(qname.substr(colon + 1))};
}

std::pair<std::string, std::string> splitEQName(std::string_view eqname)
{
    auto closeBrace = eqname.find('}');
    std::string uri(eqname.substr(2, closeBrace - 2));
    std::string local(eqname.substr(closeBrace + 1));
    return {std::move(uri), std::move(local)};
}

int64_t parseInt64Checked(std::string_view text, std::size_t offset)
{
    int64_t val = 0;
    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), val);
    if (ec != std::errc{} || ptr != text.data() + text.size())
    {
        throw lxml2::ParseException("Integer literal out of range: " + std::string(text), offset);
    }
    return val;
}

double parseDoubleChecked(std::string_view text, std::size_t offset)
{
    double val = 0.0;
    auto [ptr, ec] = fast_float::from_chars(text.data(), text.data() + text.size(), val);
    if (ec != std::errc{} || ptr != text.data() + text.size())
    {
        throw lxml2::ParseException("Floating-point literal out of range: " + std::string(text), offset);
    }
    return val;
}

bool isBinaryOperatorKeyword(std::string_view kw) noexcept
{
    return kw == "and" || kw == "or" || kw == "div" || kw == "idiv" ||
           kw == "mod" || kw == "to" || kw == "union" || kw == "intersect" ||
           kw == "except" || kw == "eq" || kw == "ne" || kw == "lt" ||
           kw == "le" || kw == "gt" || kw == "ge" || kw == "is";
}

} // namespace

XPathExprPtr XPathParser::Create(std::string_view input)
{
    XPathLexer lexer(input);
    auto tokens = lexer.tokenize();
    if (tokens.size() <= 1 && tokens[0].type == TokenType::Eof)
    {
        throw lxml2::ParseException("Empty XPath expression", 0);
    }

    XPathParser parser(std::move(tokens));
    XPathExprPtr expr = parser.parseExpr();
    if (!parser.atEnd())
    {
        const auto &tok = parser.peek();
        throw lxml2::ParseException("Unexpected token '" + tok.text + "'", tok.offset);
    }
    return expr;
}

const Token &XPathParser::peek(std::size_t lookahead) const noexcept
{
    std::size_t idx = pos_ + lookahead;
    if (idx >= tokens_.size())
    {
        return tokens_.back();
    }
    return tokens_[idx];
}

const Token &XPathParser::advance() noexcept
{
    const Token &cur = peek();
    if (pos_ + 1 < tokens_.size())
    {
        ++pos_;
    }
    return cur;
}

bool XPathParser::atEnd() const noexcept
{
    return peek().type == TokenType::Eof;
}

bool XPathParser::match(TokenType type) noexcept
{
    if (peek().type == type)
    {
        advance();
        return true;
    }
    return false;
}

bool XPathParser::checkKeyword(std::string_view kw) const noexcept
{
    const auto &t = peek();
    return t.type == TokenType::QName && t.text == kw;
}

bool XPathParser::matchKeyword(std::string_view kw) noexcept
{
    if (checkKeyword(kw))
    {
        advance();
        return true;
    }
    return false;
}

const Token &XPathParser::expect(TokenType type, std::string_view msg)
{
    const auto &t = peek();
    if (t.type != type)
    {
        throw lxml2::ParseException(std::string(msg), t.offset);
    }
    return advance();
}

XPathExprPtr XPathParser::parseExpr()
{
    ParserDepthGuard guard(depth_, peek().offset);
    std::vector<XPathExprPtr> items;
    items.push_back(parseExprSingle());
    while (match(TokenType::Comma))
    {
        items.push_back(parseExprSingle());
    }
    if (items.size() == 1)
    {
        return items[0];
    }
    return std::make_shared<SequenceExpr>(std::move(items));
}

XPathExprPtr XPathParser::parseExprSingle()
{
    ParserDepthGuard guard(depth_, peek().offset);

    if ((checkKeyword("for") || checkKeyword("let")) && peek(1).type == TokenType::VarName)
    {
        return parseFlworExpr();
    }
    if (checkKeyword("try") && peek(1).type == TokenType::OpenBrace)
    {
        return parseTryCatchExpr();
    }
    if (checkKeyword("some") && peek(1).type == TokenType::VarName)
    {
        return parseQuantifiedExpr(false);
    }
    if (checkKeyword("every") && peek(1).type == TokenType::VarName)
    {
        return parseQuantifiedExpr(true);
    }
    if (checkKeyword("if") && peek(1).type == TokenType::OpenParen)
    {
        return parseIfExpr();
    }
    return parseOrExpr();
}

XPathExprPtr XPathParser::parseFlworExpr()
{
    std::vector<FlworClause> clauses;
    while (true)
    {
        if (checkKeyword("for") && peek(1).type == TokenType::VarName)
        {
            advance(); // 'for'
            do
            {
                const Token &varTok = expect(TokenType::VarName, "Expected variable name in 'for' binding");
                std::optional<SequenceType> typeDecl;
                if (matchKeyword("as"))
                {
                    typeDecl = parseSequenceType();
                }
                std::string posVar;
                if (matchKeyword("at"))
                {
                    posVar = expect(TokenType::VarName, "Expected positional variable after 'at'").text;
                }
                if (!matchKeyword("in"))
                {
                    throw lxml2::ParseException("Expected 'in' in 'for' expression", peek().offset);
                }
                XPathExprPtr seq = parseExprSingle();
                FlworClause c;
                c.kind = FlworClause::Kind::For;
                c.varName = varTok.text;
                c.posVarName = std::move(posVar);
                c.typeDecl = std::move(typeDecl);
                c.expr = std::move(seq);
                clauses.push_back(std::move(c));
            } while (match(TokenType::Comma));
        }
        else if (checkKeyword("let") && peek(1).type == TokenType::VarName)
        {
            advance(); // 'let'
            do
            {
                const Token &varTok = expect(TokenType::VarName, "Expected variable name in 'let' binding");
                std::optional<SequenceType> typeDecl;
                if (matchKeyword("as"))
                {
                    typeDecl = parseSequenceType();
                }
                expect(TokenType::Assign, "Expected ':=' in 'let' binding");
                XPathExprPtr val = parseExprSingle();
                FlworClause c;
                c.kind = FlworClause::Kind::Let;
                c.varName = varTok.text;
                c.typeDecl = std::move(typeDecl);
                c.expr = std::move(val);
                clauses.push_back(std::move(c));
            } while (match(TokenType::Comma));
        }
        else if (matchKeyword("where"))
        {
            FlworClause c;
            c.kind = FlworClause::Kind::Where;
            c.expr = parseExprSingle();
            clauses.push_back(std::move(c));
        }
        else
        {
            break;
        }
    }

    if (!matchKeyword("return"))
    {
        throw lxml2::ParseException("Expected 'return' in FLWOR expression", peek().offset);
    }
    return std::make_shared<FlworExpr>(std::move(clauses), parseExprSingle());
}

XPathExprPtr XPathParser::parseTryCatchExpr()
{
    advance(); // 'try'
    expect(TokenType::OpenBrace, "Expected '{' after 'try'");
    XPathExprPtr tryBody;
    if (match(TokenType::CloseBrace))
    {
        tryBody = std::make_shared<SequenceExpr>(std::vector<XPathExprPtr>{});
    }
    else
    {
        tryBody = parseExpr();
        expect(TokenType::CloseBrace, "Expected '}' after 'try' block");
    }

    std::vector<CatchClause> catches;
    while (matchKeyword("catch"))
    {
        CatchClause clause;
        do
        {
            clause.errorTests.push_back(parseNodeTest(Axis::Child));
        } while (match(TokenType::Pipe));

        expect(TokenType::OpenBrace, "Expected '{' after 'catch' error list");
        if (match(TokenType::CloseBrace))
        {
            clause.body = std::make_shared<SequenceExpr>(std::vector<XPathExprPtr>{});
        }
        else
        {
            clause.body = parseExpr();
            expect(TokenType::CloseBrace, "Expected '}' after 'catch' block");
        }
        catches.push_back(std::move(clause));
    }

    if (catches.empty())
    {
        throw lxml2::ParseException("Expected at least one 'catch' clause after 'try'", peek().offset);
    }
    return std::make_shared<TryCatchExpr>(std::move(tryBody), std::move(catches));
}

XPathExprPtr XPathParser::parseQuantifiedExpr(bool isEvery)
{
    advance(); // 'some' or 'every'
    std::vector<VarBinding> bindings;
    do
    {
        const Token &varTok = expect(TokenType::VarName, "Expected variable name in quantified expression");
        if (!matchKeyword("in"))
        {
            throw lxml2::ParseException("Expected 'in' in quantified expression", peek().offset);
        }
        XPathExprPtr seq = parseExprSingle();
        bindings.push_back({varTok.text, std::move(seq)});
    } while (match(TokenType::Comma));

    if (!matchKeyword("satisfies"))
    {
        throw lxml2::ParseException("Expected 'satisfies' in quantified expression", peek().offset);
    }
    return std::make_shared<QuantifiedExpr>(isEvery, std::move(bindings), parseExprSingle());
}

XPathExprPtr XPathParser::parseIfExpr()
{
    advance(); // 'if'
    expect(TokenType::OpenParen, "Expected '(' after 'if'");
    XPathExprPtr cond = parseExpr();
    expect(TokenType::CloseParen, "Expected ')' after 'if' condition");
    if (!matchKeyword("then"))
    {
        throw lxml2::ParseException("Expected 'then' in 'if' expression", peek().offset);
    }
    XPathExprPtr thenBranch = parseExprSingle();
    if (!matchKeyword("else"))
    {
        throw lxml2::ParseException("Expected 'else' in 'if' expression", peek().offset);
    }
    XPathExprPtr elseBranch = parseExprSingle();
    return std::make_shared<IfExpr>(std::move(cond), std::move(thenBranch), std::move(elseBranch));
}

XPathExprPtr XPathParser::parseOrExpr()
{
    XPathExprPtr left = parseAndExpr();
    while (matchKeyword("or"))
    {
        left = std::make_shared<BinaryExpr>(BinaryExpr::Op::Or, std::move(left), parseAndExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseAndExpr()
{
    XPathExprPtr left = parseComparisonExpr();
    while (matchKeyword("and"))
    {
        left = std::make_shared<BinaryExpr>(BinaryExpr::Op::And, std::move(left), parseComparisonExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseComparisonExpr()
{
    XPathExprPtr left = parseStringConcatExpr();
    const Token &t = peek();

    std::optional<BinaryExpr::Op> op;
    if (t.type == TokenType::Eq) op = BinaryExpr::Op::GenEq;
    else if (t.type == TokenType::Ne) op = BinaryExpr::Op::GenNe;
    else if (t.type == TokenType::Lt) op = BinaryExpr::Op::GenLt;
    else if (t.type == TokenType::Le) op = BinaryExpr::Op::GenLe;
    else if (t.type == TokenType::Gt) op = BinaryExpr::Op::GenGt;
    else if (t.type == TokenType::Ge) op = BinaryExpr::Op::GenGe;
    else if (t.type == TokenType::NodeBefore) op = BinaryExpr::Op::NodeBefore;
    else if (t.type == TokenType::NodeAfter) op = BinaryExpr::Op::NodeAfter;
    else if (t.type == TokenType::QName)
    {
        if (t.text == "eq") op = BinaryExpr::Op::ValEq;
        else if (t.text == "ne") op = BinaryExpr::Op::ValNe;
        else if (t.text == "lt") op = BinaryExpr::Op::ValLt;
        else if (t.text == "le") op = BinaryExpr::Op::ValLe;
        else if (t.text == "gt") op = BinaryExpr::Op::ValGt;
        else if (t.text == "ge") op = BinaryExpr::Op::ValGe;
        else if (t.text == "is") op = BinaryExpr::Op::NodeIs;
    }

    if (op.has_value())
    {
        advance();
        return std::make_shared<BinaryExpr>(*op, std::move(left), parseStringConcatExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseStringConcatExpr()
{
    XPathExprPtr left = parseRangeExpr();
    while (match(TokenType::Concat))
    {
        left = std::make_shared<BinaryExpr>(BinaryExpr::Op::Concat, std::move(left), parseRangeExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseRangeExpr()
{
    XPathExprPtr left = parseAdditiveExpr();
    if (matchKeyword("to"))
    {
        return std::make_shared<RangeExpr>(std::move(left), parseAdditiveExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseAdditiveExpr()
{
    XPathExprPtr left = parseMultiplicativeExpr();
    while (peek().type == TokenType::Plus || peek().type == TokenType::Minus)
    {
        auto op = (advance().type == TokenType::Plus) ? BinaryExpr::Op::Add : BinaryExpr::Op::Sub;
        left = std::make_shared<BinaryExpr>(op, std::move(left), parseMultiplicativeExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseMultiplicativeExpr()
{
    XPathExprPtr left = parseUnionExpr();
    while (true)
    {
        if (match(TokenType::Star))
        {
            left = std::make_shared<BinaryExpr>(BinaryExpr::Op::Mul, std::move(left), parseUnionExpr());
        }
        else if (matchKeyword("div"))
        {
            left = std::make_shared<BinaryExpr>(BinaryExpr::Op::Div, std::move(left), parseUnionExpr());
        }
        else if (matchKeyword("idiv"))
        {
            left = std::make_shared<BinaryExpr>(BinaryExpr::Op::IDiv, std::move(left), parseUnionExpr());
        }
        else if (matchKeyword("mod"))
        {
            left = std::make_shared<BinaryExpr>(BinaryExpr::Op::Mod, std::move(left), parseUnionExpr());
        }
        else
        {
            break;
        }
    }
    return left;
}

XPathExprPtr XPathParser::parseUnionExpr()
{
    XPathExprPtr left = parseIntersectExceptExpr();
    while (peek().type == TokenType::Pipe || checkKeyword("union"))
    {
        advance();
        left = std::make_shared<BinaryExpr>(BinaryExpr::Op::Union, std::move(left), parseIntersectExceptExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseIntersectExceptExpr()
{
    XPathExprPtr left = parseInstanceOfExpr();
    while (checkKeyword("intersect") || checkKeyword("except"))
    {
        auto op = (advance().text == "intersect") ? BinaryExpr::Op::Intersect : BinaryExpr::Op::Except;
        left = std::make_shared<BinaryExpr>(op, std::move(left), parseInstanceOfExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parseInstanceOfExpr()
{
    XPathExprPtr expr = parseTreatExpr();
    if (checkKeyword("instance") && peek(1).type == TokenType::QName && peek(1).text == "of")
    {
        advance();
        advance();
        return std::make_shared<TypeCheckExpr>(TypeCheckExpr::Kind::InstanceOf, std::move(expr), parseSequenceType());
    }
    return expr;
}

XPathExprPtr XPathParser::parseTreatExpr()
{
    XPathExprPtr expr = parseCastableExpr();
    if (checkKeyword("treat") && peek(1).type == TokenType::QName && peek(1).text == "as")
    {
        advance();
        advance();
        return std::make_shared<TypeCheckExpr>(TypeCheckExpr::Kind::TreatAs, std::move(expr), parseSequenceType());
    }
    return expr;
}

XPathExprPtr XPathParser::parseCastableExpr()
{
    XPathExprPtr expr = parseCastExpr();
    if (checkKeyword("castable") && peek(1).type == TokenType::QName && peek(1).text == "as")
    {
        advance();
        advance();
        return std::make_shared<TypeCheckExpr>(TypeCheckExpr::Kind::CastableAs, std::move(expr), parseSequenceType(false));
    }
    return expr;
}

XPathExprPtr XPathParser::parseCastExpr()
{
    XPathExprPtr expr = parseArrowExpr();
    while (checkKeyword("cast") && peek(1).type == TokenType::QName && peek(1).text == "as")
    {
        advance();
        advance();
        expr = std::make_shared<TypeCheckExpr>(TypeCheckExpr::Kind::CastAs, std::move(expr), parseSequenceType(false));
    }
    return expr;
}

SequenceType XPathParser::parseSequenceType(bool allowMultiOccurrence)
{
    ParserDepthGuard guard(depth_, peek().offset);
    if (allowMultiOccurrence && matchKeyword("empty-sequence"))
    {
        expect(TokenType::OpenParen, "Expected '(' after empty-sequence");
        expect(TokenType::CloseParen, "Expected ')' after empty-sequence(");
        SequenceType st;
        st.itemKind = SequenceType::ItemKind::EmptySequence;
        st.occurrence = Occurrence::ZeroOrMore;
        return st;
    }

    SequenceType st = parseItemType();
    if (match(TokenType::Question))
    {
        st.occurrence = Occurrence::ZeroOrOne;
    }
    else if (allowMultiOccurrence && match(TokenType::Star))
    {
        st.occurrence = Occurrence::ZeroOrMore;
    }
    else if (allowMultiOccurrence && match(TokenType::Plus))
    {
        st.occurrence = Occurrence::OneOrMore;
    }
    else
    {
        st.occurrence = Occurrence::ExactlyOne;
    }
    return st;
}

SequenceType XPathParser::parseItemType()
{
    ParserDepthGuard guard(depth_, peek().offset);
    if (match(TokenType::OpenParen))
    {
        SequenceType inner = parseItemType();
        expect(TokenType::CloseParen, "Expected ')' closing parenthesized ItemType");
        return inner;
    }

    const Token &t = peek();
    if (t.type != TokenType::QName && t.type != TokenType::EQName)
    {
        throw lxml2::ParseException("Expected ItemType", t.offset);
    }

    if (t.type == TokenType::QName && peek(1).type == TokenType::OpenParen)
    {
        if (t.text == "item")
        {
            advance();
            expect(TokenType::OpenParen, "Expected '(' after item");
            expect(TokenType::CloseParen, "Expected ')' after item(");
            SequenceType st;
            st.itemKind = SequenceType::ItemKind::AnyItem;
            return st;
        }
        if (isKindTestName(t.text))
        {
            NodeTest nt = parseNodeTest(Axis::Child);
            SequenceType st;
            switch (nt.kind)
            {
            case NodeTest::Kind::AnyNode: st.itemKind = SequenceType::ItemKind::Node; break;
            case NodeTest::Kind::Text: st.itemKind = SequenceType::ItemKind::Text; break;
            case NodeTest::Kind::Comment: st.itemKind = SequenceType::ItemKind::Comment; break;
            case NodeTest::Kind::NamespaceNode: st.itemKind = SequenceType::ItemKind::NamespaceNode; break;
            case NodeTest::Kind::PI:
                st.itemKind = SequenceType::ItemKind::ProcessingInstruction;
                st.nodeName = nt.local;
                break;
            case NodeTest::Kind::Document:
                st.itemKind = SequenceType::ItemKind::Document;
                if (nt.innerTest)
                {
                    SequenceType inner;
                    inner.itemKind = SequenceType::ItemKind::Element;
                    inner.wildcardName = (nt.innerTest->local == "*");
                    inner.nodeName = nt.innerTest->local;
                    inner.nodeNsUri = nt.innerTest->nsUri;
                    st.innerNodeTest = std::make_shared<const SequenceType>(std::move(inner));
                }
                break;
            case NodeTest::Kind::Element:
                st.itemKind = SequenceType::ItemKind::Element;
                st.wildcardName = (nt.local.empty() || nt.local == "*");
                st.nodeName = nt.prefix.empty() ? nt.local : (nt.prefix + ":" + nt.local);
                st.nodeNsUri = nt.nsUri;
                st.typeAnnotation = nt.typeName;
                break;
            case NodeTest::Kind::Attribute:
                st.itemKind = SequenceType::ItemKind::Attribute;
                st.wildcardName = (nt.local.empty() || nt.local == "*");
                st.nodeName = nt.prefix.empty() ? nt.local : (nt.prefix + ":" + nt.local);
                st.nodeNsUri = nt.nsUri;
                st.typeAnnotation = nt.typeName;
                break;
            default:
                st.itemKind = SequenceType::ItemKind::Node;
                break;
            }
            return st;
        }
        if (t.text == "function")
        {
            advance();
            expect(TokenType::OpenParen, "Expected '(' after function");
            SequenceType st;
            st.itemKind = SequenceType::ItemKind::Function;
            if (match(TokenType::Star))
            {
                expect(TokenType::CloseParen, "Expected ')' after function(*)");
                st.anyFunction = true;
                return st;
            }
            st.anyFunction = false;
            if (!match(TokenType::CloseParen))
            {
                do
                {
                    st.paramTypes.push_back(std::make_shared<const SequenceType>(parseSequenceType()));
                } while (match(TokenType::Comma));
                expect(TokenType::CloseParen, "Expected ')' after function parameter types");
            }
            if (!matchKeyword("as"))
            {
                throw lxml2::ParseException("Expected 'as' in function(...) SequenceType", peek().offset);
            }
            st.returnType = std::make_shared<const SequenceType>(parseSequenceType());
            return st;
        }
        if (t.text == "map")
        {
            advance();
            expect(TokenType::OpenParen, "Expected '(' after map");
            SequenceType st;
            st.itemKind = SequenceType::ItemKind::Map;
            if (match(TokenType::Star))
            {
                expect(TokenType::CloseParen, "Expected ')' after map(*)");
                st.anyMap = true;
                return st;
            }
            st.anyMap = false;
            st.keyType = std::make_shared<const SequenceType>(parseItemType());
            expect(TokenType::Comma, "Expected ',' in map(K, V)");
            st.valueType = std::make_shared<const SequenceType>(parseSequenceType());
            expect(TokenType::CloseParen, "Expected ')' after map(K, V)");
            return st;
        }
        if (t.text == "array")
        {
            advance();
            expect(TokenType::OpenParen, "Expected '(' after array");
            SequenceType st;
            st.itemKind = SequenceType::ItemKind::Array;
            if (match(TokenType::Star))
            {
                expect(TokenType::CloseParen, "Expected ')' after array(*)");
                st.anyArray = true;
                return st;
            }
            st.anyArray = false;
            st.memberType = std::make_shared<const SequenceType>(parseSequenceType());
            expect(TokenType::CloseParen, "Expected ')' after array(T)");
            return st;
        }
    }

    std::string typeName = advance().text;
    return SequenceType::parse(typeName, false);
}

XPathExprPtr XPathParser::parseArrowExpr()
{
    XPathExprPtr expr = parseUnaryExpr();
    while (match(TokenType::Arrow))
    {
        const Token &fnTok = peek();
        if (fnTok.type == TokenType::QName || fnTok.type == TokenType::EQName)
        {
            std::string fnName = advance().text;
            auto args = parseArgList();
            expr = std::make_shared<ArrowExpr>(std::move(expr), std::move(fnName), std::move(args));
        }
        else if (fnTok.type == TokenType::VarName)
        {
            XPathExprPtr fnExpr = std::make_shared<VarRefExpr>(advance().text);
            auto args = parseArgList();
            expr = std::make_shared<ArrowExpr>(std::move(expr), std::move(fnExpr), std::move(args));
        }
        else if (match(TokenType::OpenParen))
        {
            XPathExprPtr fnExpr = parseExpr();
            expect(TokenType::CloseParen, "Expected ')' in dynamic arrow expression");
            auto args = parseArgList();
            expr = std::make_shared<ArrowExpr>(std::move(expr), std::move(fnExpr), std::move(args));
        }
        else
        {
            throw lxml2::ParseException("Expected function specifier after '=>'", fnTok.offset);
        }
    }
    return expr;
}

XPathExprPtr XPathParser::parseUnaryExpr()
{
    bool negate = false;
    bool sawUnary = false;
    while (peek().type == TokenType::Plus || peek().type == TokenType::Minus)
    {
        sawUnary = true;
        if (advance().type == TokenType::Minus)
        {
            negate = !negate;
        }
    }
    XPathExprPtr expr = parseSimpleMapExpr();
    if (sawUnary)
    {
        return std::make_shared<UnaryExpr>(negate, std::move(expr));
    }
    return expr;
}

XPathExprPtr XPathParser::parseSimpleMapExpr()
{
    XPathExprPtr left = parsePathExpr();
    while (match(TokenType::Bang))
    {
        left = std::make_shared<BinaryExpr>(BinaryExpr::Op::SimpleMap, std::move(left), parsePathExpr());
    }
    return left;
}

XPathExprPtr XPathParser::parsePathExpr()
{
    auto canStartStep = [this]() -> bool {
        const auto &t = peek();
        if (t.type == TokenType::At || t.type == TokenType::Star ||
            t.type == TokenType::Dot || t.type == TokenType::DotDot ||
            t.type == TokenType::OpenParen || t.type == TokenType::VarName ||
            t.type == TokenType::EQName || t.type == TokenType::OpenBracket ||
            t.type == TokenType::Question ||
            t.type == TokenType::String || t.type == TokenType::Integer ||
            t.type == TokenType::Decimal || t.type == TokenType::Double)
        {
            return true;
        }
        if (t.type == TokenType::QName)
        {
            if (peek(1).type == TokenType::AxisSep)
            {
                return true;
            }
            if ((t.text == "instance" && peek(1).text == "of") ||
                ((t.text == "treat" || t.text == "cast" || t.text == "castable") && peek(1).text == "as"))
            {
                return false;
            }
            if (isBinaryOperatorKeyword(t.text))
            {
                const auto &next = peek(1);
                // After '/', a binary operator keyword (e.g. '/ and true()', '/ union /a', '/ div 2')
                // leaves '/' as standalone root unless it's clearly a step (followed by '/', '//', '[', ')', ']', ',', EOF).
                if (next.type != TokenType::Eof && next.type != TokenType::Slash &&
                    next.type != TokenType::DoubleSlash && next.type != TokenType::OpenBracket &&
                    next.type != TokenType::CloseParen && next.type != TokenType::CloseBracket &&
                    next.type != TokenType::Comma)
                {
                    return false;
                }
            }
            return true;
        }
        return false;
    };

    bool isAbsolute = false;
    bool startsDoubleSlash = false;
    std::vector<PathStep> steps;

    if (match(TokenType::DoubleSlash))
    {
        isAbsolute = true;
        startsDoubleSlash = true;
        PathStep first = parseStepExpr();
        first.descendantOrSelfBefore = true;
        steps.push_back(std::move(first));
    }
    else if (match(TokenType::Slash))
    {
        isAbsolute = true;
        if (!canStartStep())
        {
            return std::make_shared<PathExpr>(true, false, std::move(steps));
        }
        steps.push_back(parseStepExpr());
    }
    else
    {
        PathStep first = parseStepExpr();
        if (peek().type != TokenType::Slash && peek().type != TokenType::DoubleSlash)
        {
            if (!first.isAxis && first.predicates.empty())
            {
                return first.primary;
            }
            if (!first.isAxis && !first.predicates.empty())
            {
                return std::make_shared<FilterExpr>(std::move(first.primary), std::move(first.predicates));
            }
            steps.push_back(std::move(first));
            return std::make_shared<PathExpr>(false, false, std::move(steps));
        }
        steps.push_back(std::move(first));
    }

    while (peek().type == TokenType::Slash || peek().type == TokenType::DoubleSlash)
    {
        bool dbl = (advance().type == TokenType::DoubleSlash);
        PathStep step = parseStepExpr();
        step.descendantOrSelfBefore = dbl;
        steps.push_back(std::move(step));
    }

    return std::make_shared<PathExpr>(isAbsolute, startsDoubleSlash, std::move(steps));
}

PathStep XPathParser::parseStepExpr()
{
    PathStep step;

    if (match(TokenType::DotDot))
    {
        step.isAxis = true;
        step.axis = Axis::Parent;
        step.test.kind = NodeTest::Kind::AnyNode;
        while (match(TokenType::OpenBracket))
        {
            step.predicates.push_back(parseExpr());
            expect(TokenType::CloseBracket, "Expected ']' after predicate");
        }
        return step;
    }

    if (match(TokenType::At))
    {
        step.isAxis = true;
        step.axis = Axis::Attribute;
        step.test = parseNodeTest(Axis::Attribute);
        while (match(TokenType::OpenBracket))
        {
            step.predicates.push_back(parseExpr());
            expect(TokenType::CloseBracket, "Expected ']' after predicate");
        }
        return step;
    }

    if (peek().type == TokenType::QName && peek(1).type == TokenType::AxisSep)
    {
        std::string axisName = advance().text;
        advance(); // '::'
        auto ax = parseAxisName(axisName);
        if (!ax.has_value())
        {
            throw lxml2::ParseException("Unknown XPath axis: " + axisName, peek().offset);
        }
        step.isAxis = true;
        step.axis = *ax;
        step.test = parseNodeTest(*ax);
        while (match(TokenType::OpenBracket))
        {
            step.predicates.push_back(parseExpr());
            expect(TokenType::CloseBracket, "Expected ']' after predicate");
        }
        return step;
    }

    // Check for abbreviated child axis step: *, *:local, prefix:*, Q{uri}local, KindTest(), or QName (not followed by '(' or '{' or '#')
    const Token &t = peek();
    bool isAbbrevAxis = false;
    if (t.type == TokenType::Star)
    {
        isAbbrevAxis = true;
    }
    else if (t.type == TokenType::EQName && peek(1).type != TokenType::OpenParen && peek(1).type != TokenType::Hash)
    {
        isAbbrevAxis = true;
    }
    else if (t.type == TokenType::QName)
    {
        if (peek(1).type == TokenType::OpenParen && isKindTestName(t.text))
        {
            isAbbrevAxis = true;
        }
        else if (peek(1).type != TokenType::OpenParen && peek(1).type != TokenType::Hash &&
                 !((t.text == "map" || t.text == "array") && peek(1).type == TokenType::OpenBrace))
        {
            isAbbrevAxis = true;
        }
    }

    if (isAbbrevAxis)
    {
        step.isAxis = true;
        step.axis = Axis::Child;
        step.test = parseNodeTest(Axis::Child);
        while (match(TokenType::OpenBracket))
        {
            step.predicates.push_back(parseExpr());
            expect(TokenType::CloseBracket, "Expected ']' after predicate");
        }
        return step;
    }

    step.isAxis = false;
    step.primary = parsePostfixExpr();
    return step;
}

NodeTest XPathParser::parseNodeTest(Axis /*axis*/)
{
    const Token &t = peek();
    NodeTest test;

    if (match(TokenType::Star))
    {
        if (match(TokenType::Colon))
        {
            const Token &localTok = expect(TokenType::QName, "Expected local name after '*:'");
            test.kind = NodeTest::Kind::LocalWildcard;
            test.local = localTok.text;
            return test;
        }
        test.kind = NodeTest::Kind::Wildcard;
        return test;
    }

    if (t.type == TokenType::EQName)
    {
        std::string eq = advance().text;
        auto [uri, local] = splitEQName(eq);
        if (local == "*")
        {
            test.kind = NodeTest::Kind::PrefixWildcard;
            test.nsUri = std::move(uri);
            return test;
        }
        test.kind = NodeTest::Kind::EQName;
        test.nsUri = std::move(uri);
        test.local = std::move(local);
        return test;
    }

    if (t.type == TokenType::QName)
    {
        if (peek(1).type == TokenType::OpenParen && isKindTestName(t.text))
        {
            std::string kindName = advance().text;
            advance(); // '('
            if (kindName == "node") test.kind = NodeTest::Kind::AnyNode;
            else if (kindName == "text") test.kind = NodeTest::Kind::Text;
            else if (kindName == "comment") test.kind = NodeTest::Kind::Comment;
            else if (kindName == "document-node")
            {
                test.kind = NodeTest::Kind::Document;
                if (peek().type != TokenType::CloseParen)
                {
                    NodeTest inner = parseNodeTest(Axis::Child);
                    if (inner.kind != NodeTest::Kind::Element)
                    {
                        throw lxml2::ParseException("document-node() only supports element(...) test", peek().offset);
                    }
                    test.innerTest = std::make_shared<const NodeTest>(std::move(inner));
                }
            }
            else if (kindName == "namespace-node") test.kind = NodeTest::Kind::NamespaceNode;
            else if (kindName == "processing-instruction")
            {
                test.kind = NodeTest::Kind::PI;
                if (peek().type == TokenType::QName || peek().type == TokenType::String)
                {
                    test.local = advance().text;
                }
            }
            else if (kindName == "element" || kindName == "attribute")
            {
                test.kind = (kindName == "element") ? NodeTest::Kind::Element : NodeTest::Kind::Attribute;
                if (match(TokenType::Star))
                {
                    test.local = "*";
                }
                else if (peek().type == TokenType::EQName)
                {
                    auto [uri, local] = splitEQName(advance().text);
                    test.nsUri = std::move(uri);
                    test.local = std::move(local);
                }
                else if (peek().type == TokenType::QName)
                {
                    auto [prefix, local] = splitQName(advance().text);
                    test.prefix = std::move(prefix);
                    test.local = std::move(local);
                }
                if (match(TokenType::Comma))
                {
                    if (peek().type == TokenType::QName || peek().type == TokenType::EQName)
                    {
                        test.typeName = advance().text;
                    }
                    else
                    {
                        throw lxml2::ParseException("Expected TypeName in KindTest", peek().offset);
                    }
                }
            }
            while (!atEnd() && peek().type != TokenType::CloseParen)
            {
                advance();
            }
            expect(TokenType::CloseParen, "Expected ')' closing KindTest");
            return test;
        }

        Token qtok = advance();
        std::string qname = qtok.text;
        if (!qtok.spaceAfter && match(TokenType::Colon))
        {
            expect(TokenType::Star, "Expected '*' after 'prefix:'");
            test.kind = NodeTest::Kind::PrefixWildcard;
            test.prefix = std::move(qname);
            return test;
        }

        auto [prefix, local] = splitQName(qname);
        test.kind = NodeTest::Kind::Name;
        test.prefix = std::move(prefix);
        test.local = std::move(local);
        return test;
    }

    throw lxml2::ParseException("Expected NodeTest", t.offset);
}

XPathExprPtr XPathParser::parsePostfixExpr()
{
    XPathExprPtr expr = parsePrimaryExpr();
    while (true)
    {
        if (match(TokenType::OpenBracket))
        {
            std::vector<XPathExprPtr> preds;
            preds.push_back(parseExpr());
            expect(TokenType::CloseBracket, "Expected ']' after predicate");
            while (match(TokenType::OpenBracket))
            {
                preds.push_back(parseExpr());
                expect(TokenType::CloseBracket, "Expected ']' after predicate");
            }
            expr = std::make_shared<FilterExpr>(std::move(expr), std::move(preds));
        }
        else if (peek().type == TokenType::OpenParen)
        {
            auto args = parseArgList();
            expr = std::make_shared<DynamicCallExpr>(std::move(expr), std::move(args));
        }
        else if (match(TokenType::Question))
        {
            if (match(TokenType::Star))
            {
                expr = std::make_shared<LookupExpr>(std::move(expr), true, false, 0, "", nullptr);
            }
            else if (peek().type == TokenType::Integer)
            {
                const Token &intTok = advance();
                int64_t idx = parseInt64Checked(intTok.text, intTok.offset);
                expr = std::make_shared<LookupExpr>(std::move(expr), false, true, idx, "", nullptr);
            }
            else if (peek().type == TokenType::QName)
            {
                std::string key = advance().text;
                expr = std::make_shared<LookupExpr>(std::move(expr), false, false, 0, std::move(key), nullptr);
            }
            else if (match(TokenType::OpenParen))
            {
                XPathExprPtr keyExpr = parseExpr();
                expect(TokenType::CloseParen, "Expected ')' after lookup key");
                expr = std::make_shared<LookupExpr>(std::move(expr), false, false, 0, "", std::move(keyExpr));
            }
            else
            {
                throw lxml2::ParseException("Expected key specifier after '?'", peek().offset);
            }
        }
        else
        {
            break;
        }
    }
    return expr;
}

XPathExprPtr XPathParser::parsePrimaryExpr()
{
    const Token &t = peek();

    if (t.type == TokenType::String)
    {
        return std::make_shared<LiteralExpr>(XdmAtomicValue(advance().text, AtomicType::String));
    }
    if (t.type == TokenType::Integer)
    {
        const Token &numTok = advance();
        return std::make_shared<LiteralExpr>(XdmAtomicValue(parseInt64Checked(numTok.text, numTok.offset)));
    }
    if (t.type == TokenType::Decimal)
    {
        const Token &numTok = advance();
        return std::make_shared<LiteralExpr>(XdmAtomicValue(parseDoubleChecked(numTok.text, numTok.offset), AtomicType::Decimal));
    }
    if (t.type == TokenType::Double)
    {
        const Token &numTok = advance();
        return std::make_shared<LiteralExpr>(XdmAtomicValue(parseDoubleChecked(numTok.text, numTok.offset), AtomicType::Double));
    }
    if (t.type == TokenType::Question)
    {
        return parseUnaryLookupExpr();
    }
    if (t.type == TokenType::VarName)
    {
        return std::make_shared<VarRefExpr>(advance().text);
    }
    if (match(TokenType::Dot))
    {
        return std::make_shared<ContextItemExpr>();
    }
    if (match(TokenType::OpenParen))
    {
        if (match(TokenType::CloseParen))
        {
            return std::make_shared<SequenceExpr>(std::vector<XPathExprPtr>{});
        }
        XPathExprPtr inner = parseExpr();
        expect(TokenType::CloseParen, "Expected ')'");
        return inner;
    }
    if (t.type == TokenType::OpenBracket)
    {
        return parseArrayConstructor(false);
    }
    if (checkKeyword("map") && peek(1).type == TokenType::OpenBrace)
    {
        return parseMapConstructor();
    }
    if (checkKeyword("array") && peek(1).type == TokenType::OpenBrace)
    {
        return parseArrayConstructor(true);
    }
    if (checkKeyword("function") && peek(1).type == TokenType::OpenParen)
    {
        return parseInlineFunction();
    }
    if (t.type == TokenType::QName || t.type == TokenType::EQName)
    {
        std::string name = advance().text;
        if (match(TokenType::Hash))
        {
            const Token &arityTok = expect(TokenType::Integer, "Expected integer arity after '#'");
            return std::make_shared<NamedFunctionRefExpr>(std::move(name), static_cast<std::size_t>(std::stoull(arityTok.text)));
        }
        if (peek().type == TokenType::OpenParen && !isReservedFunctionName(name))
        {
            auto args = parseArgList();
            return std::make_shared<FunctionCallExpr>(std::move(name), std::move(args));
        }
        throw lxml2::ParseException("Unexpected identifier '" + name + "'", t.offset);
    }

    throw lxml2::ParseException("Unexpected token '" + t.text + "'", t.offset);
}

XPathExprPtr XPathParser::parseMapConstructor()
{
    advance(); // 'map'
    expect(TokenType::OpenBrace, "Expected '{' after 'map'");
    std::vector<MapConstructorExpr::Entry> entries;
    if (!match(TokenType::CloseBrace))
    {
        do
        {
            XPathExprPtr key = parseExprSingle();
            expect(TokenType::Colon, "Expected ':' in map constructor entry");
            XPathExprPtr val = parseExprSingle();
            entries.emplace_back(std::move(key), std::move(val));
        } while (match(TokenType::Comma));
        expect(TokenType::CloseBrace, "Expected '}' closing map constructor");
    }
    return std::make_shared<MapConstructorExpr>(std::move(entries));
}

XPathExprPtr XPathParser::parseArrayConstructor(bool isCurly)
{
    std::vector<XPathExprPtr> items;
    if (isCurly)
    {
        advance(); // 'array'
        expect(TokenType::OpenBrace, "Expected '{' after 'array'");
        if (!match(TokenType::CloseBrace))
        {
            items.push_back(parseExpr());
            expect(TokenType::CloseBrace, "Expected '}' closing array constructor");
        }
    }
    else
    {
        expect(TokenType::OpenBracket, "Expected '['");
        if (!match(TokenType::CloseBracket))
        {
            do
            {
                items.push_back(parseExprSingle());
            } while (match(TokenType::Comma));
            expect(TokenType::CloseBracket, "Expected ']' closing array constructor");
        }
    }
    return std::make_shared<ArrayConstructorExpr>(isCurly, std::move(items));
}

XPathExprPtr XPathParser::parseInlineFunction()
{
    advance(); // 'function'
    expect(TokenType::OpenParen, "Expected '(' after 'function'");
    std::vector<std::string> params;
    if (!match(TokenType::CloseParen))
    {
        do
        {
            const Token &p = expect(TokenType::VarName, "Expected parameter name ($var)");
            params.push_back(p.text);
            if (matchKeyword("as"))
            {
                (void)parseSequenceType();
            }
        } while (match(TokenType::Comma));
        expect(TokenType::CloseParen, "Expected ')' after parameter list");
    }
    if (matchKeyword("as"))
    {
        (void)parseSequenceType();
    }
    expect(TokenType::OpenBrace, "Expected '{' before function body");
    XPathExprPtr body;
    if (match(TokenType::CloseBrace))
    {
        body = std::make_shared<SequenceExpr>(std::vector<XPathExprPtr>{});
    }
    else
    {
        body = parseExpr();
        expect(TokenType::CloseBrace, "Expected '}' after function body");
    }
    return std::make_shared<InlineFunctionExpr>(std::move(params), std::move(body));
}

XPathExprPtr XPathParser::parseUnaryLookupExpr()
{
    expect(TokenType::Question, "Expected '?'");
    if (match(TokenType::Star))
    {
        return std::make_shared<UnaryLookupExpr>(true, false, 0, "", nullptr);
    }
    if (peek().type == TokenType::Integer)
    {
        const Token &intTok = advance();
        int64_t idx = parseInt64Checked(intTok.text, intTok.offset);
        return std::make_shared<UnaryLookupExpr>(false, true, idx, "", nullptr);
    }
    if (peek().type == TokenType::QName)
    {
        std::string key = advance().text;
        return std::make_shared<UnaryLookupExpr>(false, false, 0, std::move(key), nullptr);
    }
    if (match(TokenType::OpenParen))
    {
        XPathExprPtr keyExpr = parseExpr();
        expect(TokenType::CloseParen, "Expected ')' after unary lookup key");
        return std::make_shared<UnaryLookupExpr>(false, false, 0, "", std::move(keyExpr));
    }
    throw lxml2::ParseException("Expected key specifier after '?'", peek().offset);
}

std::vector<XPathExprPtr> XPathParser::parseArgList()
{
    expect(TokenType::OpenParen, "Expected '('");
    std::vector<XPathExprPtr> args;
    if (!match(TokenType::CloseParen))
    {
        do
        {
            if (match(TokenType::Question))
            {
                args.push_back(std::make_shared<PlaceholderExpr>());
            }
            else
            {
                args.push_back(parseExprSingle());
            }
        } while (match(TokenType::Comma));
        expect(TokenType::CloseParen, "Expected ')'");
    }
    return args;
}

} // namespace lxml2::xpath

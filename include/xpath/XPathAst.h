#pragma once

#include "Platform.h"
#include "xpath/XPathTypes.h"
#include "xpath/XPathNodeAdapter.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace lxml2::xpath
{

class XPathContext;

/**
 * Base class for all XPath 3.1 AST nodes.
 * Mirrors Selector::matches() with evaluate(XPathContext&) directly on the AST.
 */
class LXQ_API XPathExpr
{
public:
    virtual ~XPathExpr() = default;

    [[nodiscard]] virtual XdmValue evaluate(XPathContext &ctx) const = 0;
    [[nodiscard]] virtual std::string toString() const = 0;
};

using XPathExprPtr = std::shared_ptr<const XPathExpr>;

struct LXQ_API PathStep
{
    bool isAxis{true};
    bool descendantOrSelfBefore{false}; // true when preceded by '//'
    Axis axis{Axis::Child};
    NodeTest test;
    XPathExprPtr primary; // used when isAxis == false
    std::vector<XPathExprPtr> predicates;
};

struct LXQ_API VarBinding
{
    std::string name;
    XPathExprPtr expr;
};

class LXQ_API LiteralExpr final : public XPathExpr
{
public:
    explicit LiteralExpr(XdmAtomicValue val) : value_(std::move(val)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    XdmAtomicValue value_;
};

class LXQ_API ContextItemExpr final : public XPathExpr
{
public:
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override { return "."; }
};

class LXQ_API VarRefExpr final : public XPathExpr
{
public:
    explicit VarRefExpr(std::string name) : name_(std::move(name)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override { return "$" + name_; }

private:
    std::string name_;
};

class LXQ_API SequenceExpr final : public XPathExpr
{
public:
    explicit SequenceExpr(std::vector<XPathExprPtr> items) : items_(std::move(items)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    std::vector<XPathExprPtr> items_;
};

class LXQ_API RangeExpr final : public XPathExpr
{
public:
    RangeExpr(XPathExprPtr start, XPathExprPtr end)
        : start_(std::move(start)), end_(std::move(end)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    XPathExprPtr start_;
    XPathExprPtr end_;
};

class LXQ_API PathExpr final : public XPathExpr
{
public:
    PathExpr(bool isAbsolute, bool startsWithDoubleSlash, std::vector<PathStep> steps)
        : isAbsolute_(isAbsolute),
          startsWithDoubleSlash_(startsWithDoubleSlash),
          steps_(std::move(steps)) {}

    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    bool isAbsolute_{false};
    bool startsWithDoubleSlash_{false};
    std::vector<PathStep> steps_;
};

class LXQ_API FilterExpr final : public XPathExpr
{
public:
    FilterExpr(XPathExprPtr base, std::vector<XPathExprPtr> predicates)
        : base_(std::move(base)), predicates_(std::move(predicates)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    XPathExprPtr base_;
    std::vector<XPathExprPtr> predicates_;
};

class LXQ_API UnaryExpr final : public XPathExpr
{
public:
    UnaryExpr(bool negate, XPathExprPtr operand)
        : negate_(negate), operand_(std::move(operand)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    bool negate_{false};
    XPathExprPtr operand_;
};

class LXQ_API BinaryExpr final : public XPathExpr
{
public:
    enum class Op
    {
        Or,
        And,
        Concat,
        Add,
        Sub,
        Mul,
        Div,
        IDiv,
        Mod,
        Union,
        Intersect,
        Except,
        GenEq,
        GenNe,
        GenLt,
        GenLe,
        GenGt,
        GenGe,
        ValEq,
        ValNe,
        ValLt,
        ValLe,
        ValGt,
        ValGe,
        NodeIs,
        NodeBefore,
        NodeAfter,
        SimpleMap
    };

    BinaryExpr(Op op, XPathExprPtr left, XPathExprPtr right)
        : op_(op), left_(std::move(left)), right_(std::move(right)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    Op op_;
    XPathExprPtr left_;
    XPathExprPtr right_;
};

class LXQ_API IfExpr final : public XPathExpr
{
public:
    IfExpr(XPathExprPtr cond, XPathExprPtr thenBranch, XPathExprPtr elseBranch)
        : cond_(std::move(cond)), then_(std::move(thenBranch)), else_(std::move(elseBranch)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    XPathExprPtr cond_;
    XPathExprPtr then_;
    XPathExprPtr else_;
};

class LXQ_API ForExpr final : public XPathExpr
{
public:
    ForExpr(std::vector<VarBinding> bindings, XPathExprPtr ret)
        : bindings_(std::move(bindings)), return_(std::move(ret)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    std::vector<VarBinding> bindings_;
    XPathExprPtr return_;
};

class LXQ_API LetExpr final : public XPathExpr
{
public:
    LetExpr(std::vector<VarBinding> bindings, XPathExprPtr ret)
        : bindings_(std::move(bindings)), return_(std::move(ret)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    std::vector<VarBinding> bindings_;
    XPathExprPtr return_;
};

class LXQ_API QuantifiedExpr final : public XPathExpr
{
public:
    QuantifiedExpr(bool isEvery, std::vector<VarBinding> bindings, XPathExprPtr satisfies)
        : isEvery_(isEvery), bindings_(std::move(bindings)), satisfies_(std::move(satisfies)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    bool isEvery_{false};
    std::vector<VarBinding> bindings_;
    XPathExprPtr satisfies_;
};

class LXQ_API FunctionCallExpr final : public XPathExpr
{
public:
    FunctionCallExpr(std::string name, std::vector<XPathExprPtr> args)
        : name_(std::move(name)), args_(std::move(args)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    std::string name_;
    std::vector<XPathExprPtr> args_;
};

class LXQ_API DynamicCallExpr final : public XPathExpr
{
public:
    DynamicCallExpr(XPathExprPtr callee, std::vector<XPathExprPtr> args)
        : callee_(std::move(callee)), args_(std::move(args)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    XPathExprPtr callee_;
    std::vector<XPathExprPtr> args_;
};

class LXQ_API NamedFunctionRefExpr final : public XPathExpr
{
public:
    NamedFunctionRefExpr(std::string name, std::size_t arity)
        : name_(std::move(name)), arity_(arity) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    std::string name_;
    std::size_t arity_{0};
};

class LXQ_API InlineFunctionExpr final : public XPathExpr
{
public:
    InlineFunctionExpr(std::vector<std::string> params, XPathExprPtr body)
        : params_(std::move(params)), body_(std::move(body)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    std::vector<std::string> params_;
    XPathExprPtr body_;
};

class LXQ_API ArrowExpr final : public XPathExpr
{
public:
    ArrowExpr(XPathExprPtr lhs, std::string funcName, std::vector<XPathExprPtr> args)
        : lhs_(std::move(lhs)), funcName_(std::move(funcName)), args_(std::move(args)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    XPathExprPtr lhs_;
    std::string funcName_;
    std::vector<XPathExprPtr> args_;
};

class LXQ_API MapConstructorExpr final : public XPathExpr
{
public:
    using Entry = std::pair<XPathExprPtr, XPathExprPtr>;
    explicit MapConstructorExpr(std::vector<Entry> entries) : entries_(std::move(entries)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    std::vector<Entry> entries_;
};

class LXQ_API ArrayConstructorExpr final : public XPathExpr
{
public:
    ArrayConstructorExpr(bool isCurly, std::vector<XPathExprPtr> items)
        : isCurly_(isCurly), items_(std::move(items)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    bool isCurly_{false};
    std::vector<XPathExprPtr> items_;
};

class LXQ_API LookupExpr final : public XPathExpr
{
public:
    LookupExpr(XPathExprPtr target, bool isWildcard, std::string ncName, XPathExprPtr keyExpr)
        : target_(std::move(target)), isWildcard_(isWildcard), ncName_(std::move(ncName)), keyExpr_(std::move(keyExpr)) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    XPathExprPtr target_;
    bool isWildcard_{false};
    std::string ncName_;
    XPathExprPtr keyExpr_;
};

class LXQ_API TypeCheckExpr final : public XPathExpr
{
public:
    enum class Kind
    {
        InstanceOf,
        CastAs,
        CastableAs,
        TreatAs
    };

    TypeCheckExpr(Kind kind, XPathExprPtr expr, std::string typeName, bool allowEmpty)
        : kind_(kind), expr_(std::move(expr)), typeName_(std::move(typeName)), allowEmpty_(allowEmpty) {}
    [[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
    [[nodiscard]] std::string toString() const override;

private:
    Kind kind_;
    XPathExprPtr expr_;
    std::string typeName_;
    bool allowEmpty_{false};
};

} // namespace lxml2::xpath

#pragma once

#include "Platform.h"
#include "xpath/XPathTypes.h"
#include "xpath/XPathNodeAdapter.h"

#include <cstdint>
#include <memory>
#include <optional>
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
	virtual ~XPathExpr();

	[[nodiscard]] virtual XdmValue evaluate(XPathContext &ctx) const = 0;
	[[nodiscard]] virtual std::string toString() const = 0;
	[[nodiscard]] virtual bool mayDependOnOuterPosition() const noexcept { return true; }
	[[nodiscard]] virtual bool isNonNumericPredicate() const noexcept { return false; }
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
	explicit LiteralExpr(XdmAtomicValue value) : value_(std::move(value)) {}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;
	[[nodiscard]] bool mayDependOnOuterPosition() const noexcept override { return false; }
	[[nodiscard]] const XdmAtomicValue &value() const noexcept { return value_; }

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
	RangeExpr(XPathExprPtr start, XPathExprPtr end) : start_(std::move(start)), end_(std::move(end)) {}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	XPathExprPtr start_;
	XPathExprPtr end_;
};

class LXQ_API PathExpr final : public XPathExpr
{
public:
	PathExpr(bool isAbsolute, bool /*startsWithDoubleSlash*/, std::vector<PathStep> steps)
	    : isAbsolute_(isAbsolute), steps_(std::move(steps))
	{
	}

	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;
	[[nodiscard]] bool mayDependOnOuterPosition() const noexcept override
	{
		for (const auto &s : steps_)
		{
			if (!s.isAxis)
			{
				return true;
			}
		}
		return false;
	}
	[[nodiscard]] bool isNonNumericPredicate() const noexcept override { return !mayDependOnOuterPosition(); }
	[[nodiscard]] bool isAbsolute() const noexcept { return isAbsolute_; }
	[[nodiscard]] const std::vector<PathStep> &steps() const noexcept { return steps_; }

private:
	bool isAbsolute_{false};
	std::vector<PathStep> steps_;
};

class LXQ_API FilterExpr final : public XPathExpr
{
public:
	FilterExpr(XPathExprPtr base, std::vector<XPathExprPtr> predicates)
	    : base_(std::move(base)), predicates_(std::move(predicates))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	XPathExprPtr base_;
	std::vector<XPathExprPtr> predicates_;
};

class LXQ_API UnaryExpr final : public XPathExpr
{
public:
	UnaryExpr(bool negate, XPathExprPtr operand) : negate_(negate), operand_(std::move(operand)) {}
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

	BinaryExpr(Op op, XPathExprPtr left, XPathExprPtr right) : op_(op), left_(std::move(left)), right_(std::move(right))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;
	[[nodiscard]] bool mayDependOnOuterPosition() const noexcept override
	{
		return left_->mayDependOnOuterPosition() || right_->mayDependOnOuterPosition();
	}
	[[nodiscard]] bool isNonNumericPredicate() const noexcept override
	{
		switch (op_)
		{
			case Op::Or:
			case Op::And:
			case Op::GenEq:
			case Op::GenNe:
			case Op::GenLt:
			case Op::GenLe:
			case Op::GenGt:
			case Op::GenGe:
			case Op::ValEq:
			case Op::ValNe:
			case Op::ValLt:
			case Op::ValLe:
			case Op::ValGt:
			case Op::ValGe:
			case Op::NodeIs:
			case Op::NodeBefore:
			case Op::NodeAfter:
				return !mayDependOnOuterPosition();
			default:
				return false;
		}
	}
	[[nodiscard]] Op op() const noexcept { return op_; }
	[[nodiscard]] const XPathExprPtr &left() const noexcept { return left_; }
	[[nodiscard]] const XPathExprPtr &right() const noexcept { return right_; }

private:
	Op op_;
	XPathExprPtr left_;
	XPathExprPtr right_;
};

class LXQ_API IfExpr final : public XPathExpr
{
public:
	IfExpr(XPathExprPtr cond, XPathExprPtr thenBranch, XPathExprPtr elseBranch)
	    : cond_(std::move(cond)), then_(std::move(thenBranch)), else_(std::move(elseBranch))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	XPathExprPtr cond_;
	XPathExprPtr then_;
	XPathExprPtr else_;
};

struct LXQ_API FlworClause
{
	enum class Kind
	{
		For,
		Let,
		Where
	};

	Kind kind{Kind::For};
	std::string varName;
	std::string posVarName; // optional 'at $pos' for For
	std::optional<SequenceType> typeDecl;
	XPathExprPtr expr;
};

class LXQ_API FlworExpr final : public XPathExpr
{
public:
	FlworExpr(std::vector<FlworClause> clauses, XPathExprPtr ret)
	    : clauses_(std::move(clauses)), return_(std::move(ret))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	std::vector<FlworClause> clauses_;
	XPathExprPtr return_;
};

struct LXQ_API CatchClause
{
	std::vector<NodeTest> errorTests;
	XPathExprPtr body;
};

class LXQ_API TryCatchExpr final : public XPathExpr
{
public:
	TryCatchExpr(XPathExprPtr tryBody, std::vector<CatchClause> catches)
	    : tryBody_(std::move(tryBody)), catches_(std::move(catches))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	XPathExprPtr tryBody_;
	std::vector<CatchClause> catches_;
};

class LXQ_API PlaceholderExpr final : public XPathExpr
{
public:
#if !defined(_MSC_VER)
	[[noreturn]]
#endif
	XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override { return "?"; }
};

class LXQ_API QuantifiedExpr final : public XPathExpr
{
public:
	QuantifiedExpr(bool isEvery, std::vector<VarBinding> bindings, XPathExprPtr satisfies)
	    : isEvery_(isEvery), bindings_(std::move(bindings)), satisfies_(std::move(satisfies))
	{
	}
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
	FunctionCallExpr(std::string name, std::vector<XPathExprPtr> args) : name_(std::move(name)), args_(std::move(args))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;
	[[nodiscard]] bool mayDependOnOuterPosition() const noexcept override
	{
		if (name_ == "position" || name_ == "last")
		{
			return true;
		}
		for (const auto &a : args_)
		{
			if (a->mayDependOnOuterPosition())
			{
				return true;
			}
		}
		return false;
	}
	[[nodiscard]] bool isNonNumericPredicate() const noexcept override
	{
		if (mayDependOnOuterPosition())
		{
			return false;
		}
		return name_ == "contains" || name_ == "starts-with" || name_ == "ends-with" || name_ == "matches" ||
		       name_ == "not" || name_ == "exists" || name_ == "empty" || name_ == "boolean" || name_ == "true" ||
		       name_ == "false";
	}

private:
	std::string name_;
	std::vector<XPathExprPtr> args_;
};

class LXQ_API DynamicCallExpr final : public XPathExpr
{
public:
	DynamicCallExpr(XPathExprPtr callee, std::vector<XPathExprPtr> args)
	    : callee_(std::move(callee)), args_(std::move(args))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	XPathExprPtr callee_;
	std::vector<XPathExprPtr> args_;
};

class LXQ_API NamedFunctionRefExpr final : public XPathExpr
{
public:
	NamedFunctionRefExpr(std::string name, std::size_t arity) : name_(std::move(name)), arity_(arity) {}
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
	    : params_(std::move(params)), body_(std::move(body))
	{
	}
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
	    : lhs_(std::move(lhs)), funcName_(std::move(funcName)), args_(std::move(args))
	{
	}
	ArrowExpr(XPathExprPtr lhs, XPathExprPtr funcExpr, std::vector<XPathExprPtr> args)
	    : lhs_(std::move(lhs)), funcExpr_(std::move(funcExpr)), args_(std::move(args))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	XPathExprPtr lhs_;
	std::string funcName_;
	XPathExprPtr funcExpr_;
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
	ArrayConstructorExpr(bool isCurly, std::vector<XPathExprPtr> items) : isCurly_(isCurly), items_(std::move(items)) {}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	bool isCurly_{false};
	std::vector<XPathExprPtr> items_;
};

class LXQ_API LookupExpr final : public XPathExpr
{
public:
	LookupExpr(XPathExprPtr target, bool isWildcard, bool isIntKey, int64_t intKey, std::string ncName,
	           XPathExprPtr keyExpr)
	    : target_(std::move(target)), isWildcard_(isWildcard), isIntKey_(isIntKey), intKey_(intKey),
	      ncName_(std::move(ncName)), keyExpr_(std::move(keyExpr))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	XPathExprPtr target_;
	bool isWildcard_{false};
	bool isIntKey_{false};
	int64_t intKey_{0};
	std::string ncName_;
	XPathExprPtr keyExpr_;
};

class LXQ_API UnaryLookupExpr final : public XPathExpr
{
public:
	UnaryLookupExpr(bool isWildcard, bool isIntKey, int64_t intKey, std::string ncName, XPathExprPtr keyExpr)
	    : isWildcard_(isWildcard), isIntKey_(isIntKey), intKey_(intKey), ncName_(std::move(ncName)),
	      keyExpr_(std::move(keyExpr))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	bool isWildcard_{false};
	bool isIntKey_{false};
	int64_t intKey_{0};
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

	TypeCheckExpr(Kind kind, XPathExprPtr expr, SequenceType targetType)
	    : kind_(kind), expr_(std::move(expr)), targetType_(std::move(targetType))
	{
	}
	[[nodiscard]] XdmValue evaluate(XPathContext &ctx) const override;
	[[nodiscard]] std::string toString() const override;

private:
	Kind kind_;
	XPathExprPtr expr_;
	SequenceType targetType_;
};

} // namespace lxml2::xpath

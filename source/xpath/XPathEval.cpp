#include "xpath/XPathContext.h"
#include "xpath/detail/XPathContextInternal.h"
#include "xpath/XPathAst.h"
#include "xpath/XPathFunctions.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace lxml2::xpath
{
using detail::EvalGuard;

namespace
{
bool checkedAdd(int64_t a, int64_t b, int64_t &res) noexcept
{
#if (defined(__GNUC__) || defined(__clang__)) && !defined(LXML2_FORCE_PORTABLE_OVERFLOW)
    return __builtin_add_overflow(a, b, &res);
#else
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if (b > 0 && a > kMax - b) return true;
    if (b < 0 && a < kMin - b) return true;
    res = a + b;
    return false;
#endif
}

bool checkedSub(int64_t a, int64_t b, int64_t &res) noexcept
{
#if (defined(__GNUC__) || defined(__clang__)) && !defined(LXML2_FORCE_PORTABLE_OVERFLOW)
    return __builtin_sub_overflow(a, b, &res);
#else
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if (b < 0 && a > kMax + b) return true;
    if (b > 0 && a < kMin + b) return true;
    res = a - b;
    return false;
#endif
}

bool checkedMul(int64_t a, int64_t b, int64_t &res) noexcept
{
#if (defined(__GNUC__) || defined(__clang__)) && !defined(LXML2_FORCE_PORTABLE_OVERFLOW)
    return __builtin_mul_overflow(a, b, &res);
#else
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if (a == 0 || b == 0)
    {
        res = 0;
        return false;
    }
    if (a > 0)
    {
        if (b > 0)
        {
            if (a > kMax / b) return true;
        }
        else
        {
            if (b < kMin / a) return true;
        }
    }
    else
    {
        if (b > 0)
        {
            if (a < kMin / b) return true;
        }
        else
        {
            if (b < kMax / a) return true;
        }
    }
    res = a * b;
    return false;
#endif
}

XdmValue applyPredicates(
    XdmValue seq,
    const std::vector<XPathExprPtr> &predicates,
    XPathContext &ctx)
{
    for (const auto &pred : predicates)
    {
        std::vector<XdmItem> kept;
        const auto &items = seq.items();
        const std::size_t sz = items.size();
        for (std::size_t i = 0; i < sz; ++i)
        {
            XPathContext itemCtx = ctx.withFocus(items[i], i + 1, sz);
            XdmValue predRes = pred->evaluate(itemCtx);
            bool keep = false;
            if (predRes.size() == 1 && predRes[0].isAtomic() && predRes[0].asAtomic().isNumeric())
            {
                double posVal = predRes[0].asAtomic().asDouble();
                keep = (posVal == static_cast<double>(i + 1));
            }
            else
            {
                keep = predRes.effectiveBooleanValue();
            }
            if (keep)
            {
                kept.push_back(items[i]);
            }
        }
        seq = XdmValue(std::move(kept));
    }
    return seq;
}

bool compareAtomic(const XdmAtomicValue &a, const XdmAtomicValue &b, BinaryExpr::Op op, bool general)
{
    auto applyDouble = [op](double x, double y) -> bool {
        switch (op)
        {
        case BinaryExpr::Op::GenEq:
        case BinaryExpr::Op::ValEq: return x == y;
        case BinaryExpr::Op::GenNe:
        case BinaryExpr::Op::ValNe: return x != y;
        case BinaryExpr::Op::GenLt:
        case BinaryExpr::Op::ValLt: return x < y;
        case BinaryExpr::Op::GenLe:
        case BinaryExpr::Op::ValLe: return x <= y;
        case BinaryExpr::Op::GenGt:
        case BinaryExpr::Op::ValGt: return x > y;
        case BinaryExpr::Op::GenGe:
        case BinaryExpr::Op::ValGe: return x >= y;
        default: return false;
        }
    };

    auto applyInt = [op](int64_t x, int64_t y) -> bool {
        switch (op)
        {
        case BinaryExpr::Op::GenEq:
        case BinaryExpr::Op::ValEq: return x == y;
        case BinaryExpr::Op::GenNe:
        case BinaryExpr::Op::ValNe: return x != y;
        case BinaryExpr::Op::GenLt:
        case BinaryExpr::Op::ValLt: return x < y;
        case BinaryExpr::Op::GenLe:
        case BinaryExpr::Op::ValLe: return x <= y;
        case BinaryExpr::Op::GenGt:
        case BinaryExpr::Op::ValGt: return x > y;
        case BinaryExpr::Op::GenGe:
        case BinaryExpr::Op::ValGe: return x >= y;
        default: return false;
        }
    };

    auto applyString = [op](const std::string &x, const std::string &y) -> bool {
        switch (op)
        {
        case BinaryExpr::Op::GenEq:
        case BinaryExpr::Op::ValEq: return x == y;
        case BinaryExpr::Op::GenNe:
        case BinaryExpr::Op::ValNe: return x != y;
        case BinaryExpr::Op::GenLt:
        case BinaryExpr::Op::ValLt: return x < y;
        case BinaryExpr::Op::GenLe:
        case BinaryExpr::Op::ValLe: return x <= y;
        case BinaryExpr::Op::GenGt:
        case BinaryExpr::Op::ValGt: return x > y;
        case BinaryExpr::Op::GenGe:
        case BinaryExpr::Op::ValGe: return x >= y;
        default: return false;
        }
    };

    if (a.isNumeric() && b.isNumeric())
    {
        if (a.type() == AtomicType::Integer && b.type() == AtomicType::Integer)
        {
            return applyInt(a.asInteger(), b.asInteger());
        }
        return applyDouble(a.asDouble(), b.asDouble());
    }

    if (general)
    {
        if (a.isUntyped() && b.type() == AtomicType::QName)
        {
            throw lxml2::XPathTypeException("Cannot compare untypedAtomic with xs:QName", "XPTY0004");
        }
        if (b.isUntyped() && a.type() == AtomicType::QName)
        {
            throw lxml2::XPathTypeException("Cannot compare untypedAtomic with xs:QName", "XPTY0004");
        }
        auto castToNumericLike = [](const XdmAtomicValue &u, AtomicType target) -> XdmAtomicValue {
            switch (target)
            {
            case AtomicType::Integer: return castAtomic(u, "xs:integer");
            case AtomicType::Decimal: return castAtomic(u, "xs:decimal");
            case AtomicType::Float: return castAtomic(u, "xs:float");
            default: return castAtomic(u, "xs:double");
            }
        };
        if (a.isUntyped() && b.isNumeric())
        {
            XdmAtomicValue ca = castToNumericLike(a, b.type());
            if (b.type() == AtomicType::Integer)
            {
                return applyInt(ca.asInteger(), b.asInteger());
            }
            return applyDouble(ca.asDouble(), b.asDouble());
        }
        if (b.isUntyped() && a.isNumeric())
        {
            XdmAtomicValue cb = castToNumericLike(b, a.type());
            if (a.type() == AtomicType::Integer)
            {
                return applyInt(a.asInteger(), cb.asInteger());
            }
            return applyDouble(a.asDouble(), cb.asDouble());
        }
        if (a.isUntyped() && b.type() == AtomicType::Boolean)
        {
            return applyInt(castAtomic(a, "xs:boolean").asBoolean() ? 1 : 0, b.asBoolean() ? 1 : 0);
        }
        if (b.isUntyped() && a.type() == AtomicType::Boolean)
        {
            return applyInt(a.asBoolean() ? 1 : 0, castAtomic(b, "xs:boolean").asBoolean() ? 1 : 0);
        }
    }

    // In value comparisons (eq/ne/lt/le/gt/ge), untypedAtomic is promoted to xs:string.
    if (a.isStringLike() && b.isStringLike())
    {
        return applyString(a.asString(), b.asString());
    }

    if (a.type() == AtomicType::Boolean && b.type() == AtomicType::Boolean)
    {
        return applyInt(a.asBoolean() ? 1 : 0, b.asBoolean() ? 1 : 0);
    }

    if (a.type() == AtomicType::QName && b.type() == AtomicType::QName &&
        (op == BinaryExpr::Op::GenEq || op == BinaryExpr::Op::ValEq ||
         op == BinaryExpr::Op::GenNe || op == BinaryExpr::Op::ValNe))
    {
        bool eq = (a.asQName() == b.asQName());
        return (op == BinaryExpr::Op::GenEq || op == BinaryExpr::Op::ValEq) ? eq : !eq;
    }

    auto toAtomicCmpOp = [op]() -> AtomicCmpOp {
        switch (op)
        {
        case BinaryExpr::Op::GenEq:
        case BinaryExpr::Op::ValEq: return AtomicCmpOp::Eq;
        case BinaryExpr::Op::GenNe:
        case BinaryExpr::Op::ValNe: return AtomicCmpOp::Ne;
        case BinaryExpr::Op::GenLt:
        case BinaryExpr::Op::ValLt: return AtomicCmpOp::Lt;
        case BinaryExpr::Op::GenLe:
        case BinaryExpr::Op::ValLe: return AtomicCmpOp::Le;
        case BinaryExpr::Op::GenGt:
        case BinaryExpr::Op::ValGt: return AtomicCmpOp::Gt;
        case BinaryExpr::Op::GenGe:
        case BinaryExpr::Op::ValGe: return AtomicCmpOp::Ge;
        default: return AtomicCmpOp::Eq;
        }
    };

    if (a.isTemporal() && b.isTemporal())
    {
        return compareTemporal(a, b, toAtomicCmpOp());
    }

    if (a.isDuration() && b.isDuration())
    {
        return compareDurations(a, b, toAtomicCmpOp());
    }

    throw lxml2::XPathTypeException("Incompatible types in comparison", "XPTY0004");
}

XdmAtomicValue extractSingleAtomic(const XdmValue &v)
{
    auto atoms = v.atomize();
    if (atoms.size() != 1)
    {
        throw lxml2::XPathTypeException("Expected single atomic value", "XPTY0004");
    }
    return atoms[0];
}

std::vector<NodeHandle> extractNodes(const XdmValue &v)
{
    std::vector<NodeHandle> nodes;
    nodes.reserve(v.size());
    for (const auto &item : v.items())
    {
        if (!item.isNode())
        {
            throw lxml2::XPathTypeException("Expected node sequence", "XPTY0004");
        }
        nodes.push_back(item.asNode());
    }
    return nodes;
}

XdmValue nodesToValue(std::vector<NodeHandle> nodes)
{
    sortAndDeduplicate(nodes);
    std::vector<XdmItem> items;
    items.reserve(nodes.size());
    for (const auto &n : nodes)
    {
        items.emplace_back(n);
    }
    return XdmValue(std::move(items));
}

} // namespace

// --- AST Evaluation ---

XdmValue LiteralExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    return XdmValue(XdmItem(value_));
}

std::string LiteralExpr::toString() const
{
    return value_.asString();
}

XdmValue ContextItemExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    if (!ctx.contextItem().has_value())
    {
        throw lxml2::XPathException("Context item is absent", "XPDY0002");
    }
    return XdmValue(*ctx.contextItem());
}

XdmValue VarRefExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    auto val = ctx.getVariable(name_);
    if (!val.has_value())
    {
        throw lxml2::XPathException("Undefined variable: $" + name_, "XPST0008");
    }
    return *val;
}

XdmValue SequenceExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue result;
    for (const auto &item : items_)
    {
        result.append(item->evaluate(ctx));
    }
    return result;
}

std::string SequenceExpr::toString() const
{
    std::string s = "(";
    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        if (i > 0) s += ", ";
        s += items_[i]->toString();
    }
    return s + ")";
}

XdmValue RangeExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue sVal = start_->evaluate(ctx);
    XdmValue eVal = end_->evaluate(ctx);
    if (sVal.empty() || eVal.empty())
    {
        return {};
    }
    int64_t start = extractSingleAtomic(sVal).asInteger();
    int64_t end = extractSingleAtomic(eVal).asInteger();
    if (start > end)
    {
        return {};
    }
    if (static_cast<uint64_t>(end - start) > XPathContext::MAX_OPS)
    {
        throw lxml2::XPathException("Range expression exceeds operation limit", "FOER0000");
    }
    std::vector<XdmItem> out;
    out.reserve(static_cast<std::size_t>(end - start + 1));
    for (int64_t i = start; i <= end; ++i)
    {
        out.emplace_back(XdmAtomicValue(i));
    }
    return XdmValue(std::move(out));
}

std::string RangeExpr::toString() const
{
    return "(" + start_->toString() + " to " + end_->toString() + ")";
}

XdmValue PathExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue current;

    if (isAbsolute_)
    {
        if (!ctx.contextItem().has_value() || !ctx.contextItem()->isNode())
        {
            throw lxml2::XPathException("Context item must be a node for absolute path", "XPDY0002");
        }
        NodeHandle ctxNode = ctx.contextItem()->asNode();
        lxq::NativeDocPtr doc = ctxNode.ownerDocument();
        NodeHandle docNode = (doc != nullptr) ? NodeHandle::fromNativeDoc(doc) : ctxNode;
        if (steps_.empty())
        {
            return XdmValue::fromNode(docNode);
        }
        current = XdmValue::fromNode(docNode);
    }
    else
    {
        if (!steps_.empty() && !steps_[0].isAxis && !steps_[0].descendantOrSelfBefore)
        {
            XdmValue first = steps_[0].primary->evaluate(ctx);
            first = applyPredicates(std::move(first), steps_[0].predicates, ctx);
            bool allNodes = !first.empty();
            for (const auto &it : first.items())
            {
                if (!it.isNode())
                {
                    allNodes = false;
                    break;
                }
            }
            if (allNodes)
            {
                std::vector<NodeHandle> nodes;
                nodes.reserve(first.size());
                for (const auto &it : first.items()) nodes.push_back(it.asNode());
                current = nodesToValue(std::move(nodes));
            }
            else
            {
                current = std::move(first);
            }
            for (std::size_t si = 1; si < steps_.size(); ++si)
            {
                const auto &step = steps_[si];
                if (step.descendantOrSelfBefore)
                {
                    std::vector<NodeHandle> expanded;
                    for (const auto &item : current.items())
                    {
                        if (!item.isNode())
                        {
                            throw lxml2::XPathTypeException("Step requires node context item", "XPTY0019");
                        }
                        auto desc = traverseAxis(item.asNode(), Axis::DescendantOrSelf);
                        expanded.insert(expanded.end(), desc.begin(), desc.end());
                    }
                    sortAndDeduplicate(expanded);
                    std::vector<XdmItem> expItems;
                    expItems.reserve(expanded.size());
                    for (const auto &n : expanded) expItems.emplace_back(n);
                    current = XdmValue(std::move(expItems));
                }
                if (step.isAxis)
                {
                    std::vector<NodeHandle> nextNodes;
                    const auto &items = current.items();
                    for (std::size_t i = 0; i < items.size(); ++i)
                    {
                        if (!items[i].isNode())
                        {
                            throw lxml2::XPathTypeException("Axis step requires node context item", "XPTY0019");
                        }
                        auto raw = traverseAxis(items[i].asNode(), step.axis);
                        std::vector<NodeHandle> matchedNodes;
                        for (const auto &cand : raw)
                        {
                            if (matchesNodeTest(cand, step.test, step.axis, ctx.namespaces()))
                            {
                                matchedNodes.push_back(cand);
                            }
                        }
                        if (isReverseAxis(step.axis) && matchedNodes.size() > 1)
                        {
                            std::sort(matchedNodes.begin(), matchedNodes.end(), [](const NodeHandle &a, const NodeHandle &b) {
                                return compareDocumentOrder(a, b) > 0;
                            });
                        }
                        std::vector<XdmItem> matched;
                        matched.reserve(matchedNodes.size());
                        for (const auto &cand : matchedNodes) matched.emplace_back(cand);
                        XdmValue filtered = applyPredicates(XdmValue(std::move(matched)), step.predicates, ctx);
                        for (const auto &kept : filtered.items()) nextNodes.push_back(kept.asNode());
                    }
                    current = nodesToValue(std::move(nextNodes));
                }
                else
                {
                    XdmValue nextVal;
                    const auto &items = current.items();
                    for (std::size_t i = 0; i < items.size(); ++i)
                    {
                        XPathContext itemCtx = ctx.withFocus(items[i], i + 1, items.size());
                        XdmValue sub = step.primary->evaluate(itemCtx);
                        sub = applyPredicates(std::move(sub), step.predicates, itemCtx);
                        nextVal.append(sub);
                    }
                    bool subAllNodes = !nextVal.empty();
                    for (const auto &it : nextVal.items())
                    {
                        if (!it.isNode()) { subAllNodes = false; break; }
                    }
                    if (subAllNodes)
                    {
                        std::vector<NodeHandle> nodes;
                        nodes.reserve(nextVal.size());
                        for (const auto &it : nextVal.items()) nodes.push_back(it.asNode());
                        current = nodesToValue(std::move(nodes));
                    }
                    else
                    {
                        current = std::move(nextVal);
                    }
                }
            }
            return current;
        }
        if (!ctx.contextItem().has_value())
        {
            throw lxml2::XPathException("Context item is absent", "XPDY0002");
        }
        current = XdmValue(*ctx.contextItem());
    }

    for (const auto &step : steps_)
    {
        if (step.descendantOrSelfBefore)
        {
            std::vector<NodeHandle> expanded;
            for (const auto &item : current.items())
            {
                if (!item.isNode())
                {
                    throw lxml2::XPathTypeException("Step requires node context item", "XPTY0019");
                }
                auto desc = traverseAxis(item.asNode(), Axis::DescendantOrSelf);
                expanded.insert(expanded.end(), desc.begin(), desc.end());
            }
            sortAndDeduplicate(expanded);
            std::vector<XdmItem> expItems;
            expItems.reserve(expanded.size());
            for (const auto &n : expanded)
            {
                expItems.emplace_back(n);
            }
            current = XdmValue(std::move(expItems));
        }

        if (step.isAxis)
        {
            std::vector<NodeHandle> nextNodes;
            const auto &items = current.items();
            for (std::size_t i = 0; i < items.size(); ++i)
            {
                if (!items[i].isNode())
                {
                    throw lxml2::XPathTypeException("Axis step requires node context item", "XPTY0019");
                }
                auto raw = traverseAxis(items[i].asNode(), step.axis);
                std::vector<NodeHandle> matchedNodes;
                for (const auto &cand : raw)
                {
                    if (matchesNodeTest(cand, step.test, step.axis, ctx.namespaces()))
                    {
                        matchedNodes.push_back(cand);
                    }
                }
                if (isReverseAxis(step.axis) && matchedNodes.size() > 1)
                {
                    std::sort(matchedNodes.begin(), matchedNodes.end(), [](const NodeHandle &a, const NodeHandle &b) {
                        return compareDocumentOrder(a, b) > 0;
                    });
                }
                std::vector<XdmItem> matched;
                matched.reserve(matchedNodes.size());
                for (const auto &cand : matchedNodes)
                {
                    matched.emplace_back(cand);
                }
                XdmValue filtered = applyPredicates(XdmValue(std::move(matched)), step.predicates, ctx);
                for (const auto &kept : filtered.items())
                {
                    nextNodes.push_back(kept.asNode());
                }
            }
            current = nodesToValue(std::move(nextNodes));
        }
        else
        {
            XdmValue nextVal;
            const auto &items = current.items();
            for (std::size_t i = 0; i < items.size(); ++i)
            {
                XPathContext itemCtx = ctx.withFocus(items[i], i + 1, items.size());
                XdmValue sub = step.primary->evaluate(itemCtx);
                sub = applyPredicates(std::move(sub), step.predicates, itemCtx);
                nextVal.append(sub);
            }
            bool allNodes = !nextVal.empty();
            for (const auto &it : nextVal.items())
            {
                if (!it.isNode())
                {
                    allNodes = false;
                    break;
                }
            }
            if (allNodes)
            {
                current = nodesToValue(extractNodes(nextVal));
            }
            else
            {
                current = std::move(nextVal);
            }
        }
    }

    return current;
}

std::string PathExpr::toString() const
{
    std::string s = isAbsolute_ ? "/" : "";
    for (std::size_t i = 0; i < steps_.size(); ++i)
    {
        if (i > 0) s += steps_[i].descendantOrSelfBefore ? "//" : "/";
        s += steps_[i].isAxis ? steps_[i].test.local : steps_[i].primary->toString();
    }
    return s;
}

XdmValue FilterExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue base = base_->evaluate(ctx);
    return applyPredicates(std::move(base), predicates_, ctx);
}

std::string FilterExpr::toString() const
{
    return base_->toString() + "[...]";
}

XdmValue UnaryExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue val = operand_->evaluate(ctx);
    if (val.empty())
    {
        return {};
    }
    XdmAtomicValue atom = extractSingleAtomic(val);
    if (!atom.isNumeric() && !atom.isUntyped())
    {
        throw lxml2::XPathTypeException("Unary +/- requires numeric operand", "XPTY0004");
    }
    if (atom.type() == AtomicType::Integer)
    {
        int64_t v = atom.asInteger();
        if (negate_ && v == std::numeric_limits<int64_t>::min())
        {
            throw lxml2::XPathException("Integer negation overflow", "FOAR0002");
        }
        return XdmValue::fromInteger(negate_ ? -v : v);
    }
    double d = atom.asDouble();
    double res = negate_ ? -d : d;
    if (atom.type() == AtomicType::Decimal)
    {
        return XdmValue(XdmItem(XdmAtomicValue(res, AtomicType::Decimal)));
    }
    if (atom.type() == AtomicType::Float)
    {
        return XdmValue(XdmItem(XdmAtomicValue(res, AtomicType::Float)));
    }
    return XdmValue::fromDouble(res);
}

std::string UnaryExpr::toString() const
{
    return (negate_ ? "-" : "+") + operand_->toString();
}

XdmValue BinaryExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);

    if (op_ == Op::Or)
    {
        if (left_->evaluate(ctx).effectiveBooleanValue()) return XdmValue::fromBoolean(true);
        return XdmValue::fromBoolean(right_->evaluate(ctx).effectiveBooleanValue());
    }
    if (op_ == Op::And)
    {
        if (!left_->evaluate(ctx).effectiveBooleanValue()) return XdmValue::fromBoolean(false);
        return XdmValue::fromBoolean(right_->evaluate(ctx).effectiveBooleanValue());
    }
    if (op_ == Op::SimpleMap)
    {
        XdmValue lhs = left_->evaluate(ctx);
        XdmValue out;
        const auto &items = lhs.items();
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            XPathContext itemCtx = ctx.withFocus(items[i], i + 1, items.size());
            out.append(right_->evaluate(itemCtx));
        }
        return out;
    }

    XdmValue lVal = left_->evaluate(ctx);
    XdmValue rVal = right_->evaluate(ctx);

    switch (op_)
    {
    case Op::Concat:
    {
        std::string ls = lVal.empty() ? "" : lVal.stringValue();
        std::string rs = rVal.empty() ? "" : rVal.stringValue();
        return XdmValue::fromString(ls + rs);
    }

    case Op::Add:
    case Op::Sub:
    case Op::Mul:
    case Op::Div:
    case Op::IDiv:
    case Op::Mod:
    {
        if (lVal.empty() || rVal.empty())
        {
            return {};
        }
        XdmAtomicValue la = extractSingleAtomic(lVal);
        XdmAtomicValue rb = extractSingleAtomic(rVal);
        if (op_ == Op::Add)
        {
            if (la.isTemporal() && rb.isDuration())
                return XdmValue(XdmItem(addDurationToDateTime(la, rb, false)));
            if (la.isDuration() && rb.isTemporal())
                return XdmValue(XdmItem(addDurationToDateTime(rb, la, false)));
            if (la.isDuration() && rb.isDuration())
                return XdmValue(XdmItem(addDurations(la, rb, false)));
        }
        else if (op_ == Op::Sub)
        {
            if (la.isTemporal() && rb.isDuration())
                return XdmValue(XdmItem(addDurationToDateTime(la, rb, true)));
            if (la.isTemporal() && rb.isTemporal())
                return XdmValue(XdmItem(subtractDateTimes(la, rb)));
            if (la.isDuration() && rb.isDuration())
                return XdmValue(XdmItem(addDurations(la, rb, true)));
        }
        else if (op_ == Op::Mul)
        {
            if (la.isDuration() && rb.isNumeric())
                return XdmValue(XdmItem(scaleDuration(la, rb, false)));
            if (la.isNumeric() && rb.isDuration())
                return XdmValue(XdmItem(scaleDuration(rb, la, false)));
        }
        else if (op_ == Op::Div)
        {
            if (la.isDuration() && rb.isNumeric())
                return XdmValue(XdmItem(scaleDuration(la, rb, true)));
            if (la.isDuration() && rb.isDuration())
                return XdmValue(XdmItem(divideDurations(la, rb)));
        }
        if ((!la.isNumeric() && !la.isUntyped()) || (!rb.isNumeric() && !rb.isUntyped()))
        {
            throw lxml2::XPathTypeException("Arithmetic operator requires numeric operands", "XPTY0004");
        }
        if (op_ == Op::IDiv)
        {
            if (la.type() == AtomicType::Integer && rb.type() == AtomicType::Integer)
            {
                int64_t a = la.asInteger();
                int64_t b = rb.asInteger();
                if (b == 0) throw lxml2::XPathException("Integer division by zero", "FOAR0001");
                if (a == std::numeric_limits<int64_t>::min() && b == -1)
                {
                    throw lxml2::XPathException("Integer division overflow", "FOAR0002");
                }
                return XdmValue::fromInteger(a / b);
            }
            double a = la.asDouble();
            double b = rb.asDouble();
            if (b == 0.0) throw lxml2::XPathException("Integer division by zero", "FOAR0001");
            if (std::isnan(a) || std::isnan(b) || std::isinf(a))
            {
                throw lxml2::XPathException("Non-finite operand in idiv", "FOAR0002");
            }
            double q = std::trunc(a / b);
            if (!std::isfinite(q) || q < static_cast<double>(std::numeric_limits<int64_t>::min()) ||
                q >= 9223372036854775808.0)
            {
                throw lxml2::XPathException("Integer division overflow", "FOAR0002");
            }
            return XdmValue::fromInteger(static_cast<int64_t>(q));
        }

        if (la.type() == AtomicType::Integer && rb.type() == AtomicType::Integer)
        {
            int64_t a = la.asInteger();
            int64_t b = rb.asInteger();
            if (op_ == Op::Div)
            {
                if (b == 0) throw lxml2::XPathException("Division by zero", "FOAR0001");
                return XdmValue(XdmItem(XdmAtomicValue(static_cast<double>(a) / static_cast<double>(b), AtomicType::Decimal)));
            }
            int64_t res = 0;
            if (op_ == Op::Add)
            {
                if (checkedAdd(a, b, res)) throw lxml2::XPathException("Integer overflow", "FOAR0002");
                return XdmValue::fromInteger(res);
            }
            if (op_ == Op::Sub)
            {
                if (checkedSub(a, b, res)) throw lxml2::XPathException("Integer overflow", "FOAR0002");
                return XdmValue::fromInteger(res);
            }
            if (op_ == Op::Mul)
            {
                if (checkedMul(a, b, res)) throw lxml2::XPathException("Integer overflow", "FOAR0002");
                return XdmValue::fromInteger(res);
            }
            if (op_ == Op::Mod)
            {
                if (b == 0) throw lxml2::XPathException("Modulo by zero", "FOAR0001");
                if (a == std::numeric_limits<int64_t>::min() && b == -1) return XdmValue::fromInteger(0);
                return XdmValue::fromInteger(a % b);
            }
        }

        auto isDecimalLike = [](AtomicType t) {
            return t == AtomicType::Decimal || t == AtomicType::Integer;
        };
        bool resultDecimal = isDecimalLike(la.type()) && isDecimalLike(rb.type());
        bool resultFloat = !resultDecimal &&
                           (la.type() != AtomicType::Double && la.type() != AtomicType::UntypedAtomic &&
                            rb.type() != AtomicType::Double && rb.type() != AtomicType::UntypedAtomic) &&
                           (la.type() == AtomicType::Float || rb.type() == AtomicType::Float);

        double a = la.asDouble();
        double b = rb.asDouble();
        double res = 0.0;
        if (op_ == Op::Add) res = a + b;
        else if (op_ == Op::Sub) res = a - b;
        else if (op_ == Op::Mul) res = a * b;
        else if (op_ == Op::Div)
        {
            if (resultDecimal && b == 0.0) throw lxml2::XPathException("Decimal division by zero", "FOAR0001");
            res = a / b;
        }
        else // Mod
        {
            if (resultDecimal && b == 0.0) throw lxml2::XPathException("Decimal modulo by zero", "FOAR0001");
            res = std::fmod(a, b);
        }

        if (resultDecimal)
        {
            if (!std::isfinite(res)) throw lxml2::XPathException("Decimal overflow", "FOAR0002");
            return XdmValue(XdmItem(XdmAtomicValue(res, AtomicType::Decimal)));
        }
        if (resultFloat)
        {
            return XdmValue(XdmItem(XdmAtomicValue(res, AtomicType::Float)));
        }
        return XdmValue::fromDouble(res);
    }

    case Op::GenEq:
    case Op::GenNe:
    case Op::GenLt:
    case Op::GenLe:
    case Op::GenGt:
    case Op::GenGe:
    {
        auto la = lVal.atomize();
        auto rb = rVal.atomize();
        for (const auto &a : la)
        {
            for (const auto &b : rb)
            {
                if (compareAtomic(a, b, op_, true))
                {
                    return XdmValue::fromBoolean(true);
                }
            }
        }
        return XdmValue::fromBoolean(false);
    }

    case Op::ValEq:
    case Op::ValNe:
    case Op::ValLt:
    case Op::ValLe:
    case Op::ValGt:
    case Op::ValGe:
    {
        auto la = lVal.atomize();
        auto rb = rVal.atomize();
        if (la.empty() || rb.empty())
        {
            return {};
        }
        if (la.size() > 1 || rb.size() > 1)
        {
            throw lxml2::XPathTypeException("Value comparison requires singleton operands", "XPTY0004");
        }
        return XdmValue::fromBoolean(compareAtomic(la[0], rb[0], op_, false));
    }

    case Op::NodeIs:
    case Op::NodeBefore:
    case Op::NodeAfter:
    {
        if (lVal.empty() || rVal.empty())
        {
            return {};
        }
        if (lVal.size() > 1 || rVal.size() > 1 || !lVal[0].isNode() || !rVal[0].isNode())
        {
            throw lxml2::XPathTypeException("Node comparison requires single node operands", "XPTY0004");
        }
        int cmp = compareDocumentOrder(lVal[0].asNode(), rVal[0].asNode());
        if (op_ == Op::NodeIs) return XdmValue::fromBoolean(cmp == 0);
        if (op_ == Op::NodeBefore) return XdmValue::fromBoolean(cmp < 0);
        return XdmValue::fromBoolean(cmp > 0);
    }

    case Op::Union:
    {
        auto ln = extractNodes(lVal);
        auto rn = extractNodes(rVal);
        ln.insert(ln.end(), rn.begin(), rn.end());
        return nodesToValue(std::move(ln));
    }

    case Op::Intersect:
    {
        auto ln = extractNodes(lVal);
        auto rn = extractNodes(rVal);
        std::vector<NodeHandle> out;
        for (const auto &n : ln)
        {
            if (std::find(rn.begin(), rn.end(), n) != rn.end())
            {
                out.push_back(n);
            }
        }
        return nodesToValue(std::move(out));
    }

    case Op::Except:
    {
        auto ln = extractNodes(lVal);
        auto rn = extractNodes(rVal);
        std::vector<NodeHandle> out;
        for (const auto &n : ln)
        {
            if (std::find(rn.begin(), rn.end(), n) == rn.end())
            {
                out.push_back(n);
            }
        }
        return nodesToValue(std::move(out));
    }

    default:
        break;
    }

    return {};
}

std::string BinaryExpr::toString() const
{
    return "(" + left_->toString() + " op " + right_->toString() + ")";
}

XdmValue IfExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    if (cond_->evaluate(ctx).effectiveBooleanValue())
    {
        return then_->evaluate(ctx);
    }
    return else_->evaluate(ctx);
}

std::string IfExpr::toString() const
{
    return "if (" + cond_->toString() + ") then " + then_->toString() + " else " + else_->toString();
}

namespace
{

void evalFlworRecursive(
    const std::vector<FlworClause> &clauses,
    std::size_t idx,
    const XPathExprPtr &retExpr,
    XPathContext &ctx,
    XdmValue &out)
{
    if (idx == clauses.size())
    {
        out.append(retExpr->evaluate(ctx));
        return;
    }
    const auto &c = clauses[idx];
    if (c.kind == FlworClause::Kind::For)
    {
        XdmValue seq = c.expr->evaluate(ctx);
        std::size_t pos = 0;
        for (const auto &item : seq.items())
        {
            ++pos;
            XPathContext nextCtx = ctx;
            XdmValue itemVal(item);
            if (c.typeDecl.has_value() && !c.typeDecl->matches(itemVal, &ctx.namespaces()))
            {
                throw lxml2::XPathTypeException("FLWOR 'for' variable $" + c.varName + " does not match declared type", "XPTY0004");
            }
            nextCtx.setVariable(c.varName, std::move(itemVal));
            if (!c.posVarName.empty())
            {
                nextCtx.setVariable(c.posVarName, XdmValue(XdmItem(XdmAtomicValue(static_cast<int64_t>(pos)))));
            }
            evalFlworRecursive(clauses, idx + 1, retExpr, nextCtx, out);
        }
    }
    else if (c.kind == FlworClause::Kind::Let)
    {
        XdmValue val = c.expr->evaluate(ctx);
        if (c.typeDecl.has_value() && !c.typeDecl->matches(val, &ctx.namespaces()))
        {
            throw lxml2::XPathTypeException("FLWOR 'let' variable $" + c.varName + " does not match declared type", "XPTY0004");
        }
        XPathContext nextCtx = ctx;
        nextCtx.setVariable(c.varName, std::move(val));
        evalFlworRecursive(clauses, idx + 1, retExpr, nextCtx, out);
    }
    else // Where
    {
        if (c.expr->evaluate(ctx).effectiveBooleanValue())
        {
            evalFlworRecursive(clauses, idx + 1, retExpr, ctx, out);
        }
    }
}

bool evalQuantRecursive(
    bool isEvery,
    const std::vector<VarBinding> &bindings,
    std::size_t idx,
    const XPathExprPtr &satExpr,
    XPathContext &ctx)
{
    if (idx == bindings.size())
    {
        return satExpr->evaluate(ctx).effectiveBooleanValue();
    }
    XdmValue seq = bindings[idx].expr->evaluate(ctx);
    for (const auto &item : seq.items())
    {
        XPathContext nextCtx = ctx;
        nextCtx.setVariable(bindings[idx].name, XdmValue(item));
        bool res = evalQuantRecursive(isEvery, bindings, idx + 1, satExpr, nextCtx);
        if (isEvery && !res) return false;
        if (!isEvery && res) return true;
    }
    return isEvery;
}

} // namespace

XdmValue FlworExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue out;
    evalFlworRecursive(clauses_, 0, return_, ctx, out);
    return out;
}

std::string FlworExpr::toString() const { return "flwor ... return ..."; }

XdmValue TryCatchExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    try
    {
        return tryBody_->evaluate(ctx);
    }
    catch (const lxml2::XPathException &ex)
    {
        constexpr std::string_view XQT_ERR_NS = "http://www.w3.org/2005/xqt-errors";
        std::string codeStr(ex.code());
        std::string errLocal = codeStr;
        std::string errUri(XQT_ERR_NS);
        if (auto colon = codeStr.find(':'); colon != std::string::npos)
        {
            errLocal = codeStr.substr(colon + 1);
        }

        auto matchesErrorTest = [&](const NodeTest &nt) -> bool {
            if (nt.kind == NodeTest::Kind::Wildcard) return true;
            if (nt.kind == NodeTest::Kind::PrefixWildcard)
            {
                std::string uri = nt.nsUri;
                if (uri.empty() && !nt.prefix.empty())
                {
                    if (nt.prefix == "err") uri = std::string(XQT_ERR_NS);
                    else if (auto it = ctx.namespaces().find(nt.prefix); it != ctx.namespaces().end()) uri = it->second;
                }
                return uri == errUri;
            }
            if (nt.kind == NodeTest::Kind::LocalWildcard)
            {
                return nt.local == errLocal;
            }
            if (nt.kind == NodeTest::Kind::EQName)
            {
                return nt.nsUri == errUri && nt.local == errLocal;
            }
            if (nt.kind == NodeTest::Kind::Name)
            {
                std::string uri;
                if (!nt.prefix.empty())
                {
                    if (nt.prefix == "err") uri = std::string(XQT_ERR_NS);
                    else if (auto it = ctx.namespaces().find(nt.prefix); it != ctx.namespaces().end()) uri = it->second;
                    else return false;
                }
                return uri == errUri && nt.local == errLocal;
            }
            return false;
        };

        for (const auto &c : catches_)
        {
            bool matched = false;
            for (const auto &nt : c.errorTests)
            {
                if (matchesErrorTest(nt))
                {
                    matched = true;
                    break;
                }
            }
            if (matched)
            {
                XPathContext catchCtx = ctx;
                QNameValue qv{"err", std::string(XQT_ERR_NS), errLocal};
                XdmValue qVal(XdmItem(XdmAtomicValue(std::move(qv))));
                XdmValue descVal(XdmItem(XdmAtomicValue(std::string(ex.what()), AtomicType::String)));
                catchCtx.setVariable("err:code", qVal);
                catchCtx.setVariable("Q{http://www.w3.org/2005/xqt-errors}code", qVal);
                catchCtx.setVariable("err:description", descVal);
                catchCtx.setVariable("Q{http://www.w3.org/2005/xqt-errors}description", descVal);
                catchCtx.setVariable("err:value", XdmValue{});
                catchCtx.setVariable("err:module", XdmValue{});
                catchCtx.setVariable("err:line-number", XdmValue{});
                catchCtx.setVariable("err:column-number", XdmValue{});
                catchCtx.setVariable("err:additional", XdmValue{});
                return c.body->evaluate(catchCtx);
            }
        }
        throw;
    }
}

std::string TryCatchExpr::toString() const { return "try { ... } catch ..."; }

XdmValue PlaceholderExpr::evaluate(XPathContext & /*ctx*/) const
{
    throw lxml2::XPathException("Unexpected '?' placeholder outside function call", "XPST0003");
}

namespace
{

XdmValue invokeCallableWithPlaceholders(
    const std::shared_ptr<const XdmFunction> &fn,
    const std::vector<XPathExprPtr> &argExprs,
    const std::optional<XdmValue> &prependArg,
    XPathContext &ctx)
{
    std::vector<std::size_t> placeholderIndices;
    std::size_t offset = prependArg.has_value() ? 1 : 0;
    std::vector<XdmValue> boundArgs(argExprs.size() + offset);
    if (prependArg.has_value())
    {
        boundArgs[0] = *prependArg;
    }
    for (std::size_t i = 0; i < argExprs.size(); ++i)
    {
        if (dynamic_cast<const PlaceholderExpr *>(argExprs[i].get()) != nullptr)
        {
            placeholderIndices.push_back(i + offset);
        }
        else
        {
            boundArgs[i + offset] = argExprs[i]->evaluate(ctx);
        }
    }

    if (placeholderIndices.empty())
    {
        return fn->call(boundArgs, ctx);
    }

    std::size_t partialArity = placeholderIndices.size();
    auto partialFn = std::make_shared<XdmFunction>(
        "(partial)",
        partialArity,
        [fn, boundArgs = std::move(boundArgs), placeholderIndices = std::move(placeholderIndices)](
            const std::vector<XdmValue> &callArgs, XPathContext &callCtx) mutable -> XdmValue {
            std::vector<XdmValue> fullArgs = boundArgs;
            for (std::size_t j = 0; j < placeholderIndices.size(); ++j)
            {
                fullArgs[placeholderIndices[j]] = callArgs[j];
            }
            return fn->call(fullArgs, callCtx);
        });
    return XdmValue(XdmItem(partialFn));
}

} // namespace

XdmValue QuantifiedExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    return XdmValue::fromBoolean(evalQuantRecursive(isEvery_, bindings_, 0, satisfies_, ctx));
}

std::string QuantifiedExpr::toString() const { return isEvery_ ? "every ... satisfies ..." : "some ... satisfies ..."; }

XdmValue FunctionCallExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    auto fn = ctx.findFunction(name_, args_.size());
    if (!fn)
    {
        throw lxml2::XPathException("Unknown function: " + name_ + "#" + std::to_string(args_.size()), "XPST0017");
    }
    return invokeCallableWithPlaceholders(fn, args_, std::nullopt, ctx);
}

std::string FunctionCallExpr::toString() const { return name_ + "(...)"; }

XdmValue DynamicCallExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue target = callee_->evaluate(ctx);
    if (target.size() != 1)
    {
        throw lxml2::XPathTypeException("Dynamic function call requires single function/map/array item", "XPTY0004");
    }
    const XdmItem &item = target[0];
    if (item.isFunction())
    {
        return invokeCallableWithPlaceholders(item.asFunction(), args_, std::nullopt, ctx);
    }

    std::vector<XdmValue> evalArgs;
    evalArgs.reserve(args_.size());
    for (const auto &arg : args_)
    {
        evalArgs.push_back(arg->evaluate(ctx));
    }
    if (item.isMap() && evalArgs.size() == 1)
    {
        auto res = item.asMap()->get(extractSingleAtomic(evalArgs[0]));
        return res.value_or(XdmValue{});
    }
    if (item.isArray() && evalArgs.size() == 1)
    {
        int64_t idx = extractSingleAtomic(evalArgs[0]).asInteger();
        if (idx < 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
        return item.asArray()->get(static_cast<std::size_t>(idx));
    }
    throw lxml2::XPathTypeException("Target is not callable", "XPTY0004");
}

std::string DynamicCallExpr::toString() const { return callee_->toString() + "(...)"; }

XdmValue NamedFunctionRefExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    auto fn = ctx.findFunction(name_, arity_);
    if (!fn)
    {
        throw lxml2::XPathException("Unknown function: " + name_ + "#" + std::to_string(arity_), "XPST0017");
    }
    return XdmValue(XdmItem(fn));
}

std::string NamedFunctionRefExpr::toString() const { return name_ + "#" + std::to_string(arity_); }

XdmValue InlineFunctionExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    auto capturedEnv = ctx.currentEnv();
    auto params = params_;
    auto body = body_;
    auto fn = std::make_shared<XdmFunction>(
        "(anonymous)",
        params.size(),
        [capturedEnv, params, body](const std::vector<XdmValue> &args, XPathContext &callCtx) -> XdmValue {
            XPathContext fnCtx = callCtx.withEnv(capturedEnv).withoutFocus();
            for (std::size_t i = 0; i < params.size(); ++i)
            {
                fnCtx.setVariable(params[i], args[i]);
            }
            return body->evaluate(fnCtx);
        });
    return XdmValue(XdmItem(fn));
}

std::string InlineFunctionExpr::toString() const { return "function(...) { ... }"; }

XdmValue ArrowExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue lhsVal = lhs_->evaluate(ctx);
    bool hasPlaceholder = false;
    for (const auto &a : args_)
    {
        if (dynamic_cast<const PlaceholderExpr *>(a.get()) != nullptr)
        {
            hasPlaceholder = true;
            break;
        }
    }
    std::vector<XPathExprPtr> effectiveArgs = args_;
    std::optional<XdmValue> prependVal = lhsVal;
    if (hasPlaceholder)
    {
        // Replace first '?' with a literal-like wrapper by passing lhsVal via a synthetic expr
        // and omit prependVal so arity matches args_.size().
        prependVal = std::nullopt;
        bool replaced = false;
        for (auto &a : effectiveArgs)
        {
            if (!replaced && dynamic_cast<const PlaceholderExpr *>(a.get()) != nullptr)
            {
                struct BoundValueExpr : public XPathExpr
                {
                    XdmValue val;
                    explicit BoundValueExpr(XdmValue v) : val(std::move(v)) {}
                    XdmValue evaluate(XPathContext &) const override { return val; }
                    std::string toString() const override { return "(arrow-lhs)"; }
                };
                a = std::make_shared<BoundValueExpr>(lhsVal);
                replaced = true;
            }
        }
    }
    std::size_t arity = effectiveArgs.size() + (prependVal.has_value() ? 1 : 0);
    if (funcExpr_)
    {
        XdmValue calleeVal = funcExpr_->evaluate(ctx);
        if (calleeVal.size() != 1 || !calleeVal[0].isFunction())
        {
            throw lxml2::XPathTypeException("Dynamic arrow target must be a single function item", "XPTY0004");
        }
        return invokeCallableWithPlaceholders(calleeVal[0].asFunction(), effectiveArgs, prependVal, ctx);
    }
    auto fn = ctx.findFunction(funcName_, arity);
    if (!fn)
    {
        throw lxml2::XPathException("Unknown function in '=>': " + funcName_ + "#" + std::to_string(arity), "XPST0017");
    }
    return invokeCallableWithPlaceholders(fn, effectiveArgs, prependVal, ctx);
}

std::string ArrowExpr::toString() const
{
    return lhs_->toString() + " => " + (funcExpr_ ? funcExpr_->toString() : funcName_) + "(...)";
}

XdmValue MapConstructorExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    std::vector<XdmMap::Entry> entries;
    entries.reserve(entries_.size());
    for (const auto &[kExpr, vExpr] : entries_)
    {
        XdmAtomicValue key = extractSingleAtomic(kExpr->evaluate(ctx));
        for (const auto &existing : entries)
        {
            if (existing.first.sameKey(key))
            {
                throw lxml2::XPathException("Duplicate key in map constructor", "XQDY0137");
            }
        }
        XdmValue val = vExpr->evaluate(ctx);
        entries.emplace_back(std::move(key), std::move(val));
    }
    return XdmValue(XdmItem(std::make_shared<const XdmMap>(std::move(entries))));
}

std::string MapConstructorExpr::toString() const { return "map { ... }"; }

XdmValue ArrayConstructorExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    std::vector<XdmValue> members;
    if (isCurly_)
    {
        if (!items_.empty())
        {
            XdmValue seq = items_[0]->evaluate(ctx);
            members.reserve(seq.size());
            for (const auto &it : seq.items())
            {
                members.emplace_back(it);
            }
        }
    }
    else
    {
        members.reserve(items_.size());
        for (const auto &it : items_)
        {
            members.push_back(it->evaluate(ctx));
        }
    }
    return XdmValue(XdmItem(std::make_shared<const XdmArray>(std::move(members))));
}

std::string ArrayConstructorExpr::toString() const { return isCurly_ ? "array { ... }" : "[...]"; }

XdmValue LookupExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue target = target_->evaluate(ctx);
    XdmValue out;

    for (const auto &item : target.items())
    {
        if (item.isMap())
        {
            const auto &m = item.asMap();
            if (isWildcard_)
            {
                for (const auto &e : m->entries())
                {
                    out.append(e.second);
                }
            }
            else if (keyExpr_)
            {
                XdmValue keys = keyExpr_->evaluate(ctx);
                for (const auto &ka : keys.atomize())
                {
                    if (auto found = m->get(ka))
                    {
                        out.append(*found);
                    }
                }
            }
            else if (isIntKey_)
            {
                if (auto found = m->get(XdmAtomicValue(intKey_)))
                {
                    out.append(*found);
                }
            }
            else
            {
                if (auto found = m->get(XdmAtomicValue(ncName_)))
                {
                    out.append(*found);
                }
            }
        }
        else if (item.isArray())
        {
            const auto &arr = item.asArray();
            if (isWildcard_)
            {
                for (const auto &m : arr->members())
                {
                    out.append(m);
                }
            }
            else if (keyExpr_)
            {
                XdmValue keys = keyExpr_->evaluate(ctx);
                for (const auto &ka : keys.atomize())
                {
                    int64_t idx = ka.asInteger();
                    if (idx < 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
                    out.append(arr->get(static_cast<std::size_t>(idx)));
                }
            }
            else if (isIntKey_)
            {
                if (intKey_ < 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
                out.append(arr->get(static_cast<std::size_t>(intKey_)));
            }
            else
            {
                throw lxml2::XPathTypeException("Array lookup requires integer key", "XPTY0004");
            }
        }
        else
        {
            throw lxml2::XPathTypeException("Lookup operator '?' requires map or array", "XPTY0004");
        }
    }
    return out;
}

std::string LookupExpr::toString() const { return target_->toString() + "?..."; }

XdmValue UnaryLookupExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    if (!ctx.contextItem().has_value())
    {
        throw lxml2::XPathException("Context item is absent for unary lookup '?'", "XPDY0002");
    }
    LookupExpr deleg(
        std::make_shared<ContextItemExpr>(),
        isWildcard_,
        isIntKey_,
        intKey_,
        ncName_,
        keyExpr_);
    return deleg.evaluate(ctx);
}

std::string UnaryLookupExpr::toString() const { return "?..."; }

XdmValue TypeCheckExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue val = expr_->evaluate(ctx);
    bool allowEmpty = (targetType_.occurrence == Occurrence::ZeroOrOne ||
                       targetType_.occurrence == Occurrence::ZeroOrMore ||
                       targetType_.itemKind == SequenceType::ItemKind::EmptySequence);
    std::string typeName = targetType_.atomicTypeName;
    switch (kind_)
    {
    case Kind::InstanceOf:
        return XdmValue::fromBoolean(targetType_.matches(val, &ctx.namespaces()));
    case Kind::TreatAs:
        if (!targetType_.matches(val, &ctx.namespaces()))
        {
            throw lxml2::XPathTypeException("Value does not match required type", "XPDY0050");
        }
        return val;
    case Kind::CastableAs:
        if (val.empty()) return XdmValue::fromBoolean(allowEmpty);
        if (val.size() > 1) return XdmValue::fromBoolean(false);
        return XdmValue::fromBoolean(castableTo(extractSingleAtomic(val), typeName, &ctx.namespaces()));
    case Kind::CastAs:
        if (val.empty())
        {
            if (allowEmpty) return {};
            throw lxml2::XPathTypeException("Empty sequence cannot be cast", "XPTY0004");
        }
        return XdmValue(XdmItem(castAtomic(extractSingleAtomic(val), typeName, &ctx.namespaces())));
    }
    return {};
}

std::string TypeCheckExpr::toString() const { return expr_->toString() + " type " + targetType_.atomicTypeName; }

} // namespace lxml2::xpath

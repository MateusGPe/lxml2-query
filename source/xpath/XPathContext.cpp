#include "xpath/XPathContext.h"
#include "xpath/XPathAst.h"
#include "xpath/XPathFunctions.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace lxml2::xpath
{

namespace
{

struct EvalGuard : lxml2::EvalDepthGuard
{
    explicit EvalGuard(XPathContext &ctx)
        : lxml2::EvalDepthGuard(ctx.evalDepth(), XPathContext::MAX_EVAL_DEPTH, "Maximum XPath evaluation depth exceeded", "FOER0000")
    {
        ctx.chargeOp();
    }
};

std::string makeFuncKey(std::string_view name, std::size_t arity)
{
    return std::string(name) + "#" + std::to_string(arity);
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

    if (a.isUntyped() && b.isNumeric())
    {
        return applyDouble(a.asDouble(), b.asDouble());
    }
    if (b.isUntyped() && a.isNumeric())
    {
        return applyDouble(a.asDouble(), b.asDouble());
    }

    if (a.isStringLike() && b.isStringLike())
    {
        return applyString(a.asString(), b.asString());
    }

    if (a.type() == AtomicType::Boolean && b.type() == AtomicType::Boolean)
    {
        return applyInt(a.asBoolean() ? 1 : 0, b.asBoolean() ? 1 : 0);
    }

    if (general && a.isUntyped() && b.type() == AtomicType::Boolean)
    {
        return applyInt(a.asBoolean() ? 1 : 0, b.asBoolean() ? 1 : 0);
    }
    if (general && b.isUntyped() && a.type() == AtomicType::Boolean)
    {
        return applyInt(a.asBoolean() ? 1 : 0, b.asBoolean() ? 1 : 0);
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

// --- XPathContext ---

XPathContext::XPathContext()
    : opCount_(std::make_shared<std::size_t>(0)),
      evalDepth_(std::make_shared<std::size_t>(0))
{
}

XPathContext::XPathContext(NodeHandle contextNode)
    : opCount_(std::make_shared<std::size_t>(0)),
      evalDepth_(std::make_shared<std::size_t>(0))
{
    if (contextNode.isValid())
    {
        contextItem_ = XdmItem(contextNode);
        xmlNodePtr nsTarget = contextNode.node;
        if (contextNode.kind == NodeHandle::Kind::Document && nsTarget != nullptr)
        {
            nsTarget = xmlDocGetRootElement(reinterpret_cast<xmlDocPtr>(nsTarget));
        }
        if (nsTarget != nullptr && nsTarget->type == XML_ELEMENT_NODE)
        {
            xmlNsPtr *nsList = xmlGetNsList(contextNode.ownerDocument(), nsTarget);
            if (nsList != nullptr)
            {
                for (xmlNsPtr *p = nsList; *p != nullptr; ++p)
                {
                    std::string prefix = (*p)->prefix ? reinterpret_cast<const char *>((*p)->prefix) : "";
                    std::string href = (*p)->href ? reinterpret_cast<const char *>((*p)->href) : "";
                    if (!prefix.empty() && !href.empty())
                    {
                        namespaces_.emplace(std::move(prefix), std::move(href));
                    }
                }
                xmlFree(nsList);
            }
        }
    }
}

void XPathContext::setVariable(std::string name, XdmValue value)
{
    if (env_)
    {
        env_ = env_->extend(std::move(name), std::move(value));
    }
    else
    {
        env_ = std::make_shared<const XPathEnv>(nullptr, std::move(name), std::move(value));
    }
}

std::optional<XdmValue> XPathContext::getVariable(std::string_view name) const
{
    return env_ ? env_->lookup(name) : std::nullopt;
}

void XPathContext::setNamespace(std::string prefix, std::string uri)
{
    namespaces_[std::move(prefix)] = std::move(uri);
}

void XPathContext::registerFunction(std::string name, std::size_t arity, XdmFunction::Callable fn)
{
    std::string key = makeFuncKey(name, arity);
    functions_[key] = std::make_shared<XdmFunction>(std::move(name), arity, std::move(fn));
}

std::shared_ptr<const XdmFunction> XPathContext::findFunction(std::string_view name, std::size_t arity) const
{
    std::string key = makeFuncKey(name, arity);
    auto it = functions_.find(key);
    if (it != functions_.end())
    {
        return it->second;
    }
    return findBuiltinFunction(name, arity);
}

XPathContext XPathContext::withFocus(XdmItem item, std::size_t pos, std::size_t sz) const
{
    XPathContext copy = *this;
    copy.contextItem_ = std::move(item);
    copy.position_ = pos;
    copy.size_ = sz;
    return copy;
}

XPathContext XPathContext::withEnv(std::shared_ptr<const XPathEnv> env) const
{
    XPathContext copy = *this;
    copy.env_ = std::move(env);
    return copy;
}

void XPathContext::chargeOp()
{
    if (++(*opCount_) > MAX_OPS)
    {
        throw lxml2::XPathException("XPath operation limit exceeded", "FOER0000");
    }
}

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
        xmlDocPtr doc = ctxNode.ownerDocument();
        NodeHandle docNode = (doc != nullptr) ? NodeHandle::fromDoc(doc) : ctxNode;
        if (steps_.empty())
        {
            return XdmValue::fromNode(docNode);
        }
        current = XdmValue::fromNode(docNode);
    }
    else
    {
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
                std::vector<XdmItem> matched;
                for (const auto &cand : raw)
                {
                    if (matchesNodeTest(cand, step.test, step.axis, ctx.namespaces()))
                    {
                        matched.emplace_back(cand);
                    }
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
        return XdmValue::fromInteger(negate_ ? -v : v);
    }
    double d = atom.asDouble();
    return XdmValue::fromDouble(negate_ ? -d : d);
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
        if ((!la.isNumeric() && !la.isUntyped()) || (!rb.isNumeric() && !rb.isUntyped()))
        {
            throw lxml2::XPathTypeException("Arithmetic operator requires numeric operands", "XPTY0004");
        }
        bool bothInt = (la.type() == AtomicType::Integer && rb.type() == AtomicType::Integer);
        if (op_ == Op::IDiv)
        {
            int64_t a = la.asInteger();
            int64_t b = rb.asInteger();
            if (b == 0) throw lxml2::XPathException("Integer division by zero", "FOAR0001");
            return XdmValue::fromInteger(a / b);
        }
        if (bothInt && op_ != Op::Div)
        {
            int64_t a = la.asInteger();
            int64_t b = rb.asInteger();
            if (op_ == Op::Add) return XdmValue::fromInteger(a + b);
            if (op_ == Op::Sub) return XdmValue::fromInteger(a - b);
            if (op_ == Op::Mul) return XdmValue::fromInteger(a * b);
            if (op_ == Op::Mod)
            {
                if (b == 0) throw lxml2::XPathException("Modulo by zero", "FOAR0001");
                return XdmValue::fromInteger(a % b);
            }
        }
        double a = la.asDouble();
        double b = rb.asDouble();
        if (op_ == Op::Add) return XdmValue::fromDouble(a + b);
        if (op_ == Op::Sub) return XdmValue::fromDouble(a - b);
        if (op_ == Op::Mul) return XdmValue::fromDouble(a * b);
        if (op_ == Op::Div) return XdmValue::fromDouble(a / b);
        return XdmValue::fromDouble(std::fmod(a, b));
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

void evalForRecursive(
    const std::vector<VarBinding> &bindings,
    std::size_t idx,
    const XPathExprPtr &retExpr,
    XPathContext &ctx,
    XdmValue &out)
{
    if (idx == bindings.size())
    {
        out.append(retExpr->evaluate(ctx));
        return;
    }
    XdmValue seq = bindings[idx].expr->evaluate(ctx);
    for (const auto &item : seq.items())
    {
        XPathContext nextCtx = ctx;
        nextCtx.setVariable(bindings[idx].name, XdmValue(item));
        evalForRecursive(bindings, idx + 1, retExpr, nextCtx, out);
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

XdmValue ForExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue out;
    evalForRecursive(bindings_, 0, return_, ctx, out);
    return out;
}

std::string ForExpr::toString() const { return "for ... return ..."; }

XdmValue LetExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XPathContext nextCtx = ctx;
    for (const auto &b : bindings_)
    {
        nextCtx.setVariable(b.name, b.expr->evaluate(nextCtx));
    }
    return return_->evaluate(nextCtx);
}

std::string LetExpr::toString() const { return "let ... return ..."; }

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
    std::vector<XdmValue> evalArgs;
    evalArgs.reserve(args_.size());
    for (const auto &arg : args_)
    {
        evalArgs.push_back(arg->evaluate(ctx));
    }
    return fn->call(evalArgs, ctx);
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
    std::vector<XdmValue> evalArgs;
    evalArgs.reserve(args_.size());
    for (const auto &arg : args_)
    {
        evalArgs.push_back(arg->evaluate(ctx));
    }

    const XdmItem &item = target[0];
    if (item.isFunction())
    {
        return item.asFunction()->call(evalArgs, ctx);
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
            XPathContext fnCtx = callCtx.withEnv(capturedEnv);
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
    std::vector<XdmValue> evalArgs;
    evalArgs.reserve(args_.size() + 1);
    evalArgs.push_back(lhs_->evaluate(ctx));
    for (const auto &arg : args_)
    {
        evalArgs.push_back(arg->evaluate(ctx));
    }
    auto fn = ctx.findFunction(funcName_, evalArgs.size());
    if (!fn)
    {
        throw lxml2::XPathException("Unknown function in '=>': " + funcName_ + "#" + std::to_string(evalArgs.size()), "XPST0017");
    }
    return fn->call(evalArgs, ctx);
}

std::string ArrowExpr::toString() const { return lhs_->toString() + " => " + funcName_ + "(...)"; }

XdmValue MapConstructorExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    std::vector<XdmMap::Entry> entries;
    entries.reserve(entries_.size());
    for (const auto &[kExpr, vExpr] : entries_)
    {
        XdmAtomicValue key = extractSingleAtomic(kExpr->evaluate(ctx));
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
            else
            {
                int64_t idx = XdmAtomicValue(ncName_).asInteger();
                if (idx < 1) throw lxml2::XPathException("Array index out of bounds", "FOAY0001");
                out.append(arr->get(static_cast<std::size_t>(idx)));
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

XdmValue TypeCheckExpr::evaluate(XPathContext &ctx) const
{
    EvalGuard g(ctx);
    XdmValue val = expr_->evaluate(ctx);
    switch (kind_)
    {
    case Kind::InstanceOf:
        return XdmValue::fromBoolean(matchesSequenceType(val, typeName_, allowEmpty_, &ctx.namespaces()));
    case Kind::TreatAs:
        if (!matchesSequenceType(val, typeName_, allowEmpty_, &ctx.namespaces()))
        {
            throw lxml2::XPathTypeException("Value does not match required type: " + typeName_, "XPDY0050");
        }
        return val;
    case Kind::CastableAs:
        if (val.empty()) return XdmValue::fromBoolean(allowEmpty_);
        if (val.size() > 1) return XdmValue::fromBoolean(false);
        return XdmValue::fromBoolean(castableTo(extractSingleAtomic(val), typeName_, &ctx.namespaces()));
    case Kind::CastAs:
        if (val.empty())
        {
            if (allowEmpty_) return {};
            throw lxml2::XPathTypeException("Empty sequence cannot be cast to " + typeName_, "XPTY0004");
        }
        return XdmValue(XdmItem(castAtomic(extractSingleAtomic(val), typeName_, &ctx.namespaces())));
    }
    return {};
}

std::string TypeCheckExpr::toString() const { return expr_->toString() + " type " + typeName_; }

} // namespace lxml2::xpath

#include "xpath/XPathFunctions.h"
#include "xpath/detail/XPathFunctionsInternal.h"
#include "xpath/XPathCollation.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathNodeAdapter.h"
#include "Helpers.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fast_float/fast_float.h>
#include <limits>
#include <memory>
#include <numeric>
#include <sstream>
#include <unordered_map>

namespace lxml2::xpath
{
using namespace detail;

namespace detail
{
// --- Common Argument Helpers ---

std::string requireSingleString(const XdmValue &v)
{
	if (v.empty())
	{
		return "";
	}
	if (v.size() > 1)
	{
		throw lxml2::XPathTypeException("Expected single string item", "XPTY0004");
	}
	return v[0].stringValue();
}

XdmAtomicValue requireSingleAtom(const XdmValue &v)
{
	auto atoms = v.atomize();
	if (atoms.size() != 1)
	{
		throw lxml2::XPathTypeException("Expected single atomic value", "XPTY0004");
	}
	return atoms[0];
}

NodeHandle requireSingleNode(const XdmValue &v)
{
	if (v.size() != 1 || !v[0].isNode())
	{
		throw lxml2::XPathTypeException("Expected single node", "XPTY0004");
	}
	return v[0].asNode();
}

NodeHandle contextNodeOrThrow(XPathContext &ctx)
{
	if (!ctx.contextItem().has_value() || !ctx.contextItem()->isNode())
	{
		throw lxml2::XPathException("Context item is not a node", "XPDY0002");
	}
	return ctx.contextItem()->asNode();
}

std::shared_ptr<const XdmFunction> requireFunction(const XdmValue &v)
{
	if (v.size() != 1 || !v[0].isFunction())
	{
		throw lxml2::XPathTypeException("Expected function item", "XPTY0004");
	}
	return v[0].asFunction();
}

std::shared_ptr<const XdmMap> requireMap(const XdmValue &v)
{
	if (v.size() != 1 || !v[0].isMap())
	{
		throw lxml2::XPathTypeException("Expected map(*)", "XPTY0004");
	}
	return v[0].asMap();
}

std::shared_ptr<const XdmArray> requireArray(const XdmValue &v)
{
	if (v.size() != 1 || !v[0].isArray())
	{
		throw lxml2::XPathTypeException("Expected array(*)", "XPTY0004");
	}
	return v[0].asArray();
}

XPathCollation resolveCollation(const std::vector<XdmValue> &args, std::size_t idx, XPathContext &ctx)
{
	if (idx < args.size())
	{
		return XPathCollation::fromUri(requireSingleString(args[idx]));
	}
	return XPathCollation::fromUri(ctx.defaultCollation());
}

double roundHalfToPosInf(double d) noexcept
{
	if (std::isnan(d) || std::isinf(d) || d == 0.0)
	{
		return d;
	}
	double r = std::floor(d + 0.5);
	if (r == 0.0 && std::signbit(d))
	{
		return -0.0;
	}
	return r;
}

int compareSortKeys(const std::vector<XdmAtomicValue> &ka, const std::vector<XdmAtomicValue> &kb,
                    const XPathCollation &col)
{
	std::size_t n = std::min(ka.size(), kb.size());
	for (std::size_t i = 0; i < n; ++i)
	{
		const auto &a = ka[i];
		const auto &b = kb[i];
		bool aNan = a.isNumeric() && std::isnan(a.asDouble());
		bool bNan = b.isNumeric() && std::isnan(b.asDouble());
		if (aNan && bNan)
		{
			continue;
		}
		if (aNan)
		{
			return -1;
		}
		if (bNan)
		{
			return 1;
		}
		if (a.isNumeric() && b.isNumeric())
		{
			double da = a.asDouble(), db = b.asDouble();
			if (da < db)
			{
				return -1;
			}
			if (da > db)
			{
				return 1;
			}
			continue;
		}
		int c = col.compare(a.asString(), b.asString());
		if (c != 0)
		{
			return c;
		}
	}
	if (ka.size() < kb.size())
	{
		return -1;
	}
	if (ka.size() > kb.size())
	{
		return 1;
	}
	return 0;
}

} // namespace detail

namespace
{
// --- Node & Context ---

XdmValue fnPosition(const std::vector<XdmValue> &, XPathContext &ctx)
{
	if (!ctx.contextItem().has_value())
	{
		throw lxml2::XPathException("Context item is absent", "XPDY0002");
	}
	return XdmValue::fromInteger(static_cast<int64_t>(ctx.position()));
}

XdmValue fnLast(const std::vector<XdmValue> &, XPathContext &ctx)
{
	if (!ctx.contextItem().has_value())
	{
		throw lxml2::XPathException("Context item is absent", "XPDY0002");
	}
	return XdmValue::fromInteger(static_cast<int64_t>(ctx.size()));
}

XdmValue fnName(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	NodeHandle n =
	    args.empty() ? contextNodeOrThrow(ctx) : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
	return XdmValue::fromString(n.isValid() ? n.nodeName() : "");
}

XdmValue fnLocalName(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	NodeHandle n =
	    args.empty() ? contextNodeOrThrow(ctx) : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
	return XdmValue::fromString(n.isValid() ? n.localName() : "");
}

XdmValue fnNamespaceUri(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	NodeHandle n =
	    args.empty() ? contextNodeOrThrow(ctx) : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
	return XdmValue::fromString(n.isValid() ? n.namespaceUri() : "");
}

XdmValue fnRoot(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	NodeHandle n =
	    args.empty() ? contextNodeOrThrow(ctx) : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
	if (!n.isValid())
	{
		return {};
	}
	lxq::NativeDocPtr doc = n.ownerDocument();
	return doc ? XdmValue::fromNode(NodeHandle::fromNativeDoc(doc)) : XdmValue::fromNode(n);
}

XdmValue fnHasChildren(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	NodeHandle n =
	    args.empty() ? contextNodeOrThrow(ctx) : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
	if (!n.isValid() || (n.kind != NodeHandle::Kind::Element && n.kind != NodeHandle::Kind::Document))
	{
		return XdmValue::fromBoolean(false);
	}
	return XdmValue::fromBoolean(n.node != nullptr && lxq::dom::firstChild(n.node) != nullptr);
}

XdmValue fnGenerateId(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	NodeHandle n =
	    args.empty() ? contextNodeOrThrow(ctx) : (args[0].empty() ? NodeHandle{} : requireSingleNode(args[0]));
	if (!n.isValid())
	{
		return XdmValue::fromString("");
	}
	char buf[64];
#ifdef LXQ_BACKEND_LIBXML2
	const std::uintptr_t extra =
	    n.attr ? reinterpret_cast<std::uintptr_t>(n.attr) : reinterpret_cast<std::uintptr_t>(n.ns);
#else
	const std::uintptr_t extra = reinterpret_cast<std::uintptr_t>(n.attr);
#endif
	std::snprintf(buf, sizeof(buf), "id_%zx_%zx", reinterpret_cast<std::uintptr_t>(n.node), extra);
	return XdmValue::fromString(buf);
}

// --- QName Functions ---

XdmValue fnQName(const std::vector<XdmValue> &args, XPathContext &)
{
	std::string uri = requireSingleString(args[0]);
	std::string qname = requireSingleString(args[1]);
	std::string prefix;
	std::string local = qname;
	if (auto colon = qname.find(':'); colon != std::string::npos)
	{
		prefix = qname.substr(0, colon);
		local = qname.substr(colon + 1);
	}
	if (!isValidNCName(local) || (!prefix.empty() && !isValidNCName(prefix)))
	{
		throw lxml2::XPathException("Invalid QName lexical form: " + qname, "FOCA0002");
	}
	if (!prefix.empty() && uri.empty())
	{
		throw lxml2::XPathException("Prefixed QName requires non-empty namespace URI", "FOCA0002");
	}
	return XdmValue(XdmItem(XdmAtomicValue(QNameValue{std::move(prefix), std::move(uri), std::move(local)})));
}

XdmValue fnLocalNameFromQName(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	if (a.type() != AtomicType::QName)
	{
		throw lxml2::XPathTypeException("Expected xs:QName", "XPTY0004");
	}
	return XdmValue(XdmItem(XdmAtomicValue(a.asQName().local, AtomicType::NCName)));
}

XdmValue fnNamespaceUriFromQName(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	if (a.type() != AtomicType::QName)
	{
		throw lxml2::XPathTypeException("Expected xs:QName", "XPTY0004");
	}
	return XdmValue(XdmItem(XdmAtomicValue(a.asQName().uri, AtomicType::AnyURI)));
}

XdmValue fnPrefixFromQName(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	if (a.type() != AtomicType::QName)
	{
		throw lxml2::XPathTypeException("Expected xs:QName", "XPTY0004");
	}
	const auto &p = a.asQName().prefix;
	if (p.empty())
	{
		return {};
	}
	return XdmValue(XdmItem(XdmAtomicValue(p, AtomicType::NCName)));
}

// --- Boolean ---

XdmValue fnTrue(const std::vector<XdmValue> &, XPathContext &)
{
	return XdmValue::fromBoolean(true);
}
XdmValue fnFalse(const std::vector<XdmValue> &, XPathContext &)
{
	return XdmValue::fromBoolean(false);
}
XdmValue fnNot(const std::vector<XdmValue> &args, XPathContext &)
{
	return XdmValue::fromBoolean(!args[0].effectiveBooleanValue());
}
XdmValue fnBoolean(const std::vector<XdmValue> &args, XPathContext &)
{
	return XdmValue::fromBoolean(args[0].effectiveBooleanValue());
}

// --- Numeric, Math & Aggregate ---

XdmValue fnNumber(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	XdmValue v = args.empty() ? fnString({}, ctx) : args[0];
	if (v.empty())
	{
		return XdmValue::fromDouble(std::numeric_limits<double>::quiet_NaN());
	}
	try
	{
		return XdmValue::fromDouble(requireSingleAtom(v).asDouble());
	}
	catch (...)
	{
		return XdmValue::fromDouble(std::numeric_limits<double>::quiet_NaN());
	}
}

namespace
{
DecimalValue roundDecimal(const DecimalValue &d, int64_t prec, bool halfToEven)
{
	if (d.isZero())
	{
		return d;
	}
	const int64_t dropDigits = static_cast<int64_t>(d.scale) - prec;
	if (dropDigits <= 0)
	{
		return d;
	}
	if (dropDigits > 10000)
	{
		return DecimalValue();
	}
	const auto k = static_cast<uint32_t>(dropDigits);
	const BigInt divisor = BigInt(1).mulPow10(k);
	auto [q, r] = d.coeff.abs().divMod(divisor);
	const int cmp = (r + r).compare(divisor);
	bool roundUp = (cmp > 0);
	if (cmp == 0)
	{
		if (halfToEven)
		{
			roundUp = !q.divMod(BigInt(2)).second.isZero();
		}
		else
		{
			roundUp = !d.isNegative();
		}
	}
	if (roundUp)
	{
		q = q + BigInt(1);
	}
	BigInt signedQ = d.isNegative() ? -q : q;
	if (prec >= 0)
	{
		return DecimalValue(std::move(signedQ), static_cast<int32_t>(prec));
	}
	const int64_t mulExp = -prec;
	if (mulExp > 10000)
	{
		return DecimalValue();
	}
	return DecimalValue(signedQ.mulPow10(static_cast<uint32_t>(mulExp)), 0);
}

double roundHalfToEvenDouble(double d) noexcept
{
	if (!std::isfinite(d) || d == 0.0 || std::abs(d) >= 4503599627370496.0)
	{
		return d;
	}
	const double f = std::floor(d);
	const double diff = d - f;
	double res = f;
	if (diff > 0.5)
	{
		res = f + 1.0;
	}
	else if (diff == 0.5)
	{
		res = (std::fmod(f, 2.0) == 0.0) ? f : (f + 1.0);
	}
	return (res == 0.0 && std::signbit(d)) ? -0.0 : res;
}

double roundFloating(double d, int64_t prec, bool halfToEven)
{
	if (!std::isfinite(d) || d == 0.0)
	{
		return d;
	}
	if (prec == 0)
	{
		return halfToEven ? roundHalfToEvenDouble(d) : roundHalfToPosInf(d);
	}
	if (prec > 308)
	{
		return d;
	}
	if (prec < -308)
	{
		return std::signbit(d) ? -0.0 : 0.0;
	}
	const double r = roundDecimal(DecimalValue::fromDouble(d), prec, halfToEven).toDouble();
	return (r == 0.0 && std::signbit(d)) ? -0.0 : r;
}

XdmValue roundImpl(const std::vector<XdmValue> &args, bool halfToEven)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	const int64_t prec = args.size() > 1 ? requireSingleAtom(args[1]).asInteger() : 0;
	if (a.isIntegerDerived())
	{
		if (prec >= 0)
		{
			return XdmValue(XdmItem(XdmAtomicValue::integer(a.asBigInt())));
		}
		DecimalValue r = roundDecimal(DecimalValue::fromBigInt(a.asBigInt()), prec, halfToEven);
		return XdmValue(XdmItem(XdmAtomicValue::integer(r.toBigInt())));
	}
	if (a.type() == AtomicType::Decimal)
	{
		return XdmValue(XdmItem(XdmAtomicValue::decimal(roundDecimal(a.asDecimal(), prec, halfToEven))));
	}
	const double r = roundFloating(a.asDouble(), prec, halfToEven);
	if (a.type() == AtomicType::Float)
	{
		return XdmValue(XdmItem(XdmAtomicValue(static_cast<double>(static_cast<float>(r)), AtomicType::Float)));
	}
	return XdmValue::fromDouble(r);
}
} // namespace

XdmValue fnAbs(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	if (a.isIntegerDerived())
	{
		return XdmValue(XdmItem(XdmAtomicValue::integer(a.asBigInt().abs())));
	}
	if (a.type() == AtomicType::Decimal)
	{
		return XdmValue(XdmItem(XdmAtomicValue::decimal(a.asDecimal().abs())));
	}
	if (a.type() == AtomicType::Float)
	{
		return XdmValue(XdmItem(XdmAtomicValue(std::abs(a.asDouble()), AtomicType::Float)));
	}
	return XdmValue::fromDouble(std::abs(a.asDouble()));
}

XdmValue fnCeiling(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	if (a.isIntegerDerived())
	{
		return XdmValue(XdmItem(XdmAtomicValue::integer(a.asBigInt())));
	}
	if (a.type() == AtomicType::Decimal)
	{
		DecimalValue d = a.asDecimal();
		BigInt q = d.toBigInt();
		if (d.scale > 0 && !d.isNegative())
		{
			q = q + BigInt(1);
		}
		return XdmValue(XdmItem(XdmAtomicValue::decimal(DecimalValue::fromBigInt(std::move(q)))));
	}
	if (a.type() == AtomicType::Float)
	{
		return XdmValue(XdmItem(XdmAtomicValue(std::ceil(a.asDouble()), AtomicType::Float)));
	}
	return XdmValue::fromDouble(std::ceil(a.asDouble()));
}

XdmValue fnFloor(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	if (a.isIntegerDerived())
	{
		return XdmValue(XdmItem(XdmAtomicValue::integer(a.asBigInt())));
	}
	if (a.type() == AtomicType::Decimal)
	{
		DecimalValue d = a.asDecimal();
		BigInt q = d.toBigInt();
		if (d.scale > 0 && d.isNegative())
		{
			q = q - BigInt(1);
		}
		return XdmValue(XdmItem(XdmAtomicValue::decimal(DecimalValue::fromBigInt(std::move(q)))));
	}
	if (a.type() == AtomicType::Float)
	{
		return XdmValue(XdmItem(XdmAtomicValue(std::floor(a.asDouble()), AtomicType::Float)));
	}
	return XdmValue::fromDouble(std::floor(a.asDouble()));
}

XdmValue fnRound(const std::vector<XdmValue> &args, XPathContext &)
{
	return roundImpl(args, false);
}

XdmValue fnRoundHalfToEven(const std::vector<XdmValue> &args, XPathContext &)
{
	return roundImpl(args, true);
}

XdmValue fnCount(const std::vector<XdmValue> &args, XPathContext &)
{
	return XdmValue::fromInteger(static_cast<int64_t>(args[0].size()));
}

XdmValue fnSum(const std::vector<XdmValue> &args, XPathContext &)
{
	auto atoms = args[0].atomize();
	if (atoms.empty())
	{
		return args.size() > 1 ? args[1] : XdmValue::fromInteger(0);
	}

	bool allInt = true;
	bool allDecOrInt = true;
	for (const auto &a : atoms)
	{
		if (!a.isIntegerDerived())
		{
			allInt = false;
		}
		if (!a.isIntegerDerived() && a.type() != AtomicType::Decimal)
		{
			allDecOrInt = false;
		}
	}

	if (allInt)
	{
		BigInt total;
		for (const auto &a : atoms)
		{
			total = total + a.asBigInt();
		}
		return XdmValue(XdmItem(XdmAtomicValue::integer(std::move(total))));
	}
	if (allDecOrInt)
	{
		DecimalValue total;
		for (const auto &a : atoms)
		{
			total = total + a.asDecimal();
		}
		return XdmValue(XdmItem(XdmAtomicValue::decimal(std::move(total))));
	}
	double total = 0.0;
	for (const auto &a : atoms)
	{
		total += a.asDouble();
	}
	return XdmValue::fromDouble(total);
}

XdmValue fnAvg(const std::vector<XdmValue> &args, XPathContext &)
{
	auto atoms = args[0].atomize();
	if (atoms.empty())
	{
		return {};
	}
	bool allExact = true;
	for (const auto &a : atoms)
	{
		if (!a.isIntegerDerived() && a.type() != AtomicType::Decimal)
		{
			allExact = false;
			break;
		}
	}
	if (allExact)
	{
		DecimalValue total;
		for (const auto &a : atoms)
		{
			total = total + a.asDecimal();
		}
		DecimalValue avg = total.div(DecimalValue::fromInt64(static_cast<int64_t>(atoms.size())));
		return XdmValue(XdmItem(XdmAtomicValue::decimal(std::move(avg))));
	}
	double total = 0.0;
	for (const auto &a : atoms)
	{
		total += a.asDouble();
	}
	double avg = total / static_cast<double>(atoms.size());
	return XdmValue::fromDouble(avg);
}

XdmValue fnMinMax(const std::vector<XdmValue> &args, XPathContext &ctx, bool isMax)
{
	auto atoms = args[0].atomize();
	if (atoms.empty())
	{
		return {};
	}

	bool hasString = false;
	bool allInt = true;
	bool allExact = true;
	for (const auto &a : atoms)
	{
		if (a.type() == AtomicType::String || a.type() == AtomicType::AnyURI)
		{
			hasString = true;
			break;
		}
		if (!a.isIntegerDerived())
		{
			allInt = false;
		}
		if (!a.isIntegerDerived() && a.type() != AtomicType::Decimal)
		{
			allExact = false;
		}
	}
	if (hasString)
	{
		XPathCollation col = resolveCollation(args, 1, ctx);
		std::string best = atoms[0].asString();
		for (std::size_t i = 1; i < atoms.size(); ++i)
		{
			std::string cur = atoms[i].asString();
			int c = col.compare(cur, best);
			if (isMax ? (c > 0) : (c < 0))
			{
				best = std::move(cur);
			}
		}
		return XdmValue::fromString(std::move(best));
	}

	if (allInt)
	{
		BigInt best = atoms[0].asBigInt();
		for (std::size_t i = 1; i < atoms.size(); ++i)
		{
			BigInt cur = atoms[i].asBigInt();
			if (isMax ? (cur > best) : (cur < best))
			{
				best = std::move(cur);
			}
		}
		return XdmValue(XdmItem(XdmAtomicValue::integer(std::move(best))));
	}
	if (allExact)
	{
		DecimalValue best = atoms[0].asDecimal();
		for (std::size_t i = 1; i < atoms.size(); ++i)
		{
			DecimalValue cur = atoms[i].asDecimal();
			if (isMax ? (cur > best) : (cur < best))
			{
				best = std::move(cur);
			}
		}
		return XdmValue(XdmItem(XdmAtomicValue::decimal(std::move(best))));
	}

	double best = atoms[0].asDouble();
	if (std::isnan(best))
	{
		return XdmValue::fromDouble(best);
	}
	for (std::size_t i = 1; i < atoms.size(); ++i)
	{
		double cur = atoms[i].asDouble();
		if (std::isnan(cur))
		{
			return XdmValue::fromDouble(cur);
		}
		if (isMax ? (cur > best) : (cur < best))
		{
			best = cur;
		}
	}
	return XdmValue::fromDouble(best);
}

XdmValue fnMin(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	return fnMinMax(args, ctx, false);
}
XdmValue fnMax(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	return fnMinMax(args, ctx, true);
}

// --- Sequence & Deep Equal ---

XdmValue fnEmpty(const std::vector<XdmValue> &args, XPathContext &)
{
	return XdmValue::fromBoolean(args[0].empty());
}
XdmValue fnExists(const std::vector<XdmValue> &args, XPathContext &)
{
	return XdmValue::fromBoolean(!args[0].empty());
}
XdmValue fnHead(const std::vector<XdmValue> &args, XPathContext &)
{
	return args[0].empty() ? XdmValue{} : XdmValue(args[0][0]);
}

XdmValue fnTail(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].size() <= 1)
	{
		return {};
	}
	return XdmValue(std::vector<XdmItem>(args[0].items().begin() + 1, args[0].items().end()));
}

XdmValue fnReverse(const std::vector<XdmValue> &args, XPathContext &)
{
	std::vector<XdmItem> out = args[0].items();
	std::reverse(out.begin(), out.end());
	return XdmValue(std::move(out));
}

XdmValue fnSubsequence(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	const double startD = roundHalfToPosInf(requireSingleAtom(args[1]).asDouble());
	if (std::isnan(startD))
	{
		return {};
	}
	const bool hasLen = args.size() > 2;
	double endD = std::numeric_limits<double>::infinity();
	if (hasLen)
	{
		const double lenD = roundHalfToPosInf(requireSingleAtom(args[2]).asDouble());
		endD = startD + lenD;
		if (std::isnan(endD))
		{
			return {};
		}
	}
	const auto &src = args[0].items();
	const auto n = static_cast<double>(src.size());
	if (startD > n || endD <= 1.0)
	{
		return {};
	}
	const std::size_t firstIdx = (startD <= 1.0) ? 0 : static_cast<std::size_t>(startD - 1.0);
	const std::size_t lastExcl = (endD > n) ? src.size() : static_cast<std::size_t>(std::ceil(endD) - 1.0);
	std::vector<XdmItem> out;
	if (firstIdx < lastExcl && firstIdx < src.size())
	{
		const std::size_t clampedEnd = std::min(lastExcl, src.size());
		out.assign(src.begin() + static_cast<std::ptrdiff_t>(firstIdx),
		           src.begin() + static_cast<std::ptrdiff_t>(clampedEnd));
	}
	return XdmValue(std::move(out));
}

XdmValue fnRemove(const std::vector<XdmValue> &args, XPathContext &)
{
	const int64_t pos = requireSingleAtom(args[1]).asInteger();
	const auto &src = args[0].items();
	if (pos < 1 || static_cast<std::size_t>(pos) > src.size())
	{
		return args[0];
	}
	std::vector<XdmItem> out;
	out.reserve(src.size() - 1);
	const auto skipIdx = static_cast<std::size_t>(pos - 1);
	for (std::size_t i = 0; i < src.size(); ++i)
	{
		if (i != skipIdx)
		{
			out.push_back(src[i]);
		}
	}
	return XdmValue(std::move(out));
}

XdmValue fnInsertBefore(const std::vector<XdmValue> &args, XPathContext &)
{
	const int64_t pos = requireSingleAtom(args[1]).asInteger();
	const auto &target = args[0].items();
	const auto &inserts = args[2].items();
	if (inserts.empty())
	{
		return args[0];
	}
	std::size_t idx = 0;
	if (pos > 1)
	{
		idx = (static_cast<std::size_t>(pos - 1) >= target.size()) ? target.size() : static_cast<std::size_t>(pos - 1);
	}
	std::vector<XdmItem> out;
	out.reserve(target.size() + inserts.size());
	out.insert(out.end(), target.begin(), target.begin() + static_cast<std::ptrdiff_t>(idx));
	out.insert(out.end(), inserts.begin(), inserts.end());
	out.insert(out.end(), target.begin() + static_cast<std::ptrdiff_t>(idx), target.end());
	return XdmValue(std::move(out));
}

bool isValidXmlCodepoint(int64_t cp) noexcept
{
	return cp == 0x9 || cp == 0xA || cp == 0xD || (cp >= 0x20 && cp <= 0xD7FF) || (cp >= 0xE000 && cp <= 0xFFFD) ||
	       (cp >= 0x10000 && cp <= 0x10FFFF);
}

XdmValue fnCodepointsToString(const std::vector<XdmValue> &args, XPathContext &)
{
	auto atoms = args[0].atomize();
	std::string out;
	for (const auto &a : atoms)
	{
		if (!a.isIntegerDerived() && a.type() != AtomicType::UntypedAtomic)
		{
			throw lxml2::XPathTypeException("codepoints-to-string expects xs:integer*", "XPTY0004");
		}
		const BigInt bi = a.asBigInt();
		if (bi < BigInt(0) || bi > BigInt(0x10FFFF))
		{
			throw lxml2::XPathException("Invalid XML codepoint", "FOCH0001");
		}
		const int64_t cp = a.asInteger();
		if (!isValidXmlCodepoint(cp))
		{
			throw lxml2::XPathException("Invalid XML codepoint", "FOCH0001");
		}
		out += codepointToUtf8(static_cast<char32_t>(cp));
	}
	return XdmValue::fromString(std::move(out));
}

XdmValue fnStringToCodepoints(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		return {};
	}
	auto a = requireSingleAtom(args[0]);
	if (a.type() != AtomicType::String && a.type() != AtomicType::UntypedAtomic && a.type() != AtomicType::AnyURI &&
	    a.type() != AtomicType::NormalizedString && a.type() != AtomicType::Token &&
	    a.type() != AtomicType::Language)
	{
		throw lxml2::XPathTypeException("string-to-codepoints expects xs:string?", "XPTY0004");
	}
	const std::string s = a.asString();
	if (s.empty())
	{
		return {};
	}
	auto cps = utf8ToCodepoints(s);
	std::vector<XdmItem> out;
	out.reserve(cps.size());
	for (char32_t cp : cps)
	{
		out.emplace_back(XdmAtomicValue(static_cast<int64_t>(cp)));
	}
	return XdmValue(std::move(out));
}

XdmValue fnDistinctValues(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	XPathCollation col = resolveCollation(args, 1, ctx);
	auto atoms = args[0].atomize();
	std::vector<XdmItem> out;
	for (const auto &a : atoms)
	{
		bool seen = false;
		for (const auto &existing : out)
		{
			const auto &ea = existing.asAtomic();
			if (a.isStringLike() && ea.isStringLike() && col.kind() != XPathCollation::Kind::Codepoint)
			{
				if (col.compare(ea.asString(), a.asString()) == 0)
				{
					seen = true;
					break;
				}
			}
			else if (ea.sameKey(a))
			{
				seen = true;
				break;
			}
		}
		if (!seen)
		{
			out.emplace_back(a);
		}
	}
	return XdmValue(std::move(out));
}

XdmValue fnIndexOf(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	XPathCollation col = resolveCollation(args, 2, ctx);
	auto atoms = args[0].atomize();
	XdmAtomicValue target = requireSingleAtom(args[1]);
	std::vector<XdmItem> out;
	for (std::size_t i = 0; i < atoms.size(); ++i)
	{
		bool match = false;
		if (atoms[i].isStringLike() && target.isStringLike())
		{
			match = (col.compare(atoms[i].asString(), target.asString()) == 0);
		}
		else
		{
			match = atoms[i].sameKey(target);
		}
		if (match)
		{
			out.emplace_back(XdmAtomicValue(static_cast<int64_t>(i + 1)));
		}
	}
	return XdmValue(std::move(out));
}

bool deepEqualItems(const XdmItem &a, const XdmItem &b, const XPathCollation &col);

bool deepEqualValues(const XdmValue &a, const XdmValue &b, const XPathCollation &col)
{
	if (a.size() != b.size())
	{
		return false;
	}
	for (std::size_t i = 0; i < a.size(); ++i)
	{
		if (!deepEqualItems(a[i], b[i], col))
		{
			return false;
		}
	}
	return true;
}

bool deepEqualItems(const XdmItem &a, const XdmItem &b, const XPathCollation &col)
{
	if (a.isFunction() || b.isFunction())
	{
		throw lxml2::XPathTypeException("Cannot compare function items with fn:deep-equal", "FOTY0015");
	}
	if (a.isAtomic() && b.isAtomic())
	{
		if (a.asAtomic().isStringLike() && b.asAtomic().isStringLike())
		{
			return col.compare(a.asAtomic().asString(), b.asAtomic().asString()) == 0;
		}
		return a.asAtomic().sameKey(b.asAtomic());
	}
	if (a.isArray() && b.isArray())
	{
		const auto &aa = a.asArray()->members();
		const auto &ba = b.asArray()->members();
		if (aa.size() != ba.size())
		{
			return false;
		}
		for (std::size_t i = 0; i < aa.size(); ++i)
		{
			if (!deepEqualValues(aa[i], ba[i], col))
			{
				return false;
			}
		}
		return true;
	}
	if (a.isMap() && b.isMap())
	{
		const auto &ma = a.asMap();
		const auto &mb = b.asMap();
		if (ma->size() != mb->size())
		{
			return false;
		}
		for (const auto &[k, v] : ma->entries())
		{
			auto ov = mb->get(k);
			if (!ov.has_value() || !deepEqualValues(v, *ov, col))
			{
				return false;
			}
		}
		return true;
	}
	if (a.isNode() && b.isNode())
	{
		return a.asNode().kind == b.asNode().kind && a.asNode().nodeName() == b.asNode().nodeName() &&
		       a.asNode().stringValue() == b.asNode().stringValue();
	}
	return false;
}

XdmValue fnDeepEqual(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	XPathCollation col = resolveCollation(args, 2, ctx);
	return XdmValue::fromBoolean(deepEqualValues(args[0], args[1], col));
}

XdmValue fnData(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	const auto &ctxItem = ctx.contextItem();
	if (args.empty() && !ctxItem.has_value())
	{
		throw lxml2::XPathException("fn:data() requires a context item", "XPDY0002");
	}
	XdmValue v = args.empty() ? XdmValue(*ctxItem) : args[0];
	auto atoms = v.atomize();
	std::vector<XdmItem> out;
	out.reserve(atoms.size());
	for (auto &a : atoms)
	{
		out.emplace_back(std::move(a));
	}
	return XdmValue(std::move(out));
}

XdmValue fnExactlyOne(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].size() != 1)
	{
		throw lxml2::XPathTypeException("fn:exactly-one called with sequence of length != 1", "FORG0005");
	}
	return args[0];
}

XdmValue fnZeroOrOne(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].size() > 1)
	{
		throw lxml2::XPathTypeException("fn:zero-or-one called with sequence of length > 1", "FORG0003");
	}
	return args[0];
}

XdmValue fnOneOrMore(const std::vector<XdmValue> &args, XPathContext &)
{
	if (args[0].empty())
	{
		throw lxml2::XPathTypeException("fn:one-or-more called with empty sequence", "FORG0004");
	}
	return args[0];
}

XdmValue fnError(const std::vector<XdmValue> &args, XPathContext &)
{
	std::string code = "FOER0000";
	if (!args.empty() && !args[0].empty() && args[0][0].isAtomic() && args[0][0].asAtomic().type() == AtomicType::QName)
	{
		code = args[0][0].asAtomic().asQName().local;
	}
	std::string msg = args.size() > 1 ? args[1].stringValue() : "XPath fn:error() raised";
	throw lxml2::XPathException(msg, code);
}

// --- Higher-Order Functions ---

XdmValue fnForEach(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	auto fn = requireFunction(args[1]);
	XdmValue out;
	for (const auto &item : args[0].items())
	{
		out.append(fn->call({XdmValue(item)}, ctx));
	}
	return out;
}

XdmValue fnFilter(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	auto fn = requireFunction(args[1]);
	XdmValue out;
	for (const auto &item : args[0].items())
	{
		if (fn->call({XdmValue(item)}, ctx).effectiveBooleanValue())
		{
			out.append(item);
		}
	}
	return out;
}

XdmValue fnFoldLeft(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	auto fn = requireFunction(args[2]);
	XdmValue acc = args[1];
	for (const auto &item : args[0].items())
	{
		acc = fn->call({acc, XdmValue(item)}, ctx);
	}
	return acc;
}

XdmValue fnFoldRight(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	auto fn = requireFunction(args[2]);
	XdmValue acc = args[1];
	const auto &items = args[0].items();
	for (auto it = items.rbegin(); it != items.rend(); ++it)
	{
		acc = fn->call({XdmValue(*it), acc}, ctx);
	}
	return acc;
}

XdmValue fnForEachPair(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	auto fn = requireFunction(args[2]);
	std::size_t n = std::min(args[0].size(), args[1].size());
	XdmValue out;
	for (std::size_t i = 0; i < n; ++i)
	{
		out.append(fn->call({XdmValue(args[0][i]), XdmValue(args[1][i])}, ctx));
	}
	return out;
}

XdmValue fnApply(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	auto fn = requireFunction(args[0]);
	auto arr = requireArray(args[1]);
	return fn->call(arr->members(), ctx);
}

XdmValue fnSort(const std::vector<XdmValue> &args, XPathContext &ctx)
{
	XPathCollation col = (args.size() > 1 && !args[1].empty()) ? XPathCollation::fromUri(requireSingleString(args[1]))
	                                                           : XPathCollation::fromUri(ctx.defaultCollation());
	std::shared_ptr<const XdmFunction> keyFn = (args.size() > 2) ? requireFunction(args[2]) : nullptr;

	struct SortEntry
	{
		XdmItem item;
		std::vector<XdmAtomicValue> key;
	};
	std::vector<SortEntry> entries;
	entries.reserve(args[0].size());
	for (const auto &it : args[0].items())
	{
		XdmValue kv = keyFn ? keyFn->call({XdmValue(it)}, ctx) : XdmValue(it);
		entries.push_back({it, kv.atomize()});
	}
	std::stable_sort(entries.begin(), entries.end(),
	                 [&col](const SortEntry &a, const SortEntry &b) { return compareSortKeys(a.key, b.key, col) < 0; });
	std::vector<XdmItem> out;
	out.reserve(entries.size());
	for (auto &e : entries)
	{
		out.push_back(std::move(e.item));
	}
	return XdmValue(std::move(out));
}

} // namespace

std::shared_ptr<const XdmFunction> findBuiltinFunction(std::string_view name, std::size_t arity)
{
	if (name.size() > 3 && name.substr(0, 3) == "fn:")
	{
		name = name.substr(3);
	}

	if (name == "concat" && arity >= 2)
	{
		return std::make_shared<XdmFunction>(std::string(name), arity, fnConcat);
	}

	// xs:* constructors (all arity-1)
	if (arity == 1 && name.size() > 3 && name.substr(0, 3) == "xs:")
	{
		std::string typeStr(name);
		return std::make_shared<XdmFunction>(
		    typeStr, 1,
		    [typeStr](const std::vector<XdmValue> &args, XPathContext &ctx) -> XdmValue
		    {
			    if (args[0].empty())
			    {
				    return {};
			    }
			    return XdmValue(XdmItem(castAtomic(requireSingleAtom(args[0]), typeStr, &ctx.namespaces())));
		    });
	}

	struct Entry
	{
		std::string_view name;
		std::size_t arity;
		BuiltinImpl fn;
	};

	static const Entry table[] = {{"position", 0, fnPosition},
	                              {"last", 0, fnLast},
	                              {"name", 0, fnName},
	                              {"name", 1, fnName},
	                              {"local-name", 0, fnLocalName},
	                              {"local-name", 1, fnLocalName},
	                              {"namespace-uri", 0, fnNamespaceUri},
	                              {"namespace-uri", 1, fnNamespaceUri},
	                              {"root", 0, fnRoot},
	                              {"root", 1, fnRoot},
	                              {"has-children", 0, fnHasChildren},
	                              {"has-children", 1, fnHasChildren},
	                              {"generate-id", 0, fnGenerateId},
	                              {"generate-id", 1, fnGenerateId},
	                              {"QName", 2, fnQName},
	                              {"local-name-from-QName", 1, fnLocalNameFromQName},
	                              {"namespace-uri-from-QName", 1, fnNamespaceUriFromQName},
	                              {"prefix-from-QName", 1, fnPrefixFromQName},
	                              {"true", 0, fnTrue},
	                              {"false", 0, fnFalse},
	                              {"not", 1, fnNot},
	                              {"boolean", 1, fnBoolean},
	                              {"string", 0, fnString},
	                              {"string", 1, fnString},
	                              {"string-join", 1, fnStringJoin},
	                              {"string-join", 2, fnStringJoin},
	                              {"normalize-space", 0, fnNormalizeSpace},
	                              {"normalize-space", 1, fnNormalizeSpace},
	                              {"normalize-unicode", 1, fnNormalizeUnicode},
	                              {"normalize-unicode", 2, fnNormalizeUnicode},
	                              {"upper-case", 1, fnUpperCase},
	                              {"lower-case", 1, fnLowerCase},
	                              {"string-length", 0, fnStringLength},
	                              {"string-length", 1, fnStringLength},
	                              {"substring", 2, fnSubstring},
	                              {"substring", 3, fnSubstring},
	                              {"compare", 2, fnCompare},
	                              {"compare", 3, fnCompare},
	                              {"contains", 2, fnContains},
	                              {"contains", 3, fnContains},
	                              {"starts-with", 2, fnStartsWith},
	                              {"starts-with", 3, fnStartsWith},
	                              {"ends-with", 2, fnEndsWith},
	                              {"ends-with", 3, fnEndsWith},
	                              {"substring-before", 2, fnSubstringBefore},
	                              {"substring-before", 3, fnSubstringBefore},
	                              {"substring-after", 2, fnSubstringAfter},
	                              {"substring-after", 3, fnSubstringAfter},
	                              {"translate", 3, fnTranslate},
	                              {"matches", 2, fnMatches},
	                              {"matches", 3, fnMatches},
	                              {"replace", 3, fnReplace},
	                              {"replace", 4, fnReplace},
	                              {"tokenize", 1, fnTokenize},
	                              {"tokenize", 2, fnTokenize},
	                              {"tokenize", 3, fnTokenize},
	                              {"parse-json", 1, fnParseJson},
	                              {"parse-json", 2, fnParseJson},
	                              {"xml-to-json", 1, fnXmlToJson},
	                              {"xml-to-json", 2, fnXmlToJson},
	                              {"number", 0, fnNumber},
	                              {"number", 1, fnNumber},
	                              {"abs", 1, fnAbs},
	                              {"ceiling", 1, fnCeiling},
	                              {"floor", 1, fnFloor},
	                              {"round", 1, fnRound},
	                              {"round", 2, fnRound},
	                              {"round-half-to-even", 1, fnRoundHalfToEven},
	                              {"round-half-to-even", 2, fnRoundHalfToEven},
	                              {"count", 1, fnCount},
	                              {"sum", 1, fnSum},
	                              {"sum", 2, fnSum},
	                              {"avg", 1, fnAvg},
	                              {"min", 1, fnMin},
	                              {"min", 2, fnMin},
	                              {"max", 1, fnMax},
	                              {"max", 2, fnMax},
	                              {"math:pi", 0, mathPi},
	                              {"math:exp", 1, mathExp},
	                              {"math:exp10", 1, mathExp10},
	                              {"math:log", 1, mathLog},
	                              {"math:log10", 1, mathLog10},
	                              {"math:sqrt", 1, mathSqrt},
	                              {"math:sin", 1, mathSin},
	                              {"math:cos", 1, mathCos},
	                              {"math:tan", 1, mathTan},
	                              {"math:asin", 1, mathAsin},
	                              {"math:acos", 1, mathAcos},
	                              {"math:atan", 1, mathAtan},
	                              {"math:pow", 2, mathPow},
	                              {"math:atan2", 2, mathAtan2},
	                              {"empty", 1, fnEmpty},
	                              {"exists", 1, fnExists},
	                              {"head", 1, fnHead},
	                              {"tail", 1, fnTail},
	                              {"reverse", 1, fnReverse},
	                              {"subsequence", 2, fnSubsequence},
	                              {"subsequence", 3, fnSubsequence},
	                              {"remove", 2, fnRemove},
	                              {"insert-before", 3, fnInsertBefore},
	                              {"codepoints-to-string", 1, fnCodepointsToString},
	                              {"string-to-codepoints", 1, fnStringToCodepoints},
	                              {"distinct-values", 1, fnDistinctValues},
	                              {"distinct-values", 2, fnDistinctValues},
	                              {"index-of", 2, fnIndexOf},
	                              {"index-of", 3, fnIndexOf},
	                              {"deep-equal", 2, fnDeepEqual},
	                              {"deep-equal", 3, fnDeepEqual},
	                              {"sort", 1, fnSort},
	                              {"sort", 2, fnSort},
	                              {"sort", 3, fnSort},
	                              {"data", 0, fnData},
	                              {"data", 1, fnData},
	                              {"exactly-one", 1, fnExactlyOne},
	                              {"zero-or-one", 1, fnZeroOrOne},
	                              {"one-or-more", 1, fnOneOrMore},
	                              {"error", 0, fnError},
	                              {"error", 1, fnError},
	                              {"error", 2, fnError},
	                              {"for-each", 2, fnForEach},
	                              {"filter", 2, fnFilter},
	                              {"fold-left", 3, fnFoldLeft},
	                              {"fold-right", 3, fnFoldRight},
	                              {"for-each-pair", 3, fnForEachPair},
	                              {"apply", 2, fnApply},
	                              {"map:merge", 1, mapMerge},
	                              {"map:merge", 2, mapMerge},
	                              {"map:size", 1, mapSize},
	                              {"map:keys", 1, mapKeys},
	                              {"map:contains", 2, mapContains},
	                              {"map:get", 2, mapGet},
	                              {"map:put", 3, mapPut},
	                              {"map:entry", 2, mapEntry},
	                              {"map:remove", 2, mapRemove},
	                              {"map:for-each", 2, mapForEach},
	                              {"map:find", 2, mapFind},
	                              {"array:size", 1, arraySize},
	                              {"array:get", 2, arrayGet},
	                              {"array:put", 3, arrayPut},
	                              {"array:append", 2, arrayAppend},
	                              {"array:subarray", 2, arraySubarray},
	                              {"array:subarray", 3, arraySubarray},
	                              {"array:remove", 2, arrayRemove},
	                              {"array:insert-before", 3, arrayInsertBefore},
	                              {"array:head", 1, arrayHead},
	                              {"array:tail", 1, arrayTail},
	                              {"array:reverse", 1, arrayReverse},
	                              {"array:join", 1, arrayJoin},
	                              {"array:flatten", 1, arrayFlatten},
	                              {"array:filter", 2, arrayFilter},
	                              {"array:fold-left", 3, arrayFoldLeft},
	                              {"array:fold-right", 3, arrayFoldRight},
	                              {"array:for-each", 2, arrayForEach},
	                              {"array:for-each-pair", 3, arrayForEachPair},
	                              {"array:sort", 1, arraySort},
	                              {"array:sort", 2, arraySort},
	                              {"array:sort", 3, arraySort}};

	for (const auto &e : table)
	{
		if (e.name == name && e.arity == arity)
		{
			return std::make_shared<XdmFunction>(std::string(name), arity, e.fn);
		}
	}
	return nullptr;
}

} // namespace lxml2::xpath

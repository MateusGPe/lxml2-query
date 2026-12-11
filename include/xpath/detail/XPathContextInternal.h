#pragma once

#include "xpath/XPathContext.h"
#include "Helpers.h"

namespace lxml2::xpath::detail
{

struct EvalGuard : lxml2::EvalDepthGuard
{
	explicit EvalGuard(XPathContext &ctx)
	    : lxml2::EvalDepthGuard(ctx.evalDepth(), XPathContext::MAX_EVAL_DEPTH,
	                            "Maximum XPath evaluation depth exceeded", "FOER0000")
	{
		ctx.chargeOp();
	}
};

struct FocusGuard
{
	XPathContext &ctx;
	std::optional<XdmItem> prevItem;
	std::size_t prevPos;
	std::size_t prevSize;

	FocusGuard(XPathContext &c, XdmItem item, std::size_t pos, std::size_t sz) noexcept
	    : ctx(c), prevItem(c.contextItem()), prevPos(c.position()), prevSize(c.size())
	{
		ctx.setFocus(std::move(item), pos, sz);
	}

	~FocusGuard() noexcept { ctx.setFocus(std::move(prevItem), prevPos, prevSize); }

	FocusGuard(const FocusGuard &) = delete;
	FocusGuard &operator=(const FocusGuard &) = delete;
};

} // namespace lxml2::xpath::detail

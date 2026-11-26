#pragma once

#include "xpath/XPathContext.h"
#include "Helpers.h"

namespace lxml2::xpath::detail
{

struct EvalGuard : lxml2::EvalDepthGuard
{
    explicit EvalGuard(XPathContext &ctx)
        : lxml2::EvalDepthGuard(ctx.evalDepth(), XPathContext::MAX_EVAL_DEPTH, "Maximum XPath evaluation depth exceeded", "FOER0000")
    {
        ctx.chargeOp();
    }
};

} // namespace lxml2::xpath::detail

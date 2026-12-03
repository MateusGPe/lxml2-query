#include "xpath/XPathContext.h"
#include "xpath/XPathAst.h"
#include "xpath/XPathFunctions.h"
#include "Helpers.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace lxml2::xpath
{

namespace
{
std::string makeFuncKey(std::string_view name, std::size_t arity)
{
    return std::string(name) + "#" + std::to_string(arity);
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
        lxq::NativeNodePtr nsTarget = contextNode.node;
        if (contextNode.kind == NodeHandle::Kind::Document && nsTarget != nullptr)
        {
            nsTarget = lxq::dom::docRoot(reinterpret_cast<lxq::NativeDocPtr>(nsTarget));
        }
#ifdef LXQ_BACKEND_LIBXML2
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
#endif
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

XPathContext XPathContext::withoutFocus() const
{
    XPathContext copy = *this;
    copy.contextItem_ = std::nullopt;
    copy.position_ = 1;
    copy.size_ = 1;
    return copy;
}

XPathContext XPathContext::withEnv(std::shared_ptr<const XPathEnv> env) const
{
    XPathContext copy = *this;
    copy.env_ = std::move(env);
    return copy;
}

void XPathContext::setDefaultCollation(std::string uri)
{
    (void)XPathCollation::fromUri(uri);
    defaultCollation_ = std::move(uri);
}

void XPathContext::chargeOp()
{
    if (++(*opCount_) > MAX_OPS)
    {
        throw lxml2::XPathException("XPath operation limit exceeded", "FOER0000");
    }
}


} // namespace lxml2::xpath

#pragma once

#include "Platform.h"
#include "Exceptions.h"
#include "xpath/XPathCollation.h"
#include "xpath/XPathTypes.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace lxml2::xpath
{

/**
 * Immutable lexical environment frame for variables (let, for, closures).
 * Forms a strict DAG via shared_ptr<const XPathEnv> so reference cycles are impossible.
 */
class LXQ_API XPathEnv
{
public:
    XPathEnv() = default;
    XPathEnv(std::shared_ptr<const XPathEnv> parent, std::string name, XdmValue value)
        : parent_(std::move(parent)), name_(std::move(name)), value_(std::move(value)) {}

    [[nodiscard]] std::shared_ptr<const XPathEnv> extend(std::string name, XdmValue value) const
    {
        return std::make_shared<const XPathEnv>(
            std::make_shared<const XPathEnv>(*this), std::move(name), std::move(value));
    }

    [[nodiscard]] std::optional<XdmValue> lookup(std::string_view name) const
    {
        for (const XPathEnv *cur = this; cur != nullptr; cur = cur->parent_.get())
        {
            if (!cur->name_.empty() && cur->name_ == name)
            {
                return cur->value_;
            }
        }
        return std::nullopt;
    }

private:
    std::shared_ptr<const XPathEnv> parent_;
    std::string name_;
    XdmValue value_;
};

class LXQ_API XPathContext
{
public:
    static constexpr std::size_t MAX_EVAL_DEPTH = 256;
    static constexpr std::size_t MAX_OPS = 1000000;

    XPathContext();
    explicit XPathContext(NodeHandle contextNode);

    void setVariable(std::string name, XdmValue value);
    [[nodiscard]] std::optional<XdmValue> getVariable(std::string_view name) const;

    void setNamespace(std::string prefix, std::string uri);
    [[nodiscard]] const std::unordered_map<std::string, std::string> &namespaces() const noexcept
    {
        return namespaces_;
    }

    void registerFunction(std::string name, std::size_t arity, XdmFunction::Callable fn);
    [[nodiscard]] std::shared_ptr<const XdmFunction> findFunction(std::string_view name, std::size_t arity) const;

    [[nodiscard]] const std::optional<XdmItem> &contextItem() const noexcept { return contextItem_; }
    [[nodiscard]] std::size_t position() const noexcept { return position_; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }

    [[nodiscard]] XPathContext withFocus(XdmItem item, std::size_t pos, std::size_t sz) const;
    [[nodiscard]] XPathContext withoutFocus() const;
    [[nodiscard]] XPathContext withEnv(std::shared_ptr<const XPathEnv> env) const;
    [[nodiscard]] std::shared_ptr<const XPathEnv> currentEnv() const noexcept { return env_; }

    void setDefaultCollation(std::string uri);
    [[nodiscard]] std::string_view defaultCollation() const noexcept { return defaultCollation_; }

    void chargeOp();
    [[nodiscard]] std::size_t &evalDepth() noexcept { return *evalDepth_; }

private:
    std::optional<XdmItem> contextItem_;
    std::size_t position_{1};
    std::size_t size_{1};
    std::shared_ptr<const XPathEnv> env_;
    std::unordered_map<std::string, std::string> namespaces_;
    std::unordered_map<std::string, std::shared_ptr<const XdmFunction>> functions_;
    std::string defaultCollation_{XPathCollation::CODEPOINT_URI};
    std::shared_ptr<std::size_t> opCount_;
    std::shared_ptr<std::size_t> evalDepth_;
};

} // namespace lxml2::xpath

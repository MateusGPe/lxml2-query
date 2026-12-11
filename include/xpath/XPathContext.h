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
	    : parent_(std::move(parent)), name_(std::move(name)), value_(std::move(value))
	{
	}

	[[nodiscard]] std::shared_ptr<const XPathEnv> extend(std::string name, XdmValue value) const
	{
		return std::make_shared<const XPathEnv>(std::make_shared<const XPathEnv>(*this), std::move(name),
		                                        std::move(value));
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
		return config_->namespaces;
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
	[[nodiscard]] std::string_view defaultCollation() const noexcept { return config_->defaultCollation; }

	void chargeOp();
	[[nodiscard]] std::size_t &evalDepth() noexcept { return counters_->evalDepth; }

	struct SharedConfig
	{
		std::unordered_map<std::string, std::string> namespaces;
		std::unordered_map<std::string, std::shared_ptr<const XdmFunction>> functions;
		std::string defaultCollation{XPathCollation::CODEPOINT_URI};
	};

	struct ExecutionCounters
	{
		std::size_t opCount{0};
		std::size_t evalDepth{0};
	};

	void setFocus(std::optional<XdmItem> item, std::size_t pos, std::size_t sz) noexcept
	{
		contextItem_ = std::move(item);
		position_ = pos;
		size_ = sz;
	}

private:
	void ensureUniqueConfig();

	std::optional<XdmItem> contextItem_;
	std::size_t position_{1};
	std::size_t size_{1};
	std::shared_ptr<const XPathEnv> env_;
	std::shared_ptr<SharedConfig> config_;
	std::shared_ptr<ExecutionCounters> counters_;
};

} // namespace lxml2::xpath

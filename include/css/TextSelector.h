#pragma once

#include "Selector.h"
#include "../Exceptions.h"
#ifdef LXQ_CSS_USE_RE2
#include <memory>
namespace re2
{
class RE2;
}
#else
#include <regex>
#include <optional>
#endif
#include <string_view>

class LXQ_API TextSelector : public Selector
{
public:
    enum class Operator
    {
        OwnContains,
        Contains,
        Matches,
        MatchesOwn,
    };

    TextSelector() = delete;
    TextSelector(Operator _operator, std::string_view value);
#ifdef LXQ_CSS_USE_RE2
    ~TextSelector() override;
#else
    ~TextSelector() override = default;
#endif

	using Selector::matches;
	[[nodiscard]] bool matches(lxq::NativeNodePtr node) const override;
	[[nodiscard]] std::string toString() const override;

	[[nodiscard]] const std::string &getValue() const noexcept { return value_; }
	[[nodiscard]] Operator getOperator() const noexcept { return operator_; }

private:
    std::string value_;
    Operator operator_;
#ifdef LXQ_CSS_USE_RE2
    std::unique_ptr<re2::RE2> regex_;
#else
    std::optional<std::regex> regex_;
#endif
};

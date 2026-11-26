#pragma once

#include "Selector.h"
#include "../Exceptions.h"
#include <regex>
#include <optional>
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
    ~TextSelector() override = default;

    [[nodiscard]] bool matches(xmlNodePtr node) const override;
    [[nodiscard]] std::string toString() const override;

    [[nodiscard]] const std::string &getValue() const noexcept { return value_; }
    [[nodiscard]] Operator getOperator() const noexcept { return operator_; }

private:
    std::string value_;
    Operator operator_;
    std::optional<std::regex> regex_;
};
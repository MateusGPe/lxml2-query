#pragma once

#include "Selector.h"
#include "../Helpers.h"
#include "../Exceptions.h"
#include <regex>
#include <optional>
#include <string_view>

class LXQ_API AttributeSelector : public Selector
{
public:
    enum class Operator
    {
        Exists,
        Equals,
        Includes,
        DashMatch,
        Prefix,
        Suffix,
        SubString,
        Regex
    };

    AttributeSelector() = delete;
    AttributeSelector(Operator _operator, std::string_view key, std::string_view value, bool sensitive);
    AttributeSelector(Operator _operator, std::string_view key, std::string_view value, bool sensitive, NsMode nsMode, std::string_view nsPrefix = "");
    [[nodiscard]] bool matches(xmlNodePtr node) const override;
    ~AttributeSelector() override = default;

    [[nodiscard]] std::string toString() const override;

    [[nodiscard]] const std::string &getKey() const noexcept { return key_; }
    [[nodiscard]] const std::string &getValue() const noexcept { return value_; }
    [[nodiscard]] Operator getOperator() const noexcept { return operator_; }
    [[nodiscard]] bool isCaseInsensitive() const noexcept { return icase_; }
    [[nodiscard]] NsMode getNsMode() const noexcept { return nsMode_; }
    [[nodiscard]] const std::string &getNsPrefix() const noexcept { return nsPrefix_; }

private:
    std::string key_;
    std::string value_;
    Operator operator_;
    bool icase_;
    NsMode nsMode_{NsMode::None};
    std::string nsPrefix_;
    std::optional<std::regex> regex_;
};

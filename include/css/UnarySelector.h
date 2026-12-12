#pragma once

#include "Selector.h"
#include <vector>

class LXQ_API UnarySelector : public Selector
{
public:
    enum class Operator
    {
        Not,
        HasDescendant,
        HasChild,
        HasRelative,
        Is,
        Where,
    };

    struct HasBranch
    {
        char combinator{' '};
        SelectorPtr selector;
        std::string display;
    };

    UnarySelector() = delete;
    UnarySelector(Operator _operator, SelectorPtr selector) : selector_(selector), operator_(_operator) {}
    explicit UnarySelector(std::vector<HasBranch> branches)
        : operator_(Operator::HasRelative), branches_(std::move(branches)) {}
    ~UnarySelector() override = default;
    bool matches(lxq::NativeNodePtr node) const override;
    bool matches(lxq::NativeNodePtr node, lxq::NativeNodePtr scope) const override;
    std::string toString() const override;

private:
    SelectorPtr selector_;
    Operator operator_;
    std::vector<HasBranch> branches_;
};

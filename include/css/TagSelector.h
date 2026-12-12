#pragma once

#include "Selector.h"
#include <vector>

class LXQ_API TagSelector : public Selector
{
public:
    enum class Operator
    {
        Empty,
        Root,
        Link,
        Lang,
        OnlyChild,
        NthChild,
        Tag,
        Enabled,
        Disabled,
        Checked,
        Scope,
        Dir,
        Required,
        Optional,
        ReadOnly,
        ReadWrite,
        PlaceholderShown,
        Default,
        Indeterminate,
        Blank,
        Open,
        Closed,
        Heading,
    };

    TagSelector() = delete;
    TagSelector(Operator _operator) : operator_(_operator), oftype_(false), a_(0), b_(0), last_(false), refvalue_("") {}
    TagSelector(Operator _operator, std::string_view refval) : operator_(_operator), oftype_(false), a_(0), b_(0), last_(false), refvalue_(refval) {}
    TagSelector(Operator _operator, std::vector<std::string> langRanges)
        : operator_(_operator), oftype_(false), a_(0), b_(0), last_(false), langRanges_(std::move(langRanges)) {}
    TagSelector(Operator _operator, std::vector<int> headingLevels)
        : operator_(_operator), oftype_(false), a_(0), b_(0), last_(false), headingLevels_(std::move(headingLevels)) {}
	explicit TagSelector(bool oftype)
	    : operator_(Operator::OnlyChild), oftype_(oftype), a_(0), b_(0), last_(false), refvalue_("")
	{
	}
	TagSelector(int a, int b, bool last, bool oftype, SelectorPtr filterSelector = nullptr)
	    : operator_(Operator::NthChild), oftype_(oftype), a_(a), b_(b), last_(last), refvalue_(""),
	      filterSelector_(std::move(filterSelector))
	{
	}
	TagSelector(const char *tagname) : TagSelector(std::string_view(tagname ? tagname : "")) {}
	TagSelector(std::string_view tagname)
	    : operator_(Operator::Tag), oftype_(false), a_(0), b_(0), last_(false), refvalue_(tagname)
	{
	}
	TagSelector(std::string_view tagname, NsMode nsMode, std::string_view nsPrefix = "")
	    : operator_(Operator::Tag), oftype_(false), a_(0), b_(0), last_(false), refvalue_(tagname), nsMode_(nsMode),
	      nsPrefix_(nsPrefix)
	{
	}
	~TagSelector() override = default;
	bool matches(lxq::NativeNodePtr node) const override;
	bool matches(lxq::NativeNodePtr node, lxq::NativeNodePtr scope) const override;

	std::string toString() const override;

private:
    Operator operator_;

    bool oftype_;
    int a_;
    int b_;
    bool last_;

    std::string refvalue_;
    NsMode nsMode_{NsMode::Any};
    std::string nsPrefix_;
    SelectorPtr filterSelector_;
    std::vector<std::string> langRanges_;
    std::vector<int> headingLevels_;
};

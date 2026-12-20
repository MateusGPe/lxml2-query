#pragma once

#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    class MockSelector : public Selector
    {
    public:
        MockSelector(bool match) : match_(match) {}
	    using Selector::matches;
	    bool matches(lxq::NativeNodePtr /*node*/) const override { return match_; }
	    std::string toString() const override { return match_ ? "MockTrue" : "MockFalse"; }

	private:
	    bool match_;
    };

    class MockName : public Selector
    {
    public:
        MockName(const std::string &match) : match_(match) {}
	    using Selector::matches;
	    bool matches(lxq::NativeNodePtr node) const override
	    {
		    const std::string_view name = lxq::dom::localName(node);
		    bool result = (name == match_);
		    GTEST_LOG_(INFO) << "node->name: " << name << " == " << match_ << " = " << std::boolalpha << result;
		    return result;
	    }
	    std::string toString() const override { return match_; }

	private:
	    std::string match_;
    };

    class MockAlphaSelector : public Selector
    {
    public:
        MockAlphaSelector(bool match) : match_(match) {}
	    using Selector::matches;
	    bool matches(lxq::NativeNodePtr /*node*/) const override { return match_; }
	    std::string toString() const override { return match_ ? "alpha" : "beta"; }

	private:
	    bool match_;
    };

} // namespace lxml2query

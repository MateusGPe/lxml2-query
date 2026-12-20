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

    TEST(UnarySelectorTest, Not_Match)
    {
        auto selector = std::make_shared<MockSelector>(false);
        UnarySelector unarySelector(UnarySelector::Operator::Not, selector);
        lxq::NativeNodePtr node = createNode("<div>Test</div>");
        EXPECT_TRUE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, Not_NoMatch)
    {
        auto selector = std::make_shared<MockSelector>(true);
        UnarySelector unarySelector(UnarySelector::Operator::Not, selector);
        lxq::NativeNodePtr node = createNode("<div>Test</div>");
        EXPECT_FALSE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, HasDescendant_Match)
    {
        auto selector = std::make_shared<MockSelector>(true);
        lxq::NativeNodePtr node = createNode("<div><span>Test</span></div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasDescendant, selector);
        EXPECT_TRUE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, HasDescendant_NoMatch)
    {
        auto selector = std::make_shared<MockSelector>(false);
        lxq::NativeNodePtr node = createNode("<div><span>Test</span></div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasDescendant, selector);
        EXPECT_FALSE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, HasDescendant_NestedMatch)
    {
        auto selector = std::make_shared<MockSelector>(true);
        lxq::NativeNodePtr node = createNode("<div><span><p>Test</p></span></div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasDescendant, selector);
        EXPECT_TRUE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, HasChild_Match)
    {
        auto selector = std::make_shared<MockSelector>(true);
        lxq::NativeNodePtr node = createNode("<div><span>Test</span></div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasChild, selector);
        EXPECT_TRUE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, HasChild_NoMatch)
    {
        auto selector = std::make_shared<MockSelector>(false);
        lxq::NativeNodePtr node = createNode("<div><span>Test</span></div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasChild, selector);
        EXPECT_FALSE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, HasChild_NestedNoMatch)
    {
        auto selector = std::make_shared<MockSelector>(true);
        lxq::NativeNodePtr node = createNode("<div>Test</div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasChild, selector);
        EXPECT_FALSE(unarySelector.matches(node));
        freeNode(node);
    }

    TEST(UnarySelectorTest, ToString_Not)
    {
        auto selector = std::make_shared<MockSelector>(true);
        UnarySelector unarySelector(UnarySelector::Operator::Not, selector);
        EXPECT_EQ(unarySelector.toString(), ":not(MockTrue)");
    }

    TEST(UnarySelectorTest, ToString_HasDescendant)
    {
        auto selector = std::make_shared<MockSelector>(true);
        UnarySelector unarySelector(UnarySelector::Operator::HasDescendant, selector);
        EXPECT_EQ(unarySelector.toString(), ":has(MockTrue)");
    }

    TEST(UnarySelectorTest, ToString_HasChild)
    {
        auto selector = std::make_shared<MockSelector>(true);
        UnarySelector unarySelector(UnarySelector::Operator::HasChild, selector);
        EXPECT_EQ(unarySelector.toString(), ":has-child(MockTrue)");
    }

    TEST(UnarySelectorTest, HasDescendant_NonElementNode)
    {
        auto selector = std::make_shared<MockSelector>(true);
        lxq::NativeNodePtr node = createNode("<div>Text</div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasDescendant, selector);

        lxq::NativeNodePtr textNode = lxq::dom::firstChild(node);
        EXPECT_FALSE(unarySelector.matches(textNode));
        freeNode(node);
    }

    TEST(UnarySelectorTest, HasChild_NonElementNode)
    {
        auto selector = std::make_shared<MockSelector>(true);
        lxq::NativeNodePtr node = createNode("<div>Text</div>");
        UnarySelector unarySelector(UnarySelector::Operator::HasChild, selector);

        lxq::NativeNodePtr textNode = lxq::dom::firstChild(node);
        EXPECT_FALSE(unarySelector.matches(textNode));
        freeNode(node);
    }

    TEST(UnarySelectorTest, IsWhereHasRelativeAndNullSelectorEdgeCases)
    {
        lxq::NativeNodePtr doc = createNode("<div><a id='a'>txt<!--c--></a><b id='b'><span>x</span></b></div>");
        ASSERT_NE(doc, nullptr);
        lxq::NativeNodePtr a = lxq::dom::firstChild(doc);
        ASSERT_NE(a, nullptr);

        UnarySelector nullNot(UnarySelector::Operator::Not, nullptr);
        UnarySelector nullIs(UnarySelector::Operator::Is, nullptr);
        UnarySelector nullWhere(UnarySelector::Operator::Where, nullptr);
        UnarySelector nullHas(UnarySelector::Operator::HasDescendant, nullptr);
        UnarySelector nullHasChild(UnarySelector::Operator::HasChild, nullptr);
        EXPECT_FALSE(nullNot.matches(a));
        EXPECT_FALSE(nullIs.matches(a));
        EXPECT_FALSE(nullWhere.matches(a));
        EXPECT_FALSE(nullHas.matches(a));
        EXPECT_FALSE(nullHasChild.matches(a));
        EXPECT_EQ(nullIs.toString(), ":is()");
        EXPECT_EQ(nullWhere.toString(), ":where()");
        EXPECT_EQ(nullHasChild.toString(), ":has-child()");

        // :has with empty selector branch, following sibling (+ / ~), and descendant
        auto spanSel = SelectorParser::Create("span");
        std::vector<UnarySelector::HasBranch> branches;
        branches.push_back({' ', nullptr, ""});
        branches.push_back({'+', spanSel, "+ span"});
        branches.push_back({' ', spanSel, "span"});
        UnarySelector hasRel(std::move(branches));
        EXPECT_EQ(hasRel.toString(), ":has(, + span, span)");
        EXPECT_TRUE(hasRel.matches(a)); // matches b > span via '+' following branch

        // Descendant-only HasRelative on element with no children vs with matching child
        std::vector<UnarySelector::HasBranch> descBranches;
        descBranches.push_back({' ', spanSel, "span"});
        UnarySelector hasRelDesc(std::move(descBranches));
        EXPECT_FALSE(hasRelDesc.matches(a));
        EXPECT_TRUE(hasRelDesc.matches(doc));

        // HasChild skips non-element children (text/comment)
        UnarySelector hasChildSpan(UnarySelector::Operator::HasChild, spanSel);
        EXPECT_FALSE(hasChildSpan.matches(a));

        // Null-node & null-operand safety guards
        EXPECT_FALSE(hasRel.matches(nullptr));
        EXPECT_FALSE(hasChildSpan.matches(nullptr));
        UnarySelector notNull(UnarySelector::Operator::Not, nullptr);
        EXPECT_FALSE(notNull.matches(a));
        UnarySelector hasDescNull(UnarySelector::Operator::HasDescendant, nullptr);
        EXPECT_FALSE(hasDescNull.matches(a));
        UnarySelector hasChildNull(UnarySelector::Operator::HasChild, nullptr);
        EXPECT_FALSE(hasChildNull.matches(a));

        freeNode(doc);
    }
    } // namespace lxml2query

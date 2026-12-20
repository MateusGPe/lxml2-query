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

    TEST(SelectorTest, Filter_AllMatch)
    {
        Selector::NodeSet nodes;
        lxq::NativeNodePtr node1 = createNode("<div>Test1</div>");
        lxq::NativeNodePtr node2 = createNode("<span>Test2</span>");
        nodes.insert(node1);
        nodes.insert(node2);

        MockSelector selector(true);
        Selector::NodeSet result = selector.Filter(nodes);

        EXPECT_EQ(result.size(), 2);
        EXPECT_EQ(result.count(node1), 1);
        EXPECT_EQ(result.count(node2), 1);

        freeNode(node1);
        freeNode(node2);
    }

    TEST(SelectorTest, Filter_NoMatch)
    {
        Selector::NodeSet nodes;
        lxq::NativeNodePtr node1 = createNode("<div>Test1</div>");
        lxq::NativeNodePtr node2 = createNode("<span>Test2</span>");
        nodes.insert(node1);
        nodes.insert(node2);

        MockSelector selector(false);
        Selector::NodeSet result = selector.Filter(nodes);

        EXPECT_TRUE(result.empty());

        freeNode(node1);
        freeNode(node2);
    }

    TEST(SelectorTest, Filter_PartialMatch)
    {
        Selector::NodeSet nodes;
        lxq::NativeNodePtr node1 = createNode("<div>Test1</div>");
        lxq::NativeNodePtr node2 = createNode("<span>Test2</span>");
        nodes.insert(node1);
        nodes.insert(node2);

        class PartialMockSelector : public Selector
        {
        public:
		    using Selector::matches;
		    bool matches(lxq::NativeNodePtr node) const override { return lxq::dom::localName(node) == "div"; }
		    std::string toString() const override { return "PartialMock"; }
	    };

	    PartialMockSelector selector;
	    Selector::NodeSet result = selector.Filter(nodes);

	    EXPECT_EQ(result.size(), 1);
	    EXPECT_EQ(result.count(node1), 1);

	    freeNode(node1);
	    freeNode(node2);
    }

    TEST(SelectorTest, MatchAll_EmptyNode)
    {
        MockSelector selector(true);
        Selector::NodeSet result = selector.MatchAll(nullptr);
        EXPECT_TRUE(result.empty());
    }

    TEST(SelectorTest, MatchAll_SingleNode)
    {
        lxq::NativeNodePtr node = createNode("<div>Test</div>");
        MockSelector selector(true);
        Selector::NodeSet result = selector.MatchAll(node);
        EXPECT_EQ(result.size(), 1);
        EXPECT_EQ(result.count(node), 1);
        freeNode(node);
    }

    TEST(SelectorTest, MatchAll_NestedNodes)
    {
        lxq::NativeNodePtr node = createNode("<div><span>Test1</span><p>Test2</p></div>");
        MockSelector selector(true);
        Selector::NodeSet result = selector.MatchAll(node);
        EXPECT_EQ(result.size(), 3);
        EXPECT_EQ(result.count(node), 1);
        EXPECT_EQ(result.count(lxq::dom::firstChild(node)), 1);
        EXPECT_EQ(result.count(lxq::dom::nextSibling(lxq::dom::firstChild(node))), 1);
        freeNode(node);
    }

    TEST(SelectorTest, MatchAll_PartialMatch)
    {
        lxq::NativeNodePtr node = createNode("<div><span>Test1</span><p>Test2</p></div>");

        class PartialMockSelector : public Selector
        {
        public:
		    using Selector::matches;
		    bool matches(lxq::NativeNodePtr node) const override { return lxq::dom::localName(node) == "span"; }
		    std::string toString() const override { return "PartialMock"; }
	    };

	    PartialMockSelector selector;
	    Selector::NodeSet result = selector.MatchAll(node);
	    EXPECT_EQ(result.size(), 1);
	    EXPECT_EQ(result.count(lxq::dom::firstChild(node)), 1);
	    freeNode(node);
    }

    TEST(SelectorTest, MatchAll_TextNodes)
    {
        lxq::NativeNodePtr node = createNode("<div>Text<span>Test1</span>Text2</div>");
        MockSelector selector(true);
        Selector::NodeSet result = selector.MatchAll(node);
        EXPECT_EQ(result.size(), 2);
        EXPECT_EQ(result.count(node), 1);
        EXPECT_EQ(result.count(lxq::dom::nextSibling(lxq::dom::firstChild(node))), 1);
        freeNode(node);
    }

    TEST(SelectorTest, ToString_Default)
    {
        Selector selector;
        EXPECT_EQ(selector.toString(), "*");
    }

    TEST(SelectorTest, ToString_Mock)
    {
        MockSelector selector(true);
        EXPECT_EQ(selector.toString(), "MockTrue");
    }

    TEST(SelectorTest, DynamicUiPseudoClassesParseAndStaticFallback)
    {
	    lxq::NativeNodePtr node = createNode("<input type='text' required='required'/>");
	    ASSERT_NE(node, nullptr);
	    const std::vector<std::string> pseudos = {
	        ":focus", ":hover", ":active", ":focus-within", ":focus-visible", ":valid", ":invalid", ":target",
	    };
	    for (const auto &pseudo : pseudos)
	    {
		    SelectorPtr sel = SelectorParser::Create(pseudo);
		    ASSERT_NE(sel, nullptr) << pseudo;
		    EXPECT_FALSE(sel->matches(node)) << pseudo;
		    EXPECT_FALSE(sel->toString().empty()) << pseudo;
	    }
	    SelectorPtr notFocus = SelectorParser::Create(":not(:focus)");
	    ASSERT_NE(notFocus, nullptr);
	    EXPECT_TRUE(notFocus->matches(node));
	    freeNode(node);
    }

    TEST(SelectorTest, BaseSelectorTraversalAndMatchAllIntoCoverage)
    {
        struct ExposedSelector : Selector
        {
            using Selector::matchAllInto;
        };
        ExposedSelector base;
        EXPECT_TRUE(base.MatchAll(nullptr).empty());
        EXPECT_TRUE(base.MatchAllOrdered(nullptr).empty());

        lxq::NativeNodePtr root = createNode("<div><p>text</p><!--cm--><span><em/></span></div>");
        ASSERT_NE(root, nullptr);
        EXPECT_EQ(base.MatchAll(root).size(), 4u);
        EXPECT_EQ(base.MatchAllOrdered(root).size(), 4u);

        Selector::NodeList list;
        std::unordered_set<lxq::NativeNodePtr> seen;
        base.matchAllInto(root, list, seen);
        EXPECT_EQ(list.size(), 4u);
        // Second call deduplicates every node
        base.matchAllInto(root, list, seen);
        EXPECT_EQ(list.size(), 4u);

        // Non-element root with children skipped in matching
        lxq::NativeNodePtr textNode = lxq::dom::firstChild(lxq::dom::firstChild(root));
        EXPECT_TRUE(base.MatchAllOrdered(textNode).empty());

        freeNode(root);
    }
    } // namespace lxml2query

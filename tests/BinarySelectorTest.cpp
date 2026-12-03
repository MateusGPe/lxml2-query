#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    class MockSelector : public Selector
    {
    public:
        MockSelector(bool match) : match_(match) {}
        bool matches(lxq::NativeNodePtr node) const override { return match_; }
        std::string toString() const override { return match_ ? "MockTrue" : "MockFalse"; }

    private:
        bool match_;
    };

    class MockName : public Selector
    {
    public:
        MockName(const std::string &match) : match_(match) {}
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
        bool matches(lxq::NativeNodePtr node) const override { return match_; }
        std::string toString() const override { return match_ ? "alpha" : "beta"; }

    private:
        bool match_;
    };

    TEST(BinarySelectorTest, Union_TrueTrue)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(BinarySelector::Operator::Union, lselector, rselector);
        lxq::NativeNodePtr node = createNode("<test/>");
        EXPECT_TRUE(selector.matches(node));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Union_TrueFalse)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);

        lxq::NativeNodePtr node = createNode("<test/>");

        BinarySelector selector1(BinarySelector::Operator::Union, lselector, rselector);
        EXPECT_TRUE(selector1.matches(node));

        BinarySelector selector2(BinarySelector::Operator::Union, rselector, lselector);
        EXPECT_TRUE(selector2.matches(node));

        freeNode(node);
    }

    TEST(BinarySelectorTest, Union_FalseFalse)
    {
        auto lselector = std::make_shared<MockSelector>(false);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Union, lselector, rselector);
        lxq::NativeNodePtr node = createNode("<test/>");
        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Intersection_TrueTrue)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(BinarySelector::Operator::Intersection, lselector, rselector);
        lxq::NativeNodePtr node = createNode("<test/>");
        EXPECT_TRUE(selector.matches(node));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Intersection_TrueFalse)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        
        lxq::NativeNodePtr node = createNode("<test/>");

        BinarySelector selector1(BinarySelector::Operator::Intersection, lselector, rselector);
        EXPECT_FALSE(selector1.matches(node));

        BinarySelector selector2(BinarySelector::Operator::Intersection, rselector, lselector);
        EXPECT_FALSE(selector2.matches(node));
        
        freeNode(node);
    }

    TEST(BinarySelectorTest, Intersection_FalseFalse)
    {
        auto lselector = std::make_shared<MockSelector>(false);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Intersection, lselector, rselector);
        lxq::NativeNodePtr node = createNode("<test/>");
        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Child_Match)
    {
        lxq::NativeNodePtr node = createNode("<parent><child></child></parent>");
        lxq::NativeNodePtr child = lxq::dom::firstChild(node);
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(BinarySelector::Operator::Child, lselector, rselector);
        EXPECT_TRUE(selector.matches(child));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Child_NoMatchParent)
    {
        lxq::NativeNodePtr node = createNode("<parent><child></child></parent>");
        lxq::NativeNodePtr child = lxq::dom::firstChild(node);
        auto lselector = std::make_shared<MockSelector>(false);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(BinarySelector::Operator::Child, lselector, rselector);
        EXPECT_FALSE(selector.matches(child));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Child_NoMatchChild)
    {
        lxq::NativeNodePtr node = createNode("<parent><child></child></parent>");
        lxq::NativeNodePtr child = lxq::dom::firstChild(node);

        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);

        BinarySelector selector(BinarySelector::Operator::Child, lselector, rselector);
        EXPECT_FALSE(selector.matches(child));

        freeNode(node);
    }

    TEST(BinarySelectorTest, Descendant_Match)
    {
        lxq::NativeNodePtr node = createNode("<parent><grandparent><child></child></grandparent></parent>");
        lxq::NativeNodePtr parent = node;
        lxq::NativeNodePtr child = lxq::dom::firstChild(lxq::dom::firstChild(node));

        auto lselector = std::make_shared<MockName>("parent");
        auto rselector = std::make_shared<MockName>("child");

        BinarySelector selector1(BinarySelector::Operator::Descendant, lselector, rselector);

        EXPECT_TRUE(selector1.matches(child));
        EXPECT_EQ(selector1.toString(), "parent child");

        BinarySelector selector2(BinarySelector::Operator::Descendant, rselector, lselector);

        EXPECT_FALSE(selector2.matches(child));
        EXPECT_EQ(selector2.toString(), "child parent");

        freeNode(node);
    }

    TEST(BinarySelectorTest, Descendant_NoMatchAncestor)
    {
        lxq::NativeNodePtr node = createNode("<parent><grandparent><child></child></grandparent></parent>");
        lxq::NativeNodePtr child = lxq::dom::firstChild(lxq::dom::firstChild(node));

        auto lselector = std::make_shared<MockSelector>(false);
        auto rselector = std::make_shared<MockSelector>(true);

        BinarySelector selector(BinarySelector::Operator::Descendant, lselector, rselector);
        EXPECT_FALSE(selector.matches(child));

        freeNode(node);
    }

    TEST(BinarySelectorTest, Descendant_NoMatchChild)
    {
        lxq::NativeNodePtr node = createNode("<parent><grandparent><child></child></grandparent></parent>");
        lxq::NativeNodePtr child = lxq::dom::firstChild(lxq::dom::firstChild(node));
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Descendant, lselector, rselector);
        EXPECT_FALSE(selector.matches(child));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Adjacent_Match)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2></parent>");
        lxq::NativeNodePtr sibling2 = lxq::dom::nextSibling(lxq::dom::firstChild(node));
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(lselector, rselector, true);
        EXPECT_TRUE(selector.matches(sibling2));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Adjacent_NoMatchSibling)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2></parent>");
        lxq::NativeNodePtr sibling2 = lxq::dom::nextSibling(lxq::dom::firstChild(node));
        auto lselector = std::make_shared<MockSelector>(false);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(lselector, rselector, true);
        EXPECT_FALSE(selector.matches(sibling2));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Adjacent_NoMatchChild)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2></parent>");
        lxq::NativeNodePtr sibling2 = lxq::dom::nextSibling(lxq::dom::firstChild(node));
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(lselector, rselector, true);
        EXPECT_FALSE(selector.matches(sibling2));
        freeNode(node);
    }

    TEST(BinarySelectorTest, GeneralSibling_Match)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2><sibling3></sibling3></parent>");
        lxq::NativeNodePtr sibling3 = lxq::dom::nextSibling(lxq::dom::nextSibling(lxq::dom::firstChild(node)));
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(lselector, rselector, false);
        EXPECT_TRUE(selector.matches(sibling3));
        freeNode(node);
    }

    TEST(BinarySelectorTest, GeneralSibling_NoMatchSibling)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2><sibling3></sibling3></parent>");
        lxq::NativeNodePtr sibling3 = lxq::dom::nextSibling(lxq::dom::nextSibling(lxq::dom::firstChild(node)));
        auto lselector = std::make_shared<MockSelector>(false);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(lselector, rselector, false);
        EXPECT_FALSE(selector.matches(sibling3));
        freeNode(node);
    }

    TEST(BinarySelectorTest, GeneralSibling_NoMatchChild)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2><sibling3></sibling3></parent>");
        lxq::NativeNodePtr sibling3 = lxq::dom::nextSibling(lxq::dom::nextSibling(lxq::dom::firstChild(node)));
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(lselector, rselector, false);
        EXPECT_FALSE(selector.matches(sibling3));
        freeNode(node);
    }

    TEST(BinarySelectorTest, ToString_Union)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Union, lselector, rselector);
        EXPECT_EQ(selector.toString(), "MockTrue, MockFalse");
    }

    TEST(BinarySelectorTest, ToString_Intersection)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Intersection, lselector, rselector);
        EXPECT_EQ(selector.toString(), "MockTrue MockFalse");
    }

    TEST(BinarySelectorTest, ToString_Child)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Child, lselector, rselector);
        EXPECT_EQ(selector.toString(), "MockTrue > MockFalse");
    }

    TEST(BinarySelectorTest, ToString_Descendant)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Descendant, lselector, rselector);
        EXPECT_EQ(selector.toString(), "MockTrue MockFalse");
    }

    TEST(BinarySelectorTest, ToString_Adjacent)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(lselector, rselector, true);
        EXPECT_EQ(selector.toString(), "MockTrue + MockFalse");

        BinarySelector selector2(lselector, rselector, false);
        EXPECT_EQ(selector2.toString(), "MockTrue ~ MockFalse");
    }

    TEST(BinarySelectorTest, ToString_Descendant_Alphanumeric)
    {
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockAlphaSelector>(true);
        BinarySelector selector(BinarySelector::Operator::Descendant, lselector, rselector);
        EXPECT_EQ(selector.toString(), "MockTrue alpha");
    }

    TEST(BinarySelectorTest, Adjacent_NonElementSibling)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2></parent>");
        lxq::NativeNodePtr sibling2 = lxq::dom::nextSibling(lxq::dom::firstChild(node));
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(lselector, rselector, false);
        EXPECT_TRUE(selector.matches(sibling2));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Adjacent_NoPreviousSibling)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1></parent>");
        lxq::NativeNodePtr sibling1 = lxq::dom::firstChild(node);
        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(lselector, rselector, true);
        EXPECT_FALSE(selector.matches(sibling1));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Descendant_NestedDescendant)
    {
        lxq::NativeNodePtr node = createNode("<parent><grandparent><child><grandchild></grandchild></child></grandparent></parent>");
        lxq::NativeNodePtr grandchild = lxq::dom::firstChild(lxq::dom::firstChild(node));

        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);

        BinarySelector selector(BinarySelector::Operator::Descendant, lselector, rselector);

        EXPECT_TRUE(selector.matches(grandchild));

        freeNode(node);
    }

    TEST(BinarySelectorTest, Descendant_NoMatchInMiddle)
    {
        lxq::NativeNodePtr node = createNode("<parent><grandparent><child><grandchild></grandchild></child></grandparent></parent>");
        lxq::NativeNodePtr grandchild = lxq::dom::firstChild(lxq::dom::firstChild(lxq::dom::firstChild(node)));

        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(false);
        BinarySelector selector(BinarySelector::Operator::Descendant, lselector, rselector);

        EXPECT_FALSE(selector.matches(grandchild));

        freeNode(node);
    }

    TEST(BinarySelectorTest, Child_NoParent)
    {
        lxq::NativeNodePtr node = createNode("<html><body>text</body></html>");

        auto lselector = std::make_shared<MockSelector>(true);
        auto rselector = std::make_shared<MockSelector>(true);
        BinarySelector selector(BinarySelector::Operator::Child, lselector, rselector);

        EXPECT_FALSE(selector.matches(node));
        freeNode(node);
    }

    TEST(BinarySelectorTest, Adjacent_MultipleSiblings)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2><sibling3></sibling3></parent>");
        lxq::NativeNodePtr sibling3 = lxq::dom::nextSibling(lxq::dom::nextSibling(lxq::dom::firstChild(node)));

        auto lselector = std::make_shared<MockName>("sibling1");
        auto rselector = std::make_shared<MockName>("sibling3");
        BinarySelector selector(lselector, rselector, true);

        EXPECT_FALSE(selector.matches(sibling3)); // Should be false, as it's not directly adjacent

        BinarySelector selector2(lselector, rselector, false);

        EXPECT_TRUE(selector2.matches(sibling3)); // Should be true, as it's a general sibling

        freeNode(node);
    }

    TEST(BinarySelectorTest, Adjacent_CommentNodeSibling)
    {
        lxq::NativeNodePtr node = createNode("<parent><sibling1></sibling1><sibling2></sibling2><sibling3></sibling3></parent>");
        lxq::NativeNodePtr sibling2 = lxq::dom::nextSibling(lxq::dom::nextSibling(lxq::dom::firstChild(node)));

        auto lselector = std::make_shared<MockName>("sibling1");
        auto rselector = std::make_shared<MockName>("sibling3");
        BinarySelector selector(lselector, rselector, true);
        EXPECT_FALSE(selector.matches(sibling2)); // Should be false, as it's not directly adjacent

        BinarySelector selector2(lselector, rselector, false);
        EXPECT_TRUE(selector2.matches(sibling2));

        freeNode(node);
    }

    TEST(BinarySelectorTest, Child_RootElementParentIsNotElement)
    {
        // When node is root element, node->parent is the document node (type != XML_ELEMENT_NODE).
        // Child combinator should safely return false without calling matches on document node.
        lxq::NativeNodePtr root = createNode("<html><body>text</body></html>");
        auto lselector = std::make_shared<MockName>("doc");
        auto rselector = std::make_shared<MockName>("html");
        BinarySelector selector(BinarySelector::Operator::Child, lselector, rselector);

        EXPECT_FALSE(selector.matches(root));
        freeNode(root);
    }

    TEST(BinarySelectorTest, NullSelectorSafety)
    {
        lxq::NativeNodePtr node = createNode("<test/>");
        BinarySelector selector(BinarySelector::Operator::Child, nullptr, nullptr);
        EXPECT_FALSE(selector.matches(node));
        EXPECT_FALSE(selector.matches(nullptr));
        freeNode(node);
    }
}
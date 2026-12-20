#include "BinarySelectorTestMocks.hpp"

namespace lxml2query
{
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

    TEST(BinarySelectorTest, NullSelectorSafety)
    {
        lxq::NativeNodePtr node = createNode("<test/>");
        BinarySelector selector(BinarySelector::Operator::Child, nullptr, nullptr);
        EXPECT_FALSE(selector.matches(node));
        EXPECT_FALSE(selector.matches(nullptr));
        freeNode(node);
    }
} // namespace lxml2query

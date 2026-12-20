#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    class QueryResultTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            ASSERT_TRUE(doc_.parseMemory(html_content_));
            root_ = doc_.getNativeRoot();
            ASSERT_NE(root_, nullptr);
        }

        void TearDown() override
        {
        }

        Document doc_;
        lxq::NativeNodePtr root_ = nullptr;
        std::string html_content_ = "<html><body><div id='div1'><p class='p1'>Text1</p><p class='p2'>Text2</p></div><div id='div2'><span class='s1'>Text3</span></div></body></html>";
    };

    TEST_F(QueryResultTest, Constructor_SingleNode)
    {
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        ASSERT_NE(div1, nullptr);
        QueryResult result(div1);

        auto nodes = result();
        ASSERT_EQ(nodes.size(), 1);
        ASSERT_EQ(*nodes.begin(), div1);
    }

    TEST_F(QueryResultTest, Constructor_NodeSet)
    {
        QueryResult::NodeSet nodes;
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        lxq::NativeNodePtr div2 = GetElementById(root_, "div2");
        ASSERT_NE(div1, nullptr);
        ASSERT_NE(div2, nullptr);
        nodes.insert(div1);
        nodes.insert(div2);

        QueryResult result(nodes);
        auto resultNodes = result();
        ASSERT_EQ(resultNodes.size(), 2);
        ASSERT_TRUE(resultNodes.find(div1) != resultNodes.end());
        ASSERT_TRUE(resultNodes.find(div2) != resultNodes.end());
    }

    TEST_F(QueryResultTest, Iterator_BasicIteration)
    {
        QueryResult::NodeSet nodes;
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        lxq::NativeNodePtr div2 = GetElementById(root_, "div2");
        nodes.insert(div1);
        nodes.insert(div2);
        QueryResult result(nodes);

        std::vector<lxq::NativeNodePtr> iteratedNodes;
        for (auto node : result)
        {
            iteratedNodes.push_back(node);
        }

        ASSERT_EQ(iteratedNodes.size(), 2);
        ASSERT_TRUE(std::find(iteratedNodes.begin(), iteratedNodes.end(), div1) != iteratedNodes.end());
        ASSERT_TRUE(std::find(iteratedNodes.begin(), iteratedNodes.end(), div2) != iteratedNodes.end());
    }

    TEST_F(QueryResultTest, Iterator_IncrementAndDereference)
    {
        QueryResult::NodeSet nodes;
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        nodes.insert(div1);
        QueryResult result(nodes);

        auto it = result.begin();
        ASSERT_EQ((*it), div1);
        ++it;
        ASSERT_EQ(it, result.end());
    }

    TEST_F(QueryResultTest, OperatorIndex_ValidIndex)
    {
        QueryResult::NodeSet nodes;
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        nodes.insert(div1);
        QueryResult result(nodes);

        auto node = result[0];
        ASSERT_TRUE(node.has_value());
        ASSERT_EQ(node.value(), div1);
    }

    TEST_F(QueryResultTest, OperatorIndex_InvalidIndex)
    {
        QueryResult result(QueryResult::NodeSet{});
        ASSERT_FALSE(result[0].has_value());
    }

    TEST_F(QueryResultTest, Find_StringSelector)
    {
        QueryResult result(root_);
        QueryResult found = result.Find("div p");
        ASSERT_EQ(found.size(), 2);
    }

    TEST_F(QueryResultTest, Find_SelectorPtr)
    {
        QueryResult result(root_);
        SelectorPtr selector = std::make_shared<TagSelector>(std::string("p"));
        QueryResult found = result.Find(selector);
        ASSERT_EQ(found.size(), 2);
    }

    TEST_F(QueryResultTest, Find_StaticStringSelector)
    {
        QueryResult found = QueryResult::Find(root_, "div p");
        ASSERT_EQ(found.size(), 2);
    }

    TEST_F(QueryResultTest, Find_StaticSelectorPtr)
    {
        SelectorPtr selector = std::make_shared<TagSelector>(std::string("p"));
        QueryResult found = QueryResult::Find(root_, selector);

        for (auto it = found.begin(); it != found.end(); ++it)
            printXmlNode(*it);
        ASSERT_EQ(found.size(), 2);
    }

    TEST_F(QueryResultTest, At_ValidIndex)
    {
        QueryResult::NodeSet nodes;
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        nodes.insert(div1);
        QueryResult result(nodes);

        auto node = result.at(0);
        ASSERT_TRUE(node.has_value());
        ASSERT_EQ(node.value(), div1);
    }

    TEST_F(QueryResultTest, At_InvalidIndex)
    {
        QueryResult result(QueryResult::NodeSet{});
        ASSERT_FALSE(result.at(0).has_value());
    }

    TEST_F(QueryResultTest, Size_BasicTest)
    {
        QueryResult::NodeSet nodes;
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        nodes.insert(div1);
        QueryResult result(nodes);
        ASSERT_EQ(result.size(), 1);
    }

    TEST_F(QueryResultTest, ToVector_BasicTest)
    {
        QueryResult::NodeSet nodes;
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        lxq::NativeNodePtr div2 = GetElementById(root_, "div2");
        nodes.insert(div1);
        nodes.insert(div2);
        QueryResult result(nodes);

        std::vector<Node> vec = result.toVector(), expected = {div1, div2};
        ASSERT_EQ(vec.size(), 2);
        ASSERT_TRUE(CompareVector(vec, expected));
        //ASSERT_EQ(vec[0], div1);
        //ASSERT_EQ(vec[1], div2);
    }

    TEST_F(QueryResultTest, DocumentOrder_Preserved)
    {
        QueryResult found = QueryResult::Find(root_, "div, p, span");
        // Document: <html><body><div id='div1'><p class='p1'>Text1</p><p class='p2'>Text2</p></div><div id='div2'><span class='s1'>Text3</span></div></body></html>
        // Expected pre-order: div1, p1, p2, div2, s1
        std::vector<std::string> ids;
        for (std::size_t i = 0; i < found.size(); ++i)
        {
            auto node = found[i];
            ASSERT_TRUE(node.has_value());
            if (auto id = node->Attribute("id"))
            {
                ids.push_back(*id);
            }
            else if (auto cls = node->Attribute("class"))
            {
                ids.push_back(*cls);
            }
        }

        std::vector<std::string> expected = {"div1", "p1", "p2", "div2", "s1"};
        ASSERT_EQ(ids, expected);
    }

    TEST_F(QueryResultTest, EdgeCases_NullSelectorEmptyAndDeduplication)
    {
        QueryResult nullNodeRes(static_cast<lxq::NativeNodePtr>(nullptr));
        EXPECT_EQ(nullNodeRes.size(), 0u);
        EXPECT_TRUE(nullNodeRes.toVector().empty());

        QueryResult nullStatic = QueryResult::Find(nullptr, "div");
        EXPECT_EQ(nullStatic.size(), 0u);

        QueryResult nullSel = QueryResult::Find(root_, SelectorPtr{});
        EXPECT_EQ(nullSel.size(), 0u);

        QueryResult res(root_);
        EXPECT_EQ(res.Find(SelectorPtr{}).size(), 0u);

        // Overlapping roots (div1 and its parent body) should deduplicate matched <p> nodes
        lxq::NativeNodePtr div1 = GetElementById(root_, "div1");
        ASSERT_NE(div1, nullptr);
        QueryResult::NodeSet overlapping;
        overlapping.insert(lxq::dom::parent(div1));
        overlapping.insert(div1);
        QueryResult multiRoot(overlapping);
        QueryResult deduped = multiRoot.Find("p");
        EXPECT_EQ(deduped.size(), 2u);

        // Move constructor from NodeSet, vector with nullptr node, operator() cache population
        QueryResult::NodeSet movedSet;
        movedSet.insert(div1);
        QueryResult fromMoved(std::move(movedSet));
        EXPECT_EQ(fromMoved().size(), 1u);

        std::vector<lxq::NativeNodePtr> withNull{nullptr, div1};
        QueryResult resWithNull(withNull);
        EXPECT_EQ(resWithNull.Find("p").size(), 2u);
        EXPECT_EQ(resWithNull().size(), 2u);
        EXPECT_TRUE(resWithNull.at(0).has_value());
        EXPECT_FALSE(resWithNull.at(99).has_value());
        EXPECT_EQ(resWithNull.toVector().size(), 2u);
    }
    } // namespace lxml2query

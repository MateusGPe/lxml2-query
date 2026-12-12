#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    class TagSelectorTest : public ::testing::Test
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
        std::string html_content_ = "<html><body>"
                                    "<div id='div1'><p id='p1'>Text1</p><p id='p2'>Text2</p><span id='span1'>Span1</span></div>"
                                    "<div id='div2'><span id='s1'>Text3</span></div>"
                                    "</body></html>";
    };

    TEST_F(TagSelectorTest, EmptyOperator_AlwaysFalse)
    {
        TagSelector selector(TagSelector::Operator::Empty);

        ASSERT_FALSE(selector.matches(root_));
        ASSERT_FALSE(selector.matches(nullptr));
    }

    TEST_F(TagSelectorTest, OnlyChildOperator_True)
    {
        TagSelector selector(TagSelector::Operator::OnlyChild);
        lxq::NativeNodePtr span1 = GetElementById(root_, "s1");

        ASSERT_NE(span1, nullptr);
        ASSERT_TRUE(selector.matches(span1));
    }

    TEST_F(TagSelectorTest, OnlyChildOperator_False)
    {
        TagSelector selector(TagSelector::Operator::OnlyChild);
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_FALSE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, OnlyChildOfTypeOperator_True)
    {
        TagSelector selector(true);
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_FALSE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, OnlyChildOfTypeOperator_False)
    {
        TagSelector selector(true);
        lxq::NativeNodePtr span1 = GetElementById(root_, "s1");

        ASSERT_NE(span1, nullptr);
        ASSERT_TRUE(selector.matches(span1));
    }

    TEST_F(TagSelectorTest, NthChildOperator_True)
    {
        TagSelector selector(0, 1, false, false); // 1st child
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_TRUE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, NthChildOperator_False)
    {
        TagSelector selector(0, 2, false, false); // 2nd child
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_FALSE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, NthLastChildOperator_True)
    {
        TagSelector selector(0, 1, true, false); // Last child
        lxq::NativeNodePtr span1 = GetElementById(root_, "span1");

        ASSERT_NE(span1, nullptr);
        ASSERT_TRUE(selector.matches(span1));
    }

    TEST_F(TagSelectorTest, NthLastChildOperator_False)
    {
        TagSelector selector(0, 1, true, false); // Last child
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_FALSE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, NthChildOfTypeOperator_True)
    {
        TagSelector selector(0, 1, false, true); // 1st child of type p
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_TRUE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, NthChildOfTypeOperator_False)
    {
        TagSelector selector(0, 2, false, true); // 2nd child of type p
        lxq::NativeNodePtr span1 = GetElementById(root_, "span1");

        ASSERT_NE(span1, nullptr);
        ASSERT_FALSE(selector.matches(span1));
    }

    TEST_F(TagSelectorTest, TagOperator_True)
    {
        std::string p("p");
        TagSelector selector(p);
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_TRUE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, TagOperator_False)
    {
        TagSelector selector(std::string_view("span"));
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");

        ASSERT_NE(p1, nullptr);
        ASSERT_FALSE(selector.matches(p1));
    }

    TEST_F(TagSelectorTest, NthChild_ArithmeticBoundaries)
    {
        // Safe handling of negative 'a', large 'b', and zero 'a'
        TagSelector selNegA(-1, 3, false, false); // :nth-child(-n+3)
        lxq::NativeNodePtr p1 = GetElementById(root_, "p1");
        ASSERT_NE(p1, nullptr);
        // p1 is 1st child of div1: diff = 1 - 3 = -2; -2 % -1 == 0 && -2 / -1 == 2 >= 0 -> true
        EXPECT_TRUE(selNegA.matches(p1));

        // Extreme bounds should not cause SIGFPE / integer overflow and must evaluate deterministically
        // -1*n + INT_MAX = 1 has n = INT_MAX - 1 >= 0, so 1st child matches
        TagSelector selExtreme(-1, std::numeric_limits<int>::max(), false, false);
        EXPECT_TRUE(selExtreme.matches(p1));

        TagSelector selZeroA(0, 1, false, false);
        EXPECT_TRUE(selZeroA.matches(p1));
    }

    TEST_F(TagSelectorTest, LinkAndRoot_NullSafety)
    {
        TagSelector linkSel(TagSelector::Operator::Link);
        EXPECT_FALSE(linkSel.matches(nullptr));

#ifdef LXQ_BACKEND_LIBXML2
        // Create standalone node without doc
	    xmlNodePtr standalone = xmlNewNode(nullptr, reinterpret_cast<const xmlChar *>("div"));
	    TagSelector rootSel(TagSelector::Operator::Root);
	    EXPECT_FALSE(rootSel.matches(standalone));
	    EXPECT_FALSE(rootSel.matches(nullptr));
	    xmlFreeNode(standalone);
#endif
    }

    TEST_F(TagSelectorTest, FormDisabledEnabledSelectOptgroupDatalist)
    {
        ::Document doc;
        ASSERT_TRUE(doc.parseMemory(
            "<form>"
            "<select id='s1' disabled><option id='o1'/><optgroup id='g1'><option id='o2'/></optgroup></select>"
            "<select id='s2'><optgroup id='g2' disabled><option id='o3'/></optgroup><option id='o4'/></select>"
            "<datalist id='dl'><option id='o5'/></datalist>"
            "</form>"));

        auto dis = doc.Find(":disabled");
        std::vector<std::string> disIds;
        for (const auto &n : dis) disIds.push_back(n.Attribute("id").value_or(""));
        EXPECT_EQ(disIds, (std::vector<std::string>{"s1", "o1", "g1", "o2", "g2", "o3"}));

        auto en = doc.Find(":enabled");
        std::vector<std::string> enIds;
        for (const auto &n : en) enIds.push_back(n.Attribute("id").value_or(""));
        EXPECT_EQ(enIds, (std::vector<std::string>{"s2", "o4"}));
    }

    TEST_F(TagSelectorTest, FormAttributeRadioCheckedAndIndeterminate)
    {
        ::Document doc1;
        ASSERT_TRUE(doc1.parseMemory(
            "<body>"
            "<form id='f'><input type='radio' name='a' id='1' checked></form>"
            "<input form='f' type='radio' name='a' id='2' checked>"
            "</body>"));
        auto chk = doc1.Find(":checked");
        ASSERT_EQ(chk.size(), 1u);
        EXPECT_EQ(chk[0]->Attribute("id").value_or(""), "2");

        ::Document doc2;
        ASSERT_TRUE(doc2.parseMemory(
            "<body>"
            "<form id='f'></form>"
            "<input form='f' type='radio' name='a' id='1'>"
            "<input type='radio' name='a' id='2' checked>"
            "</body>"));
        auto ind = doc2.Find(":indeterminate");
        ASSERT_EQ(ind.size(), 1u);
        EXPECT_EQ(ind[0]->Attribute("id").value_or(""), "1");
    }

    TEST_F(TagSelectorTest, MatchesWithScopeOverloadVisible)
    {
	    TagSelector sel("p");
	    lxq::NativeNodePtr p1 = GetElementById(root_, "p1");
	    ASSERT_NE(p1, nullptr);
	    EXPECT_TRUE(sel.matches(p1, root_));
    }
    } // namespace lxml2query

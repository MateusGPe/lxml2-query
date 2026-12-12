#include "gtest/gtest.h"
#include "TestCase.hpp"
#include "TestsUtils.hpp"

namespace lxml2query
{
    class SelectorTest : public ::testing::TestWithParam<TestCase>
    {
    protected:
        void SetUp() override
        {
            doc_.parse("./content.html");
        }

        Document doc_;
    };

    TEST_P(SelectorTest, FindAndMatch)
    {
        const TestCase &testCase = GetParam();

        std::stringstream ss;
        ss << std::endl;
        ss << "  Description: " << testCase.description << std::endl;
        ss << "  Selector: " << testCase.selector << std::endl;
        ss << "  Expected Matches: ";
        for (const auto &match : testCase.expectedMatches)
        {
            ss << match << " ";
        }
        ss << std::endl;

        SelectorPtr selector = SelectorParser::Create(testCase.selector);
        ASSERT_NE(selector, nullptr) << ss.str();
        auto res = doc_.Find(selector);
        auto resFromStr = doc_.Find(testCase.selector);
        EXPECT_EQ(res.size(), resFromStr.size()) << ss.str();

        ss << "  Actual Selector: " << selector->toString() << std::endl;
        ss << "  Actual Matches (" << res.size() << "): ";

        std::vector<std::string> resStr;
        for (auto node : res)
        {
            std::string id = GetNodeId(node);
            resStr.push_back(id);
            ss << id << " ";
        }
        ss << std::endl;

        auto input_selector = stripSelector(testCase.selector);
        auto output_selector = stripSelector(selector->toString());

        ss << "  Input Selector:  " << input_selector << std::endl;
        ss << "  Output Selector: " << output_selector << std::endl;

        EXPECT_TRUE(input_selector == output_selector) << ss.str();
        EXPECT_TRUE(CompareVector(resStr, testCase.expectedMatches)) << ss.str();
    }

    INSTANTIATE_TEST_SUITE_P(
        SelectorTests,
        SelectorTest,
        ::testing::ValuesIn(val));

    TEST(Css4SelectorTest, IsAndWhereForgiving)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(R"(
            <div>
                <h1 id="a">Title</h1>
                <p id="b" class="lead">Intro</p>
                <span id="c">Note</span>
            </div>
        )"));

        auto resIs = doc.Find(":is(h1, .lead)");
        ASSERT_EQ(resIs.size(), 2u);
        EXPECT_EQ(resIs[0]->Attribute("id"), "a");
        EXPECT_EQ(resIs[1]->Attribute("id"), "b");

        auto resWhere = doc.Find(":where(h1, :unsupported-pseudo, [bad=], .lead)");
        ASSERT_EQ(resWhere.size(), 2u);
        EXPECT_EQ(resWhere[0]->Attribute("id"), "a");
        EXPECT_EQ(resWhere[1]->Attribute("id"), "b");

        EXPECT_TRUE(doc.Find(":is()").empty());
        EXPECT_TRUE(doc.Find(":where(:unknown, [broken)").empty());
        EXPECT_THROW((void)doc.Find(":not(h1, :unknown)"), lxml2::ParseException);
    }

    TEST(Css4SelectorTest, HasRelativeSelectors)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(R"(
            <div>
                <section id="s1"><p class="lead">A</p><span>B</span></section>
                <section id="s2"><div><p class="lead">C</p></div></section>
                <h2 id="h2">Heading</h2>
                <p id="p_after">After</p>
                <em id="em_later">Later</em>
            </div>
        )"));

        auto directChild = doc.Find("section:has(> p.lead)");
        ASSERT_EQ(directChild.size(), 1u);
        EXPECT_EQ(directChild[0]->Attribute("id"), "s1");

        auto childChain = doc.Find("section:has(> p + span)");
        ASSERT_EQ(childChain.size(), 1u);
        EXPECT_EQ(childChain[0]->Attribute("id"), "s1");

        auto adjSibling = doc.Find("h2:has(+ p)");
        ASSERT_EQ(adjSibling.size(), 1u);
        EXPECT_EQ(adjSibling[0]->Attribute("id"), "h2");

        auto genSibling = doc.Find("h2:has(~ em)");
        ASSERT_EQ(genSibling.size(), 1u);
        EXPECT_EQ(genSibling[0]->Attribute("id"), "h2");

        auto multiBranch = doc.Find(":is(section, h2):has(> div, + p)");
        ASSERT_EQ(multiBranch.size(), 2u);
    }

    TEST(Css4SelectorTest, NthChildOfSelector)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(R"(
            <ul>
                <li id="l1" class="item">1</li>
                <li id="l2">2</li>
                <li id="l3" class="item">3</li>
                <li id="l4" class="item">4</li>
                <li id="l5">5</li>
                <li id="l6" class="item">6</li>
            </ul>
        )"));

        auto evenItems = doc.Find("li:nth-child(even of .item)");
        ASSERT_EQ(evenItems.size(), 2u);
        EXPECT_EQ(evenItems[0]->Attribute("id"), "l3");
        EXPECT_EQ(evenItems[1]->Attribute("id"), "l6");

        auto lastItem = doc.Find("li:nth-last-child(1 of .item)");
        ASSERT_EQ(lastItem.size(), 1u);
        EXPECT_EQ(lastItem[0]->Attribute("id"), "l6");
    }

    TEST(Css4SelectorTest, ScopePseudoClass)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(R"(
            <div id="root">
                <section id="sec">
                    <p id="p1">Direct</p>
                    <div><p id="p2">Nested</p></div>
                </section>
            </div>
        )"));

        auto rootScope = doc.Find(":scope");
        ASSERT_EQ(rootScope.size(), 1u);
        EXPECT_EQ(rootScope[0]->TagName(), "html");

        auto sec = doc.Find("#sec").front();
        ASSERT_TRUE(sec.has_value());
        auto directP = sec->Find(":scope > p");
        ASSERT_EQ(directP.size(), 1u);
        EXPECT_EQ(directP[0]->Attribute("id"), "p1");
    }

    TEST(Css4SelectorTest, NamespacesAndAttributeCaseSensitivity)
    {
#ifdef LXQ_BACKEND_LEXBOR
        GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#else
        Document xmlDoc;
        ASSERT_TRUE(xmlDoc.parseXmlMemory(R"(
            <root xmlns:svg="http://www.w3.org/2000/svg" xmlns:xml="http://www.w3.org/XML/1998/namespace">
                <svg:rect id="r1" xml:lang="de-CH" data-case="Abc"/>
                <rect id="r2" lang="en-US" data-case="abc"/>
            </root>
        )"));

        auto svgRect = xmlDoc.Find("svg|rect");
        ASSERT_EQ(svgRect.size(), 1u);
        EXPECT_EQ(svgRect[0]->Attribute("id"), "r1");

        auto noNsRect = xmlDoc.Find("|rect");
        ASSERT_EQ(noNsRect.size(), 1u);
        EXPECT_EQ(noNsRect[0]->Attribute("id"), "r2");

        auto anyNsRect = xmlDoc.Find("*|rect");
        EXPECT_EQ(anyNsRect.size(), 2u);

        auto svgAny = xmlDoc.Find("svg|*");
        ASSERT_EQ(svgAny.size(), 1u);
        EXPECT_EQ(svgAny[0]->Attribute("id"), "r1");

        auto xmlLang = xmlDoc.Find("[xml|lang='de-CH']");
        ASSERT_EQ(xmlLang.size(), 1u);
        EXPECT_EQ(xmlLang[0]->Attribute("id"), "r1");

        auto caseSensitive = xmlDoc.Find("[data-case='Abc']");
        ASSERT_EQ(caseSensitive.size(), 1u);
        EXPECT_EQ(caseSensitive[0]->Attribute("id"), "r1");

        auto caseInsensitive = xmlDoc.Find("[data-case='abc' i]");
        EXPECT_EQ(caseInsensitive.size(), 2u);

        auto langMulti = xmlDoc.Find(":lang(fr, '*-CH')");
        ASSERT_EQ(langMulti.size(), 1u);
        EXPECT_EQ(langMulti[0]->Attribute("id"), "r1");
#endif
    }

    TEST(Css4SelectorTest, DirFormAndCss5PseudoClasses)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(R"(
            <div dir="rtl">
                <p id="rtl_p">Hello</p>
                <form>
                    <input id="req" type="text" required placeholder="Name">
                    <input id="opt" type="text" readonly value="ok">
                    <input id="chk_ind" type="checkbox" indeterminate>
                    <input id="rad1" type="radio" name="g">
                    <input id="rad2" type="radio" name="g">
                    <progress id="prog"></progress>
                    <button id="btn_def" type="submit">Go</button>
                    <button id="btn_sec" type="submit">Go2</button>
                </form>
                <div id="ce" contenteditable="true"></div>
                <div id="empty_ws">   </div>
                <details id="det_open" open><summary>S</summary></details>
                <details id="det_closed"><summary>S</summary></details>
                <h1 id="h1">H1</h1>
                <h3 id="h3">H3</h3>
                <div id="aria_h" role="heading" aria-level="2">H2</div>
            </div>
        )"));

        EXPECT_EQ(doc.Find("p:dir(rtl)").size(), 1u);
        EXPECT_EQ(doc.Find("p:dir(ltr)").size(), 0u);

        auto req = doc.Find("input:required");
        ASSERT_EQ(req.size(), 1u);
        EXPECT_EQ(req[0]->Attribute("id"), "req");

        EXPECT_EQ(doc.Find("input:placeholder-shown").size(), 1u);
        EXPECT_EQ(doc.Find("input:read-write").size(), 1u);
        EXPECT_EQ(doc.Find("#ce:read-write").size(), 1u);
        EXPECT_EQ(doc.Find("#opt:read-only").size(), 1u);

        auto defBtn = doc.Find("button:default");
        ASSERT_EQ(defBtn.size(), 1u);
        EXPECT_EQ(defBtn[0]->Attribute("id"), "btn_def");

        EXPECT_EQ(doc.Find(":indeterminate").size(), 4u); // chk_ind, rad1, rad2, prog
        EXPECT_EQ(doc.Find("#empty_ws:blank").size(), 1u);
        EXPECT_EQ(doc.Find("#req:blank").size(), 1u);

        // CSS5 draft: :open, :closed, :heading, :heading(...)
        auto opened = doc.Find("details:open");
        ASSERT_EQ(opened.size(), 1u);
        EXPECT_EQ(opened[0]->Attribute("id"), "det_open");

        auto closed = doc.Find("details:closed");
        ASSERT_EQ(closed.size(), 1u);
        EXPECT_EQ(closed[0]->Attribute("id"), "det_closed");

        EXPECT_EQ(doc.Find(":heading").size(), 3u);
        auto h13 = doc.Find(":heading(1, 3)");
        ASSERT_EQ(h13.size(), 2u);
        EXPECT_EQ(h13[0]->Attribute("id"), "h1");
        EXPECT_EQ(h13[1]->Attribute("id"), "h3");
    }
    } // namespace lxml2query

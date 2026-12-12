#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    TEST(HtmlUtilsTest, normalizeHtmlText_WhitespaceNormalization)
    {
        EXPECT_EQ(normalizeHtmlText("  Hello  World  "), "Hello World");
        EXPECT_EQ(normalizeHtmlText("\t\n\r  Test \t\n\r"), "Test");
        EXPECT_EQ(normalizeHtmlText("Leading spaces"), "Leading spaces");
        EXPECT_EQ(normalizeHtmlText("Trailing spaces  "), "Trailing spaces");
        EXPECT_EQ(normalizeHtmlText("  "), "");
        EXPECT_EQ(normalizeHtmlText(""), "");
        EXPECT_EQ(normalizeHtmlText("No spaces"), "No spaces");
        EXPECT_EQ(normalizeHtmlText("  \t\n\r\f\v  test  \t\n\r\f\v  "), "test");
    }

    TEST(HtmlUtilsTest, NodeIsEmpty_EmptyNode)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div></div>"));
        ASSERT_TRUE(NodeIsEmpty(doc.Find("div").at(0)->getRaw()));
    }

    TEST(HtmlUtilsTest, NodeIsEmpty_NonEmptyNode)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div><p>Test</p></div>"));
        ASSERT_FALSE(NodeIsEmpty(doc.getNativeRoot()));
    }

    TEST(HtmlUtilsTest, IsEqualElement_EqualElements)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div><p>Test</p><p>Test</p></div>"));
        auto ps = doc.Find("p");
        ASSERT_EQ(ps.size(), 2u);
        ASSERT_TRUE(IsEqualElement(ps.at(0)->getRaw(), ps.at(1)->getRaw()));
    }

    TEST(HtmlUtilsTest, IsEqualElement_DifferentElements)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div><p>Test</p><span>Test</span></div>"));
        ASSERT_FALSE(IsEqualElement(doc.Find("p").at(0)->getRaw(), doc.Find("span").at(0)->getRaw()));
    }

    TEST(HtmlUtilsTest, NodeIsOnlyChild_OnlyChild)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div><p>Test</p></div>"));
        ASSERT_TRUE(NodeIsOnlyChild(doc.Find("p").at(0)->getRaw(), false));
    }

    TEST(HtmlUtilsTest, NodeIsOnlyChild_NotOnlyChild)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div><p>Test</p><p>Test2</p></div>"));
        ASSERT_FALSE(NodeIsOnlyChild(doc.Find("p").at(0)->getRaw(), false));
    }

    TEST(HtmlUtilsTest, NodeSiblingsCount_BasicCount)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div><p>Test</p><p>Test2</p><p>Test3</p></div>"));
        std::pair<int, int> result = NodeSiblingsCount(doc.Find("p").at(0)->getRaw(), false, true);
        EXPECT_EQ(result.first, 3);
        EXPECT_EQ(result.second, 1);
    }

    TEST(HtmlUtilsTest, NodeGetAttributeValue_BasicTest)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<a href=\"test\"></a>"));
        auto value = GetAttributeValue(doc.Find("a").at(0)->getRaw(), "href");
        ASSERT_TRUE(value.has_value());
        EXPECT_EQ(*value, "test");
    }

    TEST(HtmlUtilsTest, toLower_BasicTest)
    {
        EXPECT_EQ(toLower("TEST"), "test");
        EXPECT_EQ(toLower("Test"), "test");
        EXPECT_EQ(toLower("test"), "test");
        EXPECT_EQ(toLower(""), "");
    }

    TEST(HtmlUtilsTest, toLower_Utf8Safety)
    {
        // Pure ASCII case folding preserves UTF-8 multi-byte code points
        EXPECT_EQ(toLower("AÇÃO"), "aÇÃo");
        EXPECT_EQ(toLower("DIV#CABEÇALHO"), "div#cabeÇalho");
        EXPECT_EQ(toLower("TEST-日本語-TEST"), "test-日本語-test");
        EXPECT_EQ(toLower("BUTTON.ÁREA"), "button.Área");
        EXPECT_EQ(toLower("EMOJI-🚀-ROCKET"), "emoji-🚀-rocket");
    }

    TEST(HtmlUtilsTest, toUpper_BasicTest)
    {
        EXPECT_EQ(toUpper("test"), "TEST");
        EXPECT_EQ(toUpper("Test"), "TEST");
        EXPECT_EQ(toUpper("TEST"), "TEST");
        EXPECT_EQ(toUpper(""), "");
    }

    TEST(HtmlUtilsTest, toUpper_Utf8Safety)
    {
        EXPECT_EQ(toUpper("ação"), "AçãO");
        EXPECT_EQ(toUpper("div#cabeçalho"), "DIV#CABEçALHO");
        EXPECT_EQ(toUpper("test-日本語-test"), "TEST-日本語-TEST");
        EXPECT_EQ(toUpper("button.área"), "BUTTON.áREA");
    }

    TEST(HtmlUtilsTest, NodeText_BasicTest)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div>Test Content</div>"));
        EXPECT_EQ(NodeText(doc.Find("div").at(0)->getRaw()), "Test Content");
    }

    TEST(HtmlUtilsTest, NodeOwnText_BasicTest)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div>Own Text<p>Child Text</p></div>"));
        EXPECT_EQ(NodeOwnText(doc.Find("div").at(0)->getRaw()), "Own Text");
    }

    TEST(HtmlUtilsTest, Includes_BasicTest)
    {
        EXPECT_TRUE(Includes("this is a test", "is"));
        EXPECT_FALSE(Includes("this is a test", "not"));
        EXPECT_TRUE(Includes("test test test", "test"));
        EXPECT_FALSE(Includes("", "test"));
        EXPECT_FALSE(Includes("test", ""));
        EXPECT_TRUE(Includes("one two three", "two"));
    }

    TEST(HtmlUtilsTest, Includes_Utf8)
    {
        EXPECT_TRUE(Includes("cabeçalho área-destaque botão_primário", "área-destaque"));
        EXPECT_TRUE(Includes("cabeçalho área-destaque botão_primário", "botão_primário"));
        EXPECT_FALSE(Includes("cabeçalho área-destaque botão_primário", "área"));
        EXPECT_TRUE(Includes("日本語 テスト 検索", "テスト"));
    }

    TEST(HtmlUtilsTest, normalizeHtmlText_Utf8)
    {
        EXPECT_EQ(normalizeHtmlText("  Olá   Mundo  "), "Olá Mundo");
        EXPECT_EQ(normalizeHtmlText("\t\n  日本語  \t  テスト  \n"), "日本語 テスト");
        EXPECT_EQ(normalizeHtmlText("  🚀  Antigravity  🌟  "), "🚀 Antigravity 🌟");
    }

    TEST(HtmlUtilsTest, DepthGuard_BoundaryAndException)
    {
        std::size_t depth = 0;
        {
            lxml2::DepthGuard g1(depth, 2, "too deep");
            EXPECT_EQ(depth, 1u);
            {
                lxml2::DepthGuard g2(depth, 2, "too deep");
                EXPECT_EQ(depth, 2u);
                EXPECT_THROW(
                    ([&]() { lxml2::DepthGuard g3(depth, 2, "too deep"); })(),
                    lxml2::ParseException);
                EXPECT_EQ(depth, 2u);
            }
            EXPECT_EQ(depth, 1u);
        }
        EXPECT_EQ(depth, 0u);
    }

    TEST(HtmlUtilsTest, ZeroAllocTraversalHelpers)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div id='r'>t1<a></a>t2<b></b><c></c></div>"));
        auto r = doc.Find("#r")[0];
        ASSERT_TRUE(r.has_value());

        std::vector<std::string> elems;
        forEachElementChild(r->getRaw(), [&elems](lxq::NativeNodePtr c)
                            { elems.emplace_back(lxq::dom::localName(c)); });
        ASSERT_EQ(elems.size(), 3u);
        EXPECT_EQ(elems[0], "a");
        EXPECT_EQ(elems[1], "b");
        EXPECT_EQ(elems[2], "c");

        std::vector<lxq::NativeNodePtr> stack;
        pushElementChildrenReverse(r->getRaw(), stack);
        ASSERT_EQ(stack.size(), 3u);
        // Popping from stack yields document order: a, b, c
        EXPECT_EQ(lxq::dom::localName(stack.back()), "a");
        stack.pop_back();
        EXPECT_EQ(lxq::dom::localName(stack.back()), "b");
        stack.pop_back();
        EXPECT_EQ(lxq::dom::localName(stack.back()), "c");

        // Nullptr safety
        forEachChild(nullptr, [](lxq::NativeNodePtr) {});
        forEachChildReverse(nullptr, [](lxq::NativeNodePtr) {});
        forEachElementChild(nullptr, [](lxq::NativeNodePtr) {});
        forEachElementChildReverse(nullptr, [](lxq::NativeNodePtr) {});
        pushElementChildrenReverse(nullptr, stack);
        EXPECT_EQ(stack.size(), 1u);

        // forEachDescendant / forEachElementDescendant / forEachAttribute
        std::vector<std::string> descTags;
        forEachElementDescendant(r->getRaw(), [&descTags](lxq::NativeNodePtr c)
                                 { descTags.emplace_back(lxq::dom::localName(c)); });
        ASSERT_EQ(descTags.size(), 3u);

        std::vector<std::pair<std::string, std::string>> attrs;
        forEachAttribute(r->getRaw(), [&attrs](std::string_view k, const std::string &v)
                         { attrs.emplace_back(std::string(k), v); });
        ASSERT_EQ(attrs.size(), 1u);
        EXPECT_EQ(attrs[0].first, "id");
        EXPECT_EQ(attrs[0].second, "r");
    }
    } // namespace lxml2query

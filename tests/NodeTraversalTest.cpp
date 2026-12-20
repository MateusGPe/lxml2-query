#include <gtest/gtest.h>
#include "TestsUtils.hpp"
#include "Node.h"
#include "QueryResult.h"
#include "Document.h"
#include "Exceptions.h"
#include "css/Parser.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathParser.h"
#include "xpath/XPathContext.h"
#endif

namespace lxml2query
{
    TEST(NodeTest, Parent)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<html><body><p>Test</p></body></html>"));
        auto p = doc.Find("p").at(0);
        auto body = doc.Find("body").at(0);
        ASSERT_TRUE(p.has_value() && body.has_value());
        auto parent = p->Parent();
        ASSERT_TRUE(parent.has_value());
        EXPECT_EQ(parent.value()(), body.value()());
    }

    TEST(NodeTest, NextSibling)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<html><body><p>Test</p><div>Test2</div></body></html>"));
        auto p = doc.Find("p").at(0);
        auto div = doc.Find("div").at(0);
        ASSERT_TRUE(p.has_value() && div.has_value());
        auto nextSibling = p->NextSibling();
        ASSERT_TRUE(nextSibling.has_value());
        EXPECT_EQ(nextSibling.value()(), div.value()());
    }

    TEST(NodeTest, PrevSibling)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<html><body><p>Test</p><div>Test2</div></body></html>"));
        auto p = doc.Find("p").at(0);
        auto div = doc.Find("div").at(0);
        ASSERT_TRUE(p.has_value() && div.has_value());
        auto prevSibling = div->PrevSibling();
        ASSERT_TRUE(prevSibling.has_value());
        EXPECT_EQ(prevSibling.value()(), p.value()());
    }

    TEST(NodeTest, ChildAt)
    {
        lxq::NativeNodePtr node = createNode("<div><p>Test</p><span>Test2</span></div>");
        Node div(node);

        auto child = div.ChildAt(1);

        ASSERT_TRUE(child.has_value());
        EXPECT_EQ(child.value()(), lxq::dom::nextSibling(lxq::dom::firstChild(node))); // <span>
        freeNode(node);
    }

    TEST(NodeTest, ChildNum)
    {
        lxq::NativeNodePtr node = createNode("<div><p>Test</p><span>Test2</span></div>");

        Node span(node);

        EXPECT_EQ(span.ChildNum(), 2);

        freeNode(node);
    }

    TEST(NodeTest, Siblings)
    {
        lxq::NativeNodePtr node = createNode("<div><p>Test1</p><div>Test2</div><span>Test3</span></div>");
        lxq::NativeNodePtr pNode = lxq::dom::firstChild(node);
        lxq::NativeNodePtr divNode = lxq::dom::nextSibling(pNode);
        lxq::NativeNodePtr spanNode = lxq::dom::nextSibling(divNode);
        Node p(pNode);
        QueryResult siblings = p.Siblings();

        EXPECT_EQ(siblings.size(), 2);
        auto nodes = siblings();
        EXPECT_TRUE(nodes.find(divNode) != nodes.end());
        EXPECT_TRUE(nodes.find(spanNode) != nodes.end());

        freeNode(node);
    }

    TEST(NodeTest, PrevSiblings)
    {
        lxq::NativeNodePtr node = createNode("<div><p>Test1</p><div>Test2</div><span>Test3</span></div>");
        Node span(lxq::dom::nextSibling(lxq::dom::nextSibling(lxq::dom::firstChild(node))));
        QueryResult prev = span.PrevSiblings();

        EXPECT_EQ(prev.size(), 2);
        freeNode(node);
    }

    TEST(NodeTest, ValidNode)
    {
        lxq::NativeNodePtr node = createNode("<div>Test</div>");
        Node validNode(node);
        EXPECT_TRUE(validNode.valid());
        freeNode(node);

        Node invalidNode(nullptr);
        EXPECT_FALSE(invalidNode.valid());
    }

    TEST(NodeTest, NullNodeAndBoundarySafety)
    {
        Node nil(nullptr);
        EXPECT_FALSE(nil.Parent().has_value());
        EXPECT_FALSE(nil.NextSibling().has_value());
        EXPECT_FALSE(nil.PrevSibling().has_value());
        EXPECT_FALSE(nil.ChildAt(0).has_value());
        EXPECT_EQ(nil.ChildNum(), 0u);
        EXPECT_FALSE(nil.Attribute("id").has_value());
        EXPECT_FALSE(nil.Text().has_value());
        EXPECT_FALSE(nil.OwnText().has_value());
        EXPECT_FALSE(nil.TextNormalized().has_value());
        EXPECT_FALSE(nil.OwnTextNormalized().has_value());
        EXPECT_FALSE(nil.TagName().has_value());
        EXPECT_TRUE(nil.Attributes().empty());
        EXPECT_TRUE(nil.NextSiblings().size() == 0u);
        EXPECT_TRUE(nil.Siblings().size() == 0u);
        EXPECT_TRUE(nil.PrevSiblings().size() == 0u);
        EXPECT_TRUE(nil.Children().size() == 0u);
        EXPECT_FALSE(nil.FirstElementChild().has_value());
        EXPECT_FALSE(nil.LastElementChild().has_value());
        EXPECT_FALSE(nil.HasAttribute("id"));
        EXPECT_FALSE(nil.HasClass("a"));
        EXPECT_TRUE(nil.Classes().empty());
        EXPECT_FALSE(nil.Closest("div").has_value());
        EXPECT_FALSE(nil.Closest(SelectorParser::Create("div")).has_value());

        lxq::NativeNodePtr node = createNode("<div id='only' data-flag='yes'>text</div>");
        Node div(node);
        EXPECT_FALSE(div.ChildAt(0).has_value());
        EXPECT_FALSE(div.FirstElementChild().has_value());
        EXPECT_FALSE(div.LastElementChild().has_value());
        EXPECT_FALSE(div.NextSibling().has_value());
        EXPECT_FALSE(div.PrevSibling().has_value());
        EXPECT_FALSE(div.HasClass(""));
        EXPECT_FALSE(div.HasClass("missing"));
        EXPECT_TRUE(div.Classes().empty());
        EXPECT_TRUE(div.HasAttribute("id"));
        EXPECT_FALSE(div.HasAttribute("missing"));
        EXPECT_FALSE(div.Closest(SelectorPtr{}).has_value());

        auto attrs = div.Attributes();
        EXPECT_EQ(attrs.size(), 2u);
        EXPECT_EQ(attrs["id"], "only");
        EXPECT_EQ(attrs["data-flag"], "yes");
        freeNode(node);
    }

    TEST(NodeTest, ChildrenFirstLastAndNextSiblings)
    {
        lxq::NativeNodePtr node = createNode("<div>text1<p id='a'>1</p>text2<span id='b'>2</span><em id='c'>3</em></div>");
        Node div(node);

        auto children = div.Children();
        ASSERT_EQ(children.size(), 3u);
        EXPECT_EQ(children[0]->Attribute("id"), "a");
        EXPECT_EQ(children[2]->Attribute("id"), "c");

        auto first = div.FirstElementChild();
        ASSERT_TRUE(first.has_value());
        EXPECT_EQ(first->Attribute("id"), "a");

        auto last = div.LastElementChild();
        ASSERT_TRUE(last.has_value());
        EXPECT_EQ(last->Attribute("id"), "c");

        auto nextSibs = first->NextSiblings();
        ASSERT_EQ(nextSibs.size(), 2u);
        EXPECT_EQ(nextSibs[0]->Attribute("id"), "b");
        EXPECT_EQ(nextSibs[1]->Attribute("id"), "c");

        EXPECT_FALSE(div.ChildAt(99).has_value());
        freeNode(node);
    }

    TEST(NodeTest, NodeTypesAndRawNodeNavigation)
    {
#ifdef LXQ_BACKEND_LEXBOR
        GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#else
        Document doc;
        ASSERT_TRUE(doc.parseXmlMemory("<root>hello<!-- note --><item id='i1'>world</item><![CDATA[raw]]></root>"));

        Node root(doc.getRoot());
        ASSERT_TRUE(root.valid());
        EXPECT_EQ(root.NodeType(), XML_ELEMENT_NODE);
        EXPECT_TRUE(root.IsElement());
        EXPECT_FALSE(root.IsText());
        EXPECT_FALSE(root.IsComment());
        EXPECT_FALSE(root.IsCData());
        EXPECT_FALSE(root.IsDocument());
        EXPECT_FALSE(root.IsEmpty());

        auto docParent = root.Parent();
        ASSERT_TRUE(docParent.has_value());
        EXPECT_TRUE(docParent->IsDocument());
        EXPECT_FALSE(root.ParentElement().has_value());

        auto childNodes = root.ChildNodes();
        ASSERT_EQ(childNodes.size(), 4u);

        Node textNode = *childNodes[0];
        EXPECT_TRUE(textNode.IsText());
        EXPECT_EQ(textNode.Content(), "hello");
        EXPECT_EQ(textNode.ParentElement(), root);

        Node commentNode = *childNodes[1];
        EXPECT_TRUE(commentNode.IsComment());
        EXPECT_EQ(commentNode.Content(), " note ");

        Node itemNode = *childNodes[2];
        EXPECT_TRUE(itemNode.IsElement());
        EXPECT_EQ(itemNode.Id(), "i1");

        Node cdataNode = *childNodes[3];
        EXPECT_TRUE(cdataNode.IsCData());
        EXPECT_EQ(cdataNode.Content(), "raw");

        EXPECT_EQ(root.FirstChild(), textNode);
        EXPECT_EQ(root.LastChild(), cdataNode);
        EXPECT_EQ(textNode.NextNode(), commentNode);
        EXPECT_EQ(commentNode.PrevNode(), textNode);
        EXPECT_FALSE(textNode.PrevNode().has_value());
        EXPECT_FALSE(cdataNode.NextNode().has_value());
#endif
    }

    TEST(NodeTest, TreeTraversalAncestorsDescendantsRoot)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<html><body><section id='s'><div id='d'><p id='p1'>A</p><span id='sp'>B</span></div></section></body></html>"));

        auto pOpt = doc.Find("p#p1")[0];
        ASSERT_TRUE(pOpt.has_value());
        Node p = *pOpt;

        auto root = p.Root();
        ASSERT_TRUE(root.has_value());
        EXPECT_EQ(root->TagName(), "html");

        auto parentElem = p.ParentElement();
        ASSERT_TRUE(parentElem.has_value());
        EXPECT_EQ(parentElem->Id(), "d");

        auto ancestors = p.Ancestors();
        ASSERT_EQ(ancestors.size(), 4u);
        EXPECT_EQ(ancestors[0]->TagName(), "div");
        EXPECT_EQ(ancestors[1]->TagName(), "section");
        EXPECT_EQ(ancestors[2]->TagName(), "body");
        EXPECT_EQ(ancestors[3]->TagName(), "html");

        auto secOpt = doc.Find("section#s")[0];
        ASSERT_TRUE(secOpt.has_value());
        auto desc = secOpt->Descendants();
        ASSERT_EQ(desc.size(), 3u);
        EXPECT_EQ(desc[0]->Id(), "d");
        EXPECT_EQ(desc[1]->Id(), "p1");
        EXPECT_EQ(desc[2]->Id(), "sp");
    }

    TEST(NodeTest, ClosestSelfMatchAndSiblingsAcrossTextAndComments)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(
            "<section class='outer'>"
            "  <div id='a' class='card'>A</div>"
            "  <!-- separator -->"
            "  some text"
            "  <div id='b' class='card'>B</div>"
            "  <span id='c'>C</span>"
            "</section>"));

        auto b = doc.Find("#b")[0];
        ASSERT_TRUE(b.has_value());

        // Closest matches self when selector matches current element
        auto selfCard = b->Closest(".card");
        ASSERT_TRUE(selfCard.has_value());
        EXPECT_EQ(selfCard->Id(), "b");

        // Closest climbs to ancestor
        auto outer = b->Closest("section.outer");
        ASSERT_TRUE(outer.has_value());
        EXPECT_EQ(outer->TagName(), "section");

        // Closest returns nullopt when nothing matches
        EXPECT_FALSE(b->Closest(".does-not-exist").has_value());

        // Element siblings skip interleaved text and comments
        auto prevEl = b->PrevSibling();
        ASSERT_TRUE(prevEl.has_value());
        EXPECT_EQ(prevEl->Id(), "a");

        auto nextEl = b->NextSibling();
        ASSERT_TRUE(nextEl.has_value());
        EXPECT_EQ(nextEl->Id(), "c");

        // PrevSiblings / NextSiblings collect only element siblings
        EXPECT_EQ(b->PrevSiblings().size(), 1u);
        EXPECT_EQ(b->NextSiblings().size(), 1u);
    }

} // namespace lxml2query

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
    TEST(NodeTest, Attribute)
    {
        lxq::NativeNodePtr node = createNode("<div id='test' class='class1 class2'>Test</div>");
        Node div(node);
        auto id = div.Attribute("id");
        ASSERT_TRUE(id.has_value());
        EXPECT_EQ(id.value(), "test");
        auto classAttr = div.Attribute("class");
        ASSERT_TRUE(classAttr.has_value());
        EXPECT_EQ(classAttr.value(), "class1 class2");
        auto nonExistent = div.Attribute("nonexistent");
        EXPECT_FALSE(nonExistent.has_value());
        freeNode(node);
    }

    TEST(NodeTest, Text)
    {
        lxq::NativeNodePtr node = createNode("<div>Test <p>Nested</p> text</div>");
        Node div(node);
        auto text = div.Text();
        ASSERT_TRUE(text.has_value());
        EXPECT_EQ(text.value(), "Test Nested text");
        freeNode(node);
    }

    TEST(NodeTest, OwnText)
    {
        lxq::NativeNodePtr node = createNode("<div>Test <p>Nested</p> text</div>");
        Node div(node);

        auto ownText = div.OwnText();
        ASSERT_TRUE(ownText.has_value());
        EXPECT_EQ(ownText.value(), "Test  text");
        freeNode(node);
    }

    TEST(NodeTest, TextNormalized)
    {
        lxq::NativeNodePtr node = createNode("<div> Test  \n\t  Nested \t text\n </div>");
        Node div(node);
        auto textNormalized = div.TextNormalized();
        ASSERT_TRUE(textNormalized.has_value());
        EXPECT_EQ(textNormalized.value(), "Test Nested text");
        freeNode(node);
    }

    TEST(NodeTest, OwnTextNormalized)
    {
        lxq::NativeNodePtr node = createNode("<div> Test  \n\t  <p>Nested</p> \t text\n </div>");
        Node div(node);
        auto ownTextNormalized = div.OwnTextNormalized();
        ASSERT_TRUE(ownTextNormalized.has_value());
        EXPECT_EQ(ownTextNormalized.value(), "Test text");
        freeNode(node);
    }

    TEST(NodeTest, TagName)
    {
        lxq::NativeNodePtr node = createNode("<div>Test</div>");
        Node div(node);
        auto tagName = div.TagName();
        ASSERT_TRUE(tagName.has_value());
        EXPECT_EQ(tagName.value(), "div");
        freeNode(node);
    }

    TEST(NodeTest, HasClassAndClasses)
    {
        lxq::NativeNodePtr node = createNode("<div class='  alpha \t beta \n gamma  '>Content</div>");
        Node div(node);
        EXPECT_TRUE(div.HasClass("alpha"));
        EXPECT_TRUE(div.HasClass("beta"));
        EXPECT_TRUE(div.HasClass("gamma"));
        EXPECT_FALSE(div.HasClass("delta"));

        auto classes = div.Classes();
        ASSERT_EQ(classes.size(), 3);
        EXPECT_EQ(classes[0], "alpha");
        EXPECT_EQ(classes[1], "beta");
        EXPECT_EQ(classes[2], "gamma");
        freeNode(node);
    }

    TEST(NodeTest, Closest)
    {
        lxq::NativeNodePtr node = createNode("<div id='grandparent' class='container'><section id='parent'><p id='child'><span id='target'>Inner</span></p></section></div>");
        lxq::NativeNodePtr targetNode = lxq::dom::firstChild(lxq::dom::firstChild(lxq::dom::firstChild(node))); // <span>
        Node span(targetNode);

        auto closestSpan = span.Closest("span");
        ASSERT_TRUE(closestSpan.has_value());
        EXPECT_EQ(closestSpan->Attribute("id").value_or(""), "target");

        auto closestSection = span.Closest("section");
        ASSERT_TRUE(closestSection.has_value());
        EXPECT_EQ(closestSection->Attribute("id").value_or(""), "parent");

        auto closestContainer = span.Closest(".container");
        ASSERT_TRUE(closestContainer.has_value());
        EXPECT_EQ(closestContainer->Attribute("id").value_or(""), "grandparent");

        auto closestNonExistent = span.Closest("article");
        EXPECT_FALSE(closestNonExistent.has_value());

        freeNode(node);
    }

    TEST(NodeTest, FindStringSelector)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<html><body><p class='test'>Test1</p><div class='test'>Test2</div></body></html>"));
        auto body = doc.Find("body").at(0);
        ASSERT_TRUE(body.has_value());
        QueryResult found = body->Find(".test");
        EXPECT_EQ(found.size(), 2);
        auto nodes = found();
        EXPECT_TRUE(nodes.find(doc.Find("p").at(0)->getRaw()) != nodes.end());
        EXPECT_TRUE(nodes.find(doc.Find("div").at(0)->getRaw()) != nodes.end());
    }

    TEST(NodeTest, FindSelectorPtr)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<html><body><p id='test'>Test1</p></body></html>"));
        auto body = doc.Find("body").at(0);
        ASSERT_TRUE(body.has_value());
        auto selector = std::make_shared<AttributeSelector>(AttributeSelector::Operator::Equals, "id", "test", true);
        QueryResult found = body->Find(selector);
        EXPECT_EQ(found.size(), 1);
        EXPECT_EQ(found.at(0).value()(), doc.Find("p").at(0)->getRaw());
    }

#ifdef LXQ_HAS_XPATH3
    TEST(NodeTest, XPathMethodsOnValidAndNullNodes)
    {
        Node nil(nullptr);
        auto compiled = lxml2::xpath::XPathParser::Create("p");
        lxml2::xpath::XPathContext emptyCtx;
        EXPECT_THROW((void)nil.EvaluateXPath("p"), lxml2::DocumentException);
        EXPECT_THROW((void)nil.EvaluateXPath(compiled), lxml2::DocumentException);
        EXPECT_THROW((void)nil.EvaluateXPath("p", emptyCtx), lxml2::DocumentException);
        EXPECT_THROW((void)nil.FindXPath("p"), lxml2::DocumentException);
        EXPECT_THROW((void)nil.FindXPath(compiled), lxml2::DocumentException);

        Document doc;
        ASSERT_TRUE(doc.parseMemory("<root><box n='5'><p>Hello</p></box></root>"));
        auto boxOpt = doc.Find("box")[0];
        ASSERT_TRUE(boxOpt.has_value());

        EXPECT_EQ(boxOpt->FindXPath(compiled).size(), 1u);
        lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeNode((*boxOpt)()));
        ctx.setVariable("k", lxml2::xpath::XdmValue::fromInteger(7));
        auto sum = boxOpt->EvaluateXPath("xs:integer(@n) + $k", ctx);
        ASSERT_EQ(sum.size(), 1u);
        EXPECT_EQ(sum[0].asAtomic().asInteger(), 12);
    }
#endif

    TEST(NodeTest, NamespacesAndSerialization)
    {
#ifdef LXQ_BACKEND_LIBXML2
        Document xmlDoc;
        ASSERT_TRUE(xmlDoc.parseXmlMemory("<ns:root xmlns:ns='urn:example'><ns:item>val</ns:item><empty/></ns:root>"));
        Node xmlRoot(xmlDoc.getRoot());

        EXPECT_EQ(xmlRoot.LocalName(), "root");
        EXPECT_EQ(xmlRoot.Prefix(), "ns");
        EXPECT_EQ(xmlRoot.NamespaceUri(), "urn:example");

        auto emptyOpt = xmlRoot.LastElementChild();
        ASSERT_TRUE(emptyOpt.has_value());
        EXPECT_TRUE(emptyOpt->IsEmpty());
        EXPECT_FALSE(emptyOpt->Prefix().has_value());
        EXPECT_FALSE(emptyOpt->NamespaceUri().has_value());

        EXPECT_EQ(xmlRoot.OuterHtml(), "<ns:root xmlns:ns=\"urn:example\"><ns:item>val</ns:item><empty/></ns:root>");
        EXPECT_EQ(xmlRoot.InnerHtml(), "<ns:item>val</ns:item><empty/>");
#endif

        Document htmlDoc;
        ASSERT_TRUE(htmlDoc.parseMemory("<div id='box'><span>Hi</span><!--c--></div>"));
        auto boxOpt = htmlDoc.Find("div#box")[0];
        ASSERT_TRUE(boxOpt.has_value());
        EXPECT_EQ(boxOpt->OuterHtml(), "<div id=\"box\"><span>Hi</span><!--c--></div>");
        EXPECT_EQ(boxOpt->InnerHtml(), "<span>Hi</span><!--c-->");
    }

    TEST(NodeTest, NullSafetyForNewMethods)
    {
        Node nil(nullptr);
        Node nil2(nullptr);

        EXPECT_TRUE(nil == nil2);
        EXPECT_FALSE(nil != nil2);
        EXPECT_EQ(nil.GetNodeType(), lxq::NodeType::Unknown);
#ifdef LXQ_BACKEND_LIBXML2
        EXPECT_FALSE(nil.NodeType().has_value());
#endif
        EXPECT_FALSE(nil.IsElement());
        EXPECT_FALSE(nil.IsText());
        EXPECT_FALSE(nil.IsComment());
        EXPECT_FALSE(nil.IsCData());
        EXPECT_FALSE(nil.IsDocument());
        EXPECT_TRUE(nil.IsEmpty());
        EXPECT_FALSE(nil.Content().has_value());
        EXPECT_FALSE(nil.ParentElement().has_value());
        EXPECT_FALSE(nil.Root().has_value());
        EXPECT_FALSE(nil.FirstChild().has_value());
        EXPECT_FALSE(nil.LastChild().has_value());
        EXPECT_FALSE(nil.NextNode().has_value());
        EXPECT_FALSE(nil.PrevNode().has_value());
        EXPECT_TRUE(nil.ChildNodes().empty());
        EXPECT_TRUE(nil.Ancestors().empty());
        EXPECT_TRUE(nil.Descendants().empty());
        EXPECT_FALSE(nil.LocalName().has_value());
        EXPECT_FALSE(nil.Prefix().has_value());
        EXPECT_FALSE(nil.NamespaceUri().has_value());
        EXPECT_FALSE(nil.Id().has_value());
        EXPECT_FALSE(nil.OuterHtml().has_value());
        EXPECT_FALSE(nil.InnerHtml().has_value());

#ifdef LXQ_HAS_XPATH3
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<root><item>1</item></root>"));
        auto boxOpt = doc.Find("item").front();
        ASSERT_TRUE(boxOpt.has_value());
        lxml2::xpath::XPathExprPtr nullExpr;
        EXPECT_THROW((void)boxOpt->EvaluateXPath(nullExpr), lxml2::XPathException);
        EXPECT_THROW((void)boxOpt->FindXPath(nullExpr), lxml2::XPathException);
#endif
    }

    TEST(NodeTest, ZeroAllocPredicatesViewsAndTraversal)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(
            "<html><body>"
            "<div id='box'>hello<!--c--><span>world</span><em>!</em></div>"
            "</body></html>"));

        auto box = doc.Find("#box")[0];
        ASSERT_TRUE(box.has_value());

        EXPECT_TRUE(box->IsTag("DIV"));
        EXPECT_TRUE(box->IsTag("div"));
        EXPECT_FALSE(box->IsTag("span"));
        EXPECT_EQ(box->LocalNameView(), "div");
        EXPECT_TRUE(box->IsHtml());
        EXPECT_FALSE(box->IsNamespace());
        EXPECT_FALSE(box->IsBlank());

        auto docNode = box->DocumentNode();
        ASSERT_TRUE(docNode.has_value());
        EXPECT_TRUE(docNode->IsDocument());

        // FirstChild is a text node: check TextData() and LocalNameView()
        auto first = box->FirstChild();
        ASSERT_TRUE(first.has_value());
        EXPECT_TRUE(first->IsText());
        EXPECT_EQ(first->TextData(), "hello");
        EXPECT_TRUE(first->LocalNameView().empty());

        // Zero-allocation ForEachChild (all nodes)
        std::vector<lxq::NodeType> types;
        box->ForEachChild([&types](const Node &child)
                          { types.push_back(child.GetNodeType()); });
        ASSERT_EQ(types.size(), 4u);
        EXPECT_EQ(types[0], lxq::NodeType::Text);
        EXPECT_EQ(types[1], lxq::NodeType::Comment);
        EXPECT_EQ(types[2], lxq::NodeType::Element);
        EXPECT_EQ(types[3], lxq::NodeType::Element);

        // Zero-allocation ForEachChildReverse with early stop
        std::vector<std::string> revTags;
        box->ForEachElementChildReverse([&revTags](const Node &child)
                                        {
                                            revTags.emplace_back(child.LocalNameView());
                                            return false; // stop after first
                                        });
        ASSERT_EQ(revTags.size(), 1u);
        EXPECT_EQ(revTags[0], "em");

        // ForEachElementChild full iteration
        std::vector<std::string> fwdTags;
        box->ForEachElementChild([&fwdTags](const Node &child)
                                 { fwdTags.emplace_back(child.LocalNameView()); });
        ASSERT_EQ(fwdTags.size(), 2u);
        EXPECT_EQ(fwdTags[0], "span");
        EXPECT_EQ(fwdTags[1], "em");

        // OuterXml / InnerXml
        auto outerXml = box->OuterXml();
        auto innerXml = box->InnerXml();
        ASSERT_TRUE(outerXml.has_value());
        ASSERT_TRUE(innerXml.has_value());
        EXPECT_NE(outerXml->find("<div id=\"box\">"), std::string::npos);
        EXPECT_NE(innerXml->find("<span>world</span>"), std::string::npos);
    }

    TEST(NodeTest, ScraperCrawlerHelpers)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(
            "<html><body>"
            "<ul id='list'>"
            "  text"
            "  <li class='item active' data-id='1'><a href='/one'>One</a></li>"
            "  <li class='item' data-id='2'><a href='/two'>Two</a></li>"
            "  <li class='item' data-id='3'></li>"
            "</ul>"
            "</body></html>"));

        auto list = doc.FindFirst("#list");
        ASSERT_TRUE(list.has_value());
        EXPECT_TRUE(list->HasChildren());
        EXPECT_TRUE(list->HasElementChildren());
        EXPECT_EQ(list->Depth(), 2u); // html(0) -> body(1) -> ul(2)
        EXPECT_EQ(doc.root()->Depth(), 0u);
        EXPECT_EQ(doc.documentNode()->Depth(), 0u);

        // Matches(string_view) and Matches(SelectorPtr)
        EXPECT_TRUE(list->Matches("ul#list"));
        EXPECT_FALSE(list->Matches("div"));
        auto activeSel = SelectorParser::Create("li.active");
        auto firstLi = list->FindFirst("li");
        ASSERT_TRUE(firstLi.has_value());
        EXPECT_TRUE(firstLi->Matches(activeSel));
        EXPECT_EQ(firstLi->ElementIndex(), 0u);

        auto secondLi = firstLi->NextSibling();
        ASSERT_TRUE(secondLi.has_value());
        EXPECT_FALSE(secondLi->Matches(activeSel));
        EXPECT_EQ(secondLi->ElementIndex(), 1u);

        // FindFirst returns first in document order and nullopt when missing
        auto firstLink = list->FindFirst("a");
        ASSERT_TRUE(firstLink.has_value());
        EXPECT_EQ(firstLink->Text(), "One");
        EXPECT_FALSE(firstLink->HasElementChildren());
        EXPECT_TRUE(firstLink->HasChildren()); // text node
        EXPECT_FALSE(list->FindFirst(".nonexistent").has_value());

        // ForEachAttribute
        std::vector<std::pair<std::string, std::string>> attrs;
        firstLi->ForEachAttribute([&attrs](std::string_view k, const std::string &v)
                                  { attrs.emplace_back(std::string(k), v); });
        ASSERT_EQ(attrs.size(), 2u);

        // ForEachElementDescendant with early stop
        std::vector<std::string> tags;
        list->ForEachElementDescendant([&tags](const Node &n)
                                       {
                                           tags.emplace_back(n.LocalNameView());
                                           return n.LocalNameView() != "a"; // stop at first <a>
                                       });
        ASSERT_EQ(tags.size(), 2u);
        EXPECT_EQ(tags[0], "li");
        EXPECT_EQ(tags[1], "a");

        // ForEachDescendant visits text + element nodes
        std::size_t nodeCount = 0;
        firstLi->ForEachDescendant([&nodeCount](const Node &) { ++nodeCount; });
        EXPECT_EQ(nodeCount, 2u); // <a> and "One"
    }
} // namespace lxml2query

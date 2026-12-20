#include "BrowserTestHelpers.hpp"

TEST(BrowserBackendTest, DomTraversalAndMetadata)
{
	Document doc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());
	ASSERT_TRUE(doc.isValid());
	EXPECT_TRUE(doc.isHtml());

	auto docNode = doc.documentNode();
	ASSERT_TRUE(docNode.has_value());
	EXPECT_TRUE(docNode->IsDocument());

	auto root = doc.root();
	ASSERT_TRUE(root.has_value());
	EXPECT_EQ(root->LocalName(), "html");
	EXPECT_EQ(root->TagName(), "html");

	auto body = doc.FindFirst("body");
	ASSERT_TRUE(body.has_value());
	EXPECT_TRUE(body->HasClass("main"));
	EXPECT_TRUE(body->HasClass("dark"));
	EXPECT_FALSE(body->HasClass("missing"));

	const auto classes = body->Classes();
	ASSERT_EQ(classes.size(), 2u);
	EXPECT_EQ(classes[0], "main");
	EXPECT_EQ(classes[1], "dark");

	auto p = doc.FindFirst("p");
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->Text(), "Hello World!");
	EXPECT_EQ(p->OwnText(), "Hello !");
	EXPECT_EQ(p->Attribute("data-note"), "a<b & \"c\"");
	EXPECT_FALSE(p->Attribute("nonexistent").has_value());
	EXPECT_TRUE(p->HasAttribute("data-note"));
	EXPECT_FALSE(p->HasAttribute("nonexistent"));

	auto strong = p->FirstElementChild();
	ASSERT_TRUE(strong.has_value());
	EXPECT_EQ(strong->LocalName(), "strong");
	ASSERT_TRUE(strong->ParentElement().has_value());
	EXPECT_EQ(strong->ParentElement()->LocalName(), "p");

	auto firstText = p->FirstChild();
	ASSERT_TRUE(firstText.has_value());
	EXPECT_TRUE(firstText->IsText());
	EXPECT_EQ(firstText->TextData(), "Hello ");
	EXPECT_FALSE(lxq::dom::isBlankNode(firstText->getRaw()));

	auto lastText = p->LastChild();
	ASSERT_TRUE(lastText.has_value());
	EXPECT_TRUE(lastText->IsText());
	EXPECT_EQ(lastText->TextData(), "!");
}

TEST(BrowserBackendTest, AttributesAndNamespaces)
{
	Document doc = Document::fromBrowserSnapshot(buildSampleXmlSnapshot());
	ASSERT_TRUE(doc.isValid());
	EXPECT_FALSE(doc.isHtml());

	auto root = doc.root();
	ASSERT_TRUE(root.has_value());
	EXPECT_EQ(root->LocalName(), "catalog");
	EXPECT_EQ(root->Prefix(), "ns");
	EXPECT_EQ(root->NamespaceUri(), "urn:example:catalog");
	EXPECT_EQ(lxq::dom::qualifiedName(root->getRaw()), "ns:catalog");

	auto item = doc.FindFirst("item");
	ASSERT_TRUE(item.has_value());
	const auto attrs = item->Attributes();
	ASSERT_EQ(attrs.size(), 2u);
	EXPECT_EQ(attrs.at("id"), "42");
	EXPECT_EQ(attrs.at("lang"), "en");

	lxq::NativeAttrPtr a = lxq::dom::firstAttr(item->getRaw());
	ASSERT_NE(a, nullptr);
	EXPECT_EQ(lxq::dom::attrLocalName(a), "id");
	EXPECT_EQ(lxq::dom::attrValue(a, doc.getNativeDoc()), "42");
	EXPECT_EQ(lxq::dom::attrParent(a), item->getRaw());

	a = lxq::dom::nextAttr(a);
	ASSERT_NE(a, nullptr);
	EXPECT_EQ(lxq::dom::attrLocalName(a), "lang");
	EXPECT_EQ(lxq::dom::attrPrefix(a), "xml");
	EXPECT_EQ(lxq::dom::attrNamespaceUri(a), "http://www.w3.org/XML/1998/namespace");
	EXPECT_EQ(lxq::dom::nextAttr(a), nullptr);
}

TEST(BrowserBackendTest, SerializationHtmlAndXml)
{
	Document htmlDoc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());
	auto p = htmlDoc.FindFirst("p");
	ASSERT_TRUE(p.has_value());
	EXPECT_EQ(p->OuterHtml(), "<p data-note=\"a&lt;b &amp; &quot;c&quot;\">Hello <strong>World</strong>!</p>");
	EXPECT_EQ(p->InnerHtml(), "Hello <strong>World</strong>!");

	auto br = htmlDoc.FindFirst("br");
	ASSERT_TRUE(br.has_value());
	EXPECT_EQ(br->OuterHtml(), "<br>");

	auto script = htmlDoc.FindFirst("script");
	ASSERT_TRUE(script.has_value());
	EXPECT_EQ(script->OuterHtml(), "<script>if (a < b && c > d) {}</script>");

	Document xmlDoc = Document::fromBrowserSnapshot(buildSampleXmlSnapshot());
	auto root = xmlDoc.root();
	ASSERT_TRUE(root.has_value());
	EXPECT_EQ(root->OuterXml(), "<ns:catalog version=\"1.0\"><ns:item id=\"42\" "
	                            "xml:lang=\"en\"><![CDATA[<raw>&data</raw>]]></ns:item></ns:catalog>");
	EXPECT_EQ(root->InnerXml(), "<ns:item id=\"42\" xml:lang=\"en\"><![CDATA[<raw>&data</raw>]]></ns:item>");
}

TEST(BrowserBackendTest, CssSelectorsAndExtendedPseudoClasses)
{
	Document doc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());

	EXPECT_EQ(doc.Find("nav#top-nav ul > li.item").size(), 2u);
	EXPECT_EQ(doc.Find("li[data-active='true'] > a").size(), 1u);
	EXPECT_EQ(doc.Find("li:contains('About')").size(), 1u);
	EXPECT_EQ(doc.Find("li:has(a[href^='/home'])").size(), 1u);
	EXPECT_EQ(doc.Find("a[href~=''] ").size(), 0u);
	EXPECT_EQ(doc.Find("li:not([data-active='true'])").size(), 1u);

	auto a2 = doc.FindFirst("a[href*='about']");
	ASSERT_TRUE(a2.has_value());
	EXPECT_TRUE(a2->Matches("a[href^='/about']"));
	auto closestNav = a2->Closest("nav");
	ASSERT_TRUE(closestNav.has_value());
	EXPECT_EQ(closestNav->Id(), "top-nav");
}

#ifdef LXQ_HAS_XPATH3
TEST(BrowserBackendTest, XPath31Evaluation)
{
	Document doc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());

	auto links = doc.FindXPath("//li[@data-active='true']/a");
	ASSERT_EQ(links.size(), 1u);
	ASSERT_TRUE(links.at(0).has_value());
	EXPECT_EQ(links.at(0)->Text(), "Home");
	EXPECT_EQ(links.at(0)->Attribute("href"), "/home");

	auto countVal = doc.EvaluateXPath("count(//ul/li)");
	EXPECT_EQ(countVal.stringValue(), "2");

	auto joined = doc.EvaluateXPath("string-join(//ul/li/a, ',')");
	EXPECT_EQ(joined.stringValue(), "Home,About Us");

	auto svgCircle = doc.FindXPath("//*[local-name()='circle' and @r='10']");
	ASSERT_EQ(svgCircle.size(), 1u);
	ASSERT_TRUE(svgCircle.at(0).has_value());
	EXPECT_EQ(svgCircle.at(0)->NamespaceUri(), "http://www.w3.org/2000/svg");
}
#endif

TEST(BrowserBackendTest, DomBrowserHeaderNullEmptyAndCaseAwareAccessors)
{
	// Null / file parse stubs
	EXPECT_EQ(lxq::dom::parseHtmlFile("any.html"), nullptr);
	EXPECT_EQ(lxq::dom::parseXmlFile("any.xml"), nullptr);
	EXPECT_EQ(lxq::dom::docRoot(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::docAsNode(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::ownerDoc(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::nodeType(nullptr), lxq::NodeType::Unknown);
	EXPECT_FALSE(lxq::dom::isHtmlDoc(nullptr));
	EXPECT_FALSE(lxq::dom::isBlankNode(nullptr));
	EXPECT_EQ(lxq::dom::parent(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::firstChild(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::lastChild(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::nextSibling(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::prevSibling(nullptr), nullptr);
	EXPECT_TRUE(lxq::dom::localName(nullptr).empty());
	EXPECT_TRUE(lxq::dom::prefix(nullptr).empty());
	EXPECT_TRUE(lxq::dom::namespaceUri(nullptr).empty());
	EXPECT_TRUE(lxq::dom::textData(nullptr).empty());
	EXPECT_EQ(lxq::dom::firstAttr(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::nextAttr(nullptr), nullptr);
	EXPECT_TRUE(lxq::dom::attrLocalName(nullptr).empty());
	EXPECT_TRUE(lxq::dom::attrPrefix(nullptr).empty());
	EXPECT_TRUE(lxq::dom::attrNamespaceUri(nullptr).empty());
	EXPECT_EQ(lxq::dom::attrValue(nullptr, nullptr), "");
	EXPECT_EQ(lxq::dom::attrParent(nullptr), nullptr);
	EXPECT_FALSE(lxq::dom::getAttribute(nullptr, "id").has_value());
	EXPECT_FALSE(lxq::dom::hasAttribute(nullptr, "id"));
	EXPECT_FALSE(lxq::dom::hasAttributeCaseAware(nullptr, "id", true));
	EXPECT_FALSE(lxq::dom::attrValueEquals(nullptr, "id", "x", true));
	EXPECT_FALSE(lxq::dom::compareDocumentOrderFast(nullptr, nullptr).has_value());

	std::size_t visited = 0;
	lxq::dom::forEachDescendant(nullptr, [&](lxq::NativeNodePtr) { ++visited; });
	EXPECT_EQ(visited, 0u);

	Document doc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());
	Document doc2 = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());
	auto nav = doc.FindFirst("nav");
	auto body = doc.FindFirst("body");
	auto nav2 = doc2.FindFirst("nav");
	ASSERT_TRUE(nav.has_value() && body.has_value() && nav2.has_value());

	// Non-element node checks
	auto txtNode = lxq::dom::firstChild((*doc.FindFirst("title"))());
	ASSERT_NE(txtNode, nullptr);
	EXPECT_EQ(lxq::dom::firstAttr(txtNode), nullptr);
	EXPECT_FALSE(lxq::dom::getAttribute(txtNode, "id").has_value());
	EXPECT_FALSE(lxq::dom::hasAttribute(txtNode, "id"));
	EXPECT_FALSE(lxq::dom::hasAttributeCaseAware(txtNode, "id", false));
	EXPECT_FALSE(lxq::dom::attrValueEquals(txtNode, "id", "x", false));

	// Empty key & case-insensitive / case-sensitive attribute matching
	EXPECT_FALSE(lxq::dom::getAttribute((*nav)(), "").has_value());
	EXPECT_FALSE(lxq::dom::hasAttribute((*nav)(), ""));
	EXPECT_TRUE(lxq::dom::hasAttribute((*nav)(), "id"));
	EXPECT_FALSE(lxq::dom::hasAttribute((*nav)(), "missing"));
	EXPECT_FALSE(lxq::dom::hasAttributeCaseAware((*nav)(), "", true));
	EXPECT_TRUE(lxq::dom::hasAttributeCaseAware((*nav)(), "ID", true));
	EXPECT_FALSE(lxq::dom::hasAttributeCaseAware((*nav)(), "ID", false));
	EXPECT_FALSE(lxq::dom::hasAttributeCaseAware((*nav)(), "IDX", true));
	EXPECT_FALSE(lxq::dom::hasAttributeCaseAware((*nav)(), "ZZ", true));

	EXPECT_FALSE(lxq::dom::attrValueEquals((*nav)(), "", "top-nav", true));
	EXPECT_TRUE(lxq::dom::attrValueEquals((*nav)(), "ID", "top-nav", true));
	EXPECT_FALSE(lxq::dom::attrValueEquals((*nav)(), "ID", "top-nav", false));
	EXPECT_FALSE(lxq::dom::attrValueEquals((*nav)(), "id", "other", false));
	EXPECT_FALSE(lxq::dom::attrValueEquals((*nav)(), "missing", "x", true));
	EXPECT_FALSE(lxq::dom::attrValueEquals((*nav)(), "idx", "x", true));

	// Document order fast path: same, less, greater, cross-doc
	EXPECT_EQ(lxq::dom::compareDocumentOrderFast((*nav)(), (*nav)()), 0);
	EXPECT_EQ(lxq::dom::compareDocumentOrderFast((*body)(), (*nav)()), -1);
	EXPECT_EQ(lxq::dom::compareDocumentOrderFast((*nav)(), (*body)()), 1);
	EXPECT_FALSE(lxq::dom::compareDocumentOrderFast((*nav)(), (*nav2)()).has_value());

	// Non-contiguous doc fallback in forEachDescendant + non-contiguous compareDocumentOrderFast
	lxq::NativeDocPtr rawDoc = doc.getNativeDoc();
	const bool prevContig = rawDoc->is_preorder_contiguous;
	rawDoc->is_preorder_contiguous = false;
	EXPECT_FALSE(lxq::dom::compareDocumentOrderFast((*body)(), (*nav)()).has_value());
	std::size_t fallbackCount = 0;
	lxq::dom::forEachDescendant((*nav)(), [&](lxq::NativeNodePtr) { ++fallbackCount; });
	EXPECT_GT(fallbackCount, 0u);
	rawDoc->is_preorder_contiguous = prevContig;

	// Qualified name with prefix vs empty prefix
	EXPECT_EQ(lxq::dom::qualifiedName((*nav)()), "nav");
	auto circle = doc.FindFirst("circle");
	ASSERT_TRUE(circle.has_value());
	EXPECT_EQ(lxq::dom::qualifiedName((*circle)()), "s:circle");
	EXPECT_TRUE(lxq::dom::nodeContent((*circle)()).empty());
}



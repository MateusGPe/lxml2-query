#include "lxml2-query.h"
#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace
{

lxq::browser::SnapshotData buildSampleHtmlSnapshot()
{
	lxq::browser::SnapshotBuilder b(true);
	const uint32_t docIdx = b.addNode(lxq::NodeType::HtmlDocument, 0);
	const uint32_t htmlIdx = b.addElement(docIdx, "html");
	const uint32_t headIdx = b.addElement(htmlIdx, "head");
	const uint32_t titleIdx = b.addElement(headIdx, "title");
	b.addText(titleIdx, "Test Page");
	b.addElement(headIdx, "meta", {{"charset", "utf-8"}});

	const uint32_t bodyIdx = b.addElement(htmlIdx, "body", {{"class", "main dark"}});
	const uint32_t navIdx = b.addElement(bodyIdx, "nav", {{"id", "top-nav"}});
	const uint32_t ulIdx = b.addElement(navIdx, "ul");

	const uint32_t li1 = b.addElement(ulIdx, "li", {{"data-active", "true"}, {"class", "item first"}});
	const uint32_t a1 = b.addElement(li1, "a", {{"href", "/home"}});
	b.addText(a1, "Home");

	const uint32_t li2 = b.addElement(ulIdx, "li", {{"data-active", "false"}, {"class", "item"}});
	const uint32_t a2 = b.addElement(li2, "a", {{"href", "/about?x=1&y=2"}});
	b.addText(a2, "About Us");

	b.addComment(bodyIdx, " footer note ");
	const uint32_t pIdx = b.addElement(bodyIdx, "p", {{"data-note", "a<b & \"c\""}});
	b.addText(pIdx, "Hello ");
	const uint32_t strongIdx = b.addElement(pIdx, "strong");
	b.addText(strongIdx, "World");
	b.addText(pIdx, "!");

	const uint32_t brIdx = b.addElement(bodyIdx, "br");
	(void)brIdx;

	const uint32_t scriptIdx = b.addElement(bodyIdx, "script");
	b.addText(scriptIdx, "if (a < b && c > d) {}");

	const uint32_t svgIdx = b.addElementNs(bodyIdx, "svg", "", "http://www.w3.org/2000/svg");
	b.addElementNs(svgIdx, "circle", "s", "http://www.w3.org/2000/svg", {{"r", "10"}});

	b.setDocNode(docIdx);
	b.setRootNode(htmlIdx);
	return b.build();
}

lxq::browser::SnapshotData buildSampleXmlSnapshot()
{
	lxq::browser::SnapshotBuilder b(false);
	const uint32_t docIdx = b.addNode(lxq::NodeType::Document, 0);
	b.addProcessingInstruction(docIdx, "xml-stylesheet", "type=\"text/xsl\" href=\"style.xsl\"");
	const uint32_t rootIdx = b.addElementNs(docIdx, "catalog", "ns", "urn:example:catalog", {{"version", "1.0"}});
	const uint32_t itemIdx = b.addElementNs(rootIdx, "item", "ns", "urn:example:catalog", {{"id", "42"}},
	                                        {{"xml", "http://www.w3.org/XML/1998/namespace", "lang", "en"}});
	b.addCData(itemIdx, "<raw>&data</raw>");
	b.setDocNode(docIdx);
	b.setRootNode(rootIdx);
	return b.build();
}

} // namespace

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

TEST(BrowserBackendTest, LifecycleDirtyFlagAndFragmentRoot)
{
	Document doc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());
	EXPECT_FALSE(doc.isStale());
	EXPECT_FALSE(doc.syncIfStale());

	lxq::browser::markStale(doc.getNativeDoc());
	EXPECT_TRUE(doc.isStale());

	Document moved = std::move(doc);
	EXPECT_TRUE(moved.isValid());
	EXPECT_TRUE(moved.isStale());

	// DocumentFragment / ShadowRoot style snapshot (no Document node)
	lxq::browser::SnapshotBuilder frag(true);
	const uint32_t fragRoot = frag.addElement(0, "div", {{"id", "shadow-host"}});
	const uint32_t span = frag.addElement(fragRoot, "span");
	frag.addText(span, "inside shadow");
	frag.setDocNode(0);
	frag.setRootNode(fragRoot);

	Document fragDoc = Document::fromBrowserSnapshot(frag.build());
	ASSERT_TRUE(fragDoc.isValid());
	EXPECT_FALSE(fragDoc.documentNode().has_value());
	auto hit = fragDoc.FindFirst("span");
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(hit->Text(), "inside shadow");
}

TEST(BrowserBackendTest, RejectsMalformedAndResourceExhaustingSnapshots)
{
	// Empty snapshot
	{
		lxq::browser::SnapshotData empty;
		Document doc = Document::fromBrowserSnapshot(std::move(empty));
		EXPECT_FALSE(doc.isValid());
	}

	// Out-of-bounds string offset / integer overflow
	{
		lxq::browser::SnapshotData snap = buildSampleHtmlSnapshot();
		snap.nodes[1].name_off = std::numeric_limits<uint32_t>::max() - 2u;
		snap.nodes[1].name_len = 10u;
		Document doc = Document::fromBrowserSnapshot(std::move(snap));
		EXPECT_FALSE(doc.isValid());
	}

	// Out-of-bounds parent index
	{
		lxq::browser::SnapshotData snap = buildSampleHtmlSnapshot();
		snap.nodes[2].parent_idx = 999999u;
		Document doc = Document::fromBrowserSnapshot(std::move(snap));
		EXPECT_FALSE(doc.isValid());
	}

	// Cyclic parent chain
	{
		lxq::browser::SnapshotData snap = buildSampleHtmlSnapshot();
		snap.nodes[1].parent_idx = 2u;
		snap.nodes[2].parent_idx = 1u;
		Document doc = Document::fromBrowserSnapshot(std::move(snap));
		EXPECT_FALSE(doc.isValid());
	}

	// Cyclic sibling chain
	{
		lxq::browser::SnapshotData snap = buildSampleHtmlSnapshot();
		snap.nodes[2].next_sibling_idx = 2u;
		Document doc = Document::fromBrowserSnapshot(std::move(snap));
		EXPECT_FALSE(doc.isValid());
	}

	// Exceeding kMaxNodes
	{
		lxq::browser::SnapshotData snap;
		snap.nodes.resize(lxq::browser::kMaxNodes + 2u);
		snap.root_node_idx = 1u;
		Document doc = Document::fromBrowserSnapshot(std::move(snap));
		EXPECT_FALSE(doc.isValid());
	}
}

TEST(BrowserBackendTest, LiveStateFlagsOverrideStaticAttributes)
{
	lxq::browser::SnapshotBuilder b(true);
	const uint32_t docIdx = b.addNode(lxq::NodeType::HtmlDocument, 0);
	const uint32_t htmlIdx = b.addElement(docIdx, "html");
	const uint32_t bodyIdx = b.addElement(htmlIdx, "body");

	// Checkbox without 'checked' attribute, but live checked + indeterminate
	const uint32_t cbLiveChecked = b.addElement(bodyIdx, "input", {{"id", "cb1"}, {"type", "checkbox"}});
	b.setNodeFlags(cbLiveChecked, lxq::browser::kNodeFlagLiveStateValid | lxq::browser::kNodeFlagChecked |
	                                  lxq::browser::kNodeFlagIndeterminate);

	// Checkbox WITH 'checked' attribute, but live unchecked
	const uint32_t cbLiveUnchecked =
	    b.addElement(bodyIdx, "input", {{"id", "cb2"}, {"type", "checkbox"}, {"checked", ""}});
	b.setNodeFlags(cbLiveUnchecked, lxq::browser::kNodeFlagLiveStateValid);

	// Option without 'selected' attribute, but live selected
	const uint32_t selIdx = b.addElement(bodyIdx, "select", {{"id", "sel"}});
	const uint32_t optIdx = b.addElement(selIdx, "option", {{"id", "opt1"}});
	b.setNodeFlags(optIdx, lxq::browser::kNodeFlagLiveStateValid | lxq::browser::kNodeFlagSelected);

	// Fieldset with live disabled flag disables child input even if child liveDisabled is false
	const uint32_t fsIdx = b.addElement(bodyIdx, "fieldset", {{"id", "fs"}});
	b.setNodeFlags(fsIdx, lxq::browser::kNodeFlagLiveStateValid | lxq::browser::kNodeFlagDisabled);
	const uint32_t fsInput = b.addElement(fsIdx, "input", {{"id", "fs-in"}, {"type", "text"}});
	b.setNodeFlags(fsInput, lxq::browser::kNodeFlagLiveStateValid);

	// Input with placeholder + liveHasValue vs empty
	const uint32_t phTyped = b.addElement(bodyIdx, "input", {{"id", "ph1"}, {"type", "text"}, {"placeholder", "Name"}});
	b.setNodeFlags(phTyped, lxq::browser::kNodeFlagLiveStateValid | lxq::browser::kNodeFlagHasValue);
	const uint32_t phEmpty =
	    b.addElement(bodyIdx, "input", {{"id", "ph2"}, {"type", "text"}, {"placeholder", "Email"}, {"value", "x"}});
	b.setNodeFlags(phEmpty, lxq::browser::kNodeFlagLiveStateValid);

	// Input with liveReadOnly
	const uint32_t roInput = b.addElement(bodyIdx, "input", {{"id", "ro1"}, {"type", "text"}});
	b.setNodeFlags(roInput, lxq::browser::kNodeFlagLiveStateValid | lxq::browser::kNodeFlagReadOnly);

	// Details with liveOpen
	const uint32_t detOpen = b.addElement(bodyIdx, "details", {{"id", "det1"}});
	b.setNodeFlags(detOpen, lxq::browser::kNodeFlagLiveStateValid | lxq::browser::kNodeFlagOpen);
	const uint32_t detClosed = b.addElement(bodyIdx, "details", {{"id", "det2"}, {"open", ""}});
	b.setNodeFlags(detClosed, lxq::browser::kNodeFlagLiveStateValid);

	b.setDocNode(docIdx);
	b.setRootNode(htmlIdx);

	Document doc = Document::fromBrowserSnapshot(b.build());
	ASSERT_TRUE(doc.isValid());

	// :checked
	auto checked = doc.Find(":checked");
	ASSERT_EQ(checked.size(), 2u);
	EXPECT_EQ(checked.at(0)->Id(), "cb1");
	EXPECT_EQ(checked.at(1)->Id(), "opt1");

	// :indeterminate
	auto indet = doc.Find("#cb1:indeterminate");
	EXPECT_EQ(indet.size(), 1u);

	// :disabled via fieldset live flag
	EXPECT_EQ(doc.Find("#fs-in:disabled").size(), 1u);
	EXPECT_EQ(doc.Find("#fs-in:enabled").size(), 0u);

	// :placeholder-shown & :blank
	EXPECT_EQ(doc.Find("#ph1:placeholder-shown").size(), 0u);
	EXPECT_EQ(doc.Find("#ph1:blank").size(), 0u);
	EXPECT_EQ(doc.Find("#ph2:placeholder-shown").size(), 1u);
	EXPECT_EQ(doc.Find("#ph2:blank").size(), 1u);

	// :read-only / :read-write
	EXPECT_EQ(doc.Find("#ro1:read-only").size(), 1u);
	EXPECT_EQ(doc.Find("#ro1:read-write").size(), 0u);

	// :open / :closed
	EXPECT_EQ(doc.Find("#det1:open").size(), 1u);
	EXPECT_EQ(doc.Find("#det1:closed").size(), 0u);
	EXPECT_EQ(doc.Find("#det2:open").size(), 0u);
	EXPECT_EQ(doc.Find("#det2:closed").size(), 1u);
}

TEST(BrowserBackendTest, AutoSyncClearsStaleOnQueriesWhenEnabled)
{
	Document doc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());
	ASSERT_TRUE(doc.isValid());
	EXPECT_FALSE(doc.autoSync());

	lxq::browser::markStale(doc.getNativeDoc());
	EXPECT_TRUE(doc.isStale());
	// autoSync disabled -> Find leaves document stale
	EXPECT_EQ(doc.Find("body").size(), 1u);
	EXPECT_TRUE(doc.isStale());

	doc.setAutoSync(true);
	EXPECT_TRUE(doc.autoSync());
	Document moved = std::move(doc);
	EXPECT_TRUE(moved.autoSync());

	// autoSync enabled -> Find / FindFirst / EvaluateXPath invoke syncIfStale()
	EXPECT_EQ(moved.Find("body").size(), 1u);
	EXPECT_FALSE(moved.isStale());

	lxq::browser::markStale(moved.getNativeDoc());
	EXPECT_TRUE(moved.isStale());
	EXPECT_TRUE(moved.FindFirst("body").has_value());
	EXPECT_FALSE(moved.isStale());

#ifdef LXQ_HAS_XPATH3
	lxq::browser::markStale(moved.getNativeDoc());
	EXPECT_TRUE(moved.isStale());
	EXPECT_EQ(moved.EvaluateXPath("count(//body)").stringValue(), "1");
	EXPECT_FALSE(moved.isStale());
#endif

	// root() and documentNode() also trigger autoSync when enabled
	lxq::browser::markStale(moved.getNativeDoc());
	EXPECT_TRUE(moved.isStale());
	EXPECT_TRUE(moved.root().has_value());
	EXPECT_FALSE(moved.isStale());

	lxq::browser::markStale(moved.getNativeDoc());
	EXPECT_TRUE(moved.isStale());
	EXPECT_TRUE(moved.documentNode().has_value());
	EXPECT_FALSE(moved.isStale());

	// Raw native getters remain non-syncing
	lxq::browser::markStale(moved.getNativeDoc());
	EXPECT_TRUE(moved.isStale());
	EXPECT_NE(moved.getNativeRoot(), nullptr);
	EXPECT_NE(moved.getNativeDoc(), nullptr);
	EXPECT_TRUE(moved.isStale());
}

TEST(BrowserBackendTest, IncrementalPatchTextAndAttributesInPlace)
{
	Document doc = Document::fromBrowserSnapshot(buildSampleHtmlSnapshot());
	ASSERT_TRUE(doc.isValid());
	lxq::BrowserDoc *rawDoc = doc.getNativeDoc();
	ASSERT_NE(rawDoc, nullptr);

	auto itemOpt = doc.FindFirst("li.item");
	ASSERT_TRUE(itemOpt.has_value());
	const lxq::NativeNodePtr itemPtr = itemOpt->getRaw();
	const uint32_t itemIdx = itemPtr->id;

	// Find first text child inside li.item > a
	lxq::NativeNodePtr linkNode = lxq::dom::firstChild(itemPtr);
	ASSERT_NE(linkNode, nullptr);
	lxq::NativeNodePtr textNode = lxq::dom::firstChild(linkNode);
	ASSERT_NE(textNode, nullptr);
	EXPECT_EQ(lxq::dom::nodeType(textNode), lxq::NodeType::Text);
	const uint32_t textIdx = textNode->id;

	// Patch text in-place -> pointer identity preserved, blank flag updated
	EXPECT_TRUE(rawDoc->patchNodeText(textIdx, "   \t\n "));
	EXPECT_EQ(itemOpt->Text(), "   \t\n ");
	EXPECT_TRUE(lxq::dom::isBlankNode(textNode));

	EXPECT_TRUE(rawDoc->patchNodeText(textIdx, "Patched Item"));
	EXPECT_EQ(itemOpt->Text(), "Patched Item");
	EXPECT_FALSE(lxq::dom::isBlankNode(textNode));
	EXPECT_EQ(doc.FindFirst("li.item")->getRaw(), itemPtr);

	// Out-of-bounds or non-text/comment node rejected
	EXPECT_FALSE(rawDoc->patchNodeText(0, "bad"));
	EXPECT_FALSE(rawDoc->patchNodeText(itemIdx, "element-cannot-patch-text"));
	EXPECT_FALSE(rawDoc->patchNodeText(999999u, "oob"));

	// Patch existing attribute, add new attribute, remove attribute, update live flags
	EXPECT_TRUE(rawDoc->patchNodeAttr(itemIdx, "data-id", "", "", std::string_view("42"),
	                                  lxq::browser::kNodeFlagLiveStateValid | lxq::browser::kNodeFlagChecked));
	EXPECT_EQ(itemOpt->Attribute("data-id"), "42");
	EXPECT_EQ(lxq::dom::liveChecked(itemPtr), std::optional<bool>(true));

	EXPECT_TRUE(rawDoc->patchNodeAttr(itemIdx, "data-extra", "", "", std::string_view("hello"),
	                                  lxq::browser::kNodeFlagLiveStateValid));
	EXPECT_EQ(itemOpt->Attribute("data-extra"), "hello");
	EXPECT_EQ(lxq::dom::liveChecked(itemPtr), std::optional<bool>(false));

	EXPECT_TRUE(rawDoc->patchNodeAttr(itemIdx, "data-extra", "", "", std::nullopt, 0));
	EXPECT_FALSE(itemOpt->HasAttribute("data-extra"));
	EXPECT_EQ(doc.FindFirst("li.item")->getRaw(), itemPtr);

	// Arena bloat detection triggers when strings exceed max(2 * initial, 64KB)
	EXPECT_FALSE(rawDoc->exceedsArenaBloatLimit());
	std::string big(70000u, 'x');
	EXPECT_TRUE(rawDoc->patchNodeText(textIdx, big));
	EXPECT_TRUE(rawDoc->exceedsArenaBloatLimit());
}

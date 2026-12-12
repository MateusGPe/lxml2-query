#include <gtest/gtest.h>
#include "../include/lxml2-query.h"
#include "../include/Helpers.h"

#include <string>
#include <vector>

namespace lxml2query
{
	TEST(BackendParityTest, DocumentReParseAndXmlRejectionOnLexbor)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory("<div id='first'>one</div>"));
		EXPECT_TRUE(doc.isValid());
		EXPECT_EQ(doc.Find("#first").size(), 1u);

		// Re-parsing replaces the previous document cleanly
		ASSERT_TRUE(doc.parseMemory("<span id='second'>two</span>"));
		EXPECT_TRUE(doc.isValid());
		EXPECT_TRUE(doc.Find("#first").empty());
		EXPECT_EQ(doc.Find("#second").size(), 1u);

		// Empty parseMemory resets document validity
		EXPECT_FALSE(doc.parseMemory(""));
		EXPECT_FALSE(doc.isValid());
		EXPECT_EQ(doc.getNativeRoot(), nullptr);
		EXPECT_EQ(doc.getNativeDoc(), nullptr);

#ifdef LXQ_BACKEND_LEXBOR
		// Lexbor backend is HTML5-only and rejects XML parsing cleanly
		ASSERT_TRUE(doc.parseMemory("<p>ok</p>"));
		EXPECT_FALSE(doc.parseXmlMemory("<root><child/></root>"));
		EXPECT_FALSE(doc.isValid());
		EXPECT_FALSE(doc.parseXml("nonexistent_file.xml"));
		EXPECT_FALSE(doc.isValid());
#endif
	}

	TEST(BackendParityTest, LowLevelDomContractMatchesAcrossBackends)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<!DOCTYPE html><html><body>"
			"<div id='box' data-empty='' disabled class=' a  b\tc '>Hello<!--ign--> <span>World</span></div>"
			"</body></html>"));

		lxq::NativeDocPtr nativeDoc = doc.getNativeDoc();
		lxq::NativeNodePtr docNode = lxq::dom::docAsNode(nativeDoc);
		ASSERT_NE(nativeDoc, nullptr);
		ASSERT_NE(docNode, nullptr);
		EXPECT_EQ(lxq::dom::ownerDoc(docNode), nativeDoc);
		EXPECT_TRUE(lxq::dom::isHtmlDoc(nativeDoc));
		EXPECT_EQ(lxq::dom::nodeContent(docNode), "Hello World");

		auto box = doc.Find("#box")[0];
		ASSERT_TRUE(box.has_value());
		lxq::NativeNodePtr boxRaw = box->getRaw();
		EXPECT_EQ(lxq::dom::ownerDoc(boxRaw), nativeDoc);
		EXPECT_EQ(lxq::dom::nodeContent(boxRaw), "Hello World");
		EXPECT_EQ(box->Content(), "Hello World");
		EXPECT_EQ(box->Text(), "Hello World");
		EXPECT_EQ(box->OwnText(), "Hello ");
		EXPECT_EQ(box->OwnTextNormalized(), "Hello");
		EXPECT_EQ(box->TextNormalized(), "Hello World");

		EXPECT_TRUE(box->HasAttribute("disabled"));
		ASSERT_TRUE(box->Attribute("disabled").has_value());
#if defined(LXQ_BACKEND_LEXBOR) || defined(LXQ_HAS_HTML5)
		EXPECT_EQ(box->Attribute("disabled"), "");
#else
		EXPECT_EQ(box->Attribute("disabled"), "disabled");
#endif
		EXPECT_TRUE(box->HasAttribute("data-empty"));
		EXPECT_EQ(box->Attribute("data-empty"), "");
		EXPECT_FALSE(box->HasAttribute("missing-attr"));
		EXPECT_FALSE(box->Attribute("missing-attr").has_value());

		EXPECT_TRUE(box->HasClass("a"));
		EXPECT_TRUE(box->HasClass("b"));
		EXPECT_TRUE(box->HasClass("c"));
		EXPECT_FALSE(box->HasClass("d"));
		EXPECT_EQ(box->Classes(), (std::vector<std::string>{"a", "b", "c"}));
	}

	TEST(BackendParityTest, SerializationVoidElementsEntitiesAndComments)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory("<div id='wrap'>A &amp; B<br><hr><!--note--><span>C</span></div>"));
		auto wrap = doc.Find("#wrap")[0];
		ASSERT_TRUE(wrap.has_value());

		auto outer = wrap->OuterHtml();
		auto inner = wrap->InnerHtml();
		ASSERT_TRUE(outer.has_value());
		ASSERT_TRUE(inner.has_value());
		EXPECT_NE(outer->find("<div id=\"wrap\">"), std::string::npos);
		EXPECT_NE(outer->find("</div>"), std::string::npos);
		EXPECT_NE(inner->find("A &amp; B"), std::string::npos);
		EXPECT_NE(inner->find("<br"), std::string::npos);
		EXPECT_NE(inner->find("<!--note-->"), std::string::npos);
		EXPECT_NE(inner->find("<span>C</span>"), std::string::npos);

		// Text and comment node content / serialization
		auto firstText = wrap->FirstChild();
		ASSERT_TRUE(firstText.has_value());
		EXPECT_TRUE(firstText->IsText());
		EXPECT_EQ(firstText->Content(), "A & B");
		EXPECT_FALSE(firstText->HasAttribute("id"));
		EXPECT_FALSE(firstText->Attribute("id").has_value());
		EXPECT_TRUE(firstText->Classes().empty());
	}

	TEST(BackendParityTest, BlankNodeAndEmptyElementDetection)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<div id='ws'>   \t\n\r  </div>"
			"<div id='cmt'><!-- only comment --></div>"
			"<div id='mix'>  <span>x</span>  </div>"
			"<div id='txt'>nonblank</div>"));

		auto ws = doc.Find("#ws")[0];
		auto cmt = doc.Find("#cmt")[0];
		auto mix = doc.Find("#mix")[0];
		auto txt = doc.Find("#txt")[0];
		ASSERT_TRUE(ws.has_value() && cmt.has_value() && mix.has_value() && txt.has_value());

		EXPECT_TRUE(ws->IsEmpty());
		EXPECT_TRUE(cmt->IsEmpty());
		EXPECT_FALSE(mix->IsEmpty());
		EXPECT_FALSE(txt->IsEmpty());
		EXPECT_EQ(doc.Find("div:empty").size(), 2u);
	}

#ifdef LXQ_HAS_XPATH3
	TEST(BackendParityTest, XPathDocumentStringValueAndBasicQueries)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<html><body>"
			"<p>Alpha<!--c--> <b>Beta</b></p>"
			"<p data-k=\"v\">Gamma</p>"
			"</body></html>"));

		auto strRoot = doc.EvaluateXPath("string(/)");
		ASSERT_EQ(strRoot.size(), 1u);
		EXPECT_EQ(strRoot[0].asAtomic().asString(), "Alpha BetaGamma");

		auto normRoot = doc.EvaluateXPath("normalize-space(/)");
		ASSERT_EQ(normRoot.size(), 1u);
		EXPECT_EQ(normRoot[0].asAtomic().asString(), "Alpha BetaGamma");

		auto countP = doc.EvaluateXPath("count(//p)");
		ASSERT_EQ(countP.size(), 1u);
		EXPECT_EQ(countP[0].asAtomic().asInteger(), 2);

		auto attrMatch = doc.FindXPath("//p[@data-k='v']");
		ASSERT_EQ(attrMatch.size(), 1u);
		EXPECT_EQ(attrMatch[0]->Text(), "Gamma");
	}
#endif

	TEST(BackendParityTest, NewNodeAndDocumentHelpersParity)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory("<html><body><div id='p'><span>1</span><b>2</b></div></body></html>"));

		EXPECT_TRUE(doc.isHtml());
		ASSERT_TRUE(doc.root().has_value());
		EXPECT_TRUE(doc.root()->IsTag("html"));
		ASSERT_TRUE(doc.documentNode().has_value());
		EXPECT_TRUE(doc.documentNode()->IsDocument());

		auto p = doc.Find("#p")[0];
		ASSERT_TRUE(p.has_value());
		EXPECT_TRUE(p->IsTag("DIV"));
		EXPECT_EQ(p->LocalNameView(), "div");
		EXPECT_TRUE(p->IsHtml());
		EXPECT_EQ(lxq::dom::outerXml(p->getRaw()), p->OuterXml());
		EXPECT_EQ(lxq::dom::innerXml(p->getRaw()), p->InnerXml());
		EXPECT_NE(p->InnerXml()->find("<span>1</span>"), std::string::npos);
	}

	TEST(BackendParityTest, TraversalAndAttributeListParity)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<html><body>"
			"<section id='sec' data-role='main'>"
			"<h1 id='h'>Title</h1>"
			"<!--sep-->"
			"<p id='p1' class='lead'>One</p>"
			"<p id='p2'>Two</p>"
			"<span id='s1'>Three</span>"
			"</section>"
			"</body></html>"));

		auto p1 = doc.Find("#p1")[0];
		ASSERT_TRUE(p1.has_value());
		EXPECT_EQ(p1->ParentElement()->Attribute("id"), "sec");
		EXPECT_EQ(p1->PrevSiblings().size(), 1u);
		EXPECT_EQ(p1->PrevSiblings()[0]->Attribute("id"), "h");
		EXPECT_EQ(p1->NextSiblings().size(), 2u);
		EXPECT_EQ(p1->NextSiblings()[0]->Attribute("id"), "p2");
		EXPECT_EQ(p1->NextSiblings()[1]->Attribute("id"), "s1");

		auto sec = doc.Find("#sec")[0];
		ASSERT_TRUE(sec.has_value());
		EXPECT_EQ(sec->Children().size(), 4u);
		EXPECT_GE(sec->Ancestors().size(), 2u);
		EXPECT_EQ(sec->Descendants().size(), 4u);

		auto attrs = sec->Attributes();
		EXPECT_EQ(attrs.size(), 2u);
	}

	TEST(BackendParityTest, CssSelectorsAndCombinatorsParity)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<html><body>"
			"<ul id='list'>"
			"<li data-kind='Alpha'>A</li>"
			"<li data-kind='beta' class='active'>B</li>"
			"<li data-kind='gamma'><span>C</span></li>"
			"<li data-kind='delta'>D</li>"
			"</ul>"
			"</body></html>"));

		EXPECT_EQ(doc.Find("#list > li:nth-child(2)")[0]->Text(), "B");
		EXPECT_EQ(doc.Find("#list > li:first-of-type")[0]->Text(), "A");
		EXPECT_EQ(doc.Find("#list > li:last-of-type")[0]->Text(), "D");
		EXPECT_EQ(doc.Find("#list > li:has(> span)")[0]->Text(), "C");
		EXPECT_EQ(doc.Find("#list > li:is(.active, :last-child)").size(), 2u);
		EXPECT_EQ(doc.Find("#list > li:not(.active)").size(), 3u);
		EXPECT_EQ(doc.Find("li[data-kind='alpha' i]").size(), 1u);
		EXPECT_EQ(doc.Find("li.active + li")[0]->Text(), "C");
		EXPECT_EQ(doc.Find("li.active ~ li").size(), 2u);
	}

#ifdef LXQ_HAS_XPATH3
	TEST(BackendParityTest, XPathAxesAndFunctionsParityOnHtml)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<html><body>"
			"<div id='outer'><p id='a'>1</p><p id='b'>2</p><p id='c'>3</p></div>"
			"</body></html>"));

		EXPECT_EQ(doc.FindXPath("//p[@id='b']/preceding-sibling::p").size(), 1u);
		EXPECT_EQ(doc.FindXPath("//p[@id='b']/following-sibling::p").size(), 1u);
		EXPECT_EQ(doc.FindXPath("//p[@id='b']/ancestor::div").size(), 1u);
		EXPECT_EQ(doc.EvaluateXPath("local-name(//p[@id='b'])").stringValue(), "p");

		auto genId = doc.EvaluateXPath("generate-id(//p[@id='b'])").stringValue();
		EXPECT_FALSE(genId.empty());
		EXPECT_EQ(genId, doc.EvaluateXPath("generate-id(//div/p[2])").stringValue());

		auto joined = doc.EvaluateXPath("string-join(//p/text(), ',')").stringValue();
		EXPECT_EQ(joined, "1,2,3");

	    Document cards;
	    ASSERT_TRUE(
	        cards.parseMemory("<section>"
	                          "<article class='card' data-id='1'><h2 class='title'>One</h2></article>"
	                          "<article class='other' data-id='2'><h2 class='title'>Two</h2></article>"
	                          "<article class='card' data-id='3' data-flag='on'><h2 class='title'>Three</h2></article>"
	                          "</section>"));
	    EXPECT_EQ(cards.FindXPath("//article[@class='card']//h2[@class='title']").size(), 2u);
	    EXPECT_EQ(
	        cards.EvaluateXPath("string-join(//article[@class='card']//h2[@class='title']/text(), '|')").stringValue(),
	        "One|Three");
	    EXPECT_EQ(cards.FindXPath("//article[@data-flag]").size(), 1u);
	    EXPECT_EQ(cards.FindXPath("//article[@class='card'][@data-flag='on']").size(), 1u);
	    EXPECT_EQ(cards.FindXPath("//article[@class='card'][2]/h2")[0]->Text(), "Three");
    }
#endif

    TEST(BackendParityTest, DynamicUiPseudoClassesStaticFallbackParity)
    {
	    Document doc;
	    ASSERT_TRUE(doc.parseMemory("<form><input id='in' type='text' required></form>"));
	    EXPECT_TRUE(doc.Find("#in:focus").empty());
	    EXPECT_TRUE(doc.Find("#in:hover").empty());
	    EXPECT_TRUE(doc.Find("#in:active").empty());
	    EXPECT_TRUE(doc.Find("#in:focus-within").empty());
	    EXPECT_TRUE(doc.Find("#in:focus-visible").empty());
	    EXPECT_TRUE(doc.Find("#in:valid").empty());
	    EXPECT_TRUE(doc.Find("#in:invalid").empty());
	    EXPECT_TRUE(doc.Find("#in:target").empty());
	    EXPECT_EQ(doc.Find("#in:not(:focus):not(:hover):not(:target)").size(), 1u);
    }
} // namespace lxml2query

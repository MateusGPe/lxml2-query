#include <gtest/gtest.h>
#include "Document.h"
#include "DomBackend.h"

#include <cstdio>
#include <fstream>
#include <string>

#ifdef LXQ_BACKEND_LEXBOR

TEST(LexborBackendTest, NullGuardsAndFileEdgeCases)
{
	EXPECT_EQ(lxq::dom::parseHtmlMemory(""), nullptr);
	EXPECT_EQ(lxq::dom::parseXmlMemory("<a/>"), nullptr);
	EXPECT_EQ(lxq::dom::parseXmlFile("a.xml"), nullptr);
	EXPECT_EQ(lxq::dom::parseHtmlFile("/nonexistent/lxml2_query_missing_lexbor.html"), nullptr);

	const std::string zeroPath = "/tmp/lxml2_query_zero_lexbor.html";
	{
		std::ofstream ofs(zeroPath, std::ios::binary | std::ios::trunc);
		ASSERT_TRUE(ofs.is_open());
	}
	EXPECT_EQ(lxq::dom::parseHtmlFile(zeroPath), nullptr);
	std::remove(zeroPath.c_str());

	const std::string validPath = "/tmp/lxml2_query_valid_lexbor.html";
	{
		std::ofstream ofs(validPath, std::ios::binary | std::ios::trunc);
		ofs << "<!DOCTYPE html><html><body><p>hi</p></body></html>";
	}
	lxq::NativeDocPtr d = lxq::dom::parseHtmlFile(validPath);
	ASSERT_NE(d, nullptr);
	lxq::dom::freeDoc(d);
	std::remove(validPath.c_str());

	lxq::dom::freeDoc(nullptr);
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
	EXPECT_TRUE(lxq::dom::qualifiedName(nullptr).empty());
	EXPECT_TRUE(lxq::dom::textData(nullptr).empty());
	EXPECT_TRUE(lxq::dom::nodeContent(nullptr).empty());
	EXPECT_FALSE(lxq::dom::getAttribute(nullptr, "id").has_value());
	EXPECT_FALSE(lxq::dom::hasAttribute(nullptr, "id"));
	EXPECT_EQ(lxq::dom::firstAttr(nullptr), nullptr);
	EXPECT_EQ(lxq::dom::nextAttr(nullptr), nullptr);
	EXPECT_TRUE(lxq::dom::attrLocalName(nullptr).empty());
	EXPECT_TRUE(lxq::dom::attrPrefix(nullptr).empty());
	EXPECT_TRUE(lxq::dom::attrNamespaceUri(nullptr).empty());
	EXPECT_TRUE(lxq::dom::attrValue(nullptr, nullptr).empty());
	EXPECT_EQ(lxq::dom::attrParent(nullptr), nullptr);
	EXPECT_TRUE(lxq::dom::outerHtml(nullptr).empty());
	EXPECT_TRUE(lxq::dom::innerHtml(nullptr).empty());
	EXPECT_TRUE(lxq::dom::outerXml(nullptr).empty());
	EXPECT_TRUE(lxq::dom::innerXml(nullptr).empty());
}

TEST(LexborBackendTest, NodeTypesNamespacesBlankNodesAndAttributes)
{
	Document doc;
	ASSERT_TRUE(doc.parseMemory(
		"<!DOCTYPE html><html><body>"
		"<!--cm--><p id='p1' data-empty=''>   \t\n  </p><p id='p2'>abc</p>"
		"<svg><circle cx='1'/></svg><math><mi>x</mi></math>"
		"</body></html>"));

	lxq::NativeDocPtr raw = doc.getNativeDoc();
	ASSERT_TRUE(lxq::dom::isHtmlDoc(raw));
	lxq::NativeNodePtr docNode = lxq::dom::docAsNode(raw);
	EXPECT_EQ(lxq::dom::ownerDoc(docNode), raw);
	EXPECT_EQ(lxq::dom::nodeType(docNode), lxq::NodeType::HtmlDocument);
	EXPECT_FALSE(lxq::dom::isBlankNode(docNode));
	EXPECT_TRUE(lxq::dom::localName(docNode).empty());
	EXPECT_TRUE(lxq::dom::prefix(docNode).empty());
	EXPECT_TRUE(lxq::dom::namespaceUri(docNode).empty());
	EXPECT_TRUE(lxq::dom::qualifiedName(docNode).empty());
	EXPECT_TRUE(lxq::dom::textData(docNode).empty());
	EXPECT_EQ(lxq::dom::nodeContent(docNode), "   \t\n  abcx");

	auto p1 = doc.FindFirst("#p1");
	auto p2 = doc.FindFirst("#p2");
	auto svg = doc.FindFirst("svg");
	auto math = doc.FindFirst("math");
	ASSERT_TRUE(p1.has_value() && p2.has_value() && svg.has_value() && math.has_value());

	EXPECT_EQ(lxq::dom::namespaceUri((*p1)()), "http://www.w3.org/1999/xhtml");
	EXPECT_EQ(lxq::dom::namespaceUri((*svg)()), "http://www.w3.org/2000/svg");
	EXPECT_EQ(lxq::dom::namespaceUri((*math)()), "http://www.w3.org/1998/Math/MathML");

	lxq::NativeNodePtr blankTxt = lxq::dom::firstChild((*p1)());
	lxq::NativeNodePtr nonBlankTxt = lxq::dom::firstChild((*p2)());
	EXPECT_TRUE(lxq::dom::isBlankNode(blankTxt));
	EXPECT_FALSE(lxq::dom::isBlankNode(nonBlankTxt));
	EXPECT_EQ(lxq::dom::firstAttr(blankTxt), nullptr);
	EXPECT_FALSE(lxq::dom::getAttribute(blankTxt, "id").has_value());
	EXPECT_FALSE(lxq::dom::hasAttribute(blankTxt, "id"));

	EXPECT_EQ(lxq::dom::getAttribute((*p1)(), "data-empty"), "");
	EXPECT_FALSE(lxq::dom::getAttribute((*p1)(), "missing").has_value());
	EXPECT_TRUE(lxq::dom::hasAttribute((*p1)(), "id"));

	lxq::NativeAttrPtr attr = lxq::dom::firstAttr((*p1)());
	ASSERT_NE(attr, nullptr);
	EXPECT_EQ(lxq::dom::attrLocalName(attr), "id");
	EXPECT_TRUE(lxq::dom::attrPrefix(attr).empty());
	EXPECT_TRUE(lxq::dom::attrNamespaceUri(attr).empty());
	EXPECT_EQ(lxq::dom::attrValue(attr, raw), "p1");
	EXPECT_EQ(lxq::dom::attrParent(attr), (*p1)());

	EXPECT_EQ(lxq::dom::outerXml((*p2)()), "<p id=\"p2\">abc</p>");
	EXPECT_EQ(lxq::dom::innerXml((*p2)()), "abc");

	// Comment & doctype nodes
	auto body = doc.FindFirst("body");
	ASSERT_TRUE(body.has_value());
	lxq::NativeNodePtr cm = lxq::dom::firstChild((*body)());
	ASSERT_NE(cm, nullptr);
	EXPECT_EQ(lxq::dom::nodeType(cm), lxq::NodeType::Comment);
	EXPECT_EQ(lxq::dom::textData(cm), "cm");
	EXPECT_EQ(lxq::dom::nodeContent(cm), "cm");

	lxq::NativeNodePtr dt = lxq::dom::firstChild(docNode);
	ASSERT_NE(dt, nullptr);
	EXPECT_EQ(lxq::dom::nodeType(dt), lxq::NodeType::DocumentType);
}

#endif // LXQ_BACKEND_LEXBOR

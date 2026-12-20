#pragma once

#include "lxml2-query.h"
#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace
{

inline lxq::browser::SnapshotData buildSampleHtmlSnapshot()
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

inline lxq::browser::SnapshotData buildSampleXmlSnapshot()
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


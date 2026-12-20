#include <gtest/gtest.h>
#include "Document.h"
#include "Html5Parser.h"
#include "Node.h"
#include "QueryResult.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace lxml2query
{
	TEST(Html5ParserTest, EmptyAndMissingFileReturnFalse)
	{
		Document doc;
		EXPECT_FALSE(doc.parseMemory(""));
		EXPECT_FALSE(doc.isValid());
		EXPECT_FALSE(doc.parse("/nonexistent/path/html5_missing_file.html"));
		EXPECT_FALSE(doc.isValid());
	}

	TEST(Html5ParserTest, XmlRemainsUnaffected)
	{
#ifdef LXQ_BACKEND_LEXBOR
		GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#else
		Document doc;
		ASSERT_TRUE(doc.parseXmlMemory("<table><tr><td>a</td></tr></table>"));
		EXPECT_EQ(doc.Find("table > tr").size(), 1u);
		EXPECT_EQ(doc.Find("table > tbody").size(), 0u);
#endif
	}

	TEST(Html5ParserTest, BackendCrossCheckSharedAndDivergentQueries)
	{
		// Both backends must parse well-formed HTML5 documents and match identical queries
		{
			Document doc;
			ASSERT_TRUE(doc.parseMemory("<!DOCTYPE html><html><head><title>T</title></head><body><div id='a' class='x y'><p>Hello</p></div></body></html>"));
			auto p = doc.Find("html > body > div#a.x > p");
			ASSERT_EQ(p.size(), 1u);
			EXPECT_EQ(p.at(0)->Text(), "Hello");
		}
		// Implicit tbody differs by backend: lexbor inserts <tbody>, libxml2 HTML4 does not
		{
			Document doc;
			ASSERT_TRUE(doc.parseMemory("<table><tr><td>a</td></tr></table>"));
			auto td = doc.Find("table td");
			ASSERT_EQ(td.size(), 1u);
			EXPECT_EQ(td.at(0)->Text(), "a");
#if defined(LXQ_HAS_HTML5) || defined(LXQ_BACKEND_LEXBOR)
			EXPECT_EQ(doc.Find("table > tbody > tr > td").size(), 1u);
			EXPECT_EQ(doc.Find("table > tr").size(), 0u);
#else
			EXPECT_EQ(doc.Find("table > tbody").size(), 0u);
			EXPECT_EQ(doc.Find("table > tr > td").size(), 1u);
#endif
		}
	}

#if defined(LXQ_HAS_HTML5) || defined(LXQ_BACKEND_LEXBOR)
	TEST(Html5ParserTest, ImpliedTbodyAndColgroup)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<table><col span=\"1\"><col span=\"2\"><tr><td>a</td></tr><tr><td>b</td></tr></table>"));
		EXPECT_EQ(doc.Find("table > colgroup > col").size(), 2u);
		EXPECT_EQ(doc.Find("table > tbody").size(), 1u);
		EXPECT_EQ(doc.Find("table > tbody > tr").size(), 2u);
		EXPECT_EQ(doc.Find("table > tr").size(), 0u);
	}

	TEST(Html5ParserTest, ImpliedHeadAndBodyShell)
	{
		{
			Document doc;
			ASSERT_TRUE(doc.parseMemory("<p>Hello</p>"));
			EXPECT_EQ(doc.Find("html > head").size(), 1u);
			EXPECT_EQ(doc.Find("html > body > p").size(), 1u);
			EXPECT_EQ(doc.Find("html > body > p").at(0)->Text(), "Hello");
		}
		{
			Document doc;
			ASSERT_TRUE(doc.parseMemory("<title>Hi</title>"));
			EXPECT_EQ(doc.Find("html > head > title").size(), 1u);
			EXPECT_EQ(doc.Find("html > body").size(), 1u);
		}
	}

	TEST(Html5ParserTest, TableFosterParenting)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory("<table><div>foster</div><tr><td>1</td></tr></table>"));
		EXPECT_EQ(doc.Find("body > div").size(), 1u);
		EXPECT_EQ(doc.Find("body > div").at(0)->Text(), "foster");
		EXPECT_EQ(doc.Find("table div").size(), 0u);
		EXPECT_EQ(doc.Find("table > tbody > tr > td").size(), 1u);
	}

	TEST(Html5ParserTest, AdoptionAgencyFormatting)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory("<p><b>1<i>2</b>3</i></p>"));
		EXPECT_EQ(doc.Find("p > b > i").size(), 1u);
		EXPECT_EQ(doc.Find("p > i").size(), 1u);
	}

	TEST(Html5ParserTest, NonVoidSelfClosingHtmlTag)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory("<div><span/><b>bold</b></div>"));
		EXPECT_EQ(doc.Find("div > span > b").size(), 1u);
		EXPECT_EQ(doc.Find("div > span > b").at(0)->Text(), "bold");
	}

	TEST(Html5ParserTest, TemplateContentIsInertToQueries)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<template><div class=\"inside\">hidden</div></template><div class=\"outside\">visible</div>"));
		EXPECT_EQ(doc.Find("template").size(), 1u);
		EXPECT_TRUE(doc.Find("div.inside").empty());
		EXPECT_EQ(doc.Find("div.outside").size(), 1u);
		EXPECT_EQ(doc.Find("div.outside").at(0)->Text(), "visible");
	}

	TEST(Html5ParserTest, FileParsingWorks)
	{
		const auto tmpPath = std::filesystem::temp_directory_path() / "lxml2_query_html5_test.html";
		{
			std::ofstream out(tmpPath, std::ios::binary);
			ASSERT_TRUE(out.is_open());
			out << "<!DOCTYPE html><table><tr><td>cell</td></tr></table>";
		}

		Document doc;
		const bool ok = doc.parse(tmpPath.string());
		std::error_code ec;
		std::filesystem::remove(tmpPath, ec);

		ASSERT_TRUE(ok);
		EXPECT_EQ(doc.Find("table > tbody > tr > td").size(), 1u);
		EXPECT_EQ(doc.Find("table > tbody > tr > td").at(0)->Text(), "cell");
	}

#ifdef LXQ_HAS_XPATH3
	TEST(Html5ParserTest, XPathForeignNamespacesAndTableTbody)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<table><tr><td>val</td></tr></table>"
			"<svg><circle cx=\"1\"/></svg>"
			"<math><mi>x</mi></math>"));

		EXPECT_EQ(doc.FindXPath("//table/tbody/tr/td").size(), 1u);
		EXPECT_EQ(doc.EvaluateXPath("string(namespace-uri(//*:svg))").stringValue(), "http://www.w3.org/2000/svg");
		EXPECT_EQ(doc.EvaluateXPath("string(namespace-uri(//*:math))").stringValue(), "http://www.w3.org/1998/Math/MathML");
		EXPECT_EQ(doc.FindXPath("//Q{http://www.w3.org/2000/svg}circle").size(), 1u);
		EXPECT_EQ(doc.FindXPath("//Q{http://www.w3.org/1998/Math/MathML}mi").size(), 1u);
	}
#endif

	TEST(Html5ParserTest, RcdataRawtextAndForeignSvgCamelCase)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<title><b>not-a-tag</b></title>"
			"<textarea><i>raw</i></textarea>"
			"<script>const x = '<div>ignored</div>';</script>"
			"<svg viewBox=\"0 0 10 10\"><linearGradient id=\"g1\"/></svg>"
			"<!-- comment ending --!><p id='after'>ok</p>"));

		EXPECT_TRUE(doc.Find("title b").empty());
		EXPECT_TRUE(doc.Find("textarea i").empty());
		EXPECT_TRUE(doc.Find("script div").empty());
		EXPECT_EQ(doc.Find("title").at(0)->Text(), "<b>not-a-tag</b>");
		EXPECT_EQ(doc.Find("textarea").at(0)->Text(), "<i>raw</i>");
		EXPECT_EQ(doc.Find("#after").size(), 1u);

		auto grad = doc.Find("#g1").at(0);
		ASSERT_TRUE(grad.has_value());
		EXPECT_EQ(grad->NamespaceUri(), "http://www.w3.org/2000/svg");
		EXPECT_EQ(grad->TagName(), "lineargradient");
		EXPECT_TRUE(grad->ParentElement().has_value());
		EXPECT_EQ(grad->ParentElement()->Attribute("viewBox"), "0 0 10 10");
	}

	TEST(Html5ParserTest, EntitiesAndFosterParentedCssContext)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<p id='ent'>&copy; 2026 &mdash; A&nbsp;B &#x2603;</p>"
			"<table id='tbl'><div class='foster'>moved</div><tr><td>cell</td></tr></table>"));

		auto ent = doc.Find("#ent")[0];
		ASSERT_TRUE(ent.has_value());
		auto entText = ent->Text();
		ASSERT_TRUE(entText.has_value());
		EXPECT_NE(entText->find("\xC2\xA9"), std::string::npos);
		EXPECT_NE(entText->find("\xE2\x80\x94"), std::string::npos);
		EXPECT_NE(entText->find("\xE2\x98\x83"), std::string::npos);

		// Foster-parented div is reachable via body > div.foster, not inside table
		EXPECT_EQ(doc.Find("body > div.foster").size(), 1u);
		EXPECT_TRUE(doc.Find("#tbl div.foster").empty());
		EXPECT_EQ(doc.Find("#tbl + div.foster").size(), 0u);
		EXPECT_EQ(doc.Find("div.foster + #tbl").size(), 1u);
	}

	TEST(Html5ParserTest, TemplateInertnessWithCssAndAdoptionAgency)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<template id='tpl'><span class='secret'>hidden</span><p>inert</p></template>"
			"<div id='wrap'><a>1<p>2</a>3</p></div>"));

		EXPECT_EQ(doc.Find("template#tpl").size(), 1u);
		EXPECT_TRUE(doc.Find(".secret").empty());
		EXPECT_TRUE(doc.Find("template p").empty());
		EXPECT_EQ(doc.Find("#wrap > a").size(), 1u);
		EXPECT_EQ(doc.Find("#wrap > p").size(), 1u);
		EXPECT_EQ(doc.Find("#wrap > p > a").size(), 1u);
	}

#ifdef LXQ_HAS_XPATH3
	TEST(Html5ParserTest, XPathExclusiveHtml5Contexts)
	{
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<template><item>ignored</item></template>"
			"<table><div id='foster'>F</div><tr><td>T</td></tr></table>"
			"<svg viewBox='0 0 10 10'><circle cx='5'/></svg>"
			"<math><mrow><mi>x</mi></mrow></math>"));

		// Template content must not leak into XPath queries
		EXPECT_TRUE(doc.FindXPath("//item").empty());
		EXPECT_EQ(doc.FindXPath("//template").size(), 1u);

		// Foster-parented element precedes table in document order
		EXPECT_EQ(doc.FindXPath("//body/div[@id='foster']/following-sibling::table").size(), 1u);
		EXPECT_TRUE(doc.FindXPath("//table//div[@id='foster']").empty());

		// Foreign namespaces & attributes in XPath 3.1
		EXPECT_EQ(doc.EvaluateXPath("string(//Q{http://www.w3.org/2000/svg}svg/@viewBox)").stringValue(), "0 0 10 10");
		EXPECT_EQ(doc.FindXPath("//Q{http://www.w3.org/1998/Math/MathML}mi[text()='x']").size(), 1u);
	}
#endif

#ifdef LXQ_HAS_HTML5
	TEST(Html5ParserTest, DoctypePublicSystemIdsCommentsCdataAndEmptyTemplates)
	{
		// DOCTYPE with PUBLIC and SYSTEM identifiers
		Document doc;
		ASSERT_TRUE(doc.parseMemory(
			"<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\">"
			"<html><body>"
			"<!----><!-- non-empty -->"
			"<template id='empty-tpl'></template>"
			"<svg><desc><![CDATA[raw <svg> & data]]></desc></svg>"
			"<math><mi>y</mi></math>"
			"<div data-empty='' data-val='ok'></div>"
			"</body></html>"));

		EXPECT_TRUE(doc.isValid());
		EXPECT_EQ(doc.Find("template#empty-tpl").size(), 1u);
		EXPECT_EQ(doc.Find("math mi").size(), 1u);
		auto div = doc.Find("div").at(0);
		ASSERT_TRUE(div.has_value());
		EXPECT_EQ(div->Attribute("data-empty"), "");
		EXPECT_EQ(div->Attribute("data-val"), "ok");

		// Empty input returns false / nullptr
		Document emptyDoc;
		EXPECT_FALSE(emptyDoc.parseMemory(""));
		EXPECT_EQ(lxml2::parseHtml5MemoryToXmlDoc(""), nullptr);

		// Missing file returns nullptr
		EXPECT_EQ(lxml2::parseHtml5FileToXmlDoc("/nonexistent/path/lxml2_query_missing.html"), nullptr);

		// Zero-byte file returns nullptr
		const std::string zeroPath = "/tmp/lxml2_query_zero_html5.html";
		{
			std::ofstream ofs(zeroPath, std::ios::binary | std::ios::trunc);
			ASSERT_TRUE(ofs.is_open());
		}
		EXPECT_EQ(lxml2::parseHtml5FileToXmlDoc(zeroPath), nullptr);
		std::remove(zeroPath.c_str());

		// Valid file parses cleanly
		const std::string validPath = "/tmp/lxml2_query_valid_html5.html";
		{
			std::ofstream ofs(validPath, std::ios::binary | std::ios::trunc);
			ofs << "<!DOCTYPE html><html><body><p id='f'>from file</p></body></html>";
		}
		xmlDocPtr parsedFile = lxml2::parseHtml5FileToXmlDoc(validPath);
		ASSERT_NE(parsedFile, nullptr);
		xmlFreeDoc(parsedFile);
		std::remove(validPath.c_str());
	}
#endif
#endif
} // namespace lxml2query

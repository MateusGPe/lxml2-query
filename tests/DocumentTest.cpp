#include <gtest/gtest.h>
#include "TestsUtils.hpp"
#include "Document.h"
#include "Exceptions.h"
#include "css/Parser.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathParser.h"
#include "xpath/XPathContext.h"
#endif
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace lxml2query
{
	TEST(DocumentTest, parseMemory_ValidHtml)
	{
		const std::string input_html = R"(<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Mini HTML Page</title>
</head>
<body>
    <header>
        <h1>Welcome!</h1>
        <nav>
            <a href="#">Home</a> |
            <a href="#">About</a> |
            <a href="#">Contact</a>
        </nav>
    </header>

    <main>
        <section>
            <h2>This is a Mini HTML Page</h2>
            <p>This is a simple example of an HTML page. It includes a header, navigation, main content, and a footer.</p>
            <ul>
                <li>Item 1</li>
                <li>Item 2</li>
                <li>Item 3</li>
            </ul>
        </section>
    </main>

    <footer>
        <p>&copy; 2024 Mini HTML</p>
    </footer>
</body>
</html>)";

		Document doc;
		ASSERT_TRUE(doc.parseMemory(input_html));
		ASSERT_TRUE(doc.isValid());
	}

	TEST(DocumentTest, parseMemory_EmptyString)
	{
		Document doc;
		ASSERT_FALSE(doc.parseMemory(""));
		ASSERT_FALSE(doc.isValid());
	}

	TEST(DocumentTest, parseMemory_NullTerminatedString)
	{
		const char *null_terminated_html = "<p>Test</p>";
		Document doc;
		ASSERT_TRUE(doc.parseMemory(null_terminated_html));
		ASSERT_TRUE(doc.isValid());
	}

	TEST(DocumentTest, parseMemory_LargeString)
	{
		std::stringstream large_html;
		large_html << "<root>";
		for (int i = 0; i < 1000; ++i)
		{
			large_html << "<item>" << i << "</item>";
		}
		large_html << "</root>";

		Document doc;
		ASSERT_TRUE(doc.parseMemory(large_html.str()));
		ASSERT_TRUE(doc.isValid());
	}

	TEST(DocumentTest, parseXmlMemory_ValidXml)
	{
		const std::string input_xml = "<catalog><book id='bk101'><title>XML Developer's Guide</title></book></catalog>";
		Document doc;
#ifdef LXQ_BACKEND_LEXBOR
		EXPECT_FALSE(doc.parseXmlMemory(input_xml));
		EXPECT_FALSE(doc.isValid());
#else
		ASSERT_TRUE(doc.parseXmlMemory(input_xml));
		ASSERT_TRUE(doc.isValid());
		QueryResult res = doc.Find("book#bk101 title");
		EXPECT_EQ(res.size(), 1);
		EXPECT_EQ(res.at(0)->Text(), "XML Developer's Guide");
#endif
	}

	TEST(DocumentTest, UninitializedThrowsDocumentException)
	{
		Document doc;
		EXPECT_THROW((void)doc.Find("div"), lxml2::DocumentException);
	}

	TEST(DocumentTest, MoveSemantics)
	{
		Document doc1;
		ASSERT_TRUE(doc1.parseMemory("<div class='hello'>World</div>"));
		ASSERT_TRUE(doc1.isValid());

		Document doc2 = std::move(doc1);
		EXPECT_FALSE(doc1.isValid());
		EXPECT_TRUE(doc2.isValid());

		QueryResult res = doc2.Find(".hello");
		EXPECT_EQ(res.size(), 1);
		EXPECT_EQ(res.at(0)->Text(), "World");
	}

	TEST(DocumentTest, Utf8_Queries_Html)
	{
		const std::string html = R"(
			<div id="cabeçalho" class="seção destaque-área" data-status="concluído" title="uma ação">
				<h1>Olá Mundo</h1>
				<p class="conteúdo" data-info="informação">Texto com acentuação e português.</p>
				<span id="日本語" class="テスト" title="テストタイトル">日本語のテキスト</span>
			</div>
		)";

		Document doc;
		ASSERT_TRUE(doc.parseMemory(html));
		ASSERT_TRUE(doc.isValid());

		// Query by UTF-8 ID
		auto res1 = doc.Find("#cabeçalho");
		EXPECT_EQ(res1.size(), 1);
		EXPECT_EQ(res1.at(0)->Attribute("data-status"), "concluído");

		// Query by UTF-8 Class
		auto res2 = doc.Find(".destaque-área");
		EXPECT_EQ(res2.size(), 1);
		EXPECT_EQ(res2.at(0)->Attribute("id"), "cabeçalho");

		// Query by UTF-8 Attribute Value
		auto res3 = doc.Find("[data-status='concluído']");
		EXPECT_EQ(res3.size(), 1);

		// Query by UTF-8 Attribute substring
		auto res4 = doc.Find("[title*='ação']");
		EXPECT_EQ(res4.size(), 1);

		// Query Japanese UTF-8 ID & Class
		auto res5 = doc.Find("#日本語.テスト");
		EXPECT_EQ(res5.size(), 1);
		EXPECT_EQ(res5.at(0)->Text(), "日本語のテキスト");

		// Query with Unicode Escape Sequences in CSS selector
		auto res6 = doc.Find("#cabe\\0000e7alho"); // \0000e7 is 'ç' (6-digit hex)
		EXPECT_EQ(res6.size(), 1);
		EXPECT_EQ(res6.at(0)->Attribute("id"), "cabeçalho");

		auto res6b = doc.Find("#cabe\\e7 alho"); // \e7 followed by space delimiter is 'ç'
		EXPECT_EQ(res6b.size(), 1);
		EXPECT_EQ(res6b.at(0)->Attribute("id"), "cabeçalho");

		// Query with :contains
		auto res7 = doc.Find("h1:contains('olá mundo')");
		EXPECT_EQ(res7.size(), 1);
		EXPECT_EQ(res7.at(0)->Text(), "Olá Mundo");
	}

	TEST(DocumentTest, Utf8_Queries_Xml)
	{
		const std::string xml = R"(<?xml version="1.0" encoding="UTF-8"?>
			<loja>
				<produto id="prod-1" categoria="eletrônicos">
					<nome>Televisão</nome>
					<preço moeda="BRL">2500.00</preço>
				</produto>
				<produto id="prod-2" categoria="móveis">
					<nome>Sofá Retrátil</nome>
					<preço moeda="BRL">1800.00</preço>
				</produto>
			</loja>
		)";

		Document doc;
#ifdef LXQ_BACKEND_LEXBOR
		GTEST_SKIP() << "XML-only test skipped on lexbor backend";
#else
		ASSERT_TRUE(doc.parseXmlMemory(xml));
		ASSERT_TRUE(doc.isValid());

		auto res1 = doc.Find("produto[categoria='eletrônicos'] nome");
		EXPECT_EQ(res1.size(), 1);
		EXPECT_EQ(res1.at(0)->Text(), "Televisão");

		auto res2 = doc.Find("produto[categoria='móveis'] nome");
		EXPECT_EQ(res2.size(), 1);
		EXPECT_EQ(res2.at(0)->Text(), "Sofá Retrátil");
#endif
	}

	TEST(DocumentTest, ParseFilesAndInvalidXml)
	{
		namespace fs = std::filesystem;
		const fs::path tmpDir = fs::temp_directory_path();
		const fs::path htmlPath = tmpDir / "lxml2_query_test_doc.html";
		const fs::path xmlPath = tmpDir / "lxml2_query_test_doc.xml";

		{
			std::ofstream out(htmlPath);
			out << "<!DOCTYPE html><html><body><p id='f'>From File</p></body></html>";
		}
		{
			std::ofstream out(xmlPath);
			out << "<root><item key='v'>XML File</item></root>";
		}

		Document htmlDoc;
		EXPECT_TRUE(htmlDoc.parse(htmlPath.string()));
		EXPECT_TRUE(htmlDoc.isValid());
		EXPECT_EQ(htmlDoc.Find("#f").at(0)->Text(), "From File");

		Document xmlDoc;
#ifdef LXQ_BACKEND_LEXBOR
		EXPECT_FALSE(xmlDoc.parseXml(xmlPath.string()));
		EXPECT_FALSE(xmlDoc.isValid());
#else
		EXPECT_TRUE(xmlDoc.parseXml(xmlPath.string()));
		EXPECT_TRUE(xmlDoc.isValid());
		EXPECT_EQ(xmlDoc.Find("item[key='v']").at(0)->Text(), "XML File");
#endif

		std::remove(htmlPath.string().c_str());
		std::remove(xmlPath.string().c_str());

		Document missing;
		EXPECT_FALSE(missing.parse((tmpDir / "nonexistent_lxml2_query_12345.html").string()));
		EXPECT_FALSE(missing.isValid());
		EXPECT_FALSE(missing.parseXml((tmpDir / "nonexistent_lxml2_query_12345.xml").string()));
		EXPECT_FALSE(missing.isValid());

		Document badXml;
		EXPECT_FALSE(badXml.parseXmlMemory(""));
		EXPECT_FALSE(badXml.parseXmlMemory("<<<not-xml>>>"));
		EXPECT_FALSE(badXml.isValid());

		// Find(SelectorPtr) on valid and uninitialized documents
		auto sel = SelectorParser::Create("p");
		EXPECT_EQ(htmlDoc.Find(sel).size(), 1u);
		EXPECT_THROW((void)missing.Find(sel), lxml2::DocumentException);
	}

#ifdef LXQ_HAS_XPATH3
	TEST(DocumentTest, XPathUninitializedAndOverloads)
	{
		Document uninit;
		auto compiled = lxml2::xpath::XPathParser::Create("//item");
		EXPECT_THROW((void)uninit.EvaluateXPath("//item"), lxml2::DocumentException);
		EXPECT_THROW((void)uninit.EvaluateXPath(compiled), lxml2::DocumentException);
		EXPECT_THROW((void)uninit.FindXPath("//item"), lxml2::DocumentException);
		EXPECT_THROW((void)uninit.FindXPath(compiled), lxml2::DocumentException);

		lxml2::xpath::XPathContext emptyCtx;
		EXPECT_THROW((void)uninit.EvaluateXPath("$x", emptyCtx), lxml2::DocumentException);

		Document doc;
		ASSERT_TRUE(doc.parseMemory("<root><item>42</item></root>"));
		EXPECT_EQ(doc.FindXPath(compiled).size(), 1u);

		lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(doc.getNativeDoc()));
		ctx.setVariable("offset", lxml2::xpath::XdmValue::fromInteger(8));
		auto val = doc.EvaluateXPath("xs:integer(//item) + $offset", ctx);
		ASSERT_EQ(val.size(), 1u);
		EXPECT_EQ(val[0].asAtomic().asInteger(), 50);

		lxml2::xpath::XPathExprPtr nullExpr;
		EXPECT_THROW((void)doc.EvaluateXPath(nullExpr), lxml2::XPathException);
		EXPECT_THROW((void)doc.FindXPath(nullExpr), lxml2::XPathException);
	}
#endif

	TEST(DocumentTest, ParseEdgeCasesBomZeroByteFileAndMalformedHtml)
	{
		// UTF-8 BOM + malformed unclosed tags recovery
		Document bomDoc;
		const std::string htmlWithBom = "\xEF\xBB\xBF<div><p>First<p>Second<span>Nested</div>";
		ASSERT_TRUE(bomDoc.parseMemory(htmlWithBom));
		EXPECT_TRUE(bomDoc.isValid());
		EXPECT_EQ(bomDoc.Find("div p").size(), 2u);

		// 0-byte file should fail cleanly without crashing
		const auto emptyPath = std::filesystem::temp_directory_path() / "lxml2_query_empty_edge.html";
		{
			std::ofstream out(emptyPath, std::ios::binary | std::ios::trunc);
			ASSERT_TRUE(out.is_open());
		}
		Document emptyFileDoc;
		EXPECT_FALSE(emptyFileDoc.parse(emptyPath.string()));
		EXPECT_FALSE(emptyFileDoc.isValid());
		std::error_code ec;
		std::filesystem::remove(emptyPath, ec);

		// Null-byte-containing string_view is safely bounded by size
		const std::string withEmbeddedNul = std::string("<div id='a'>hi</div>", 20);
		Document boundedDoc;
		ASSERT_TRUE(boundedDoc.parseMemory(withEmbeddedNul));
		EXPECT_EQ(boundedDoc.Find("#a").size(), 1u);
	}

	TEST(DocumentTest, RootDocumentNodeAndIsHtml)
	{
		Document uninit;
		EXPECT_FALSE(uninit.root().has_value());
		EXPECT_FALSE(uninit.documentNode().has_value());
		EXPECT_FALSE(uninit.isHtml());

		Document htmlDoc;
		ASSERT_TRUE(htmlDoc.parseMemory("<html><body><p>ok</p></body></html>"));
		EXPECT_TRUE(htmlDoc.isHtml());
		ASSERT_TRUE(htmlDoc.root().has_value());
		EXPECT_TRUE(htmlDoc.root()->IsTag("html"));
		ASSERT_TRUE(htmlDoc.documentNode().has_value());
		EXPECT_TRUE(htmlDoc.documentNode()->IsDocument());

#ifndef LXQ_BACKEND_LEXBOR
		Document xmlDoc;
		ASSERT_TRUE(xmlDoc.parseXmlMemory("<catalog><book id='1'/></catalog>"));
		EXPECT_FALSE(xmlDoc.isHtml());
		ASSERT_TRUE(xmlDoc.root().has_value());
		EXPECT_TRUE(xmlDoc.root()->IsTag("catalog"));
		ASSERT_TRUE(xmlDoc.documentNode().has_value());
		EXPECT_TRUE(xmlDoc.documentNode()->IsDocument());
#endif
	}

	TEST(DocumentTest, FindFirstUninitializedAndValid)
	{
		Document uninit;
		auto sel = SelectorParser::Create("p");
		EXPECT_THROW((void)uninit.FindFirst("p"), lxml2::DocumentException);
		EXPECT_THROW((void)uninit.FindFirst(sel), lxml2::DocumentException);

		Document doc;
		ASSERT_TRUE(doc.parseMemory("<div><p id='1'>A</p><p id='2'>B</p></div>"));
		auto first = doc.FindFirst("p");
		ASSERT_TRUE(first.has_value());
		EXPECT_EQ(first->Id(), "1");
		EXPECT_EQ(doc.FindFirst(sel)->Id(), "1");
		EXPECT_FALSE(doc.FindFirst("span").has_value());
	}
    } // namespace lxml2query

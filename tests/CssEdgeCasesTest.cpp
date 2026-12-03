#include <gtest/gtest.h>
#include "Document.h"
#include "Exceptions.h"
#include "css/Lexer.h"
#include "css/Parser.h"
#include "css/UnarySelector.h"
#include "css/TagSelector.h"

namespace lxml2query
{
    TEST(CssEdgeCasesTest, LexerCommentsEscapesAndOffsets)
    {
        // Comments and unclosed comment
        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div><p id='a'>One</p><span class='b'>Two</span></div>"));

        EXPECT_EQ(doc.Find("/* leading */ div /* mid */ > /* child */ p#a").size(), 1u);
        EXPECT_EQ(doc.Find("p/* unclosed comment").size(), 1u);

        // Escaped special chars in identifiers
        Document escDoc;
        ASSERT_TRUE(escDoc.parseMemory("<div id='foo:bar' class='a.b'>Hit</div>"));
        EXPECT_EQ(escDoc.Find("#foo\\:bar").size(), 1u);
        EXPECT_EQ(escDoc.Find(".a\\.b").size(), 1u);

        // ParseException carries byte offset on syntax error
        try
        {
            (void)SelectorParser::Create("div > [");
            FAIL() << "Expected ParseException";
        }
        catch (const lxml2::ParseException &ex)
        {
            EXPECT_GT(ex.offset(), 0u);
        }

        // Direct Lexer boundary checks
        SelectorLexer lx("abc");
        lx.Advance(-5);
        EXPECT_EQ(lx.GetOffset(), 0u);
        EXPECT_EQ(lx.PeekSubstring(10), "abc");
        lx.Advance(100);
        EXPECT_TRUE(lx.EndOfFile());
        EXPECT_EQ(lx.PeekChar(), '\0');
        EXPECT_EQ(lx.ConsumeChar(), '\0');
        EXPECT_EQ(lx.PeekSubstring(2), "");
    }

    TEST(CssEdgeCasesTest, RelativeHasIsWhereAndToString)
    {
        const char *html = R"(
            <div id="root">
                <section id="s1"><h2>Title</h2><p class="lead">Intro</p></section>
                <section id="s2"><p>Plain</p></section>
                <article id="a1"></article><aside id="as1">Side</aside>
            </div>
        )";
        Document doc;
        ASSERT_TRUE(doc.parseMemory(html));

        // :has(> p.lead), :has(+ aside), :has(~ aside)
        auto hasChildLead = doc.Find("section:has(> p.lead)");
        ASSERT_EQ(hasChildLead.size(), 1u);
        EXPECT_EQ(hasChildLead[0]->Attribute("id"), "s1");

        auto hasNextAside = doc.Find("article:has(+ aside)");
        ASSERT_EQ(hasNextAside.size(), 1u);
        EXPECT_EQ(hasNextAside[0]->Attribute("id"), "a1");

        auto hasSubAside = doc.Find("section:has(~ aside)");
        EXPECT_EQ(hasSubAside.size(), 2u);

        // :is() and :where()
        EXPECT_EQ(doc.Find(":is(h2, aside)").size(), 2u);
        EXPECT_EQ(doc.Find(":where(article, aside)").size(), 2u);

        // :scope inside Node::Find
        auto rootNode = doc.Find("#root")[0];
        ASSERT_TRUE(rootNode.has_value());
        EXPECT_EQ(rootNode->Find(":scope > section").size(), 2u);

        // toString() coverage for UnarySelector
        EXPECT_EQ(SelectorParser::Create(":is(div, p)")->toString(), ":is(div, p)");
        EXPECT_EQ(SelectorParser::Create(":where(div)")->toString(), ":where(div)");
        EXPECT_EQ(SelectorParser::Create(":has(> p, + span)")->toString(), ":has(> p, + span)");
        EXPECT_EQ(SelectorParser::Create(":has-child(p)")->toString(), ":has-child(p)");

        // Empty :has() must throw ParseException with offset
        for (const char *badHas : {"div:has()", "div:has(>)"})
        {
            try
            {
                (void)SelectorParser::Create(badHas);
                FAIL() << "Expected ParseException for: " << badHas;
            }
            catch (const lxml2::ParseException &e)
            {
                EXPECT_GT(e.offset(), 0u) << badHas;
            }
        }
    }

    TEST(CssEdgeCasesTest, FormStateLangDirHeadingAndStructuralPseudos)
    {
        const char *html = R"(
            <html lang="en-US">
            <body>
                <form>
                    <input id="i1" type="text" required placeholder="Name" />
                    <input id="i2" type="text" disabled readonly value="Locked" />
                    <input id="i3" type="checkbox" checked />
                    <button id="b1" type="submit">Go</button>
                </form>
                <details id="d1" open><summary>More</summary></details>
                <details id="d2"><summary>Less</summary></details>
                <div id="rtl" dir="rtl"><span id="inner"></span></div>
                <p id="blank">   </p>
                <p id="empty"></p>
                <h1>H1</h1><h3>H3</h3>
            </body>
            </html>
        )";
        Document doc;
        ASSERT_TRUE(doc.parseMemory(html));

        EXPECT_EQ(doc.Find(":root").size(), 1u);
        EXPECT_EQ(doc.Find("input:enabled").size(), 2u);
        EXPECT_EQ(doc.Find("input:disabled").size(), 1u);
        EXPECT_EQ(doc.Find("input:checked").size(), 1u);
        EXPECT_EQ(doc.Find("input:required").size(), 1u);
        EXPECT_EQ(doc.Find("input:optional").size(), 2u);
        EXPECT_EQ(doc.Find("input:read-only").size(), 2u);
        EXPECT_EQ(doc.Find("input:read-write").size(), 1u);
        EXPECT_EQ(doc.Find("input:placeholder-shown").size(), 1u);
        EXPECT_EQ(doc.Find("button:default").size(), 1u);
        EXPECT_EQ(doc.Find("details:open").size(), 1u);
        EXPECT_EQ(doc.Find("details:closed").size(), 1u);
        EXPECT_EQ(doc.Find("span:dir(rtl)").size(), 1u);
        EXPECT_EQ(doc.Find("span:lang(en)").size(), 1u);
        EXPECT_EQ(doc.Find("p:blank").size(), 2u);
        EXPECT_EQ(doc.Find("p:empty").size(), 2u);
        EXPECT_EQ(doc.Find(":heading").size(), 2u);
        EXPECT_EQ(doc.Find(":heading(1, 3)").size(), 2u);
        EXPECT_EQ(doc.Find(":heading(2)").size(), 0u);

        // toString() coverage for TagSelector pseudo-classes
        for (const char *sel : {":root", ":scope", ":link", ":lang(en)", ":dir(rtl)",
                                ":enabled", ":disabled", ":checked", ":required", ":optional",
                                ":read-only", ":read-write", ":placeholder-shown", ":default",
                                ":indeterminate", ":blank", ":open", ":closed", ":heading", ":heading(1)"})
        {
            auto parsed = SelectorParser::Create(sel);
            ASSERT_NE(parsed, nullptr) << sel;
            EXPECT_FALSE(parsed->toString().empty()) << sel;
        }

        // Invalid :dir(...) and :lang()
        for (const char *badPseudo : {":dir(auto)", ":lang()"})
        {
            try
            {
                (void)SelectorParser::Create(badPseudo);
                FAIL() << "Expected ParseException for: " << badPseudo;
            }
            catch (const lxml2::ParseException &e)
            {
                EXPECT_GE(e.offset(), 5u) << badPseudo;
            }
        }
    }

    TEST(CssEdgeCasesTest, HtmlVsXmlCaseSensitivityAndAttrFlags)
    {
        Document htmlDoc;
        ASSERT_TRUE(htmlDoc.parseMemory("<DIV DATA-K='Val'><P>text</P></DIV>"));
        EXPECT_EQ(htmlDoc.Find("div[data-k='Val']").size(), 1u);
        EXPECT_EQ(htmlDoc.Find("div[data-k='val']").size(), 0u);
        EXPECT_EQ(htmlDoc.Find("div[data-k='val' i]").size(), 1u);

#ifdef LXQ_BACKEND_LIBXML2
        Document xmlDoc;
        ASSERT_TRUE(xmlDoc.parseXmlMemory("<Root><Item Code='AbC'/></Root>"));
        EXPECT_EQ(xmlDoc.Find("item[code='AbC']").size(), 1u);
        EXPECT_EQ(xmlDoc.Find("item").size(), 1u);
        EXPECT_EQ(xmlDoc.Find("item[code='abc' i]").size(), 1u);
        EXPECT_EQ(xmlDoc.Find("item[code='abc' s]").size(), 0u);
#endif
    }

    TEST(CssEdgeCasesTest, HasRelativeSiblingCombinators)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(
            "<div>"
            "  <h1 id='h1'>Title</h1>"
            "  <a id='a1'>Link</a>"
            "  <b id='b1'>Bold</b>"
            "  <p id='p1'><span>Nested</span></p>"
            "</div>"));

        EXPECT_EQ(doc.Find("h1:has(+ a)").size(), 1u);
        EXPECT_EQ(doc.Find("h1:has(+ b)").size(), 0u);
        EXPECT_EQ(doc.Find("h1:has(+ a + b)").size(), 1u);
        EXPECT_EQ(doc.Find("h1:has(~ p span)").size(), 1u);
        EXPECT_EQ(doc.Find("b:has(+ p span)").size(), 1u);
    }

    TEST(CssEdgeCasesTest, RootScopeEscapesAndNestedFunctionalPseudos)
    {
        Document doc;
        ASSERT_TRUE(doc.parseMemory(
            "<html><body>"
            "<div id='scope-root'>"
            "  <p id='a:1' class='x.y item' data-lang='en-US' data-tags='alpha beta'>One</p>"
            "  <p id='p2' class='item skip' data-lang='en'>Two</p>"
            "  <span class='item'>Three</span>"
            "  <p id='p4' class='item' data-prefix='pre-mid-suf'>Four</p>"
            "</div>"
            "<p class='item'>Outside</p>"
            "</body></html>"));

        // :root matches <html>; :scope on Document::Find matches root, on Node::Find matches the node
        EXPECT_EQ(doc.Find(":root").size(), 1u);
        EXPECT_EQ(doc.Find(":root")[0]->TagName(), "html");
        auto scopeRoot = doc.Find("#scope-root")[0];
        ASSERT_TRUE(scopeRoot.has_value());
        EXPECT_EQ(scopeRoot->Find(":scope > p.item").size(), 3u);
        EXPECT_EQ(scopeRoot->Find(":scope > :is(p, span):not(.skip)").size(), 3u);
        EXPECT_EQ(scopeRoot->Find(":scope > :where(p, span):has(~ span)").size(), 2u);

        // Escaped special characters in ID and class selectors
        EXPECT_EQ(doc.Find("#a\\:1").size(), 1u);
        EXPECT_EQ(doc.Find(".x\\.y").size(), 1u);

        // Attribute operators edge cases
        EXPECT_EQ(doc.Find("p[data-lang|='en']").size(), 2u);
        EXPECT_EQ(doc.Find("p[data-tags~='beta']").size(), 1u);
        EXPECT_EQ(doc.Find("p[data-tags~='']").size(), 0u);
        EXPECT_EQ(doc.Find("p[data-prefix^='pre-'][data-prefix$='-suf'][data-prefix*='-mid-']").size(), 1u);
    }
} // namespace lxml2query

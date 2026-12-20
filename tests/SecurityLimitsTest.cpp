#include <gtest/gtest.h>
#include <thread>
#include <vector>
#include <string>
#include <limits>
#include "TestsUtils.hpp"

namespace lxml2query
{
    TEST(SecurityAndStabilityTest, RecursionDepthBoundaryEnforcement)
    {
        // Boundary check: nesting up to 60 levels of :not should succeed
        std::string safeNested;
        for (int i = 0; i < 40; ++i)
        {
            safeNested += ":not(";
        }
        safeNested += "div";
        for (int i = 0; i < 40; ++i)
        {
            safeNested += ")";
        }
        auto safeSel = SelectorParser::Create(safeNested);
        ASSERT_NE(safeSel, nullptr);
        EXPECT_EQ(safeSel->toString().substr(0, 5), ":not(");

        // Nesting exceeding MAX_RECURSION_DEPTH (64) must throw lxml2::ParseException
        std::string dangerousNested;
        for (int i = 0; i < 70; ++i)
        {
            dangerousNested += ":not(";
        }
        dangerousNested += "div";
        for (int i = 0; i < 70; ++i)
        {
            dangerousNested += ")";
        }

        try
        {
            (void)SelectorParser::Create(dangerousNested);
            FAIL() << "Expected ParseException for depth > 64";
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_NE(std::string(e.what()).find("Maximum selector nesting depth exceeded"), std::string::npos);
        }

        // Test deeply nested :has(...) pseudo-classes
        std::string dangerousHas;
        for (int i = 0; i < 70; ++i)
        {
            dangerousHas += ":has(";
        }
        dangerousHas += "span";
        for (int i = 0; i < 70; ++i)
        {
            dangerousHas += ")";
        }
        EXPECT_THROW((void)SelectorParser::Create(dangerousHas), lxml2::ParseException);
    }

    TEST(SecurityAndStabilityTest, SelectorLengthBoundaryEnforcement)
    {
        // Selector length > 2048 characters must throw ParseException
        std::string oversized(2049, 'a');
        try
        {
            (void)SelectorParser::Create(oversized);
            FAIL() << "Expected ParseException for selector length > 2048";
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_NE(std::string(e.what()).find("Selector string exceeds maximum allowed length"), std::string::npos);
        }
    }

    TEST(SecurityAndStabilityTest, RegexLengthBoundaryEnforcement)
    {
        // Regex length > 512 characters in attribute selector [attr#=/.../]
        std::string longPattern(513, 'x');
        std::string attrSel = "div[data-val#=/" + longPattern + "/]";
        try
        {
            (void)SelectorParser::Create(attrSel);
            FAIL() << "Expected ParseException for regex pattern > 512 chars";
        }
        catch (const lxml2::ParseException &e)
        {
            EXPECT_NE(std::string(e.what()).find("Regex pattern exceeds maximum allowed length"), std::string::npos);
        }

        // Direct construction of AttributeSelector with oversized regex
        EXPECT_THROW(AttributeSelector(AttributeSelector::Operator::Regex, "key", longPattern, false),
                     lxml2::InvalidSelectorException);

        // Regex length > 512 in :matches(...)
        std::string textSel = "div:matches(\"" + longPattern + "\")";
        EXPECT_THROW((void)SelectorParser::Create(textSel), lxml2::ParseException);

        // Direct construction of TextSelector with oversized regex
        EXPECT_THROW(TextSelector(TextSelector::Operator::Matches, longPattern),
                     lxml2::InvalidSelectorException);
    }

    // =========================================================================
    // 3. Document Order & O(1) Random Access Verification
    // =========================================================================
    TEST(SecurityAndStabilityTest, BinaryChainDepthAndTrailingTokens)
    {
        // Chained simple selectors (.a.a.a...) exceeding MAX_RECURSION_DEPTH (64)
        std::string deepChain;
        for (int i = 0; i < 70; ++i)
        {
            deepChain += ".a";
        }
        EXPECT_THROW((void)SelectorParser::Create(deepChain), lxml2::ParseException);

        // Chained combinators (div>div>...) exceeding MAX_RECURSION_DEPTH (64)
        std::string deepCombinators = "div";
        for (int i = 0; i < 70; ++i)
        {
            deepCombinators += ">div";
        }
        EXPECT_THROW((void)SelectorParser::Create(deepCombinators), lxml2::ParseException);

        // Trailing unparsed tokens must be rejected
        EXPECT_THROW((void)SelectorParser::Create("div )"), lxml2::ParseException);
        EXPECT_THROW((void)SelectorParser::Create("div ]"), lxml2::ParseException);
        EXPECT_THROW((void)SelectorParser::Create("div !invalid"), lxml2::ParseException);
    }

    TEST(SecurityAndStabilityTest, EscapeSequenceNullAndSurrogateRejection)
    {
        // Hex escape for NUL (\0) and UTF-16 surrogates (\d800, \dfff) must throw ParseException
        EXPECT_THROW((void)SelectorParser::Create("#\\0 "), lxml2::ParseException);
        EXPECT_THROW((void)SelectorParser::Create("#\\000000"), lxml2::ParseException);
        EXPECT_THROW((void)SelectorParser::Create("#\\d800 "), lxml2::ParseException);
        EXPECT_THROW((void)SelectorParser::Create("#\\dfff "), lxml2::ParseException);

        // Escaped literal NUL byte must throw ParseException
        std::string_view literalNullEscape("#\\\0abc", 6);
        EXPECT_THROW((void)SelectorParser::Create(literalNullEscape), lxml2::ParseException);
    }

    TEST(SecurityAndStabilityTest, DeeplyNestedIsNotHasAndMalformedSelectors)
    {
        // Deeply nested :not(...) must hit DepthGuard and throw ParseException
        std::string deepNot;
        for (int i = 0; i < 100; ++i)
            deepNot += ":not(";
        deepNot += "div";
        for (int i = 0; i < 100; ++i)
            deepNot += ")";
        EXPECT_THROW((void)SelectorParser::Create(deepNot), lxml2::ParseException);

        // Deeply nested :is(...) is forgiving but must not overflow the stack
        std::string deepIs;
        for (int i = 0; i < 100; ++i)
            deepIs += ":is(";
        deepIs += "div";
        for (int i = 0; i < 100; ++i)
            deepIs += ")";
        auto deepIsSel = SelectorParser::Create(deepIs);
        ASSERT_NE(deepIsSel, nullptr);
        EXPECT_TRUE(deepIsSel->toString().find(":is(") != std::string::npos);

        // Malformed pseudo-classes and attribute selectors
        EXPECT_THROW((void)SelectorParser::Create("div:unknown-pseudo"), lxml2::ParseException);
        EXPECT_THROW((void)SelectorParser::Create("div[attr='unterminated]"), lxml2::ParseException);
        EXPECT_THROW((void)SelectorParser::Create("div:nth-child(abc)"), lxml2::ParseException);
    }

#ifdef LXQ_HAS_XPATH3
    TEST(SecurityAndStabilityTest, XPathDeeplyNestedTreeNoStackOverflow)
    {
        constexpr int depth = 3000;
#ifdef LXQ_BACKEND_LIBXML2
	    xmlDocPtr rawDoc = xmlNewDoc(reinterpret_cast<const xmlChar *>("1.0"));
	    ASSERT_NE(rawDoc, nullptr);
	    xmlNodePtr root = xmlNewNode(nullptr, reinterpret_cast<const xmlChar *>("root"));
	    xmlDocSetRootElement(rawDoc, root);

	    xmlNodePtr cur = root;
	    for (int i = 0; i < depth; ++i)
	    {
		    xmlNodePtr child = xmlNewNode(nullptr, reinterpret_cast<const xmlChar *>("n"));
		    xmlAddChild(cur, child);
		    cur = child;
	    }
	    xmlNodePtr leaf = xmlNewNode(nullptr, reinterpret_cast<const xmlChar *>("leaf"));
	    xmlNodeSetContent(leaf, reinterpret_cast<const xmlChar *>("ok"));
	    xmlAddChild(cur, leaf);

	    Node rootNode(root);
	    auto res = rootNode.EvaluateXPath("//leaf");
	    ASSERT_EQ(res.size(), 1u);
	    EXPECT_EQ(res[0].asNode().stringValue(), "ok");

	    auto prec = rootNode.EvaluateXPath("count(//leaf/preceding::*)");
	    ASSERT_EQ(prec.size(), 1u);
	    EXPECT_EQ(prec[0].asAtomic().asInteger(), 0);

	    xmlFreeDoc(rawDoc);
#else
        std::string html;
        html.reserve(static_cast<std::size_t>(depth) * 9 + 32);
        for (int i = 0; i < depth; ++i)
        {
            html += "<div>";
        }
        html += "<span>ok</span>";
        for (int i = 0; i < depth; ++i)
        {
            html += "</div>";
        }

        Document doc;
        ASSERT_TRUE(doc.parseMemory(html));
        Node rootNode(doc.getNativeRoot());
        auto res = rootNode.EvaluateXPath("//span");
        ASSERT_EQ(res.size(), 1u);
        EXPECT_EQ(res[0].asNode().stringValue(), "ok");

        auto prec = rootNode.EvaluateXPath("count(//span/preceding::*)");
        ASSERT_EQ(prec.size(), 1u);
        // lexbor HTML5 parser synthesizes <head> before <body>
        EXPECT_EQ(prec[0].asAtomic().asInteger(), 1);
#endif
    }
#endif
} // namespace lxml2query

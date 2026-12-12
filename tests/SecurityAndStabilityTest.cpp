#include <gtest/gtest.h>
#include <thread>
#include <vector>
#include <string>
#include <limits>
#include "TestsUtils.hpp"

namespace lxml2query
{
    // =========================================================================
    // 1. Thread-Safe Concurrent Parsing & Querying Test
    // =========================================================================
    TEST(SecurityAndStabilityTest, ConcurrentDocumentParsingAndQuerying)
    {
        static constexpr int numThreads = 8;
        static constexpr int iterationsPerThread = 20;
        std::vector<std::thread> threads;
        threads.reserve(numThreads);

        for (int t = 0; t < numThreads; ++t)
        {
            threads.emplace_back([t]() {
                for (int i = 0; i < iterationsPerThread; ++i)
                {
                    Document doc;
                    std::string html = "<div id='thread-" + std::to_string(t) +
                                       "' class='container'><p class='item'>Hello " +
                                       std::to_string(i) + "</p></div>";
                    ASSERT_TRUE(doc.parseMemory(html));
                    ASSERT_TRUE(doc.isValid());

                    QueryResult res = doc.Find(".container > .item");
                    EXPECT_EQ(res.size(), 1);
                    if (res.size() > 0 && res[0].has_value())
                    {
                        EXPECT_EQ(res[0]->TagName().value_or(""), "p");
                    }
                }
            });
        }

        for (auto &th : threads)
        {
            th.join();
        }
    }

    // =========================================================================
    // 2. Parser Security Limits (Recursion Depth & Input Lengths)
    // =========================================================================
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
    TEST(SecurityAndStabilityTest, DocumentOrderPreOrderTraversal)
    {
        std::string html =
            "<div id='root'>"
            "  <div id='d1'>"
            "    <span id='s1'>First Span</span>"
            "    <p id='p1'>First Paragraph</p>"
            "  </div>"
            "  <div id='d2'>"
            "    <p id='p2'>Second Paragraph</p>"
            "    <span id='s2'>Second Span</span>"
            "  </div>"
            "</div>";

        Document doc;
        ASSERT_TRUE(doc.parseMemory(html));

        // Query matching multiple elements across the DOM tree
        QueryResult res = doc.Find("span, p, div");
        ASSERT_EQ(res.size(), 7);

        // Verify exact document pre-order: root -> d1 -> s1 -> p1 -> d2 -> p2 -> s2
        std::vector<std::string> expectedOrder = {"root", "d1", "s1", "p1", "d2", "p2", "s2"};
        std::vector<std::string> actualOrder;

        for (std::size_t i = 0; i < res.size(); ++i)
        {
            auto node = res[i];
            ASSERT_TRUE(node.has_value());
            actualOrder.push_back(node->Attribute("id").value_or(""));
        }

        EXPECT_EQ(actualOrder, expectedOrder);

        // Verify O(1) front() and back()
        EXPECT_EQ(res.front()->Attribute("id").value_or(""), "root");
        EXPECT_EQ(res.back()->Attribute("id").value_or(""), "s2");

        // Verify compatibility with operator()() NodeSet
        const auto &nodeSet = res();
        EXPECT_EQ(nodeSet.size(), 7);
    }

    // =========================================================================
    // 4. Combinator Safety & Node-Type Boundaries
    // =========================================================================
    TEST(SecurityAndStabilityTest, ChildCombinatorRootElementSafety)
    {
        std::string html = "<html><body><main id='content'>Hello</main></body></html>";
        Document doc;
        ASSERT_TRUE(doc.parseMemory(html));

        // Query root element directly with child combinator
        // Root's parent is XML_DOCUMENT_NODE; must safely return false and not crash
        auto lsel = std::make_shared<TagSelector>("html");
        auto rsel = std::make_shared<TagSelector>("body");
        BinarySelector childSel(BinarySelector::Operator::Child, lsel, rsel);

        // Root element 'html' does not have an element parent
        lxq::NativeNodePtr root = doc.getNativeRoot();
        ASSERT_NE(root, nullptr);
        EXPECT_FALSE(childSel.matches(root));

        // 'body' is a direct child of 'html'
        lxq::NativeNodePtr body = lxq::dom::firstChild(root);
	    while (body && (lxq::dom::nodeType(body) != lxq::NodeType::Element || lxq::dom::localName(body) != "body"))
	    {
		    body = lxq::dom::nextSibling(body);
	    }
	    ASSERT_NE(body, nullptr);
	    EXPECT_TRUE(childSel.matches(body));
    }

    TEST(SecurityAndStabilityTest, UnaryNotRestrictedToElementNodes)
    {
        // :not(*) should only match XML_ELEMENT_NODE, never text/comment/doc nodes
        auto anySel = std::make_shared<Selector>();
        UnarySelector notSel(UnarySelector::Operator::Not, anySel);

        Document doc;
        ASSERT_TRUE(doc.parseMemory("<div>sample text<!--sample comment--></div>"));
        lxq::NativeNodePtr div = doc.Find("div").at(0)->getRaw();
        lxq::NativeNodePtr textNode = lxq::dom::firstChild(div);
        lxq::NativeNodePtr commentNode = lxq::dom::nextSibling(textNode);

        EXPECT_FALSE(notSel.matches(lxq::dom::docAsNode(doc.getNativeDoc())));
        EXPECT_FALSE(notSel.matches(textNode));
        EXPECT_FALSE(notSel.matches(commentNode));
    }

    // =========================================================================
    // 5. Nth-Child Arithmetic & Bound Safety
    // =========================================================================
    TEST(SecurityAndStabilityTest, NthChildNegativeStepAndFormulas)
    {
        std::string html =
            "<ul>"
            "  <li id='l1'>1</li>"
            "  <li id='l2'>2</li>"
            "  <li id='l3'>3</li>"
            "  <li id='l4'>4</li>"
            "  <li id='l5'>5</li>"
            "</ul>";

        Document doc;
        ASSERT_TRUE(doc.parseMemory(html));

        // :nth-child(-n+3): elements where n >= 0 such that -n + 3 == pos => pos in {3, 2, 1}
        QueryResult resNegativeA = doc.Find("li:nth-child(-n+3)");
        ASSERT_EQ(resNegativeA.size(), 3);
        EXPECT_EQ(resNegativeA[0]->Attribute("id").value_or(""), "l1");
        EXPECT_EQ(resNegativeA[1]->Attribute("id").value_or(""), "l2");
        EXPECT_EQ(resNegativeA[2]->Attribute("id").value_or(""), "l3");

        // :nth-child(2n+1): odd positions => 1, 3, 5
        QueryResult resOdd = doc.Find("li:nth-child(odd)");
        ASSERT_EQ(resOdd.size(), 3);
        EXPECT_EQ(resOdd[0]->Attribute("id").value_or(""), "l1");
        EXPECT_EQ(resOdd[1]->Attribute("id").value_or(""), "l3");
        EXPECT_EQ(resOdd[2]->Attribute("id").value_or(""), "l5");

        // Extreme bounds should safely evaluate to false without integer overflow
        TagSelector extremeSel(0, std::numeric_limits<int>::max(), false, false);
        EXPECT_FALSE(extremeSel.matches(resOdd[0]->getRaw()));
    }

    // =========================================================================
    // 6. Defensive Null & Malformed Node Handling
    // =========================================================================
    TEST(SecurityAndStabilityTest, DefensiveNullPointerHandling)
    {
        // BinarySelector with null children
        BinarySelector nullBin(BinarySelector::Operator::Child, nullptr, nullptr);
        EXPECT_FALSE(nullBin.matches(nullptr));
        EXPECT_EQ(nullBin.toString(), " > ");

        // UnarySelector with null child
        UnarySelector nullUnary(UnarySelector::Operator::Not, nullptr);
        EXPECT_FALSE(nullUnary.matches(nullptr));
        EXPECT_EQ(nullUnary.toString(), ":not()");

        // TagSelector with null node or unattached node
        TagSelector linkSel(TagSelector::Operator::Link);
        EXPECT_FALSE(linkSel.matches(nullptr));

#ifdef LXQ_BACKEND_LIBXML2
	    xmlNodePtr nodeNoDoc = xmlNewNode(nullptr, reinterpret_cast<const xmlChar *>("a"));
	    TagSelector rootSel(TagSelector::Operator::Root);
	    EXPECT_FALSE(rootSel.matches(nodeNoDoc)); // node->doc is null
	    xmlFreeNode(nodeNoDoc);
#endif

        // Universal Selector and TextSelector with null / non-element nodes
        Selector universalSel;
        TextSelector textSel(TextSelector::Operator::OwnContains, "sample");
        Document textDoc;
        ASSERT_TRUE(textDoc.parseMemory("<div>sample text</div>"));
        lxq::NativeNodePtr textNode = lxq::dom::firstChild(textDoc.Find("div").at(0)->getRaw());
        EXPECT_FALSE(universalSel.matches(nullptr));
        EXPECT_FALSE(universalSel.matches(textNode));
        EXPECT_FALSE(textSel.matches(nullptr));
        EXPECT_FALSE(textSel.matches(textNode));
    }

    // =========================================================================
    // 7. Binary Chain Depth, Trailing Tokens, Escape Validation & Fieldset Logic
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

    TEST(SecurityAndStabilityTest, EnabledDisabledFieldsetAndNodeTraversalOrder)
    {
        std::string html =
            "<form id='f1'>"
            "  <div id='d1'>Not a form control</div>"
            "  <fieldset id='fs1' disabled>"
            "    <legend id='leg1'><input id='in_legend1' type='text'/></legend>"
            "    <legend id='leg2'><input id='in_legend2' type='text'/></legend>"
            "    <input id='in_fs' type='text'/>"
            "  </fieldset>"
            "  <input id='in_enabled' type='text'/>"
            "</form>";

        Document doc;
        ASSERT_TRUE(doc.parseMemory(html));

        // :enabled should only match enabled form controls (in_legend1, in_enabled), NOT div/form/legend
        QueryResult enabledRes = doc.Find(":enabled");
        std::vector<std::string> enabledIds;
        for (auto node : enabledRes)
        {
            enabledIds.push_back(node.Attribute("id").value_or(""));
        }
        std::vector<std::string> expectedEnabled = {"in_legend1", "in_enabled"};
        EXPECT_EQ(enabledIds, expectedEnabled);

        // :disabled should match fs1, in_legend2 (second legend), and in_fs
        QueryResult disabledRes = doc.Find(":disabled");
        std::vector<std::string> disabledIds;
        for (auto node : disabledRes)
        {
            disabledIds.push_back(node.Attribute("id").value_or(""));
        }
        std::vector<std::string> expectedDisabled = {"fs1", "in_legend2", "in_fs"};
        EXPECT_EQ(disabledIds, expectedDisabled);

        // Verify Node::Children, NextSiblings, PrevSiblings preserve order
        auto formOpt = doc.Find("#f1").front();
        ASSERT_TRUE(formOpt.has_value());
        QueryResult children = formOpt->Children();
        ASSERT_EQ(children.size(), 3);
        EXPECT_EQ(children[0]->Attribute("id").value_or(""), "d1");
        EXPECT_EQ(children[1]->Attribute("id").value_or(""), "fs1");
        EXPECT_EQ(children[2]->Attribute("id").value_or(""), "in_enabled");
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

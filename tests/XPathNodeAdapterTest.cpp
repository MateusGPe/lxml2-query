#include <gtest/gtest.h>
#include "Document.h"
#include "xpath/XPathTypes.h"
#include "xpath/XPathNodeAdapter.h"

using namespace lxml2::xpath;

namespace
{

const char *SAMPLE_XML = R"(
<root xmlns:ns="http://example.com/ns" id="r">
  <!-- top comment -->
  <ns:item id="1" type="book">Alpha<sub id="1a">One</sub></ns:item>
  <item id="2" type="cd">Beta</item>
  <?pi target-data?>
</root>
)";

} // namespace

#ifdef LXQ_BACKEND_LEXBOR
#define SKIP_IF_LEXBOR() GTEST_SKIP() << "XML-only test skipped on lexbor backend"
#else
#define SKIP_IF_LEXBOR() ((void)0)
#endif

TEST(XPathNodeAdapterTest, All13AxesOnXmlTree)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(SAMPLE_XML));

    auto rootNode = NodeHandle::fromNativeNode(doc.getNativeRoot());
    ASSERT_TRUE(rootNode.isValid());
    EXPECT_EQ(rootNode.kind, NodeHandle::Kind::Element);
    EXPECT_EQ(rootNode.localName(), "root");

    // child::
    auto children = traverseAxis(rootNode, Axis::Child);
    // comment, ns:item, item, pi
    ASSERT_EQ(children.size(), 4u);
    EXPECT_EQ(children[0].kind, NodeHandle::Kind::Comment);
    EXPECT_EQ(children[1].localName(), "item");
    EXPECT_EQ(children[1].namespaceUri(), "http://example.com/ns");
    EXPECT_EQ(children[2].localName(), "item");
    EXPECT_EQ(children[3].kind, NodeHandle::Kind::ProcessingInstruction);

    // attribute::
    auto attrs = traverseAxis(children[1], Axis::Attribute);
    ASSERT_EQ(attrs.size(), 2u);
    EXPECT_EQ(attrs[0].localName(), "id");
    EXPECT_EQ(attrs[0].stringValue(), "1");
    EXPECT_EQ(attrs[1].localName(), "type");
    EXPECT_EQ(attrs[1].stringValue(), "book");

    // namespace:: (xml + ns on ns:item)
    auto namespaces = traverseAxis(children[1], Axis::Namespace);
    bool foundNs = false;
    for (const auto &nsNode : namespaces)
    {
        EXPECT_EQ(nsNode.kind, NodeHandle::Kind::Namespace);
        EXPECT_EQ(nsNode.parent(), children[1]);
        if (nsNode.localName() == "ns")
        {
            foundNs = true;
            EXPECT_EQ(nsNode.stringValue(), "http://example.com/ns");
        }
    }
    EXPECT_TRUE(foundNs);

    // parent:: and ancestor::
    auto subNodes = traverseAxis(children[1], Axis::Child);
    ASSERT_EQ(subNodes.size(), 2u); // "Alpha" text + <sub>
    auto sub = subNodes[1];
    EXPECT_EQ(sub.localName(), "sub");

    auto parents = traverseAxis(sub, Axis::Parent);
    ASSERT_EQ(parents.size(), 1u);
    EXPECT_EQ(parents[0], children[1]);

    auto ancestors = traverseAxis(sub, Axis::Ancestor);
    ASSERT_EQ(ancestors.size(), 3u); // ns:item, root, document (reverse doc order -> doc order after sort)

    auto ancestorOrSelf = traverseAxis(sub, Axis::AncestorOrSelf);
    ASSERT_EQ(ancestorOrSelf.size(), 4u);

    // descendant:: and descendant-or-self::
    auto descendants = traverseAxis(rootNode, Axis::Descendant);
    EXPECT_GE(descendants.size(), 6u);
    auto descOrSelf = traverseAxis(rootNode, Axis::DescendantOrSelf);
    EXPECT_EQ(descOrSelf.size(), descendants.size() + 1);

    // self::
    auto self = traverseAxis(sub, Axis::Self);
    ASSERT_EQ(self.size(), 1u);
    EXPECT_EQ(self[0], sub);

    // following-sibling:: and preceding-sibling::
    auto followingSibs = traverseAxis(children[1], Axis::FollowingSibling);
    ASSERT_EQ(followingSibs.size(), 2u); // item, pi
    auto precedingSibs = traverseAxis(children[2], Axis::PrecedingSibling);
    ASSERT_EQ(precedingSibs.size(), 2u); // ns:item, comment

    // following:: and preceding::
    auto following = traverseAxis(sub, Axis::Following);
    ASSERT_EQ(following.size(), 3u); // item, "Beta", pi
    auto preceding = traverseAxis(children[2], Axis::Preceding);
    EXPECT_GE(preceding.size(), 4u); // comment, ns:item's text/sub, etc. (not ancestors)
}

TEST(XPathNodeAdapterTest, DocumentOrderAndDeduplication)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(SAMPLE_XML));
    auto rootNode = NodeHandle::fromNativeNode(doc.getNativeRoot());
    auto children = traverseAxis(rootNode, Axis::Child);
    auto attrs = traverseAxis(children[1], Axis::Attribute);
    auto namespaces = traverseAxis(children[1], Axis::Namespace);

    // Element < Namespace < Attribute < Child
    ASSERT_FALSE(namespaces.empty());
    ASSERT_FALSE(attrs.empty());
    EXPECT_LT(compareDocumentOrder(children[1], namespaces[0]), 0);
    EXPECT_LT(compareDocumentOrder(namespaces[0], attrs[0]), 0);
    EXPECT_LT(compareDocumentOrder(attrs[0], children[2]), 0);

    std::vector<NodeHandle> list = {children[2], attrs[0], rootNode, children[2], rootNode};
    sortAndDeduplicate(list);
    ASSERT_EQ(list.size(), 3u);
    EXPECT_EQ(list[0], rootNode);
    EXPECT_EQ(list[1], attrs[0]);
    EXPECT_EQ(list[2], children[2]);
}

TEST(XPathNodeAdapterTest, XdmValueAndStrictToQueryResult)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory("<div><p>Hello</p><span>World</span></div>"));
    auto rootNode = NodeHandle::fromNativeNode(doc.getNativeRoot());
    auto bodyChildren = traverseAxis(rootNode, Axis::Child);
    ASSERT_FALSE(bodyChildren.empty());

    // Element-only sequence converts to QueryResult
    XdmValue elemSeq({XdmItem(rootNode)});
    QueryResult qr = elemSeq.toQueryResult();
    EXPECT_EQ(qr.size(), 1u);

    // Atomic value throws XPathTypeException
    XdmValue atomicSeq({XdmItem(XdmAtomicValue(int64_t{42}))});
    EXPECT_THROW((void)atomicSeq.toQueryResult(), lxml2::XPathTypeException);

    // Effective boolean value
    EXPECT_FALSE(XdmValue().effectiveBooleanValue());
    EXPECT_TRUE(elemSeq.effectiveBooleanValue());
    EXPECT_FALSE(XdmValue({XdmItem(XdmAtomicValue(int64_t{0}))}).effectiveBooleanValue());
    EXPECT_TRUE(XdmValue({XdmItem(XdmAtomicValue(int64_t{1}))}).effectiveBooleanValue());
    EXPECT_FALSE(XdmValue({XdmItem(XdmAtomicValue(std::string("")))}).effectiveBooleanValue());
    EXPECT_TRUE(XdmValue({XdmItem(XdmAtomicValue(std::string("a")))}).effectiveBooleanValue());
}

TEST(XPathNodeAdapterTest, HtmlVsXmlCaseSensitivity)
{
    Document htmlDoc;
    ASSERT_TRUE(htmlDoc.parseMemory("<HTML><BODY><DIV data-Id=\"42\"><SPAN>Hi</SPAN></DIV></BODY></HTML>"));

    auto htmlRoot = NodeHandle::fromNativeNode(htmlDoc.getNativeRoot());
    auto divRes = htmlDoc.EvaluateXPath("//DIV");
    EXPECT_EQ(divRes.size(), 1u);
    auto divLowerRes = htmlDoc.EvaluateXPath("//div");
    EXPECT_EQ(divLowerRes.size(), 1u);
    auto eqEmptyRes = htmlDoc.EvaluateXPath("//Q{}DIV");
    EXPECT_EQ(eqEmptyRes.size(), 1u);
    auto localWildRes = htmlDoc.EvaluateXPath("//*:SPAN");
    EXPECT_EQ(localWildRes.size(), 1u);
    auto elemKindRes = htmlDoc.EvaluateXPath("//element(DIV)");
    EXPECT_EQ(elemKindRes.size(), 1u);
    auto attrKindRes = htmlDoc.EvaluateXPath("//div/@attribute(DATA-ID)");
    EXPECT_EQ(attrKindRes.size(), 1u);
    EXPECT_TRUE(htmlRoot.isHtml());

#ifdef LXQ_BACKEND_LIBXML2
	Document xmlTestDoc;
	ASSERT_TRUE(xmlTestDoc.parseXmlMemory(SAMPLE_XML));
	EXPECT_EQ(xmlTestDoc.EvaluateXPath("//ITEM").size(), 0u);
	EXPECT_EQ(xmlTestDoc.EvaluateXPath("//item").size(), 1u);
	EXPECT_EQ(xmlTestDoc.EvaluateXPath("//element(ITEM)").size(), 0u);
#endif
}

TEST(XPathNodeAdapterTest, PrefixWildcardWithUriAndEQName)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(SAMPLE_XML));
    auto rootNode = NodeHandle::fromNativeNode(doc.getNativeRoot());
    auto children = traverseAxis(rootNode, Axis::Child);
    ASSERT_EQ(children.size(), 4u);

    NodeTest prefixUriWildcard;
    prefixUriWildcard.kind = NodeTest::Kind::PrefixWildcard;
    prefixUriWildcard.nsUri = "http://example.com/ns";

    std::unordered_map<std::string, std::string> emptyNs;
    EXPECT_TRUE(matchesNodeTest(children[1], prefixUriWildcard, Axis::Child, emptyNs));
    EXPECT_FALSE(matchesNodeTest(children[2], prefixUriWildcard, Axis::Child, emptyNs));

    auto eqWildcardRes = doc.EvaluateXPath("//Q{http://example.com/ns}*");
    ASSERT_EQ(eqWildcardRes.size(), 1u);
    EXPECT_EQ(eqWildcardRes[0].asNode().localName(), "item");
    EXPECT_EQ(eqWildcardRes[0].asNode().namespaceUri(), "http://example.com/ns");
}

TEST(XPathNodeAdapterTest, NestedDocumentNodeAndTypedKindTests)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(SAMPLE_XML));

    auto docRootMatch = doc.EvaluateXPath("/self::document-node(element(root))");
    EXPECT_EQ(docRootMatch.size(), 1u);

    auto docWrongRoot = doc.EvaluateXPath("/self::document-node(element(other))");
    EXPECT_EQ(docWrongRoot.size(), 0u);

    auto docElemWildcard = doc.EvaluateXPath("/self::document-node(element(*))");
    EXPECT_EQ(docElemWildcard.size(), 1u);

    auto typedElemOk = doc.EvaluateXPath("//element(item, xs:untyped)");
    EXPECT_EQ(typedElemOk.size(), 1u);

    auto typedElemFail = doc.EvaluateXPath("//element(item, xs:integer)");
    EXPECT_EQ(typedElemFail.size(), 0u);

    auto typedAttrOk = doc.EvaluateXPath("//@attribute(id, xs:untypedAtomic)");
    EXPECT_EQ(typedAttrOk.size(), 4u);

    auto typedAttrFail = doc.EvaluateXPath("//@attribute(id, xs:integer)");
    EXPECT_EQ(typedAttrFail.size(), 0u);

    auto nsElem = doc.EvaluateXPath("//element(Q{http://example.com/ns}item)");
    ASSERT_EQ(nsElem.size(), 1u);
    EXPECT_EQ(nsElem[0].asNode().namespaceUri(), "http://example.com/ns");

    // Multi-element document (e.g. HTML fragment or XML without single root element)
    Document emptyDoc;
    ASSERT_TRUE(emptyDoc.parseXmlMemory("<root/>"));
    NodeTest docTest;
    docTest.kind = NodeTest::Kind::Document;
    auto inner = std::make_shared<NodeTest>();
    inner->kind = NodeTest::Kind::Element;
    inner->local = "root";
    docTest.innerTest = inner;
    std::unordered_map<std::string, std::string> emptyNs;
    EXPECT_TRUE(matchesNodeTest(NodeHandle::fromNativeDoc(emptyDoc.getNativeDoc()), docTest, Axis::Self, emptyNs));
}

TEST(XPathNodeAdapterTest, CrossDocumentCompareDocumentOrderStrictWeakOrdering)
{
    SKIP_IF_LEXBOR();
    Document doc1;
    Document doc2;
    Document doc3;
    ASSERT_TRUE(doc1.parseXmlMemory("<a id='1'><b/></a>"));
    ASSERT_TRUE(doc2.parseXmlMemory("<c id='2'><d/></c>"));
    ASSERT_TRUE(doc3.parseXmlMemory("<e id='3'><f/></e>"));

    std::vector<NodeHandle> nodes;
    for (Document *d : {&doc1, &doc2, &doc3})
    {
        auto root = NodeHandle::fromNativeNode(d->getNativeRoot());
        nodes.push_back(NodeHandle::fromNativeDoc(d->getNativeDoc()));
        nodes.push_back(root);
        for (const auto &attr : traverseAxis(root, Axis::Attribute))
        {
            nodes.push_back(attr);
        }
        for (const auto &child : traverseAxis(root, Axis::Child))
        {
            nodes.push_back(child);
        }
    }

    // Verify irreflexivity, asymmetry, and transitivity across all triples
    for (std::size_t i = 0; i < nodes.size(); ++i)
    {
        EXPECT_EQ(compareDocumentOrder(nodes[i], nodes[i]), 0);
        for (std::size_t j = 0; j < nodes.size(); ++j)
        {
            int cij = compareDocumentOrder(nodes[i], nodes[j]);
            int cji = compareDocumentOrder(nodes[j], nodes[i]);
            EXPECT_EQ(cij, -cji);
            if (cij < 0)
            {
                for (std::size_t k = 0; k < nodes.size(); ++k)
                {
                    if (compareDocumentOrder(nodes[j], nodes[k]) < 0)
                    {
                        EXPECT_LT(compareDocumentOrder(nodes[i], nodes[k]), 0);
                    }
                }
            }
        }
    }

    // Duplicate + reverse-order sortAndDeduplicate across multiple documents
    std::vector<NodeHandle> mixed(nodes.rbegin(), nodes.rend());
    mixed.insert(mixed.end(), nodes.begin(), nodes.end());
    sortAndDeduplicate(mixed);
    EXPECT_EQ(mixed.size(), nodes.size());
}

TEST(XPathNodeAdapterTest, All13AxesAndNameTestsXmlVsHtml)
{
    SKIP_IF_LEXBOR();
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(
        "<?pi v?><root xmlns:ns='urn:ns'><!--c--><ns:a id='1'><b/>txt<c/></ns:a><d/></root>"));

    auto root = NodeHandle::fromNativeDoc(doc.getNativeDoc());
    auto docChildren = traverseAxis(root, Axis::Child);
    // PI + root element = 2
    EXPECT_EQ(docChildren.size(), 2u);

    auto bRes = doc.EvaluateXPath("//b");
    ASSERT_EQ(bRes.size(), 1u);
    NodeHandle b = bRes[0].asNode();

    EXPECT_EQ(traverseAxis(b, Axis::Self).size(), 1u);
    EXPECT_EQ(traverseAxis(b, Axis::Parent).size(), 1u);
    EXPECT_EQ(traverseAxis(b, Axis::Ancestor).size(), 3u); // ns:a, root, doc
    EXPECT_EQ(traverseAxis(b, Axis::AncestorOrSelf).size(), 4u);
    EXPECT_EQ(traverseAxis(b, Axis::FollowingSibling).size(), 2u); // txt, c
    EXPECT_EQ(traverseAxis(b, Axis::PrecedingSibling).size(), 0u);
    EXPECT_EQ(traverseAxis(b, Axis::Following).size(), 3u); // txt, c, d
    EXPECT_EQ(traverseAxis(b, Axis::Preceding).size(), 2u); // <!--c-->, <?pi v?>

    // Namespace & Attribute axes on ns:a
    auto aNode = doc.EvaluateXPath("//ns:a")[0].asNode();
    EXPECT_EQ(traverseAxis(aNode, Axis::Attribute).size(), 1u);
    EXPECT_GE(traverseAxis(aNode, Axis::Namespace).size(), 2u); // ns + xml

    // NameTests: *, ns:*, *:a, Q{urn:ns}a
    EXPECT_EQ(doc.EvaluateXPath("count(//ns:*)")[0].asAtomic().asInteger(), 1);
    EXPECT_EQ(doc.EvaluateXPath("count(//*:a)")[0].asAtomic().asInteger(), 1);
    EXPECT_EQ(doc.EvaluateXPath("count(//Q{urn:ns}a)")[0].asAtomic().asInteger(), 1);

    // HTML5 case-insensitive element NameTest
    Document htmlDoc;
    ASSERT_TRUE(htmlDoc.parseMemory("<DIV><SPAN>ok</SPAN></DIV>"));
    EXPECT_EQ(htmlDoc.EvaluateXPath("count(//span)")[0].asAtomic().asInteger(), 1);
}

TEST(XPathNodeAdapterTest, HtmlAllAxesDocumentStringValueAndTextAttrParents)
{
    Document doc;
    ASSERT_TRUE(doc.parseMemory(
        "<html><body>"
        "<div id='wrap' data-role='main'><!--c--><a id='a1'>one</a>txt<b id='b1'>two</b></div>"
        "<p id='p1'>end</p>"
        "</body></html>"));

    // Document string-value includes all descendant text, excludes comments
    auto docStr = doc.EvaluateXPath("string(/)");
    ASSERT_EQ(docStr.size(), 1u);
    EXPECT_EQ(docStr[0].asAtomic().asString(), "onetxttwoend");

    auto aNode = doc.EvaluateXPath("//a")[0].asNode();
    EXPECT_EQ(traverseAxis(aNode, Axis::Self).size(), 1u);
    EXPECT_EQ(traverseAxis(aNode, Axis::Parent).size(), 1u);
    EXPECT_EQ(traverseAxis(aNode, Axis::Ancestor).size(), 4u); // div, body, html, doc
    EXPECT_EQ(traverseAxis(aNode, Axis::AncestorOrSelf).size(), 5u);
    EXPECT_EQ(traverseAxis(aNode, Axis::FollowingSibling).size(), 2u); // txt, b
    EXPECT_EQ(traverseAxis(aNode, Axis::PrecedingSibling).size(), 1u); // <!--c-->
    EXPECT_EQ(traverseAxis(aNode, Axis::Following).size(), 5u); // txt, b, 'two', p, 'end'
    EXPECT_GE(traverseAxis(aNode, Axis::Preceding).size(), 1u); // <!--c--> (plus implicit <head> on HTML5)

    // Parent axis from attribute and text nodes
    auto attrParent = doc.EvaluateXPath("local-name(//div/@data-role/parent::*)");
    ASSERT_EQ(attrParent.size(), 1u);
    EXPECT_EQ(attrParent[0].asAtomic().asString(), "div");

    auto textParent = doc.EvaluateXPath("string(//a/text()/parent::*/@id)");
    ASSERT_EQ(textParent.size(), 1u);
    EXPECT_EQ(textParent[0].asAtomic().asString(), "a1");
}

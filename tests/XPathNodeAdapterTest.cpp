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

TEST(XPathNodeAdapterTest, All13AxesOnXmlTree)
{
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(SAMPLE_XML));

    auto rootNode = NodeHandle::fromNode(doc.getRoot());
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
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory(SAMPLE_XML));
    auto rootNode = NodeHandle::fromNode(doc.getRoot());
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
    auto rootNode = NodeHandle::fromNode(doc.getRoot());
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

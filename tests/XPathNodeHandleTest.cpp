#include <gtest/gtest.h>
#include "Document.h"
#include "xpath/XPathTypes.h"

using namespace lxml2::xpath;

TEST(XPathNodeHandleTest, NullAndInvalidHandles)
{
	NodeHandle nullNode = NodeHandle::fromNativeNode(nullptr);
	EXPECT_EQ(nullNode.kind, NodeHandle::Kind::Invalid);
	EXPECT_EQ(nullNode.localName(), "");
	EXPECT_EQ(nullNode.namespaceUri(), "");
	EXPECT_EQ(nullNode.prefix(), "");
	EXPECT_EQ(nullNode.nodeName(), "");
	EXPECT_EQ(nullNode.stringValue(), "");
	EXPECT_EQ(nullNode.ownerDocument(), nullptr);
	EXPECT_EQ(nullNode.parent().kind, NodeHandle::Kind::Invalid);
	EXPECT_FALSE(nullNode.isHtml());

	EXPECT_EQ(NodeHandle::fromNativeDoc(nullptr).kind, NodeHandle::Kind::Invalid);
	EXPECT_EQ(NodeHandle::fromNativeAttr(nullptr).kind, NodeHandle::Kind::Invalid);

	NodeHandle otherInvalid;
	EXPECT_TRUE(nullNode == otherInvalid);
}

TEST(XPathNodeHandleTest, HtmlDocumentAndNodeMetadata)
{
	Document html;
	ASSERT_TRUE(html.parseMemory("<html><body><div id='x'>hello<!--c--></div></body></html>"));
	auto docHandle = NodeHandle::fromNativeDoc(html.getNativeDoc());
	EXPECT_EQ(docHandle.kind, NodeHandle::Kind::Document);
	EXPECT_TRUE(docHandle.isHtml());
	EXPECT_EQ(docHandle.parent().kind, NodeHandle::Kind::Invalid);
	EXPECT_EQ(docHandle.localName(), "");
	EXPECT_EQ(docHandle.namespaceUri(), "");
	EXPECT_EQ(docHandle.prefix(), "");

	auto divOpt = html.Find("div").at(0);
	ASSERT_TRUE(divOpt.has_value());
	auto divHandle = NodeHandle::fromNativeNode((*divOpt)());
	EXPECT_EQ(divHandle.kind, NodeHandle::Kind::Element);
	EXPECT_TRUE(divHandle.isHtml());
	EXPECT_EQ(divHandle.localName(), "div");
	EXPECT_EQ(divHandle.nodeName(), "div");
	EXPECT_EQ(divHandle.stringValue(), "hello");
	EXPECT_EQ(divHandle.parent().localName(), "body");
	EXPECT_FALSE(divHandle == docHandle);
	EXPECT_TRUE(divHandle == NodeHandle::fromNativeNode((*divOpt)()));
}

#ifdef LXQ_BACKEND_LIBXML2
TEST(XPathNodeHandleTest, LibXml2AllNodeKindsAttributesAndNamespaces)
{
	Document xml;
	ASSERT_TRUE(xml.parseXmlMemory(
	    "<ns:root xmlns:ns='urn:test'><?pi data?><!--note--><![CDATA[cd]]>txt<ns:child ns:k='v'/></ns:root>"));
	auto docHandle = NodeHandle::fromNativeDoc(xml.getNativeDoc());
	EXPECT_EQ(docHandle.kind, NodeHandle::Kind::Document);
	EXPECT_FALSE(docHandle.isHtml());

	auto root = xml.getRoot();
	ASSERT_NE(root, nullptr);
	auto rootHandle = NodeHandle::fromNativeNode(root);
	EXPECT_EQ(rootHandle.kind, NodeHandle::Kind::Element);
	EXPECT_EQ(rootHandle.localName(), "root");
	EXPECT_EQ(rootHandle.prefix(), "ns");
	EXPECT_EQ(rootHandle.namespaceUri(), "urn:test");
	EXPECT_EQ(rootHandle.nodeName(), "ns:root");

	// Namespace handle null guards & equality
	EXPECT_EQ(NodeHandle::fromNs(nullptr, root).kind, NodeHandle::Kind::Invalid);
	EXPECT_EQ(NodeHandle::fromNs(root->nsDef, nullptr).kind, NodeHandle::Kind::Invalid);
	ASSERT_NE(root->nsDef, nullptr);
	auto nsHandle = NodeHandle::fromNs(root->nsDef, root);
	EXPECT_EQ(nsHandle.kind, NodeHandle::Kind::Namespace);
	EXPECT_EQ(nsHandle.localName(), "ns");
	EXPECT_EQ(nsHandle.stringValue(), "urn:test");
	EXPECT_TRUE(nsHandle.parent() == rootHandle);
	EXPECT_TRUE(nsHandle == NodeHandle::fromNs(root->nsDef, root));

	NodeHandle nsNullNs;
	nsNullNs.kind = NodeHandle::Kind::Namespace;
	nsNullNs.node = root;
	nsNullNs.ns = nullptr;
	EXPECT_EQ(nsNullNs.localName(), "");
	EXPECT_EQ(nsNullNs.stringValue(), "");
	EXPECT_FALSE(nsHandle == nsNullNs);
	EXPECT_FALSE(nsNullNs == nsHandle);

	NodeHandle nsOtherOwner;
	nsOtherOwner.kind = NodeHandle::Kind::Namespace;
	nsOtherOwner.node = nullptr;
	nsOtherOwner.ns = root->nsDef;
	EXPECT_FALSE(nsHandle == nsOtherOwner);

	// Default namespace (prefix == nullptr)
	Document defNsDoc;
	ASSERT_TRUE(defNsDoc.parseXmlMemory("<root xmlns='urn:def'/>"));
	auto defRoot = defNsDoc.getRoot();
	ASSERT_NE(defRoot, nullptr);
	ASSERT_NE(defRoot->nsDef, nullptr);
	auto defNsHandle = NodeHandle::fromNs(defRoot->nsDef, defRoot);
	EXPECT_EQ(defNsHandle.localName(), "");
	EXPECT_EQ(defNsHandle.stringValue(), "urn:def");

	// Namespace node passed through fromNativeNode
	auto rawNs = NodeHandle::fromNativeNode(reinterpret_cast<lxq::NativeNodePtr>(root->nsDef));
	EXPECT_EQ(rawNs.kind, NodeHandle::Kind::Namespace);

	// Walk all child kinds: PI, Comment, CData, Text, Element + Attribute
	bool sawPi = false, sawComment = false, sawCData = false, sawText = false, sawAttr = false;
	for (lxq::NativeNodePtr ch = lxq::dom::firstChild(root); ch != nullptr; ch = lxq::dom::nextSibling(ch))
	{
		auto h = NodeHandle::fromNativeNode(ch);
		if (lxq::dom::nodeType(ch) == lxq::NodeType::ProcessingInstruction)
		{
			sawPi = true;
			EXPECT_EQ(h.kind, NodeHandle::Kind::ProcessingInstruction);
			EXPECT_EQ(h.localName(), "pi");
			EXPECT_EQ(h.stringValue(), "data");
		}
		else if (lxq::dom::nodeType(ch) == lxq::NodeType::Comment)
		{
			sawComment = true;
			EXPECT_EQ(h.kind, NodeHandle::Kind::Comment);
			EXPECT_EQ(h.stringValue(), "note");
		}
		else if (lxq::dom::nodeType(ch) == lxq::NodeType::CData)
		{
			sawCData = true;
			EXPECT_EQ(h.kind, NodeHandle::Kind::Text);
			EXPECT_EQ(h.stringValue(), "cd");
		}
		else if (lxq::dom::nodeType(ch) == lxq::NodeType::Text)
		{
			sawText = true;
			EXPECT_EQ(h.kind, NodeHandle::Kind::Text);
			EXPECT_EQ(h.stringValue(), "txt");
		}
		else if (lxq::dom::nodeType(ch) == lxq::NodeType::Element)
		{
			xmlAttrPtr attr = ch->properties;
			ASSERT_NE(attr, nullptr);
			sawAttr = true;
			auto ah = NodeHandle::fromNativeAttr(attr);
			EXPECT_EQ(ah.kind, NodeHandle::Kind::Attribute);
			EXPECT_EQ(ah.localName(), "k");
			EXPECT_EQ(ah.prefix(), "ns");
			EXPECT_EQ(ah.namespaceUri(), "urn:test");
			EXPECT_EQ(ah.nodeName(), "ns:k");
			EXPECT_EQ(ah.stringValue(), "v");
			EXPECT_TRUE(ah.parent() == h);
			EXPECT_EQ(ah.ownerDocument(), xml.getNativeDoc());
			EXPECT_TRUE(ah == NodeHandle::fromNativeNode(reinterpret_cast<lxq::NativeNodePtr>(attr)));
		}
	}
	EXPECT_TRUE(sawPi && sawComment && sawCData && sawText && sawAttr);

	// Null attr / null node defensive guards
	NodeHandle nullAttr;
	nullAttr.kind = NodeHandle::Kind::Attribute;
	nullAttr.attr = nullptr;
	EXPECT_EQ(nullAttr.stringValue(), "");
	EXPECT_EQ(nullAttr.ownerDocument(), nullptr);
	EXPECT_EQ(nullAttr.parent().kind, NodeHandle::Kind::Invalid);

	NodeHandle nullElem;
	nullElem.kind = NodeHandle::Kind::Element;
	nullElem.node = nullptr;
	EXPECT_EQ(nullElem.stringValue(), "");
	EXPECT_EQ(nullElem.ownerDocument(), nullptr);
	EXPECT_EQ(nullElem.parent().kind, NodeHandle::Kind::Invalid);
}
#endif

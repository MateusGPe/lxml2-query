#include <gtest/gtest.h>
#include "Helpers.h"
#include "Exceptions.h"
#include "Document.h"
#include "xpath/XPathTypes.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathParser.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using namespace lxml2::xpath;

namespace
{

template <typename Fn>
void expectXPathErrorCode(Fn &&fn, const std::string &expectedCode)
{
    try
    {
        fn();
        FAIL() << "Expected XPathException with code " << expectedCode;
    }
    catch (const lxml2::XPathException &ex)
    {
        EXPECT_EQ(ex.code(), expectedCode) << "Message: " << ex.what();
    }
}

} // namespace


TEST(XPathTypesTest, SequenceTypeParsingMatchingAndSubtyping)
{
    auto stEmpty = SequenceType::parse("empty-sequence()");
    EXPECT_TRUE(stEmpty.matches(XdmValue{}));
    EXPECT_FALSE(stEmpty.matches(XdmValue::fromInteger(1)));

    auto stIntPlus = SequenceType::parse("xs:integer+");
    EXPECT_FALSE(stIntPlus.matches(XdmValue{}));
    EXPECT_TRUE(stIntPlus.matches(XdmValue::fromInteger(42)));
    EXPECT_TRUE(stIntPlus.matches(XdmValue(std::vector<XdmItem>{
        XdmItem(XdmAtomicValue(static_cast<int64_t>(1), AtomicType::Byte)),
        XdmItem(XdmAtomicValue(static_cast<int64_t>(2), AtomicType::PositiveInteger)),
    })));
    EXPECT_FALSE(stIntPlus.matches(XdmValue::fromString("42")));

    auto stNum = SequenceType::parse("xs:numeric?");
    EXPECT_TRUE(stNum.matches(XdmValue{}));
    EXPECT_TRUE(stNum.matches(XdmValue(XdmItem(XdmAtomicValue(1.5, AtomicType::Decimal)))));

    // Map & Array SequenceTypes
    auto m = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{
        {XdmAtomicValue("a"), XdmValue::fromInteger(1)},
        {XdmAtomicValue("b"), XdmValue(std::vector<XdmItem>{XdmItem(XdmAtomicValue(static_cast<int64_t>(2))), XdmItem(XdmAtomicValue(static_cast<int64_t>(3)))})},
    });
    EXPECT_TRUE(SequenceType::parse("map(xs:string, xs:integer+)").matches(XdmValue(XdmItem(m))));
    EXPECT_FALSE(SequenceType::parse("map(xs:string, xs:integer)").matches(XdmValue(XdmItem(m))));
    EXPECT_TRUE(SequenceType::parse("function(*)").matches(XdmValue(XdmItem(m))));
    EXPECT_TRUE(SequenceType::parse("function(xs:string) as xs:integer*").matches(XdmValue(XdmItem(m))));
    EXPECT_FALSE(SequenceType::parse("function(xs:string) as xs:integer+").matches(XdmValue(XdmItem(m))));

    auto arr = std::make_shared<const XdmArray>(std::vector<XdmValue>{
        XdmValue::fromDouble(1.5),
        XdmValue{},
    });
    EXPECT_TRUE(SequenceType::parse("array(xs:double?)").matches(XdmValue(XdmItem(arr))));
    EXPECT_FALSE(SequenceType::parse("array(xs:double)").matches(XdmValue(XdmItem(arr))));

    // Function contravariant params & covariant return
    auto stDecimal = std::make_shared<const SequenceType>(SequenceType::parse("xs:decimal"));
    auto stInt = std::make_shared<const SequenceType>(SequenceType::parse("xs:integer"));
    auto stDouble = std::make_shared<const SequenceType>(SequenceType::parse("xs:double"));
    auto fn = std::make_shared<const XdmFunction>(
        "f", 1,
        [](const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromInteger(1); },
        std::vector<std::shared_ptr<const SequenceType>>{stDecimal},
        stInt);
    EXPECT_TRUE(SequenceType::parse("function(xs:integer) as xs:decimal").matches(XdmValue(XdmItem(fn))));
    EXPECT_FALSE(SequenceType::parse("function(xs:double) as xs:decimal").matches(XdmValue(XdmItem(fn))));
    EXPECT_FALSE(SequenceType::parse("function(xs:integer) as xs:byte").matches(XdmValue(XdmItem(fn))));
    EXPECT_TRUE(SequenceType::parse("xs:byte").isSubtypeOf(*stDouble) == false);
    EXPECT_TRUE(SequenceType::parse("xs:byte").isSubtypeOf(*stDecimal));

    // Nested document-node(element(root))
    Document doc;
#ifdef LXQ_BACKEND_LEXBOR
    ASSERT_TRUE(doc.parseMemory("<root><child/></root>"));
    XdmValue docVal(XdmItem(NodeHandle::fromNativeDoc(doc.getNativeDoc())));
    EXPECT_TRUE(SequenceType::parse("document-node(element(html))").matches(docVal));
#else
    ASSERT_TRUE(doc.parseXmlMemory("<root><child/></root>"));
    XdmValue docVal(XdmItem(NodeHandle::fromNativeDoc(doc.getNativeDoc())));
    EXPECT_TRUE(SequenceType::parse("document-node(element(root))").matches(docVal));
#endif
    EXPECT_FALSE(SequenceType::parse("document-node(element(other))").matches(docVal));
}

// ============================================================================
// F8: Helpers.h (UTF-8, XML NCName, DepthGuard, EvalDepthGuard)
// ============================================================================

TEST(XPathTypesTest, SharedHelpersUtf8NcNameAndDepthGuards)
{
    // Valid UTF-8 (ASCII + 2-byte + 3-byte + 4-byte emoji)
    std::string s = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"; // "aé€😀"
    EXPECT_TRUE(lxml2::utf8Valid(s));
    EXPECT_EQ(lxml2::utf8Length(s), 4u);
    auto cps = lxml2::utf8ToCodepoints(s);
    ASSERT_EQ(cps.size(), 4u);
    EXPECT_EQ(cps[0], U'a');
    EXPECT_EQ(cps[1], 0x00E9u);
    EXPECT_EQ(cps[2], 0x20ACu);
    EXPECT_EQ(cps[3], 0x1F600u);
    EXPECT_EQ(lxml2::utf8Slice(s, 1, 2), "\xC3\xA9\xE2\x82\xAC");

    // Invalid UTF-8: surrogate U+D800, overlong '/', > U+10FFFF
    EXPECT_FALSE(lxml2::utf8Valid("\xED\xA0\x80"));
    EXPECT_FALSE(lxml2::utf8Valid("\xC0\xAF"));
    EXPECT_FALSE(lxml2::utf8Valid("\xF4\x90\x80\x80"));
    EXPECT_FALSE(lxml2::utf8Valid("\x80"));

    // XML 1.0 5th ed NCName / Name / QName / PI target
    EXPECT_FALSE(lxml2::isXmlNCNameStart(0xD7)); // ×
    EXPECT_FALSE(lxml2::isXmlNCNameStart(0xF7)); // ÷
    EXPECT_TRUE(lxml2::isXmlNCNameStart(0xC0));  // À
    EXPECT_TRUE(lxml2::isValidNCName("foo_bar-1.2"));
    EXPECT_FALSE(lxml2::isValidNCName("a:b"));
    EXPECT_TRUE(lxml2::isValidQName("a:b"));
    EXPECT_FALSE(lxml2::isValidQName("a:b:c"));
    EXPECT_TRUE(lxml2::isValidXmlName(":a:b"));
    EXPECT_TRUE(lxml2::isValidNMTOKEN("123-abc"));
    EXPECT_TRUE(lxml2::isValidPITarget("my-pi"));
    EXPECT_FALSE(lxml2::isValidPITarget("xml"));
    EXPECT_FALSE(lxml2::isValidPITarget("XML"));

    // DepthGuard must not leak depth on throw
    std::size_t parseDepth = 2;
    EXPECT_THROW({ lxml2::DepthGuard g(parseDepth, 2, "limit", 0); }, lxml2::ParseException);
    EXPECT_EQ(parseDepth, 2u);

    // EvalDepthGuard throws XPathException("FOER0000") and must not leak depth on throw
    std::size_t evalDepth = 2;
    expectXPathErrorCode([&] { lxml2::EvalDepthGuard g(evalDepth, 2, "eval limit"); }, "FOER0000");
    EXPECT_EQ(evalDepth, 2u);
}

TEST(XPathSequenceTypeTest, ParseAllKindsErrorsAndOccurrenceRules)
{
    // Empty & invalid occurrence on empty-sequence()
    EXPECT_THROW((void)SequenceType::parse(""), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("   \t  "), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("empty-sequence()?"), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("empty-sequence()*"), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("empty-sequence()+"), lxml2::ParseException);

    // allowEmptyFallback sets ZeroOrOne when no trailing occurrence
    auto stFallback = SequenceType::parse("xs:string", true);
    EXPECT_EQ(stFallback.occurrence, Occurrence::ZeroOrOne);
    EXPECT_TRUE(stFallback.matches(XdmValue{}));

    // Simple node kinds
    EXPECT_EQ(SequenceType::parse("item()").itemKind, SequenceType::ItemKind::AnyItem);
    EXPECT_EQ(SequenceType::parse("node()").itemKind, SequenceType::ItemKind::Node);
    EXPECT_EQ(SequenceType::parse("text()").itemKind, SequenceType::ItemKind::Text);
    EXPECT_EQ(SequenceType::parse("comment()").itemKind, SequenceType::ItemKind::Comment);
    EXPECT_EQ(SequenceType::parse("namespace-node()").itemKind, SequenceType::ItemKind::NamespaceNode);

    // Processing instruction variants
    auto piAny = SequenceType::parse("processing-instruction()");
    EXPECT_EQ(piAny.itemKind, SequenceType::ItemKind::ProcessingInstruction);
    EXPECT_TRUE(piAny.nodeName.empty());
    EXPECT_EQ(SequenceType::parse("processing-instruction(xml-stylesheet)").nodeName, "xml-stylesheet");
    EXPECT_EQ(SequenceType::parse("processing-instruction(\" target \")").nodeName, "target");
    EXPECT_EQ(SequenceType::parse("processing-instruction('target')").nodeName, "target");

    // Document, element, attribute, schema-* variants
    auto docBare = SequenceType::parse("document-node()");
    EXPECT_EQ(docBare.itemKind, SequenceType::ItemKind::Document);
    EXPECT_FALSE(docBare.innerNodeTest);

    auto elWild = SequenceType::parse("element(*, xs:anyType?)");
    EXPECT_TRUE(elWild.wildcardName);
    EXPECT_TRUE(elWild.nillable);
    EXPECT_EQ(elWild.typeAnnotation, "xs:anyType");

    auto elNamed = SequenceType::parse("element(item, xs:untyped)");
    EXPECT_EQ(elNamed.nodeName, "item");
    EXPECT_FALSE(elNamed.nillable);
    EXPECT_EQ(elNamed.typeAnnotation, "xs:untyped");

    auto attrWild = SequenceType::parse("attribute(*, xs:untypedAtomic)");
    EXPECT_TRUE(attrWild.wildcardName);
    EXPECT_EQ(attrWild.typeAnnotation, "xs:untypedAtomic");

    auto schemaEl = SequenceType::parse("schema-element(foo)");
    EXPECT_EQ(schemaEl.itemKind, SequenceType::ItemKind::SchemaElement);
    auto schemaAttr = SequenceType::parse("schema-attribute(bar)");
    EXPECT_EQ(schemaAttr.itemKind, SequenceType::ItemKind::SchemaAttribute);

    // Map & Array variants and errors
    EXPECT_TRUE(SequenceType::parse("map(*)").anyMap);
    EXPECT_THROW((void)SequenceType::parse("map(xs:string)"), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("map(xs:string, xs:integer, xs:boolean)"), lxml2::ParseException);
    EXPECT_TRUE(SequenceType::parse("array(*)").anyArray);
    EXPECT_FALSE(SequenceType::parse("array(xs:string)").anyArray);

    // Nested commas inside function/map/array + quoted strings inside kind tests
    auto nestedMap = SequenceType::parse("map(xs:string, function(xs:integer, xs:string) as xs:boolean?)");
    EXPECT_EQ(nestedMap.itemKind, SequenceType::ItemKind::Map);
    ASSERT_TRUE(nestedMap.valueType);
    EXPECT_EQ(nestedMap.valueType->itemKind, SequenceType::ItemKind::Function);
    EXPECT_EQ(nestedMap.valueType->paramTypes.size(), 2u);

    auto fnQuoted = SequenceType::parse("function(processing-instruction(\"a,b\"), array(xs:integer)) as item()*");
    EXPECT_EQ(fnQuoted.paramTypes.size(), 2u);

    // Function edge cases & errors
    EXPECT_TRUE(SequenceType::parse("function(*)").anyFunction);
    auto fnBare = SequenceType::parse("function()");
    EXPECT_FALSE(fnBare.anyFunction);
    ASSERT_TRUE(fnBare.returnType);
    EXPECT_EQ(fnBare.returnType->itemKind, SequenceType::ItemKind::AnyItem);
    EXPECT_EQ(fnBare.returnType->occurrence, Occurrence::ZeroOrMore);

    auto fnAsNoSpace = SequenceType::parse("function()as(xs:integer)");
    EXPECT_TRUE(fnAsNoSpace.returnType != nullptr);
    EXPECT_THROW((void)SequenceType::parse("function("), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("function(xs:integer"), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("function() foo"), lxml2::ParseException);

    // Function trailing occurrence without `as` applies to function itself
    auto fnZeroOrOne = SequenceType::parse("function(*)?");
    EXPECT_EQ(fnZeroOrOne.occurrence, Occurrence::ZeroOrOne);
    EXPECT_TRUE(fnZeroOrOne.anyFunction);

    // Trailing comma / mismatched close bracket inside splitTopLevelComma
    EXPECT_THROW((void)SequenceType::parse("map(xs:string, )"), lxml2::ParseException);
    EXPECT_THROW((void)SequenceType::parse("map(xs:string] , xs:integer)"), lxml2::ParseException);

    // Unmatched paren with quote inside findMatchingParen
    EXPECT_THROW((void)SequenceType::parse("function(processing-instruction(')')"), lxml2::ParseException);
}

TEST(XPathSequenceTypeTest, MatchAllNodeKindsNamespacesAndTypeAnnotations)
{
    Document htmlDoc;
    ASSERT_TRUE(htmlDoc.parseMemory("<html><body><DIV id='d1' class='c'>hi<!--cm--></DIV></body></html>"));
    auto divNode = htmlDoc.Find("div").at(0);
    ASSERT_TRUE(divNode.has_value());
    XdmValue divVal(XdmItem(NodeHandle::fromNativeNode((*divNode)())));
    EXPECT_TRUE(SequenceType::parse("element(DIV)").matches(divVal));
    EXPECT_TRUE(SequenceType::parse("element(div)").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("element(span)").matches(divVal));
    EXPECT_TRUE(SequenceType::parse("element(*, xs:anyType)").matches(divVal));
    EXPECT_TRUE(SequenceType::parse("element(*, xs:untyped)").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("element(*, xs:integer)").matches(divVal));
    EXPECT_TRUE(SequenceType::parse("node()").matches(divVal));
    EXPECT_TRUE(SequenceType::parse("item()").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("empty-sequence()").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("xs:string").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("schema-element(div)").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("schema-attribute(id)").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("map(*)").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("array(*)").matches(divVal));
    EXPECT_FALSE(SequenceType::parse("function(xs:string) as xs:string").matches(divVal));

    // Occurrence mismatch paths
    XdmValue twoInts(std::vector<XdmItem>{
        XdmItem(XdmAtomicValue(static_cast<int64_t>(1))),
        XdmItem(XdmAtomicValue(static_cast<int64_t>(2))),
    });
    EXPECT_FALSE(SequenceType::parse("xs:integer").matches(twoInts));
    EXPECT_FALSE(SequenceType::parse("xs:integer?").matches(twoInts));
    EXPECT_TRUE(SequenceType::parse("xs:integer+").matches(twoInts));
    EXPECT_TRUE(SequenceType::parse("xs:integer*").matches(twoInts));
    EXPECT_FALSE(SequenceType::parse("xs:integer+").matches(XdmValue{}));

    // Null document node
    NodeHandle nullDoc;
    nullDoc.kind = NodeHandle::Kind::Document;
    nullDoc.node = nullptr;
    EXPECT_TRUE(SequenceType::parse("document-node()").matches(XdmValue(XdmItem(nullDoc))));
    EXPECT_FALSE(SequenceType::parse("document-node(element(root))").matches(XdmValue(XdmItem(nullDoc))));

    // Free function overloads
    EXPECT_TRUE(matchesSequenceType(XdmValue::fromInteger(5), "xs:integer", false));
    EXPECT_TRUE(matchesSequenceType(XdmValue{}, "xs:integer", true));
    EXPECT_FALSE(matchesSequenceType(XdmValue{}, "xs:integer", false));
    EXPECT_TRUE(matchesSequenceType(XdmValue::fromInteger(5), SequenceType::parse("xs:numeric")));

    // Text, comment, namespace-node, attribute, processing-instruction matching
    EXPECT_FALSE(SequenceType::parse("processing-instruction()").matches(divVal));

#ifndef LXQ_BACKEND_LEXBOR
    Document xDoc;
    ASSERT_TRUE(xDoc.parseXmlMemory(
        "<ns:root xmlns:ns='urn:test'><?my-pi payload?><!--c-->txt<ns:item a='1'/><other/></ns:root>"));
    XdmValue xmlDocVal(XdmItem(NodeHandle::fromNativeDoc(xDoc.getNativeDoc())));
    EXPECT_TRUE(SequenceType::parse("document-node(element(ns:root))").matches(xmlDocVal));
    EXPECT_FALSE(SequenceType::parse("document-node(element(ns:root))").matches(divVal));

    std::unordered_map<std::string, std::string> nsBindings{{"p", "urn:test"}};
    auto rootNode = xDoc.getRoot();
    XdmValue rootVal(XdmItem(NodeHandle::fromNativeNode(rootNode)));
    EXPECT_TRUE(SequenceType::parse("element(p:root)").matches(rootVal, &nsBindings));
    EXPECT_TRUE(SequenceType::parse("element(ns:root)").matches(rootVal));
    EXPECT_FALSE(SequenceType::parse("element(root)").matches(rootVal));

    ASSERT_NE(rootNode->nsDef, nullptr);
    XdmValue nsVal{XdmItem(NodeHandle::fromNs(rootNode->nsDef, rootNode))};
    EXPECT_TRUE(SequenceType::parse("namespace-node()").matches(nsVal));
    EXPECT_FALSE(SequenceType::parse("text()").matches(nsVal));

    SequenceType explicitUri = SequenceType::parse("element(root)");
    explicitUri.nodeNsUri = "urn:test";
    EXPECT_TRUE(explicitUri.matches(rootVal));
    explicitUri.nodeNsUri = "urn:wrong";
    EXPECT_FALSE(explicitUri.matches(rootVal));

    // Walk children for text, comment, PI, attribute
    bool sawText = false, sawComment = false, sawPi = false, sawAttr = false;
    for (lxq::NativeNodePtr ch = lxq::dom::firstChild(rootNode); ch != nullptr; ch = lxq::dom::nextSibling(ch))
    {
        XdmValue cv(XdmItem(NodeHandle::fromNativeNode(ch)));
        if (lxq::dom::nodeType(ch) == lxq::NodeType::Text)
        {
            sawText = true;
            EXPECT_TRUE(SequenceType::parse("text()").matches(cv));
            EXPECT_FALSE(SequenceType::parse("element()").matches(cv));
        }
        else if (lxq::dom::nodeType(ch) == lxq::NodeType::Comment)
        {
            sawComment = true;
            EXPECT_TRUE(SequenceType::parse("comment()").matches(cv));
        }
        else if (lxq::dom::nodeType(ch) == lxq::NodeType::ProcessingInstruction)
        {
            sawPi = true;
            EXPECT_TRUE(SequenceType::parse("processing-instruction()").matches(cv));
            EXPECT_TRUE(SequenceType::parse("processing-instruction(my-pi)").matches(cv));
            EXPECT_FALSE(SequenceType::parse("processing-instruction(other)").matches(cv));
        }
        else if (lxq::dom::nodeType(ch) == lxq::NodeType::Element && lxq::dom::localName(ch) == "item")
        {
            XdmValue av{XdmItem(NodeHandle::fromNativeAttr(ch->properties))};
            sawAttr = true;
            EXPECT_TRUE(SequenceType::parse("attribute()").matches(av));
            EXPECT_TRUE(SequenceType::parse("attribute(a)").matches(av));
            EXPECT_FALSE(SequenceType::parse("attribute(b)").matches(av));
            EXPECT_TRUE(SequenceType::parse("attribute(a, xs:anySimpleType)").matches(av));
            EXPECT_TRUE(SequenceType::parse("attribute(a, xs:anyAtomicType)").matches(av));
            EXPECT_TRUE(SequenceType::parse("attribute(a, xs:untypedAtomic)").matches(av));
            EXPECT_TRUE(SequenceType::parse("attribute(a, xs:anyType)").matches(av));
            EXPECT_FALSE(SequenceType::parse("attribute(a, xs:integer)").matches(av));
            EXPECT_FALSE(SequenceType::parse("attribute()").matches(cv));
        }
    }
    EXPECT_TRUE(sawText && sawComment && sawPi && sawAttr);

    // Document with 0 top-level elements fails document-node(element())
    xmlDocPtr emptyXmlDoc = xmlNewDoc(reinterpret_cast<const xmlChar *>("1.0"));
    ASSERT_NE(emptyXmlDoc, nullptr);
    XdmValue emptyXmlDocVal{XdmItem(NodeHandle::fromNativeDoc(emptyXmlDoc))};
    EXPECT_TRUE(SequenceType::parse("document-node()").matches(emptyXmlDocVal));
    EXPECT_FALSE(SequenceType::parse("document-node(element())").matches(emptyXmlDocVal));
    xmlFreeDoc(emptyXmlDoc);
#endif
}

TEST(XPathSequenceTypeTest, MapArrayFunctionMatchingEdgeCases)
{
    auto m = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{
        {XdmAtomicValue("k"), XdmValue::fromInteger(10)},
    });
    XdmValue mv{XdmItem(m)};
    EXPECT_TRUE(SequenceType::parse("map(*)").matches(mv));
    EXPECT_FALSE(SequenceType::parse("map(xs:integer, xs:integer)").matches(mv));
    EXPECT_TRUE(SequenceType::parse("map(xs:string, xs:integer)").matches(mv));
    EXPECT_FALSE(SequenceType::parse("function(xs:string, xs:string) as xs:integer?").matches(mv));
    EXPECT_FALSE(SequenceType::parse("function(xs:string) as xs:string?").matches(mv));
    EXPECT_TRUE(SequenceType::parse("function(xs:string) as xs:integer?").matches(mv));
    EXPECT_FALSE(SequenceType::parse("function(xs:string) as xs:integer").matches(mv));

    auto arr = std::make_shared<const XdmArray>(std::vector<XdmValue>{
        XdmValue::fromInteger(1),
        XdmValue::fromInteger(2),
    });
    XdmValue av{XdmItem(arr)};
    EXPECT_TRUE(SequenceType::parse("array(*)").matches(av));
    EXPECT_TRUE(SequenceType::parse("function(*)").matches(av));
    EXPECT_TRUE(SequenceType::parse("function(xs:integer) as xs:integer").matches(av));
    EXPECT_FALSE(SequenceType::parse("function(xs:integer, xs:integer) as xs:integer").matches(av));
    EXPECT_FALSE(SequenceType::parse("function(xs:string) as xs:integer").matches(av));
    EXPECT_FALSE(SequenceType::parse("function(xs:integer) as xs:string").matches(av));

    // Function arity & missing paramTypes
    auto fnNoTypes = std::make_shared<const XdmFunction>(
        "g", 2, [](const std::vector<XdmValue> &, XPathContext &) { return XdmValue::fromInteger(0); });
    EXPECT_FALSE(SequenceType::parse("function(xs:integer) as xs:integer").matches(XdmValue(XdmItem(fnNoTypes))));
    EXPECT_TRUE(SequenceType::parse("function(xs:integer, xs:string) as item()*").matches(XdmValue(XdmItem(fnNoTypes))));
}

TEST(XPathSequenceTypeTest, SubtypingMatrixAndDeepEqualAllKinds)
{
    auto sub = [](std::string_view a, std::string_view b) {
        return SequenceType::parse(a).isSubtypeOf(SequenceType::parse(b));
    };

    // Empty sequence subtyping
    EXPECT_TRUE(sub("empty-sequence()", "empty-sequence()"));
    EXPECT_TRUE(sub("empty-sequence()", "xs:integer?"));
    EXPECT_TRUE(sub("empty-sequence()", "xs:integer*"));
    EXPECT_FALSE(sub("empty-sequence()", "xs:integer"));
    EXPECT_FALSE(sub("xs:integer", "empty-sequence()"));

    // Occurrence subtyping
    EXPECT_TRUE(sub("xs:integer", "xs:integer*"));
    EXPECT_TRUE(sub("xs:integer+", "xs:integer*"));
    EXPECT_TRUE(sub("xs:integer", "xs:integer+"));
    EXPECT_FALSE(sub("xs:integer*", "xs:integer+"));
    EXPECT_TRUE(sub("xs:integer", "xs:integer?"));
    EXPECT_FALSE(sub("xs:integer+", "xs:integer?"));
    EXPECT_TRUE(sub("xs:integer", "xs:integer"));
    EXPECT_FALSE(sub("xs:integer?", "xs:integer"));

    // AnyItem & Node & Atomic
    EXPECT_TRUE(sub("xs:integer", "item()"));
    EXPECT_FALSE(sub("item()", "xs:integer"));
    EXPECT_TRUE(sub("element(a)", "node()"));
    EXPECT_TRUE(sub("text()", "node()"));
    EXPECT_TRUE(sub("comment()", "node()"));
    EXPECT_TRUE(sub("attribute()", "node()"));
    EXPECT_TRUE(sub("document-node()", "node()"));
    EXPECT_TRUE(sub("processing-instruction()", "node()"));
    EXPECT_TRUE(sub("namespace-node()", "node()"));
    EXPECT_TRUE(sub("xs:integer", "xs:anyAtomicType"));
    EXPECT_TRUE(sub("xs:integer", "xs:anySimpleType"));
    EXPECT_TRUE(sub("xs:integer", "xs:anyType"));
    EXPECT_TRUE(sub("xs:integer", "xs:numeric"));
    EXPECT_TRUE(sub("xs:numeric", "xs:numeric"));
    EXPECT_FALSE(sub("xs:string", "xs:numeric"));
    EXPECT_TRUE(sub("custom:foo", "custom:foo"));
    EXPECT_FALSE(sub("custom:foo", "custom:bar"));

    // Function, Map, Array subtyping
    EXPECT_TRUE(sub("map(*)", "function(*)"));
    EXPECT_TRUE(sub("array(*)", "function(*)"));
    EXPECT_TRUE(sub("function(xs:decimal) as xs:integer", "function(*)"));
    EXPECT_FALSE(sub("map(*)", "function(xs:string) as xs:string"));
    EXPECT_TRUE(sub("function(xs:decimal) as xs:integer", "function(xs:integer) as xs:decimal"));
    EXPECT_FALSE(sub("function(xs:integer) as xs:integer", "function(xs:integer, xs:integer) as xs:integer"));
    EXPECT_FALSE(sub("function(xs:integer) as xs:integer", "function(xs:decimal) as xs:integer"));

    EXPECT_TRUE(sub("map(xs:string, xs:integer)", "map(*)"));
    EXPECT_FALSE(sub("map(*)", "map(xs:string, xs:integer)"));
    EXPECT_TRUE(sub("map(xs:string, xs:byte)", "map(xs:string, xs:decimal)"));
    EXPECT_FALSE(sub("map(xs:integer, xs:string)", "map(xs:string, xs:string)"));

    EXPECT_TRUE(sub("array(xs:integer)", "array(*)"));
    EXPECT_FALSE(sub("array(*)", "array(xs:integer)"));
    EXPECT_TRUE(sub("array(xs:byte)", "array(xs:decimal)"));

    // Element, Attribute, Document, PI subtyping
    EXPECT_FALSE(sub("element(a)", "attribute(a)"));
    EXPECT_TRUE(sub("element(a)", "element(*)"));
    EXPECT_FALSE(sub("element(a)", "element(b)"));
    EXPECT_TRUE(sub("element(a, xs:anyType)", "element(a, xs:anyType)"));
    EXPECT_FALSE(sub("element(a)", "element(a, xs:anyType)"));
    EXPECT_TRUE(sub("document-node(element(a))", "document-node()"));
    EXPECT_FALSE(sub("document-node()", "document-node(element(a))"));
    EXPECT_TRUE(sub("document-node(element(a))", "document-node(element(*))"));
    EXPECT_TRUE(sub("processing-instruction(x)", "processing-instruction()"));
    EXPECT_FALSE(sub("processing-instruction(x)", "processing-instruction(y)"));
    EXPECT_TRUE(sub("text()", "text()"));

    // deepEqual across all kinds
    EXPECT_FALSE(deepEqual(XdmValue::fromInteger(1), XdmValue{}));
    EXPECT_TRUE(deepEqual(XdmValue::fromInteger(1), XdmValue::fromInteger(1)));
    EXPECT_FALSE(deepEqual(XdmValue::fromInteger(1), XdmValue::fromInteger(2)));
    EXPECT_FALSE(deepEqual(XdmItem(XdmAtomicValue(static_cast<int64_t>(1))), XdmItem(XdmAtomicValue("1"))));

    // Maps
    auto m1 = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{{XdmAtomicValue("a"), XdmValue::fromInteger(1)}});
    auto m2 = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{{XdmAtomicValue("a"), XdmValue::fromInteger(1)}});
    auto m3 = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{{XdmAtomicValue("a"), XdmValue::fromInteger(2)}});
    auto m4 = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{{XdmAtomicValue("b"), XdmValue::fromInteger(1)}});
    auto m5 = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{
        {XdmAtomicValue("a"), XdmValue::fromInteger(1)},
        {XdmAtomicValue("b"), XdmValue::fromInteger(2)},
    });
    EXPECT_TRUE(deepEqual(XdmItem(m1), XdmItem(m2)));
    EXPECT_FALSE(deepEqual(XdmItem(m1), XdmItem(m3)));
    EXPECT_FALSE(deepEqual(XdmItem(m1), XdmItem(m4)));
    EXPECT_FALSE(deepEqual(XdmItem(m1), XdmItem(m5)));

    // Arrays
    auto a1 = std::make_shared<const XdmArray>(std::vector<XdmValue>{XdmValue::fromInteger(1)});
    auto a2 = std::make_shared<const XdmArray>(std::vector<XdmValue>{XdmValue::fromInteger(1)});
    auto a3 = std::make_shared<const XdmArray>(std::vector<XdmValue>{XdmValue::fromInteger(2)});
    auto a4 = std::make_shared<const XdmArray>(std::vector<XdmValue>{XdmValue::fromInteger(1), XdmValue::fromInteger(2)});
    EXPECT_TRUE(deepEqual(XdmItem(a1), XdmItem(a2)));
    EXPECT_FALSE(deepEqual(XdmItem(a1), XdmItem(a3)));
    EXPECT_FALSE(deepEqual(XdmItem(a1), XdmItem(a4)));

    // Functions throw FOTY0015
    auto f1 = std::make_shared<const XdmFunction>("f1", 0, [](const std::vector<XdmValue> &, XPathContext &) { return XdmValue{}; });
    expectXPathErrorCode([&] { (void)deepEqual(XdmItem(f1), XdmItem(f1)); }, "FOTY0015");

    // Nodes: same, diff kind, text, comment, PI, namespace, attribute, mixed
#ifdef LXQ_BACKEND_LIBXML2
    Document dqDoc;
    ASSERT_TRUE(dqDoc.parseXmlMemory(
        "<r xmlns:p='urn:u1' xmlns:q='urn:u2'><?pi d1?><?pi d2?><e a='1' b='2'/>t1<!--c1--></r>"));
    auto dqRoot = dqDoc.getRoot();
    ASSERT_NE(dqRoot, nullptr);
    ASSERT_NE(dqRoot->nsDef, nullptr);
    ASSERT_NE(dqRoot->nsDef->next, nullptr);
    auto ns1 = NodeHandle::fromNs(dqRoot->nsDef, dqRoot);
    auto ns2 = NodeHandle::fromNs(dqRoot->nsDef->next, dqRoot);
    EXPECT_TRUE(deepEqual(XdmItem(ns1), XdmItem(ns1)));
    EXPECT_FALSE(deepEqual(XdmItem(ns1), XdmItem(ns2)));

    auto pi1 = NodeHandle::fromNativeNode(dqRoot->children);
    auto pi2 = NodeHandle::fromNativeNode(dqRoot->children->next);
    EXPECT_FALSE(deepEqual(XdmItem(pi1), XdmItem(pi2)));

    auto el = dqRoot->children->next->next;
    auto attr1 = NodeHandle::fromNativeAttr(el->properties);
    auto attr2 = NodeHandle::fromNativeAttr(el->properties->next);
    EXPECT_FALSE(deepEqual(XdmItem(attr1), XdmItem(attr2)));

    auto txt1 = NodeHandle::fromNativeNode(el->next);
    auto cm1 = NodeHandle::fromNativeNode(el->next->next);
    EXPECT_FALSE(deepEqual(XdmItem(txt1), XdmItem(cm1)));
    EXPECT_FALSE(deepEqual(XdmItem(txt1), XdmItem(XdmAtomicValue("x"))));
#endif
    EXPECT_FALSE(deepEqual(XdmItem(m1), XdmItem(a1)));
}

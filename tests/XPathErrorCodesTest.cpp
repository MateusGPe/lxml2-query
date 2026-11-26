#include <gtest/gtest.h>
#include "Document.h"
#include "Exceptions.h"

namespace
{
void expectErrorCode(Document &doc, const std::string &expr, const std::string &expectedCode)
{
    try
    {
        (void)doc.EvaluateXPath(expr);
        FAIL() << "Expected XPathException(" << expectedCode << ") for: " << expr;
    }
    catch (const lxml2::XPathException &ex)
    {
        EXPECT_EQ(ex.code(), expectedCode) << "Expression: " << expr << " | msg: " << ex.what();
    }
}
} // namespace

TEST(XPathErrorCodesTest, CardinalityAndSequenceTypeErrors)
{
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<root><a/><b/></root>"));

    // FORG0003: zero-or-one with >1 item
    expectErrorCode(doc, "fn:zero-or-one((1, 2))", "FORG0003");
    // FORG0004: one-or-more with empty sequence
    expectErrorCode(doc, "fn:one-or-more(())", "FORG0004");
    // FORG0005: exactly-one with 0 or >1 items
    expectErrorCode(doc, "fn:exactly-one(())", "FORG0005");
    expectErrorCode(doc, "fn:exactly-one((1, 2))", "FORG0005");

    // XPTY0019: path step LHS is not a node sequence
    expectErrorCode(doc, "(1, 2)/a", "XPTY0019");
}

TEST(XPathErrorCodesTest, FunctionItemAtomizationStringAndDeepEqualErrors)
{
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<root/>"));

    // FOTY0013: atomizing a function item
    expectErrorCode(doc, "fn:data(function($x) { $x })", "FOTY0013");
    // FOTY0014: string value of a function item
    expectErrorCode(doc, "fn:string(function($x) { $x })", "FOTY0014");
    // FOTY0015: deep-equal on function items
    expectErrorCode(doc, "fn:deep-equal(function($x) { $x }, function($x) { $x })", "FOTY0015");
}

TEST(XPathErrorCodesTest, StaticAndCollationNormalizationErrors)
{
    Document doc;
    ASSERT_TRUE(doc.parseXmlMemory("<root/>"));

    // XPST0008: undefined variable
    expectErrorCode(doc, "$undefined_var + 1", "XPST0008");
    // XPST0017: unknown function / wrong arity
    expectErrorCode(doc, "fn:nonexistent_func(1)", "XPST0017");
    expectErrorCode(doc, "fn:abs(1, 2)", "XPST0017");
    // FOCH0003: unsupported normalization form
    expectErrorCode(doc, "fn:normalize-unicode('abc', 'UNSUPPORTED-FORM')", "FOCH0003");
}

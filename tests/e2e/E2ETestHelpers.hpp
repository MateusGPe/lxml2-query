#pragma once

#include "Document.h"
#include "Node.h"
#include "QueryResult.h"
#include "Exceptions.h"
#include "xpath/XPathTypes.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathParser.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace lxml2::e2e
{

#ifdef LXQ_BACKEND_LEXBOR
#define LXQ_SKIP_XML_ON_LEXBOR() GTEST_SKIP() << "XML-only E2E test skipped on lexbor backend"
#else
#define LXQ_SKIP_XML_ON_LEXBOR() ((void)0)
#endif

inline Document parseXmlDoc(std::string_view xml)
{
    Document doc;
    EXPECT_TRUE(doc.parseXmlMemory(xml));
    EXPECT_TRUE(doc.isValid());
    return doc;
}

inline Document parseHtmlDoc(std::string_view html)
{
    Document doc;
    EXPECT_TRUE(doc.parseMemory(html));
    EXPECT_TRUE(doc.isValid());
    return doc;
}

inline Document makeStubDoc()
{
    return parseHtmlDoc("<root/>");
}

inline lxml2::xpath::XdmValue eval(const Document &doc, std::string_view expr)
{
    return doc.EvaluateXPath(expr);
}

inline lxml2::xpath::XdmValue eval(
    const Document &doc,
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx)
{
    return doc.EvaluateXPath(expr, ctx);
}

inline lxml2::xpath::XdmValue eval(const Node &node, std::string_view expr)
{
    return node.EvaluateXPath(expr);
}

inline lxml2::xpath::XdmValue evalStub(std::string_view expr)
{
    Document doc = makeStubDoc();
    return doc.EvaluateXPath(expr);
}

inline lxml2::xpath::XdmValue evalStub(
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx)
{
    Document doc = makeStubDoc();
    return doc.EvaluateXPath(expr, ctx);
}

inline void checkBoolValue(
    const lxml2::xpath::XdmValue &val,
    bool expected,
    std::string_view expr)
{
    ASSERT_EQ(val.size(), 1u) << "expr: " << expr;
    ASSERT_TRUE(val[0].isAtomic()) << "expr: " << expr;
    EXPECT_EQ(val[0].asAtomic().asBoolean(), expected) << "expr: " << expr;
}

inline void expectBool(
    const Document &doc,
    std::string_view expr,
    bool expected)
{
    checkBoolValue(doc.EvaluateXPath(expr), expected, expr);
}

inline void expectBool(
    const Document &doc,
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx,
    bool expected)
{
    checkBoolValue(doc.EvaluateXPath(expr, ctx), expected, expr);
}

inline void expectBool(std::string_view expr, bool expected)
{
    Document doc = makeStubDoc();
    expectBool(doc, expr, expected);
}

inline void expectTrue(const Document &doc, std::string_view expr)
{
    expectBool(doc, expr, true);
}

inline void expectTrue(
    const Document &doc,
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx)
{
    expectBool(doc, expr, ctx, true);
}

inline void expectTrue(std::string_view expr)
{
    expectBool(expr, true);
}

inline void expectFalse(const Document &doc, std::string_view expr)
{
    expectBool(doc, expr, false);
}

inline void expectFalse(std::string_view expr)
{
    expectBool(expr, false);
}

inline void checkStringValue(
    const lxml2::xpath::XdmValue &val,
    std::string_view expected,
    std::string_view expr)
{
    ASSERT_EQ(val.size(), 1u) << "expr: " << expr;
    ASSERT_TRUE(val[0].isAtomic()) << "expr: " << expr;
    EXPECT_EQ(val[0].asAtomic().asString(), expected) << "expr: " << expr;
}

inline void expectString(
    const Document &doc,
    std::string_view expr,
    std::string_view expected)
{
    checkStringValue(doc.EvaluateXPath(expr), expected, expr);
}

inline void expectString(
    const Document &doc,
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx,
    std::string_view expected)
{
    checkStringValue(doc.EvaluateXPath(expr, ctx), expected, expr);
}

inline void expectString(std::string_view expr, std::string_view expected)
{
    Document doc = makeStubDoc();
    expectString(doc, expr, expected);
}

inline void checkIntegerValue(
    const lxml2::xpath::XdmValue &val,
    std::int64_t expected,
    std::string_view expr)
{
    ASSERT_EQ(val.size(), 1u) << "expr: " << expr;
    ASSERT_TRUE(val[0].isAtomic()) << "expr: " << expr;
    EXPECT_EQ(val[0].asAtomic().asInteger(), expected) << "expr: " << expr;
}

inline void expectInteger(
    const Document &doc,
    std::string_view expr,
    std::int64_t expected)
{
    checkIntegerValue(doc.EvaluateXPath(expr), expected, expr);
}

inline void expectInteger(
    const Document &doc,
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx,
    std::int64_t expected)
{
    checkIntegerValue(doc.EvaluateXPath(expr, ctx), expected, expr);
}

inline void expectInteger(std::string_view expr, std::int64_t expected)
{
    Document doc = makeStubDoc();
    expectInteger(doc, expr, expected);
}

inline void checkDoubleValue(
    const lxml2::xpath::XdmValue &val,
    double expected,
    std::string_view expr,
    double tolerance = 1e-12)
{
    ASSERT_EQ(val.size(), 1u) << "expr: " << expr;
    ASSERT_TRUE(val[0].isAtomic()) << "expr: " << expr;
    const double actual = val[0].asAtomic().asDouble();
    if (std::isnan(expected))
    {
        EXPECT_TRUE(std::isnan(actual)) << "expr: " << expr;
    }
    else if (std::isinf(expected))
    {
        EXPECT_TRUE(std::isinf(actual)) << "expr: " << expr;
        EXPECT_EQ(std::signbit(actual), std::signbit(expected)) << "expr: " << expr;
    }
    else
    {
        EXPECT_NEAR(actual, expected, tolerance) << "expr: " << expr;
    }
}

inline void expectDouble(
    const Document &doc,
    std::string_view expr,
    double expected,
    double tolerance = 1e-12)
{
    checkDoubleValue(doc.EvaluateXPath(expr), expected, expr, tolerance);
}

inline void expectDouble(
    std::string_view expr,
    double expected,
    double tolerance = 1e-12)
{
    Document doc = makeStubDoc();
    expectDouble(doc, expr, expected, tolerance);
}

inline void expectEmpty(const Document &doc, std::string_view expr)
{
    const auto val = doc.EvaluateXPath(expr);
    EXPECT_TRUE(val.empty()) << "expr: " << expr << ", size: " << val.size();
}

inline void expectEmpty(std::string_view expr)
{
    Document doc = makeStubDoc();
    expectEmpty(doc, expr);
}

inline void checkStringsSequence(
    const lxml2::xpath::XdmValue &val,
    const std::vector<std::string> &expected,
    std::string_view expr)
{
    ASSERT_EQ(val.size(), expected.size()) << "expr: " << expr;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        EXPECT_EQ(val[i].stringValue(), expected[i]) << "expr: " << expr << ", index: " << i;
    }
}

inline void expectStrings(
    const Document &doc,
    std::string_view expr,
    const std::vector<std::string> &expected)
{
    checkStringsSequence(doc.EvaluateXPath(expr), expected, expr);
}

inline void expectStrings(
    const Document &doc,
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx,
    const std::vector<std::string> &expected)
{
    checkStringsSequence(doc.EvaluateXPath(expr, ctx), expected, expr);
}

inline void expectStrings(
    std::string_view expr,
    const std::vector<std::string> &expected)
{
    Document doc = makeStubDoc();
    expectStrings(doc, expr, expected);
}

inline void checkIntegersSequence(
    const lxml2::xpath::XdmValue &val,
    const std::vector<std::int64_t> &expected,
    std::string_view expr)
{
    ASSERT_EQ(val.size(), expected.size()) << "expr: " << expr;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        ASSERT_TRUE(val[i].isAtomic()) << "expr: " << expr << ", index: " << i;
        EXPECT_EQ(val[i].asAtomic().asInteger(), expected[i]) << "expr: " << expr << ", index: " << i;
    }
}

inline void expectIntegers(
    const Document &doc,
    std::string_view expr,
    const std::vector<std::int64_t> &expected)
{
    checkIntegersSequence(doc.EvaluateXPath(expr), expected, expr);
}

inline void expectIntegers(
    std::string_view expr,
    const std::vector<std::int64_t> &expected)
{
    Document doc = makeStubDoc();
    expectIntegers(doc, expr, expected);
}

inline void expectBooleans(
    const Document &doc,
    std::string_view expr,
    const std::vector<bool> &expected)
{
    const auto val = doc.EvaluateXPath(expr);
    ASSERT_EQ(val.size(), expected.size()) << "expr: " << expr;
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        ASSERT_TRUE(val[i].isAtomic()) << "expr: " << expr << ", index: " << i;
        EXPECT_EQ(val[i].asAtomic().asBoolean(), expected[i]) << "expr: " << expr << ", index: " << i;
    }
}

inline void expectBooleans(
    std::string_view expr,
    const std::vector<bool> &expected)
{
    Document doc = makeStubDoc();
    expectBooleans(doc, expr, expected);
}

inline void expectXPathErrorAny(
    const Document &doc,
    std::string_view expr,
    std::initializer_list<std::string_view> expectedCodes,
    const lxml2::xpath::XPathContext *ctx = nullptr)
{
    try
    {
        if (ctx != nullptr)
        {
            (void)doc.EvaluateXPath(expr, *ctx);
        }
        else
        {
            (void)doc.EvaluateXPath(expr);
        }
        ADD_FAILURE() << "Expected XPathException for expr: " << expr;
    }
    catch (const lxml2::XPathException &e)
    {
        bool matched = false;
        for (std::string_view code : expectedCodes)
        {
            if (e.code() == code)
            {
                matched = true;
                break;
            }
        }
        EXPECT_TRUE(matched) << "Unexpected error code '" << e.code()
                             << "' (what: " << e.what() << ") for expr: " << expr;
    }
    catch (const std::exception &e)
    {
        ADD_FAILURE() << "Expected XPathException, got std::exception: " << e.what()
                      << " for expr: " << expr;
    }
}

inline void expectXPathError(
    const Document &doc,
    std::string_view expr,
    std::string_view expectedCode)
{
    expectXPathErrorAny(doc, expr, {expectedCode});
}

inline void expectXPathError(
    const Document &doc,
    std::string_view expr,
    const lxml2::xpath::XPathContext &ctx,
    std::string_view expectedCode)
{
    expectXPathErrorAny(doc, expr, {expectedCode}, &ctx);
}

inline void expectXPathError(
    std::string_view expr,
    std::string_view expectedCode)
{
    Document doc = makeStubDoc();
    expectXPathErrorAny(doc, expr, {expectedCode});
}

inline void expectXPathErrorAny(
    std::string_view expr,
    std::initializer_list<std::string_view> expectedCodes)
{
    Document doc = makeStubDoc();
    expectXPathErrorAny(doc, expr, expectedCodes);
}

inline void expectFindXPathTypeError(
    const Document &doc,
    std::string_view expr)
{
    try
    {
        (void)doc.FindXPath(expr);
        ADD_FAILURE() << "Expected XPathTypeException from FindXPath for expr: " << expr;
    }
    catch (const lxml2::XPathTypeException &e)
    {
        EXPECT_EQ(e.code(), "XPTY0004") << "expr: " << expr << ", what: " << e.what();
    }
    catch (const std::exception &e)
    {
        ADD_FAILURE() << "Expected XPathTypeException, got std::exception: " << e.what()
                      << " for expr: " << expr;
    }
}

inline void expectFindXPathTypeError(
    const Node &node,
    std::string_view expr)
{
    try
    {
        (void)node.FindXPath(expr);
        ADD_FAILURE() << "Expected XPathTypeException from Node::FindXPath for expr: " << expr;
    }
    catch (const lxml2::XPathTypeException &e)
    {
        EXPECT_EQ(e.code(), "XPTY0004") << "expr: " << expr << ", what: " << e.what();
    }
    catch (const std::exception &e)
    {
        ADD_FAILURE() << "Expected XPathTypeException, got std::exception: " << e.what()
                      << " for expr: " << expr;
    }
}

inline void expectParseError(
    const Document &doc,
    std::string_view expr,
    bool requirePositiveOffset = false)
{
    try
    {
        (void)doc.EvaluateXPath(expr);
        ADD_FAILURE() << "Expected ParseException for expr: " << expr;
    }
    catch (const lxml2::ParseException &e)
    {
        if (requirePositiveOffset)
        {
            EXPECT_GT(e.offset(), 0u) << "expr: " << expr << ", what: " << e.what();
        }
        else
        {
            EXPECT_LE(e.offset(), expr.size() + 1u) << "expr: " << expr << ", what: " << e.what();
        }
    }
    catch (const std::exception &e)
    {
        ADD_FAILURE() << "Expected ParseException, got std::exception: " << e.what()
                      << " for expr: " << expr;
    }
}

inline void expectParseError(
    std::string_view expr,
    bool requirePositiveOffset = false)
{
    Document doc = makeStubDoc();
    expectParseError(doc, expr, requirePositiveOffset);
}

} // namespace lxml2::e2e

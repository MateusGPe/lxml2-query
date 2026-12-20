#include <gtest/gtest.h>
#include "Document.h"
#include "Exceptions.h"
#include "QueryResult.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathTypes.h"

#include <memory>
#include <string>
#include <vector>

using namespace lxml2::xpath;

TEST(XPathContextAndXdmTest, ContextVariablesNamespacesFunctionsFocusAndLimits)
{
	XPathContext ctx;
	EXPECT_FALSE(ctx.getVariable("x").has_value());
	ctx.setVariable("x", XdmValue::fromInteger(1));
	ctx.setVariable("y", XdmValue::fromInteger(2));
	EXPECT_EQ(ctx.getVariable("x")->stringValue(), "1");
	EXPECT_EQ(ctx.getVariable("y")->stringValue(), "2");
	EXPECT_FALSE(ctx.getVariable("z").has_value());

	// Copy-on-write config when shared
	XPathContext ctxCopy = ctx.withoutFocus();
	ctxCopy.setNamespace("p", "urn:p");
	ctxCopy.registerFunction("custom", 1, [](const std::vector<XdmValue> &args, XPathContext &) { return args[0]; });
	EXPECT_NE(ctxCopy.findFunction("custom", 1), nullptr);
	EXPECT_EQ(ctx.findFunction("custom", 1), nullptr);
	EXPECT_EQ(ctxCopy.findFunction("does-not-exist", 0), nullptr);

	ctxCopy.setDefaultCollation(std::string(XPathCollation::HTML_ASCII_CI_URI));
	EXPECT_EQ(ctxCopy.defaultCollation(), XPathCollation::HTML_ASCII_CI_URI);
	EXPECT_THROW(ctxCopy.setDefaultCollation("http://example.com/bad"), lxml2::XPathException);

	// withFocus & withEnv
	auto focused = ctxCopy.withFocus(XdmItem(XdmAtomicValue(static_cast<int64_t>(99))), 2, 5);
	EXPECT_TRUE(focused.contextItem().has_value());
	EXPECT_EQ(focused.position(), 2u);
	EXPECT_EQ(focused.size(), 5u);
	auto noFocus = focused.withoutFocus();
	EXPECT_FALSE(noFocus.contextItem().has_value());
	EXPECT_EQ(noFocus.position(), 1u);
	EXPECT_EQ(noFocus.size(), 1u);
	auto newEnv = std::make_shared<const XPathEnv>(nullptr, "k", XdmValue::fromString("v"));
	EXPECT_EQ(focused.withEnv(newEnv).getVariable("k")->stringValue(), "v");

	// Context from invalid handle
	XPathContext invalidCtx(NodeHandle{});
	EXPECT_FALSE(invalidCtx.contextItem().has_value());

	// Context from valid HTML doc / element (covers initNamespacesFromNode)
	Document html;
	ASSERT_TRUE(html.parseMemory("<html><body><p>ok</p></body></html>"));
	XPathContext docCtx(NodeHandle::fromNativeDoc(html.getNativeDoc()));
	EXPECT_TRUE(docCtx.contextItem().has_value());
	auto p = html.FindFirst("p");
	ASSERT_TRUE(p.has_value());
	XPathContext textCtx(NodeHandle::fromNativeNode(lxq::dom::firstChild((*p)())));
	EXPECT_TRUE(textCtx.contextItem().has_value());
}

TEST(XPathContextAndXdmTest, XdmItemValueArrayMapFunctionErrorsAndConversions)
{
	auto atomItem = XdmItem(XdmAtomicValue(static_cast<int64_t>(7)));
	auto arr = std::make_shared<const XdmArray>(std::vector<XdmValue>{XdmValue::fromInteger(1)});
	auto map = std::make_shared<const XdmMap>(std::vector<XdmMap::Entry>{
		{XdmAtomicValue("k"), XdmValue::fromInteger(1)},
		{XdmAtomicValue("k"), XdmValue::fromInteger(2)}, // duplicate key replaces
	});
	auto fn = std::make_shared<const XdmFunction>(
		"id", 1, [](const std::vector<XdmValue> &args, XPathContext &) { return args[0]; });

	// Wrong-variant accessors throw XPathTypeException
	EXPECT_THROW((void)XdmItem(arr).asAtomic(), lxml2::XPathTypeException);
	EXPECT_THROW((void)atomItem.asNode(), lxml2::XPathTypeException);
	EXPECT_THROW((void)atomItem.asArray(), lxml2::XPathTypeException);
	EXPECT_THROW((void)atomItem.asMap(), lxml2::XPathTypeException);
	EXPECT_THROW((void)atomItem.asFunction(), lxml2::XPathTypeException);

	// stringValue on map/array/function throws FOTY0014
	EXPECT_THROW((void)XdmItem(map).stringValue(), lxml2::XPathTypeException);
	EXPECT_THROW((void)XdmItem(arr).stringValue(), lxml2::XPathTypeException);
	EXPECT_THROW((void)XdmItem(fn).stringValue(), lxml2::XPathTypeException);

	// effectiveBooleanValue across all variants
	EXPECT_FALSE(XdmValue{}.effectiveBooleanValue());
	EXPECT_TRUE(XdmValue::fromInteger(1).effectiveBooleanValue());
	EXPECT_THROW((void)XdmValue(std::vector<XdmItem>{atomItem, atomItem}).effectiveBooleanValue(),
				 lxml2::XPathTypeException);
	EXPECT_THROW((void)XdmValue{XdmItem(map)}.effectiveBooleanValue(), lxml2::XPathTypeException);
	EXPECT_THROW((void)XdmValue{XdmItem(arr)}.effectiveBooleanValue(), lxml2::XPathTypeException);
	EXPECT_THROW((void)XdmValue{XdmItem(fn)}.effectiveBooleanValue(), lxml2::XPathTypeException);

	// atomize across atomic, array, map (throws FOTY0013), function (throws FOTY0013)
	EXPECT_EQ(XdmValue{XdmItem(arr)}.atomize().size(), 1u);
	EXPECT_THROW((void)XdmValue{XdmItem(map)}.atomize(), lxml2::XPathTypeException);
	EXPECT_THROW((void)XdmValue{XdmItem(fn)}.atomize(), lxml2::XPathTypeException);

	// stringValue on empty and >1 items
	EXPECT_EQ(XdmValue{}.stringValue(), "");
	EXPECT_THROW((void)XdmValue(std::vector<XdmItem>{atomItem, atomItem}).stringValue(), lxml2::XPathTypeException);

	// toQueryResult rejects non-node and non-element node
	EXPECT_THROW((void)XdmValue::fromInteger(1).toQueryResult(), lxml2::XPathTypeException);
	Document doc;
	ASSERT_TRUE(doc.parseMemory("<html><body><p>txt</p></body></html>"));
	auto p = doc.FindFirst("p");
	ASSERT_TRUE(p.has_value());
	XdmValue txtVal{XdmItem(NodeHandle::fromNativeNode(lxq::dom::firstChild((*p)())))};
	EXPECT_THROW((void)txtVal.toQueryResult(), lxml2::XPathTypeException);
	EXPECT_EQ(txtVal.atomize().size(), 1u);

	// Array out of bounds (0 and > size)
	EXPECT_EQ(arr->get(1).stringValue(), "1");
	EXPECT_THROW((void)arr->get(0), lxml2::XPathException);
	EXPECT_THROW((void)arr->get(2), lxml2::XPathException);

	// Map contains/get/keys & duplicate replacement
	EXPECT_EQ(map->size(), 1u);
	EXPECT_TRUE(map->contains(XdmAtomicValue("k")));
	EXPECT_FALSE(map->contains(XdmAtomicValue("missing")));
	EXPECT_EQ(map->get(XdmAtomicValue("k"))->stringValue(), "2");
	EXPECT_FALSE(map->get(XdmAtomicValue("missing")).has_value());
	EXPECT_EQ(map->keys().size(), 1u);

	// Function arity mismatch vs success
	XPathContext ctx;
	EXPECT_THROW((void)fn->call({}, ctx), lxml2::XPathTypeException);
	EXPECT_EQ(fn->call({XdmValue::fromInteger(42)}, ctx).stringValue(), "42");
}

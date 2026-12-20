#include <gtest/gtest.h>
#include "Exceptions.h"
#include "xpath/XPathCollation.h"

#include <string>

using namespace lxml2::xpath;

namespace
{

template <typename Fn>
void expectFoch0002(Fn &&fn)
{
	try
	{
		fn();
		FAIL() << "Expected XPathException with code FOCH0002";
	}
	catch (const lxml2::XPathException &ex)
	{
		EXPECT_EQ(ex.code(), "FOCH0002") << "Message: " << ex.what();
	}
}

} // namespace

TEST(XPathCollationTest, FromUriAndErrorHandling)
{
	auto cpEmpty = XPathCollation::fromUri("");
	EXPECT_EQ(cpEmpty.kind(), XPathCollation::Kind::Codepoint);
	EXPECT_EQ(cpEmpty.uri(), XPathCollation::CODEPOINT_URI);

	auto cpExplicit = XPathCollation::fromUri(XPathCollation::CODEPOINT_URI);
	EXPECT_EQ(cpExplicit.kind(), XPathCollation::Kind::Codepoint);

	auto htmlCi = XPathCollation::fromUri(XPathCollation::HTML_ASCII_CI_URI);
	EXPECT_EQ(htmlCi.kind(), XPathCollation::Kind::HtmlAsciiCaseInsensitive);

	auto unicodeCf = XPathCollation::fromUri(XPathCollation::UNICODE_CASEFOLD_URI);
	EXPECT_EQ(unicodeCf.kind(), XPathCollation::Kind::UnicodeCaseFold);

	auto ucaFallback = XPathCollation::fromUri("http://www.w3.org/2013/collation/UCA?lang=en;fallback=yes");
	EXPECT_EQ(ucaFallback.kind(), XPathCollation::Kind::Codepoint);

	expectFoch0002([] { (void)XPathCollation::fromUri("http://www.w3.org/2013/collation/UCA?lang=en"); });
	expectFoch0002([] { (void)XPathCollation::fromUri("http://example.com/unknown-collation"); });
}

TEST(XPathCollationTest, CodepointOperations)
{
	auto cp = XPathCollation::fromUri(XPathCollation::CODEPOINT_URI);
	EXPECT_EQ(cp.collationKey("AbC"), "AbC");
	EXPECT_EQ(cp.compare("a", "b"), -1);
	EXPECT_EQ(cp.compare("b", "a"), 1);
	EXPECT_EQ(cp.compare("a", "a"), 0);

	EXPECT_TRUE(cp.contains("hello world", ""));
	EXPECT_TRUE(cp.contains("hello world", "lo wo"));
	EXPECT_FALSE(cp.contains("hello world", "HELLO"));

	EXPECT_TRUE(cp.startsWith("hello", ""));
	EXPECT_TRUE(cp.startsWith("hello", "hel"));
	EXPECT_FALSE(cp.startsWith("hello", "HEL"));
	EXPECT_FALSE(cp.startsWith("hi", "hello"));

	EXPECT_TRUE(cp.endsWith("hello", ""));
	EXPECT_TRUE(cp.endsWith("hello", "llo"));
	EXPECT_FALSE(cp.endsWith("hello", "LLO"));
	EXPECT_FALSE(cp.endsWith("hi", "hello"));

	EXPECT_EQ(cp.substringBefore("a-b-c", ""), "");
	EXPECT_EQ(cp.substringBefore("a-b-c", "-"), "a");
	EXPECT_EQ(cp.substringBefore("a-b-c", "z"), "");

	EXPECT_EQ(cp.substringAfter("a-b-c", ""), "a-b-c");
	EXPECT_EQ(cp.substringAfter("a-b-c", "-"), "b-c");
	EXPECT_EQ(cp.substringAfter("a-b-c", "z"), "");
}

TEST(XPathCollationTest, HtmlAsciiCaseInsensitiveOperations)
{
	auto ci = XPathCollation::fromUri(XPathCollation::HTML_ASCII_CI_URI);
	EXPECT_EQ(ci.collationKey("AbC"), "abc");
	EXPECT_EQ(ci.compare("AbC", "abc"), 0);
	EXPECT_EQ(ci.compare("a", "B"), -1);
	EXPECT_EQ(ci.compare("Z", "a"), 1);

	EXPECT_TRUE(ci.contains("Hello World", ""));
	EXPECT_TRUE(ci.contains("Hello World", "wOrLd"));
	EXPECT_FALSE(ci.contains("Hello World", "xyz"));

	EXPECT_TRUE(ci.startsWith("Hello", "hEL"));
	EXPECT_FALSE(ci.startsWith("Hi", "hello"));
	EXPECT_FALSE(ci.startsWith("Hello", "xyz"));

	EXPECT_TRUE(ci.endsWith("Hello", "LLO"));
	EXPECT_FALSE(ci.endsWith("Hi", "hello"));
	EXPECT_FALSE(ci.endsWith("Hello", "xyz"));

	EXPECT_EQ(ci.substringBefore("FooBarBaz", ""), "");
	EXPECT_EQ(ci.substringBefore("FooBarBaz", "bAr"), "Foo");
	EXPECT_EQ(ci.substringBefore("FooBarBaz", "zzz"), "");

	EXPECT_EQ(ci.substringAfter("FooBarBaz", ""), "FooBarBaz");
	EXPECT_EQ(ci.substringAfter("FooBarBaz", "bAr"), "Baz");
	EXPECT_EQ(ci.substringAfter("FooBarBaz", "zzz"), "");
}

TEST(XPathCollationTest, UnicodeCaseFoldAndUtf8Boundaries)
{
	auto cf = XPathCollation::fromUri(XPathCollation::UNICODE_CASEFOLD_URI);
	EXPECT_EQ(cf.collationKey(""), "");
	EXPECT_EQ(cf.collationKey("STRASSE"), "strasse");
	EXPECT_EQ(cf.compare("stra\xC3\x9F" "e", "STRASSE"), 0); // ß == SS under casefold
	EXPECT_EQ(cf.compare("\xC3\x89", "\xC3\xA9"), 0);      // É == é

	EXPECT_TRUE(cf.contains("Caf\xC3\xA9", "\xC3\x89"));
	EXPECT_FALSE(cf.contains("Caf\xC3\xA9", "xyz"));

	EXPECT_TRUE(cf.startsWith("\xC3\x9F" "foo", "ss"));
	EXPECT_FALSE(cf.startsWith("a", "abcdef"));
	EXPECT_FALSE(cf.startsWith("\xC3\xA9" "foo", "z"));

	EXPECT_TRUE(cf.endsWith("foo\xC3\x9F", "SS"));
	EXPECT_FALSE(cf.endsWith("a", "abcdef"));
	EXPECT_FALSE(cf.endsWith("foo\xC3\xA9", "z"));

	EXPECT_EQ(cf.substringBefore("ab\xC3\x89 cd", ""), "");
	EXPECT_EQ(cf.substringBefore("ab\xC3\x89 cd", "\xC3\xA9"), "ab");
	EXPECT_EQ(cf.substringBefore("ab\xC3\x9F cd", "SS"), "ab");
	EXPECT_EQ(cf.substringBefore("ab\xC3\x89 cd", "zzz"), "");

	EXPECT_EQ(cf.substringAfter("ab\xC3\x89 cd", ""), "ab\xC3\x89 cd");
	EXPECT_EQ(cf.substringAfter("ab\xC3\x89 cd", "\xC3\xA9"), " cd");
	EXPECT_EQ(cf.substringAfter("ab\xC3\x9F cd", "SS"), " cd");
	EXPECT_EQ(cf.substringAfter("ab\xC3\x89 cd", "zzz"), "");
}

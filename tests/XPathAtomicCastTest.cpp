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


TEST(XPathTypesTest, SameKeyDeepEqualAndXdmMap)
{
    XdmAtomicValue nanDouble(std::numeric_limits<double>::quiet_NaN(), AtomicType::Double);
    XdmAtomicValue nanFloat(std::numeric_limits<double>::quiet_NaN(), AtomicType::Float);
    EXPECT_TRUE(nanDouble.sameKey(nanFloat));
    EXPECT_TRUE(nanDouble.deepEqual(nanFloat));

    XdmAtomicValue negZero(-0.0, AtomicType::Double);
    XdmAtomicValue posZero(0.0, AtomicType::Double);
    XdmAtomicValue intZero(static_cast<int64_t>(0));
    EXPECT_TRUE(negZero.sameKey(posZero));
    EXPECT_TRUE(negZero.sameKey(intZero));

    // float32 collapse
    EXPECT_TRUE(XdmAtomicValue(16777216.0, AtomicType::Float).sameKey(XdmAtomicValue(16777217.0, AtomicType::Float)));

    // 2^63 vs INT64_MAX / INT64_MIN
    XdmAtomicValue intMax(std::numeric_limits<int64_t>::max());
    XdmAtomicValue intMin(std::numeric_limits<int64_t>::min());
    XdmAtomicValue pow63(9223372036854775808.0, AtomicType::Double);
    EXPECT_FALSE(pow63.sameKey(intMax));
    EXPECT_FALSE(pow63.sameKey(intMin));

    // decimal(0.1) != double(0.1)
    EXPECT_FALSE(XdmAtomicValue::decimal("0.1").sameKey(XdmAtomicValue(0.1, AtomicType::Double)));
    // decimal(0.5) == double(0.5)
    EXPECT_TRUE(XdmAtomicValue::decimal("0.5").sameKey(XdmAtomicValue(0.5, AtomicType::Double)));

    // Zoned vs unzoned temporal keys distinct in sameKey, equal in deepEqual with matching implicitTZ
    auto dtNoTz = XdmAtomicValue::dateTime("2020-01-01T00:00:00");
    auto dtUtc = XdmAtomicValue::dateTime("2020-01-01T00:00:00Z");
    EXPECT_FALSE(dtNoTz.sameKey(dtUtc));
    EXPECT_TRUE(dtNoTz.deepEqual(dtUtc, 0));
    EXPECT_FALSE(dtNoTz.deepEqual(dtUtc, 60));

    // Normalized duration keys
    EXPECT_TRUE(XdmAtomicValue::duration("P1Y").sameKey(XdmAtomicValue::duration("P12M")));
    EXPECT_TRUE(XdmAtomicValue::duration("-PT0S").sameKey(XdmAtomicValue::dayTimeDuration("PT0S")));

    // untypedAtomic in sameKey vs deepEqual
    auto untypedOne = XdmAtomicValue::untyped("1");
    auto strOne = XdmAtomicValue("1", AtomicType::String);
    auto intOne = XdmAtomicValue(static_cast<int64_t>(1));
    auto uriOne = XdmAtomicValue("1", AtomicType::AnyURI);
    EXPECT_TRUE(untypedOne.sameKey(strOne));
    EXPECT_TRUE(uriOne.sameKey(strOne));
    EXPECT_FALSE(untypedOne.sameKey(intOne));
    EXPECT_FALSE(untypedOne.deepEqual(intOne));
    EXPECT_TRUE(untypedOne.deepEqual(strOne));
    EXPECT_TRUE(uriOne.deepEqual(strOne));

    // XdmMap wired to sameKey
    XdmMap map({
        {nanDouble, XdmValue::fromInteger(1)},
        {nanFloat, XdmValue::fromInteger(2)},
        {intMax, XdmValue::fromString("max")},
        {pow63, XdmValue::fromString("pow63")},
        {intMin, XdmValue::fromString("min")},
        {dtNoTz, XdmValue::fromInteger(10)},
        {dtUtc, XdmValue::fromInteger(20)},
    });
    EXPECT_EQ(map.size(), 6u);
    EXPECT_TRUE(map.contains(nanDouble));
    EXPECT_EQ(map.get(nanDouble)->atomize()[0].asInteger(), 2);
    EXPECT_EQ(map.get(intMax)->stringValue(), "max");
    EXPECT_EQ(map.get(pow63)->stringValue(), "pow63");
    EXPECT_EQ(map.get(intMin)->stringValue(), "min");
    EXPECT_EQ(map.get(dtNoTz)->atomize()[0].asInteger(), 10);
    EXPECT_EQ(map.get(dtUtc)->atomize()[0].asInteger(), 20);
}

// ============================================================================
// F7: Full Casting Matrix & SequenceType
// ============================================================================

TEST(XPathTypesTest, CastingMatrixGregorianBinaryAndSubtypes)
{
    // Gregorian
    EXPECT_EQ(castAtomic(XdmAtomicValue("2024+00:00"), "xs:gYear").asString(), "2024Z");
    EXPECT_EQ(castAtomic(XdmAtomicValue("2024-05-00:00"), "xs:gYearMonth").asString(), "2024-05Z");
    EXPECT_EQ(castAtomic(XdmAtomicValue("--02-29"), "xs:gMonthDay").asString(), "--02-29");
    EXPECT_EQ(castAtomic(XdmAtomicValue("---31"), "xs:gDay").asString(), "---31");
    EXPECT_EQ(castAtomic(XdmAtomicValue("--12"), "xs:gMonth").asString(), "--12");
    EXPECT_EQ(castAtomic(XdmAtomicValue::date("2024-05-06Z"), "xs:gYearMonth").asString(), "2024-05Z");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("0000"), "xs:gYear"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("--02-30"), "xs:gMonthDay"); }, "FORG0001");

    // Binary hexBinary <-> base64Binary
    auto b64 = castAtomic(XdmAtomicValue("Zg=="), "xs:base64Binary");
    EXPECT_EQ(b64.type(), AtomicType::Base64Binary);
    auto hex = castAtomic(b64, "xs:hexBinary");
    EXPECT_EQ(hex.type(), AtomicType::HexBinary);
    EXPECT_EQ(hex.asString(), "66");
    EXPECT_EQ(castAtomic(XdmAtomicValue("0f"), "xs:hexBinary").asString(), "0F");
    EXPECT_EQ(castAtomic(XdmAtomicValue("Zm8="), "xs:base64Binary").asString(), "Zm8=");
    // Non-zero trailing pad bits rejected in strict XSD base64
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("Zm9="), "xs:base64Binary"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("abc"), "xs:hexBinary"); }, "FORG0001");

    // Integer subtypes
    auto ul = castAtomic(XdmAtomicValue("18446744073709551615"), "xs:unsignedLong");
    EXPECT_EQ(ul.type(), AtomicType::UnsignedLong);
    EXPECT_EQ(ul.asString(), "18446744073709551615");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("-1"), "xs:unsignedLong"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("128"), "xs:byte"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("0"), "xs:positiveInteger"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("1"), "xs:negativeInteger"); }, "FORG0001");

    // String subtypes
    EXPECT_EQ(castAtomic(XdmAtomicValue("a\tb\nc"), "xs:normalizedString").asString(), "a b c");
    EXPECT_EQ(castAtomic(XdmAtomicValue("  a\t\n  b  "), "xs:token").asString(), "a b");
    EXPECT_EQ(castAtomic(XdmAtomicValue("en-US"), "xs:language").asString(), "en-US");
    EXPECT_EQ(castAtomic(XdmAtomicValue("foo_bar"), "xs:NCName").asString(), "foo_bar");
    EXPECT_EQ(castAtomic(XdmAtomicValue("a:b"), "xs:Name").asString(), "a:b");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("a:b"), "xs:NCName"); }, "FORG0001");

    // Abstract target XPST0080 (even in castableTo)
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue(static_cast<int64_t>(1)), "xs:anyAtomicType"); }, "XPST0080");
    expectXPathErrorCode([] { (void)castableTo(XdmAtomicValue(static_cast<int64_t>(1)), "xs:NOTATION"); }, "XPST0080");
    expectXPathErrorCode([] { (void)castableTo(XdmAtomicValue(static_cast<int64_t>(1)), "xs:unknownType"); }, "XPST0051");
}

TEST(XPathAtomicCastTest, AccessorErrorsAndTypeConversions)
{
    auto dateVal = XdmAtomicValue::date("2024-06-15Z");
    auto dtVal = XdmAtomicValue::dateTime("2024-06-15T12:30:45Z");
    auto timeVal = XdmAtomicValue::time("12:30:45Z");
    auto durVal = XdmAtomicValue::duration("P1Y2M3DT4H5M6S");
    auto qnVal = XdmAtomicValue::qname("p", "urn:p", "loc");
    auto binVal = XdmAtomicValue::hexBinary({0xDE, 0xAD});
    auto bigVal = XdmAtomicValue::integer("123456789012345678901234567890");
    auto decZero = XdmAtomicValue::decimal("0.0");
    auto decNonZero = XdmAtomicValue::decimal("1.25");
    auto fltNaN = XdmAtomicValue::xsFloat(std::numeric_limits<float>::quiet_NaN());
    auto dblInf = XdmAtomicValue(std::numeric_limits<double>::infinity(), AtomicType::Double);
    auto dblNegInf = XdmAtomicValue(-std::numeric_limits<double>::infinity(), AtomicType::Double);
    auto dblZero = XdmAtomicValue(-0.0, AtomicType::Double);
    auto boolTrue = XdmAtomicValue(true);
    auto boolFalse = XdmAtomicValue(false);

    // isNaN
    EXPECT_TRUE(fltNaN.isNaN());
    EXPECT_FALSE(dblInf.isNaN());
    EXPECT_FALSE(boolTrue.isNaN());

    // asBoolean across all types
    EXPECT_TRUE(boolTrue.asBoolean());
    EXPECT_FALSE(boolFalse.asBoolean());
    EXPECT_TRUE(bigVal.asBoolean());
    EXPECT_FALSE(XdmAtomicValue::integer("0").asBoolean());
    EXPECT_FALSE(decZero.asBoolean());
    EXPECT_TRUE(decNonZero.asBoolean());
    EXPECT_FALSE(fltNaN.asBoolean());
    EXPECT_FALSE(dblZero.asBoolean());
    EXPECT_TRUE(dblInf.asBoolean());
    EXPECT_FALSE(XdmAtomicValue("").asBoolean());
    EXPECT_TRUE(XdmAtomicValue("x").asBoolean());
    expectXPathErrorCode([&] { (void)dateVal.asBoolean(); }, "FORG0006");
    expectXPathErrorCode([&] { (void)durVal.asBoolean(); }, "FORG0006");
    expectXPathErrorCode([&] { (void)qnVal.asBoolean(); }, "FORG0006");
    expectXPathErrorCode([&] { (void)binVal.asBoolean(); }, "FORG0006");

    // asBigInt / asInteger across all types & errors
    EXPECT_EQ(bigVal.asBigInt().toString(), "123456789012345678901234567890");
    EXPECT_EQ(decNonZero.asBigInt().toInt64(), 1);
    EXPECT_EQ(boolTrue.asBigInt().toInt64(), 1);
    EXPECT_EQ(boolFalse.asBigInt().toInt64(), 0);
    EXPECT_EQ(XdmAtomicValue(42.9, AtomicType::Double).asBigInt().toInt64(), 42);
    expectXPathErrorCode([&] { (void)fltNaN.asBigInt(); }, "FOCA0002");
    expectXPathErrorCode([&] { (void)dblInf.asBigInt(); }, "FOCA0002");
    expectXPathErrorCode([&] { (void)dateVal.asBigInt(); }, "XPTY0004");
    EXPECT_EQ(XdmAtomicValue("99").asInteger(), 99);

    // asDecimal across all types & errors
    EXPECT_EQ(XdmAtomicValue(static_cast<int64_t>(7)).asDecimal().toString(), "7");
    EXPECT_EQ(bigVal.asDecimal().toString(), "123456789012345678901234567890");
    EXPECT_EQ(boolTrue.asDecimal().toString(), "1");
    EXPECT_EQ(boolFalse.asDecimal().toString(), "0");
    EXPECT_EQ(XdmAtomicValue(2.5, AtomicType::Double).asDecimal().toString(), "2.5");
    EXPECT_EQ(XdmAtomicValue("3.14").asDecimal().toString(), "3.14");
    expectXPathErrorCode([&] { (void)dateVal.asDecimal(); }, "XPTY0004");

    // asDouble / asFloat across all types & lexical edge cases
    EXPECT_DOUBLE_EQ(bigVal.asDouble(), 1.2345678901234568e29);
    EXPECT_DOUBLE_EQ(decNonZero.asDouble(), 1.25);
    EXPECT_DOUBLE_EQ(boolTrue.asDouble(), 1.0);
    EXPECT_DOUBLE_EQ(boolFalse.asDouble(), 0.0);
    EXPECT_TRUE(std::isinf(XdmAtomicValue("+INF").asDouble()) && XdmAtomicValue("+INF").asDouble() > 0);
    EXPECT_TRUE(std::isinf(XdmAtomicValue("-INF").asDouble()) && XdmAtomicValue("-INF").asDouble() < 0);
    EXPECT_TRUE(std::isnan(XdmAtomicValue("NaN").asDouble()));
    EXPECT_DOUBLE_EQ(XdmAtomicValue("+1.5e+2").asDouble(), 150.0);
    EXPECT_DOUBLE_EQ(XdmAtomicValue(".5").asDouble(), 0.5);
    expectXPathErrorCode([] { (void)XdmAtomicValue("").asDouble(); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue("+").asDouble(); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue(".").asDouble(); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue("1e").asDouble(); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue("1e+").asDouble(); }, "FORG0001");
    expectXPathErrorCode([] { (void)XdmAtomicValue("1.2x").asDouble(); }, "FORG0001");
    expectXPathErrorCode([&] { (void)dateVal.asDouble(); }, "XPTY0004");

    EXPECT_TRUE(std::isinf(XdmAtomicValue("INF").asFloat()) && XdmAtomicValue("INF").asFloat() > 0);
    EXPECT_TRUE(std::isinf(XdmAtomicValue("+INF").asFloat()) && XdmAtomicValue("+INF").asFloat() > 0);
    EXPECT_TRUE(std::isinf(XdmAtomicValue("-INF").asFloat()) && XdmAtomicValue("-INF").asFloat() < 0);
    EXPECT_TRUE(std::isnan(XdmAtomicValue("NaN").asFloat()));
    EXPECT_FLOAT_EQ(XdmAtomicValue("+2.5").asFloat(), 2.5f);
    expectXPathErrorCode([] { (void)XdmAtomicValue("bad").asFloat(); }, "FORG0001");
    EXPECT_FLOAT_EQ(XdmAtomicValue(static_cast<int64_t>(5)).asFloat(), 5.0f);

    // asString for all variants
    EXPECT_EQ(boolTrue.asString(), "true");
    EXPECT_EQ(boolFalse.asString(), "false");
    EXPECT_EQ(bigVal.asString(), "123456789012345678901234567890");
    EXPECT_EQ(timeVal.asString(), "12:30:45Z");
    EXPECT_EQ(dtVal.asString(), "2024-06-15T12:30:45Z");
    EXPECT_EQ(durVal.asString(), "P1Y2M3DT4H5M6S");
    EXPECT_EQ(qnVal.asString(), "p:loc");
    EXPECT_EQ(binVal.asString(), "DEAD");
    EXPECT_EQ(XdmAtomicValue::base64Binary({0x66, 0x6F, 0x6F}).asString(), "Zm9v");
    EXPECT_EQ(XdmAtomicValue::base64Binary({0x66, 0x6F}).asString(), "Zm8=");
    EXPECT_EQ(XdmAtomicValue::base64Binary({0x66}).asString(), "Zg==");
    EXPECT_EQ(XdmAtomicValue::base64Binary({}).asString(), "");

    // Wrong-type accessors throw XPTY0004
    expectXPathErrorCode([&] { (void)boolTrue.asDateTime(); }, "XPTY0004");
    expectXPathErrorCode([&] { (void)boolTrue.asDuration(); }, "XPTY0004");
    expectXPathErrorCode([&] { (void)boolTrue.asQName(); }, "XPTY0004");
    expectXPathErrorCode([&] { (void)boolTrue.asBytes(); }, "XPTY0004");
    (void)dblNegInf;
}

TEST(XPathAtomicCastTest, BinaryStringDerivedQNameTemporalAndDurationCastErrors)
{
    // HexBinary errors
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("GG"), "xs:hexBinary"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("0g"), "xs:hexBinary"); }, "FORG0001");

    // Base64Binary valid & errors
    EXPECT_EQ(castAtomic(XdmAtomicValue("   \t\n\r  "), "xs:base64Binary").asBytes().size(), 0u);
    EXPECT_EQ(castAtomic(XdmAtomicValue("Zm9v"), "xs:base64Binary").asString(), "Zm9v");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("abc"), "xs:base64Binary"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("Z!== "), "xs:base64Binary"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("Zh=="), "xs:base64Binary"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("Zm??"), "xs:base64Binary"); }, "FORG0001");

    // String-derived validation errors
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue(""), "xs:language"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("123"), "xs:language"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("en_US"), "xs:language"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("en-123456789"), "xs:language"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("bad nmtoken"), "xs:NMTOKEN"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("1bad"), "xs:Name"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("bad:id"), "xs:ID"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("bad:ref"), "xs:IDREF"); }, "FORG0001");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("bad:ent"), "xs:ENTITY"); }, "FORG0001");
    EXPECT_EQ(castAtomic(XdmAtomicValue("  a\tb  "), "xs:anyURI").asString(), "a b");

    // Boolean lexical edge cases
    EXPECT_TRUE(castAtomic(XdmAtomicValue("1"), "xs:boolean").asBoolean());
    EXPECT_FALSE(castAtomic(XdmAtomicValue("0"), "xs:boolean").asBoolean());
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("yes"), "xs:boolean"); }, "FORG0001");

    // QName casting with/without nsBindings & errors
    std::unordered_map<std::string, std::string> ns{{"", "urn:def"}, {"p", "urn:p"}};
    auto qDef = castAtomic(XdmAtomicValue("elem"), "xs:QName", &ns);
    EXPECT_EQ(qDef.asQName().uri, "urn:def");
    auto qPref = castAtomic(XdmAtomicValue("p:elem"), "xs:QName", &ns);
    EXPECT_EQ(qPref.asQName().uri, "urn:p");
    auto qXml = castAtomic(XdmAtomicValue("xml:lang"), "xs:QName");
    EXPECT_EQ(qXml.asQName().uri, "http://www.w3.org/XML/1998/namespace");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("1bad"), "xs:QName"); }, "FORG0001");
    expectXPathErrorCode([&] { (void)castAtomic(XdmAtomicValue("u:elem"), "xs:QName", &ns); }, "FONS0004");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("u:elem"), "xs:QName"); }, "FONS0004");

    // Temporal casting matrix
    auto dtNoTz = XdmAtomicValue::dateTime("2024-06-15T12:30:45");
    auto dtTz = XdmAtomicValue::dateTime("2024-06-15T12:30:45Z");
    auto dNoTz = XdmAtomicValue::date("2024-06-15");
    auto dTz = XdmAtomicValue::date("2024-06-15Z");
    EXPECT_EQ(castAtomic(dtTz, "xs:dateTimeStamp").asString(), "2024-06-15T12:30:45Z");
    expectXPathErrorCode([&] { (void)castAtomic(dtNoTz, "xs:dateTimeStamp"); }, "FORG0001");
    EXPECT_EQ(castAtomic(dtTz, "xs:date").asString(), "2024-06-15Z");
    EXPECT_EQ(castAtomic(dtTz, "xs:time").asString(), "12:30:45Z");
    EXPECT_EQ(castAtomic(dtTz, "xs:gYear").asString(), "2024Z");
    EXPECT_EQ(castAtomic(dTz, "xs:dateTime").asString(), "2024-06-15T00:00:00Z");
    EXPECT_EQ(castAtomic(dTz, "xs:dateTimeStamp").asString(), "2024-06-15T00:00:00Z");
    expectXPathErrorCode([&] { (void)castAtomic(dNoTz, "xs:dateTimeStamp"); }, "FORG0001");
    expectXPathErrorCode([&] { (void)castAtomic(XdmAtomicValue::time("12:00:00"), "xs:date"); }, "XPTY0004");
    EXPECT_EQ(castAtomic(XdmAtomicValue::dateTimeStamp("2024-06-15T12:30:45Z"), "xs:dateTime").type(),
              AtomicType::DateTime);
    EXPECT_EQ(castAtomic(XdmAtomicValue::dateTimeStamp("2024-06-15T12:30:45Z"), "xs:dateTimeStamp").type(),
              AtomicType::DateTimeStamp);

    // Duration casting
    auto dur = XdmAtomicValue::duration("-P1Y2M3DT4H");
    EXPECT_EQ(castAtomic(dur, "xs:yearMonthDuration").asString(), "-P1Y2M");
    EXPECT_EQ(castAtomic(dur, "xs:dayTimeDuration").asString(), "-P3DT4H");
    EXPECT_EQ(castAtomic(XdmAtomicValue::duration("-PT0S"), "xs:dayTimeDuration").asString(), "PT0S");
    EXPECT_EQ(castAtomic(XdmAtomicValue::duration("P0D"), "xs:yearMonthDuration").asString(), "P0M");
    EXPECT_EQ(castAtomic(XdmAtomicValue::yearMonthDuration("P2Y"), "xs:duration").asString(), "P2Y");

    // Non-string to string / untyped / token & numeric/boolean casts
    EXPECT_EQ(castAtomic(XdmAtomicValue(static_cast<int64_t>(12)), "xs:string").asString(), "12");
    EXPECT_EQ(castAtomic(XdmAtomicValue(static_cast<int64_t>(12)), "xs:untypedAtomic").type(),
              AtomicType::UntypedAtomic);
    EXPECT_EQ(castAtomic(XdmAtomicValue(static_cast<int64_t>(12)), "xs:token").asString(), "12");
    EXPECT_EQ(castAtomic(XdmAtomicValue(static_cast<int64_t>(1)), "xs:boolean").asBoolean(), true);
    EXPECT_EQ(castAtomic(XdmAtomicValue(true), "xs:integer").asInteger(), 1);
    EXPECT_EQ(castAtomic(XdmAtomicValue(true), "xs:decimal").asString(), "1");
    EXPECT_DOUBLE_EQ(castAtomic(XdmAtomicValue(true), "xs:double").asDouble(), 1.0);
    EXPECT_FLOAT_EQ(castAtomic(XdmAtomicValue(true), "xs:float").asFloat(), 1.0f);
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue(true), "xs:date"); }, "XPTY0004");
    expectXPathErrorCode([] { (void)castAtomic(XdmAtomicValue("x"), "xs:unknownType"); }, "XPST0051");

    // sameKey & deepEqual branches across all families
    auto dt1 = XdmAtomicValue::dateTime("2024-06-15T12:00:00Z");
    auto dt2 = XdmAtomicValue::dateTime("2024-06-15T14:00:00+02:00");
    EXPECT_TRUE(dt1.sameKey(dt2));
    EXPECT_FALSE(dt1.sameKey(XdmAtomicValue::dateTime("2024-06-15T12:00:00")));
    EXPECT_FALSE(dt1.sameKey(XdmAtomicValue::date("2024-06-15Z")));
    EXPECT_TRUE(XdmAtomicValue::dateTime("2024-06-15T12:00:00").sameKey(XdmAtomicValue::dateTime("2024-06-15T12:00:00")));
    EXPECT_TRUE(XdmAtomicValue(std::string("2024"), AtomicType::GYear)
                    .sameKey(XdmAtomicValue(std::string("2024"), AtomicType::GYear)));
    EXPECT_TRUE(XdmAtomicValue::qname("a", "urn:x", "n").sameKey(XdmAtomicValue::qname("b", "urn:x", "n")));
    EXPECT_TRUE(XdmAtomicValue::hexBinary({1, 2}).sameKey(XdmAtomicValue::hexBinary({1, 2})));
    EXPECT_FALSE(XdmAtomicValue::hexBinary({1, 2}).sameKey(XdmAtomicValue::base64Binary({1, 2})));
    EXPECT_TRUE(XdmAtomicValue(true).sameKey(XdmAtomicValue(true)));
    EXPECT_FALSE(XdmAtomicValue(true).sameKey(XdmAtomicValue("true")));
    EXPECT_TRUE(XdmAtomicValue::xsFloat(std::numeric_limits<float>::quiet_NaN())
                    .sameKey(XdmAtomicValue(std::numeric_limits<double>::quiet_NaN(), AtomicType::Double)));
    EXPECT_FALSE(XdmAtomicValue(std::numeric_limits<double>::infinity(), AtomicType::Double)
                     .sameKey(XdmAtomicValue(static_cast<int64_t>(1))));

    // deepEqual with untypedAtomic, duration, temporal mismatch, QName, binary, boolean
    EXPECT_TRUE(XdmAtomicValue::untyped("abc").deepEqual(XdmAtomicValue("abc")));
    EXPECT_FALSE(XdmAtomicValue::untyped("1").deepEqual(XdmAtomicValue(static_cast<int64_t>(1))));
    EXPECT_TRUE(XdmAtomicValue("abc").deepEqual(XdmAtomicValue("abc")));
    EXPECT_TRUE(XdmAtomicValue(false).deepEqual(XdmAtomicValue(false)));
    EXPECT_TRUE(XdmAtomicValue::duration("P1D").deepEqual(XdmAtomicValue::duration("PT24H")));
    EXPECT_FALSE(XdmAtomicValue::date("2024-06-15Z").deepEqual(XdmAtomicValue::time("12:00:00Z")));
    EXPECT_TRUE(XdmAtomicValue::qname("a", "urn:u", "n").deepEqual(XdmAtomicValue::qname("b", "urn:u", "n")));
    EXPECT_TRUE(XdmAtomicValue::hexBinary({0x0A}).deepEqual(XdmAtomicValue::hexBinary({0x0A})));
    EXPECT_FALSE(XdmAtomicValue(true).deepEqual(XdmAtomicValue::qname("", "", "true")));

    // matchesAtomicType
    EXPECT_TRUE(matchesAtomicType(XdmAtomicValue(static_cast<int64_t>(1)), "xs:anyAtomicType"));
    EXPECT_TRUE(matchesAtomicType(XdmAtomicValue(static_cast<int64_t>(1)), "xs:anySimpleType"));
    EXPECT_TRUE(matchesAtomicType(XdmAtomicValue(static_cast<int64_t>(1)), "xs:numeric"));
    EXPECT_FALSE(matchesAtomicType(XdmAtomicValue("x"), "xs:numeric"));
    EXPECT_FALSE(matchesAtomicType(XdmAtomicValue("x"), "xs:doesNotExist"));
    EXPECT_TRUE(matchesAtomicType(XdmAtomicValue(static_cast<int64_t>(1)), "xs:decimal"));

    // castableTo true/false
    EXPECT_TRUE(castableTo(XdmAtomicValue("123"), "xs:integer"));
    EXPECT_FALSE(castableTo(XdmAtomicValue("abc"), "xs:integer"));
}


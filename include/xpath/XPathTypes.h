#pragma once

#include "Platform.h"
#include "DomBackend.h"
#include "Exceptions.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

class QueryResult;

namespace lxml2::xpath
{

class XPathContext;
class XdmValue;
class XdmArray;
class XdmMap;
class XdmFunction;

enum class AtomicType
{
    UntypedAtomic,
    String,
    Boolean,
    Integer,
    Double,
    Decimal,
    Float,
    AnyURI,
    QName,
    // Temporal
    Date,
    DateTime,
    DateTimeStamp,
    Time,
    // Duration
    Duration,
    YearMonthDuration,
    DayTimeDuration,
    // Gregorian
    GYear,
    GYearMonth,
    GMonth,
    GMonthDay,
    GDay,
    // Binary
    HexBinary,
    Base64Binary,
    // Derived integer subtypes
    Long,
    Int,
    Short,
    Byte,
    UnsignedLong,
    UnsignedInt,
    UnsignedShort,
    UnsignedByte,
    NonNegativeInteger,
    NonPositiveInteger,
    PositiveInteger,
    NegativeInteger,
    // Derived string subtypes
    NormalizedString,
    Token,
    Language,
    NMTOKEN,
    Name,
    NCName,
    ID,
    IDREF,
    ENTITY
};

[[nodiscard]] LXQ_API bool isIntegerDerived(AtomicType t) noexcept;
[[nodiscard]] LXQ_API bool isStringDerived(AtomicType t) noexcept;
[[nodiscard]] LXQ_API bool isNumericType(AtomicType t) noexcept;
[[nodiscard]] LXQ_API bool isDurationType(AtomicType t) noexcept;
[[nodiscard]] LXQ_API bool isTemporalType(AtomicType t) noexcept;
[[nodiscard]] LXQ_API bool isGregorianType(AtomicType t) noexcept;
[[nodiscard]] LXQ_API bool isBinaryType(AtomicType t) noexcept;
[[nodiscard]] LXQ_API std::string_view atomicTypeName(AtomicType t) noexcept;
[[nodiscard]] LXQ_API std::optional<AtomicType> parseAtomicTypeName(std::string_view name) noexcept;
[[nodiscard]] LXQ_API bool isAtomicSubtypeOf(AtomicType actual, AtomicType target) noexcept;

/**
 * Arbitrary-precision signed integer in base-10^9 representation.
 */
class LXQ_API BigInt
{
public:
    BigInt() = default;
    explicit BigInt(int64_t v);

    [[nodiscard]] static BigInt fromInt64(int64_t v) { return BigInt(v); }
    [[nodiscard]] static BigInt fromUInt64(uint64_t v);
    [[nodiscard]] static BigInt parse(std::string_view s);

    [[nodiscard]] bool isZero() const noexcept { return limbs_.empty(); }
    [[nodiscard]] bool isNegative() const noexcept { return negative_ && !limbs_.empty(); }
    [[nodiscard]] int sign() const noexcept { return limbs_.empty() ? 0 : (negative_ ? -1 : 1); }

    [[nodiscard]] bool fitsInt64() const noexcept;
    [[nodiscard]] int64_t toInt64() const;
    [[nodiscard]] bool fitsUInt64() const noexcept;
    [[nodiscard]] uint64_t toUInt64() const;
    [[nodiscard]] double toDouble() const;
    [[nodiscard]] std::string toString() const;

    [[nodiscard]] BigInt abs() const;
    [[nodiscard]] BigInt operator-() const;
    [[nodiscard]] BigInt operator+(const BigInt &rhs) const;
    [[nodiscard]] BigInt operator-(const BigInt &rhs) const;
    [[nodiscard]] BigInt operator*(const BigInt &rhs) const;
    [[nodiscard]] std::pair<BigInt, BigInt> divMod(const BigInt &divisor) const;
    [[nodiscard]] BigInt operator/(const BigInt &rhs) const;
    [[nodiscard]] BigInt operator%(const BigInt &rhs) const;

    [[nodiscard]] BigInt mulPow10(uint32_t k) const;
    [[nodiscard]] BigInt mulPow2(uint32_t k) const;
    [[nodiscard]] int compare(const BigInt &rhs) const noexcept;

    [[nodiscard]] bool operator==(const BigInt &rhs) const noexcept { return compare(rhs) == 0; }
    [[nodiscard]] bool operator!=(const BigInt &rhs) const noexcept { return compare(rhs) != 0; }
    [[nodiscard]] bool operator<(const BigInt &rhs) const noexcept { return compare(rhs) < 0; }
    [[nodiscard]] bool operator<=(const BigInt &rhs) const noexcept { return compare(rhs) <= 0; }
    [[nodiscard]] bool operator>(const BigInt &rhs) const noexcept { return compare(rhs) > 0; }
    [[nodiscard]] bool operator>=(const BigInt &rhs) const noexcept { return compare(rhs) >= 0; }

private:
    bool negative_{false};
    std::vector<uint32_t> limbs_; // little-endian base 10^9

    void normalize() noexcept;
    [[nodiscard]] static int compareAbs(const BigInt &a, const BigInt &b) noexcept;
    [[nodiscard]] static BigInt addAbs(const BigInt &a, const BigInt &b);
    [[nodiscard]] static BigInt subAbs(const BigInt &a, const BigInt &b); // assumes |a| >= |b|
};

/**
 * Exact canonical base-10 decimal value: coeff * 10^(-scale), scale >= 0.
 * Normalized so zero has coeff=0, scale=0 and positive scales have coeff % 10 != 0.
 */
struct LXQ_API DecimalValue
{
    BigInt coeff;
    int32_t scale{0};

    DecimalValue() = default;
    DecimalValue(BigInt c, int32_t s);

    [[nodiscard]] static DecimalValue fromInt64(int64_t v) { return DecimalValue(BigInt(v), 0); }
    [[nodiscard]] static DecimalValue fromBigInt(BigInt v) { return DecimalValue(std::move(v), 0); }
    [[nodiscard]] static DecimalValue parse(std::string_view s);
    [[nodiscard]] static DecimalValue fromDouble(double d);

    [[nodiscard]] bool isZero() const noexcept { return coeff.isZero(); }
    [[nodiscard]] bool isNegative() const noexcept { return coeff.isNegative(); }
    [[nodiscard]] int sign() const noexcept { return coeff.sign(); }
    [[nodiscard]] bool isInteger() const noexcept { return scale == 0; }

    [[nodiscard]] BigInt toBigInt() const; // truncates toward zero
    [[nodiscard]] double toDouble() const;
    [[nodiscard]] std::string toString() const;

    [[nodiscard]] DecimalValue abs() const;
    [[nodiscard]] DecimalValue operator-() const;
    [[nodiscard]] DecimalValue operator+(const DecimalValue &rhs) const;
    [[nodiscard]] DecimalValue operator-(const DecimalValue &rhs) const;
    [[nodiscard]] DecimalValue operator*(const DecimalValue &rhs) const;
    [[nodiscard]] DecimalValue div(const DecimalValue &rhs, int32_t maxFracDigits = 28) const;
    [[nodiscard]] DecimalValue operator/(const DecimalValue &rhs) const { return div(rhs); }

    [[nodiscard]] int compare(const DecimalValue &rhs) const;
    [[nodiscard]] bool operator==(const DecimalValue &rhs) const { return compare(rhs) == 0; }
    [[nodiscard]] bool operator!=(const DecimalValue &rhs) const { return compare(rhs) != 0; }
    [[nodiscard]] bool operator<(const DecimalValue &rhs) const { return compare(rhs) < 0; }
    [[nodiscard]] bool operator<=(const DecimalValue &rhs) const { return compare(rhs) <= 0; }
    [[nodiscard]] bool operator>(const DecimalValue &rhs) const { return compare(rhs) > 0; }
    [[nodiscard]] bool operator>=(const DecimalValue &rhs) const { return compare(rhs) >= 0; }

    void normalize();
};

/**
 * Proleptic Gregorian temporal value (no year 0, per XSD 1.0 / SCOPE.md).
 */
struct LXQ_API DateTimeValue
{
    int64_t year{1970};
    int month{1};
    int day{1};
    int hour{0};
    int minute{0};
    int second{0};
    int32_t nanosecond{0};
    bool hasTz{false};
    int tzOffsetMins{0};

    [[nodiscard]] static DateTimeValue parseDate(std::string_view s);
    [[nodiscard]] static DateTimeValue parseDateTime(std::string_view s);
    [[nodiscard]] static DateTimeValue parseDateTimeStamp(std::string_view s);
    [[nodiscard]] static DateTimeValue parseTime(std::string_view s);

    [[nodiscard]] std::string formatDate() const;
    [[nodiscard]] std::string formatDateTime() const;
    [[nodiscard]] std::string formatTime() const;

    [[nodiscard]] bool operator==(const DateTimeValue &other) const noexcept
    {
        return year == other.year && month == other.month && day == other.day &&
               hour == other.hour && minute == other.minute && second == other.second &&
               nanosecond == other.nanosecond && hasTz == other.hasTz &&
               tzOffsetMins == other.tzOffsetMins;
    }
    [[nodiscard]] bool operator!=(const DateTimeValue &other) const noexcept { return !(*this == other); }
};

/**
 * Exact ISO-8601 duration value (months + exact base-10 seconds).
 */
struct LXQ_API DurationValue
{
    bool negative{false};
    int64_t months{0};         // non-negative total months
    DecimalValue totalSeconds; // non-negative exact total seconds

    [[nodiscard]] static DurationValue parseDuration(std::string_view s);
    [[nodiscard]] static DurationValue parseYearMonthDuration(std::string_view s);
    [[nodiscard]] static DurationValue parseDayTimeDuration(std::string_view s);

    [[nodiscard]] bool isZero() const noexcept { return months == 0 && totalSeconds.isZero(); }
    [[nodiscard]] std::string format(AtomicType kind = AtomicType::Duration) const;

    [[nodiscard]] bool operator==(const DurationValue &other) const
    {
        if (isZero() && other.isZero())
        {
            return true;
        }
        return negative == other.negative && months == other.months && totalSeconds == other.totalSeconds;
    }
    [[nodiscard]] bool operator!=(const DurationValue &other) const { return !(*this == other); }
};

/**
 * xs:QName value holding prefix, namespace URI, and local name.
 * Equality compares (uri, local) only, ignoring prefix.
 */
struct LXQ_API QNameValue
{
    std::string prefix;
    std::string uri;
    std::string local;

    [[nodiscard]] std::string toString() const
    {
        return prefix.empty() ? local : (prefix + ":" + local);
    }

    [[nodiscard]] bool operator==(const QNameValue &other) const noexcept
    {
        return uri == other.uri && local == other.local;
    }
    [[nodiscard]] bool operator!=(const QNameValue &other) const noexcept { return !(*this == other); }
};

class LXQ_API XdmAtomicValue
{
public:
    using Storage = std::variant<
        bool,
        int64_t,
        BigInt,
        DecimalValue,
        double,
        std::string,
        DateTimeValue,
        DurationValue,
        QNameValue,
        std::vector<uint8_t>>;

    XdmAtomicValue() : type_(AtomicType::String), data_(std::string{}) {}
    XdmAtomicValue(const XdmAtomicValue &);
    XdmAtomicValue(XdmAtomicValue &&) noexcept;
    XdmAtomicValue &operator=(const XdmAtomicValue &);
    XdmAtomicValue &operator=(XdmAtomicValue &&) noexcept;
    ~XdmAtomicValue();
    explicit XdmAtomicValue(bool b) : type_(AtomicType::Boolean), data_(b) {}
    explicit XdmAtomicValue(int64_t i, AtomicType t = AtomicType::Integer);
    explicit XdmAtomicValue(double d, AtomicType t = AtomicType::Double);
    explicit XdmAtomicValue(std::string s, AtomicType t = AtomicType::String) : type_(t), data_(std::move(s)) {}
    explicit XdmAtomicValue(const char *s, AtomicType t = AtomicType::String) : type_(t), data_(std::string(s ? s : "")) {}
    explicit XdmAtomicValue(BigInt bi, AtomicType t = AtomicType::Integer);
    explicit XdmAtomicValue(DecimalValue dec, AtomicType t = AtomicType::Decimal);
    explicit XdmAtomicValue(DateTimeValue dt, AtomicType t = AtomicType::DateTime);
    explicit XdmAtomicValue(DurationValue dur, AtomicType t = AtomicType::Duration);
    explicit XdmAtomicValue(QNameValue qn, AtomicType t = AtomicType::QName);
    explicit XdmAtomicValue(std::vector<uint8_t> bytes, AtomicType t = AtomicType::HexBinary);

    [[nodiscard]] static XdmAtomicValue untyped(std::string s)
    {
        return XdmAtomicValue(std::move(s), AtomicType::UntypedAtomic);
    }
    [[nodiscard]] static XdmAtomicValue integer(std::string_view s, AtomicType t = AtomicType::Integer);
    [[nodiscard]] static XdmAtomicValue integer(BigInt bi, AtomicType t = AtomicType::Integer);
    [[nodiscard]] static XdmAtomicValue decimal(std::string_view s);
    [[nodiscard]] static XdmAtomicValue decimal(DecimalValue dec);
    [[nodiscard]] static XdmAtomicValue xsFloat(float f) { return XdmAtomicValue(static_cast<double>(f), AtomicType::Float); }
    [[nodiscard]] static XdmAtomicValue xsFloat(double d) { return XdmAtomicValue(d, AtomicType::Float); }
    [[nodiscard]] static XdmAtomicValue date(std::string_view s);
    [[nodiscard]] static XdmAtomicValue dateTime(std::string_view s);
    [[nodiscard]] static XdmAtomicValue dateTimeStamp(std::string_view s);
    [[nodiscard]] static XdmAtomicValue time(std::string_view s);
    [[nodiscard]] static XdmAtomicValue duration(std::string_view s);
    [[nodiscard]] static XdmAtomicValue yearMonthDuration(std::string_view s);
    [[nodiscard]] static XdmAtomicValue dayTimeDuration(std::string_view s);
    [[nodiscard]] static XdmAtomicValue qname(std::string prefix, std::string uri, std::string local);
    [[nodiscard]] static XdmAtomicValue hexBinary(std::vector<uint8_t> bytes);
    [[nodiscard]] static XdmAtomicValue base64Binary(std::vector<uint8_t> bytes);

    [[nodiscard]] AtomicType type() const noexcept { return type_; }
    [[nodiscard]] const Storage &raw() const noexcept { return data_; }

    [[nodiscard]] bool isNumeric() const noexcept { return isNumericType(type_); }
    [[nodiscard]] bool isUntyped() const noexcept { return type_ == AtomicType::UntypedAtomic; }
    [[nodiscard]] bool isStringLike() const noexcept
    {
        return type_ == AtomicType::String || type_ == AtomicType::UntypedAtomic ||
               type_ == AtomicType::AnyURI || isStringDerived(type_);
    }
    [[nodiscard]] bool isIntegerDerived() const noexcept { return lxml2::xpath::isIntegerDerived(type_); }
    [[nodiscard]] bool isTemporal() const noexcept { return isTemporalType(type_); }
    [[nodiscard]] bool isDuration() const noexcept { return isDurationType(type_); }
    [[nodiscard]] bool isNaN() const noexcept;

    [[nodiscard]] bool asBoolean() const;
    [[nodiscard]] int64_t asInteger() const;
    [[nodiscard]] BigInt asBigInt() const;
    [[nodiscard]] DecimalValue asDecimal() const;
    [[nodiscard]] double asDouble() const;
    [[nodiscard]] float asFloat() const;
    [[nodiscard]] std::string asString() const;
    [[nodiscard]] const DateTimeValue &asDateTime() const;
    [[nodiscard]] const DurationValue &asDuration() const;
    [[nodiscard]] const QNameValue &asQName() const;
    [[nodiscard]] const std::vector<uint8_t> &asBytes() const;

    /**
     * XPath 3.1 map key equivalence (same-key):
     * - NaN == NaN, -0.0 == +0.0 == 0
     * - xs:float collapses to single precision
     * - Exact dyadic rational comparison for numerics (2^63 != INT64_MAX, decimal(0.1) != double(0.1))
     * - String, UntypedAtomic, AnyURI, and string subtypes fold together
     * - Durations fold to normalized (months, totalSeconds)
     * - Zoned and unzoned temporal keys remain distinct
     * - QNames compare (uri, local)
     */
    [[nodiscard]] bool sameKey(const XdmAtomicValue &other, const XPathContext *ctx = nullptr) const;

    /**
     * XPath 3.1 fn:deep-equal atomic comparison:
     * - NaN == NaN
     * - UntypedAtomic promotes to xs:string (so untyped("1") != 1)
     * - Unzoned temporal values attach implicitTzMins
     * - Incompatible types return false without throwing
     */
    [[nodiscard]] bool deepEqual(const XdmAtomicValue &other, int implicitTzMins = 0) const;

    [[nodiscard]] bool operator==(const XdmAtomicValue &other) const;
    [[nodiscard]] bool operator!=(const XdmAtomicValue &other) const { return !(*this == other); }

private:
    AtomicType type_;
    Storage data_;
};

struct LXQ_API NodeHandle
{
    enum class Kind
    {
        Invalid,
        Document,
        Element,
        Attribute,
        Text,
        Comment,
        ProcessingInstruction,
        Namespace
    };

    Kind kind{Kind::Invalid};
    lxq::NativeNodePtr node{nullptr};
    lxq::NativeAttrPtr attr{nullptr};
#ifdef LXQ_BACKEND_LIBXML2
    xmlNsPtr ns{nullptr};
#endif

    [[nodiscard]] static NodeHandle fromNativeNode(lxq::NativeNodePtr n) noexcept;
    [[nodiscard]] static NodeHandle fromNativeDoc(lxq::NativeDocPtr d) noexcept;
    [[nodiscard]] static NodeHandle fromNativeAttr(lxq::NativeAttrPtr a) noexcept;
#ifdef LXQ_BACKEND_LIBXML2
    [[nodiscard]] static NodeHandle fromNode(xmlNodePtr n) noexcept { return fromNativeNode(n); }
    [[nodiscard]] static NodeHandle fromDoc(xmlDocPtr d) noexcept { return fromNativeDoc(d); }
    [[nodiscard]] static NodeHandle fromAttr(xmlAttrPtr a) noexcept { return fromNativeAttr(a); }
    [[nodiscard]] static NodeHandle fromNs(xmlNsPtr n, xmlNodePtr owner) noexcept;
#endif

    [[nodiscard]] bool isValid() const noexcept { return kind != Kind::Invalid; }
    [[nodiscard]] bool isElement() const noexcept { return kind == Kind::Element && node != nullptr; }
    [[nodiscard]] bool isHtml() const noexcept;

	[[nodiscard]] std::string_view localNameView() const noexcept;
	[[nodiscard]] std::string_view namespaceUriView() const noexcept;
	[[nodiscard]] std::string_view prefixView() const noexcept;
	[[nodiscard]] std::string localName() const;
	[[nodiscard]] std::string namespaceUri() const;
	[[nodiscard]] std::string prefix() const;
	[[nodiscard]] std::string nodeName() const;
	[[nodiscard]] std::string stringValue() const;

	[[nodiscard]] lxq::NativeDocPtr ownerDocument() const noexcept;
	[[nodiscard]] NodeHandle parent() const noexcept;

	[[nodiscard]] bool operator==(const NodeHandle &other) const noexcept;
	[[nodiscard]] bool operator!=(const NodeHandle &other) const noexcept { return !(*this == other); }
};

class LXQ_API XdmItem
{
public:
    using Variant = std::variant<
        XdmAtomicValue,
        NodeHandle,
        std::shared_ptr<const XdmArray>,
        std::shared_ptr<const XdmMap>,
        std::shared_ptr<const XdmFunction>>;

    explicit XdmItem(XdmAtomicValue v) : value_(std::move(v)) {}
    explicit XdmItem(NodeHandle n) : value_(n) {}
    explicit XdmItem(std::shared_ptr<const XdmArray> a) : value_(std::move(a)) {}
    explicit XdmItem(std::shared_ptr<const XdmMap> m) : value_(std::move(m)) {}
    explicit XdmItem(std::shared_ptr<const XdmFunction> f) : value_(std::move(f)) {}

    [[nodiscard]] bool isAtomic() const noexcept { return std::holds_alternative<XdmAtomicValue>(value_); }
    [[nodiscard]] bool isNode() const noexcept { return std::holds_alternative<NodeHandle>(value_); }
    [[nodiscard]] bool isArray() const noexcept { return std::holds_alternative<std::shared_ptr<const XdmArray>>(value_); }
    [[nodiscard]] bool isMap() const noexcept { return std::holds_alternative<std::shared_ptr<const XdmMap>>(value_); }
    [[nodiscard]] bool isFunction() const noexcept { return std::holds_alternative<std::shared_ptr<const XdmFunction>>(value_); }

    [[nodiscard]] const XdmAtomicValue &asAtomic() const;
    [[nodiscard]] const NodeHandle &asNode() const;
    [[nodiscard]] const std::shared_ptr<const XdmArray> &asArray() const;
    [[nodiscard]] const std::shared_ptr<const XdmMap> &asMap() const;
    [[nodiscard]] const std::shared_ptr<const XdmFunction> &asFunction() const;

    [[nodiscard]] const Variant &raw() const noexcept { return value_; }
    [[nodiscard]] std::string stringValue() const;

private:
    Variant value_;
};

class LXQ_API XdmValue
{
public:
    XdmValue() = default;
    explicit XdmValue(std::vector<XdmItem> items) : items_(std::move(items)) {}
    explicit XdmValue(XdmItem item) { items_.push_back(std::move(item)); }

    [[nodiscard]] static XdmValue fromBoolean(bool b) { return XdmValue(XdmItem(XdmAtomicValue(b))); }
    [[nodiscard]] static XdmValue fromInteger(int64_t i) { return XdmValue(XdmItem(XdmAtomicValue(i))); }
    [[nodiscard]] static XdmValue fromDouble(double d) { return XdmValue(XdmItem(XdmAtomicValue(d))); }
    [[nodiscard]] static XdmValue fromString(std::string s) { return XdmValue(XdmItem(XdmAtomicValue(std::move(s)))); }
    [[nodiscard]] static XdmValue fromNode(NodeHandle n)
    {
        return n.isValid() ? XdmValue(XdmItem(n)) : XdmValue();
    }

    [[nodiscard]] bool empty() const noexcept { return items_.empty(); }
    [[nodiscard]] std::size_t size() const noexcept { return items_.size(); }
    [[nodiscard]] const std::vector<XdmItem> &items() const noexcept { return items_; }
    [[nodiscard]] const XdmItem &operator[](std::size_t idx) const { return items_[idx]; }

    void append(XdmItem item) { items_.push_back(std::move(item)); }
    void append(const XdmValue &other)
    {
        items_.insert(items_.end(), other.items_.begin(), other.items_.end());
    }

    [[nodiscard]] bool effectiveBooleanValue() const;
    [[nodiscard]] std::vector<XdmAtomicValue> atomize() const;
    [[nodiscard]] std::string stringValue() const;

    /**
     * Converts an element-only sequence to QueryResult.
     * Throws XPathTypeException if any item is not an element node.
     */
    [[nodiscard]] QueryResult toQueryResult() const;

private:
    std::vector<XdmItem> items_;
};

class LXQ_API XdmArray
{
public:
    explicit XdmArray(std::vector<XdmValue> members) : members_(std::move(members)) {}

    [[nodiscard]] std::size_t size() const noexcept { return members_.size(); }
    [[nodiscard]] const std::vector<XdmValue> &members() const noexcept { return members_; }
    [[nodiscard]] const XdmValue &get(std::size_t oneBasedIndex) const;

private:
    std::vector<XdmValue> members_;
};

class LXQ_API XdmMap
{
public:
    using Entry = std::pair<XdmAtomicValue, XdmValue>;

    XdmMap() = default;
    explicit XdmMap(std::vector<Entry> entries);

    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
    [[nodiscard]] const std::vector<Entry> &entries() const noexcept { return entries_; }
    [[nodiscard]] bool contains(const XdmAtomicValue &key) const;
    [[nodiscard]] std::optional<XdmValue> get(const XdmAtomicValue &key) const;
    [[nodiscard]] XdmValue keys() const;

private:
    std::vector<Entry> entries_;
};

enum class Occurrence
{
    ExactlyOne,
    ZeroOrOne,
    ZeroOrMore,
    OneOrMore
};

/**
 * Immutable acyclic DAG representation of an XPath 3.1 SequenceType.
 */
struct LXQ_API SequenceType
{
    enum class ItemKind
    {
        EmptySequence,
        AnyItem,
        Atomic,
        Node,
        Text,
        Comment,
        NamespaceNode,
        ProcessingInstruction,
        Document,
        Element,
        Attribute,
        SchemaElement,
        SchemaAttribute,
        Function,
        Map,
        Array
    };

    ItemKind itemKind{ItemKind::AnyItem};
    Occurrence occurrence{Occurrence::ExactlyOne};

    // Atomic
    std::optional<AtomicType> atomicType;
    std::string atomicTypeName;

    // KindTest
    bool wildcardName{false};
    std::string nodeName;
    std::string nodeNsUri;
    std::string typeAnnotation;
    bool nillable{false};
    std::shared_ptr<const SequenceType> innerNodeTest;

    // Function(*) / function(T1,...) as R
    bool anyFunction{true};
    std::vector<std::shared_ptr<const SequenceType>> paramTypes;
    std::shared_ptr<const SequenceType> returnType;

    // Map(*) / map(K, V)
    bool anyMap{true};
    std::shared_ptr<const SequenceType> keyType;
    std::shared_ptr<const SequenceType> valueType;

    // Array(*) / array(T)
    bool anyArray{true};
    std::shared_ptr<const SequenceType> memberType;

    [[nodiscard]] static SequenceType parse(std::string_view spec, bool allowEmptyFallback = false);
    [[nodiscard]] bool matches(
        const XdmValue &val,
        const std::unordered_map<std::string, std::string> *nsBindings = nullptr) const;
    [[nodiscard]] bool matchesItem(
        const XdmItem &item,
        const std::unordered_map<std::string, std::string> *nsBindings = nullptr) const;
    [[nodiscard]] bool isSubtypeOf(const SequenceType &other) const;
};

class LXQ_API XdmFunction
{
public:
    using Callable = std::function<XdmValue(const std::vector<XdmValue> &, XPathContext &)>;

    XdmFunction(std::string name, std::size_t arity, Callable fn)
        : name_(std::move(name)), arity_(arity), fn_(std::move(fn)) {}

    XdmFunction(
        std::string name,
        std::size_t arity,
        Callable fn,
        std::vector<std::shared_ptr<const SequenceType>> paramTypes,
        std::shared_ptr<const SequenceType> returnType)
        : name_(std::move(name)),
          arity_(arity),
          fn_(std::move(fn)),
          paramTypes_(std::move(paramTypes)),
          returnType_(std::move(returnType)) {}

    [[nodiscard]] const std::string &name() const noexcept { return name_; }
    [[nodiscard]] std::size_t arity() const noexcept { return arity_; }
    [[nodiscard]] const std::vector<std::shared_ptr<const SequenceType>> &paramTypes() const noexcept
    {
        return paramTypes_;
    }
    [[nodiscard]] const std::shared_ptr<const SequenceType> &returnType() const noexcept
    {
        return returnType_;
    }
    [[nodiscard]] XdmValue call(const std::vector<XdmValue> &args, XPathContext &ctx) const;

private:
    std::string name_;
    std::size_t arity_{0};
    Callable fn_;
    std::vector<std::shared_ptr<const SequenceType>> paramTypes_;
    std::shared_ptr<const SequenceType> returnType_;
};

// --- Formatting ---

[[nodiscard]] LXQ_API std::string formatDoubleXPath(double d);
[[nodiscard]] LXQ_API std::string formatFloatXPath(float f);

// --- Temporal & Duration Arithmetic and Comparisons ---

enum class AtomicCmpOp
{
    Eq,
    Ne,
    Lt,
    Le,
    Gt,
    Ge
};

[[nodiscard]] LXQ_API XdmAtomicValue addDurationToDateTime(
    const XdmAtomicValue &dt,
    const XdmAtomicValue &dur,
    bool subtract = false);

[[nodiscard]] LXQ_API XdmAtomicValue subtractDateTimes(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    int implicitTzMins = 0);

[[nodiscard]] LXQ_API XdmAtomicValue addDurations(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    bool subtract = false);

[[nodiscard]] LXQ_API XdmAtomicValue scaleDuration(
    const XdmAtomicValue &dur,
    const XdmAtomicValue &num,
    bool divide = false);

// Raises FODT0002 on division by zero duration per W3C F&O 3.1 §8.4.
[[nodiscard]] LXQ_API XdmAtomicValue divideDurations(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b);

[[nodiscard]] LXQ_API bool compareTemporal(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    AtomicCmpOp op,
    int implicitTzMins = 0);

[[nodiscard]] LXQ_API bool compareDurations(
    const XdmAtomicValue &a,
    const XdmAtomicValue &b,
    AtomicCmpOp op);

// --- Casting & SequenceType Matching ---

[[nodiscard]] LXQ_API XdmAtomicValue castAtomic(
    const XdmAtomicValue &val,
    std::string_view targetType,
    const std::unordered_map<std::string, std::string> *nsBindings = nullptr);

[[nodiscard]] LXQ_API bool castableTo(
    const XdmAtomicValue &val,
    std::string_view targetType,
    const std::unordered_map<std::string, std::string> *nsBindings = nullptr);

[[nodiscard]] LXQ_API bool matchesAtomicType(const XdmAtomicValue &v, std::string_view typeName);

[[nodiscard]] LXQ_API bool matchesSequenceType(
    const XdmValue &val,
    const SequenceType &st,
    const std::unordered_map<std::string, std::string> *nsBindings = nullptr);

[[nodiscard]] LXQ_API bool matchesSequenceType(
    const XdmValue &val,
    std::string_view typeName,
    bool allowEmpty,
    const std::unordered_map<std::string, std::string> *nsBindings = nullptr);

[[nodiscard]] LXQ_API bool deepEqual(const XdmItem &a, const XdmItem &b, int implicitTzMins = 0);
[[nodiscard]] LXQ_API bool deepEqual(const XdmValue &a, const XdmValue &b, int implicitTzMins = 0);

} // namespace lxml2::xpath

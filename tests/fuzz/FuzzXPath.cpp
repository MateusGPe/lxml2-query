#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include <fuzzer/FuzzedDataProvider.h>

#include "Document.h"
#include "Exceptions.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathParser.h"

namespace
{

constexpr const char *kXmlDocs[] = {
    "<?xml version='1.0' encoding='UTF-8'?>"
    "<root xmlns='urn:def' xmlns:ns='urn:ns' xml:lang='en-US' id='r1'>"
    "<ns:a b='2' c='hello world'>text</ns:a>"
    "<a b='3'>42</a><num>3.14</num>"
    "<date>2024-06-15T12:30:45Z</date>"
    "<!--comment--><?pi val?></root>",
    "<items><item id='1'>10</item><item id='2'>20</item><item id='3'>-5.5</item></items>",
};

constexpr const char *kXPathFragments[] = {
    "/",              "//",                "child::",          "descendant::",
    "following-sibling::", "ancestor::",   "node()",           "text()",
    "comment()",      "processing-instruction()", "namespace-node()", "@*",
    "Q{urn:ns}a",     " + ",               " - ",              " * ",
    " div ",          " idiv ",            " mod ",            " | ",
    " union ",        " intersect ",       " except ",         " eq ",
    " lt ",           " and ",             " or ",             " => ",
    " ! ",            " ? ",               "fn:count(",        "fn:sum(",
    "fn:round-half-to-even(", "fn:normalize-unicode(", "fn:json-to-xml(",
    "fn:xml-to-json(", "fn:matches(",      "fn:distinct-values(", "fn:deep-equal(",
    "map:merge(",     "array:subarray(",   "array:join(",      "math:sqrt(",
    "xs:integer(",    "xs:double(",        "xs:float(",        "xs:decimal(",
    "xs:dateTime(",   "xs:duration(",      "xs:hexBinary(",    "xs:base64Binary(",
    " cast as xs:string", " instance of xs:numeric", "try { ", " } catch * { }",
    "if (",           " then ",            " else ",           "for $x in 1 to 3 return ",
    "some $x in (1,2) satisfies ", "every $x in (1,2) satisfies ",
    "map { 'a': 1 }", "[1, 2, 3]",         "(:c:)",            "0",
    "-0.0e0",         "NaN",               "INF",              "-INF",
};

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size == 0 || size > 4096)
    {
        return 0;
    }

    FuzzedDataProvider fdp(data, size);
    const uint8_t docIdx = fdp.ConsumeIntegralInRange<uint8_t>(0, 1);
    const bool bindNs = fdp.ConsumeBool();
    const bool bindVar = fdp.ConsumeBool();
    const bool checkRoundTrip = fdp.ConsumeBool();
    const std::string exprStr = fdp.ConsumeRemainingBytesAsString();

    if (exprStr.empty())
    {
        return 0;
    }

    try
    {
        auto parsed = lxml2::xpath::XPathParser::Create(exprStr);
        if (!parsed)
        {
            return 0;
        }

        const std::string printed = parsed->toString();
        assert(!printed.empty());

        if (checkRoundTrip)
        {
            try
            {
                auto reparsed = lxml2::xpath::XPathParser::Create(printed);
                if (reparsed)
                {
                    (void)reparsed->toString();
                }
            }
            catch (const lxml2::Exception &)
            {
            }
        }

        Document doc;
        if (!doc.parseXmlMemory(kXmlDocs[docIdx]))
        {
            return 0;
        }

        lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(doc.getNativeDoc()));
        if (bindNs)
        {
            ctx.setNamespace("ns", "urn:ns");
            ctx.setNamespace("def", "urn:def");
        }
        if (bindVar)
        {
            ctx.setVariable("x", lxml2::xpath::XdmValue::fromInteger(42));
            ctx.setVariable("s", lxml2::xpath::XdmValue::fromString("hello"));
        }

        auto r1 = doc.EvaluateXPath(exprStr, ctx);
        (void)r1;
        if (!bindNs && !bindVar)
        {
            auto r2 = doc.EvaluateXPath(parsed);
            (void)r2;
        }
    }
    catch (const lxml2::XPathException &e)
    {
        assert(e.what() != nullptr && e.what()[0] != '\0');
    }
    catch (const lxml2::ParseException &e)
    {
        assert(e.what() != nullptr && e.what()[0] != '\0');
    }
    catch (const lxml2::Exception &e)
    {
        assert(e.what() != nullptr && e.what()[0] != '\0');
    }

    return 0;
}

#ifdef LIBFUZZER_ACTIVE
extern "C" size_t LLVMFuzzerMutate(uint8_t *Data, size_t Size, size_t MaxSize);

extern "C" size_t LLVMFuzzerCustomMutator(uint8_t *Data, size_t Size, size_t MaxSize, unsigned int Seed)
{
    if (MaxSize < 4)
    {
        return LLVMFuzzerMutate(Data, Size, MaxSize);
    }

    uint32_t rng = Seed ^ 0x85EBCA6Bu;
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;

    if ((rng % 5u) >= 2u || Size == 0)
    {
        return LLVMFuzzerMutate(Data, Size, MaxSize);
    }

    const size_t fragCount = sizeof(kXPathFragments) / sizeof(kXPathFragments[0]);
    const std::string_view frag(kXPathFragments[(rng >> 8) % fragCount]);

    std::string out(reinterpret_cast<const char *>(Data), Size);
    const size_t headerLen = (out.size() > 1) ? 1 : 0;
    const size_t action = (rng >> 16) % 3u;
    if (action == 0)
    {
        out.append(frag);
    }
    else if (action == 1 && out.size() > headerLen)
    {
        const size_t pos = headerLen + ((rng >> 20) % (out.size() - headerLen + 1));
        out.insert(pos, frag);
    }
    else
    {
        out.assign(out.data(), headerLen);
        out.append(frag);
    }

    if (out.size() > MaxSize)
    {
        out.resize(MaxSize);
    }
    std::memcpy(Data, out.data(), out.size());
    return out.size();
}

extern "C" size_t LLVMFuzzerCustomCrossOver(const uint8_t *Data1, size_t Size1, const uint8_t *Data2, size_t Size2,
                                            uint8_t *Out, size_t MaxOutSize, unsigned int Seed)
{
    if (MaxOutSize == 0 || (Size1 == 0 && Size2 == 0))
    {
        return 0;
    }

    const size_t cut1 = (Size1 > 0) ? (Seed % Size1) : 0;
    const size_t cut2 = (Size2 > 0) ? ((Seed >> 11) % Size2) : 0;
    const char *ops[] = {" | ", ", ", " + ", "/", " => "};
    const std::string_view sep(ops[Seed % 5u]);

    std::string merged;
    merged.reserve(std::min(MaxOutSize, Size1 + Size2 + sep.size()));
    merged.append(reinterpret_cast<const char *>(Data1), cut1);
    merged.append(sep);
    if (Size2 > cut2)
    {
        merged.append(reinterpret_cast<const char *>(Data2) + cut2, Size2 - cut2);
    }

    if (merged.size() > MaxOutSize)
    {
        merged.resize(MaxOutSize);
    }
    std::memcpy(Out, merged.data(), merged.size());
    return merged.size();
}
#endif

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <fuzzer/FuzzedDataProvider.h>

#include "Document.h"
#include "Exceptions.h"
#include "Node.h"
#include "QueryResult.h"
#include "css/Parser.h"

namespace
{

constexpr const char *kHtmlFixtures[] = {
    "<!DOCTYPE html><html lang='en-US'><head><title>T</title></head>"
    "<body><div id='a' class='x y' data-k='val-1'><p lang='fr-CA'>hello <b>world</b></p>"
    "<span class='y'>2</span><a href='#a'>link</a><ul><li>1</li><li>2</li><li>3</li></ul>"
    "<input type='checkbox' checked><button disabled>go</button></div></body></html>",
    "<div class='outer'><section><article data-n='10' title='foo bar'><span></span></article>"
    "<article data-n='20' title='baz'><p>text</p></article></section></div>",
};

constexpr const char *kXmlFixtures[] = {
    "<?xml version='1.0' encoding='UTF-8'?>"
    "<root xmlns='urn:def' xmlns:ns='urn:ns' xml:lang='en'>"
    "<ns:item id='i1' ns:k='v1'>alpha</ns:item><item id='i2' class='c1 c2'>beta</item>"
    "<!--comment--><?pi target?></root>",
};

constexpr const char *kCssFragments[] = {
    " ",          " > ",       " + ",        " ~ ",          ", ",         "*",
    "div",        "p",         "span",       "a",            "li",         ".x",
    ".y",         "#a",        "*|*",        "ns|item",      "[data-k]",   "[data-k='val-1']",
    "[class~='x' i]", "[lang|='en']", "[href^='#']", "[title$='bar']", "[title*='oo']",
    "[data-k#=/^v[a-z]+/]", ":root", ":empty", ":first-child", ":last-child",
    ":only-child", ":nth-child(2n+1)", ":nth-last-child(odd of .y)", ":not(.x)",
    ":is(div, p)", ":where(span, a)", ":has(> span)", ":lang(en, fr)", ":contains('hello')",
    ":matches('^he')", ":scope > *", ":checked", ":disabled", "/*c*/",
};

bool isAsciiControlOrEmpty(const std::string &s)
{
    return s.empty();
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size == 0 || size > 4096)
    {
        return 0;
    }

    FuzzedDataProvider fdp(data, size);
    const uint8_t mode = fdp.ConsumeIntegralInRange<uint8_t>(0, 3);
    const bool useXml = fdp.ConsumeBool();
    const bool checkRoundTrip = fdp.ConsumeBool();
    const std::string selector = fdp.ConsumeRemainingBytesAsString();

    if (selector.empty())
    {
        return 0;
    }

    try
    {
        SelectorPtr sel = SelectorParser::Create(selector);
        if (!sel)
        {
            return 0;
        }

        const std::string serialized = sel->toString();
        assert(!isAsciiControlOrEmpty(serialized));

        if (checkRoundTrip)
        {
            // Round-trip invariant: re-parsing serialized output must not crash.
            try
            {
                SelectorPtr reparsed = SelectorParser::Create(serialized);
                if (reparsed)
                {
                    (void)reparsed->toString();
                }
            }
            catch (const lxml2::Exception &)
            {
                // Some valid inputs may serialize into forms rejected by length/escape limits.
            }
        }

        Document doc;
        bool parsed = false;
        if (useXml)
        {
            parsed = doc.parseXmlMemory(kXmlFixtures[mode % (sizeof(kXmlFixtures) / sizeof(kXmlFixtures[0]))]);
        }
        else
        {
            parsed = doc.parseMemory(kHtmlFixtures[mode % (sizeof(kHtmlFixtures) / sizeof(kHtmlFixtures[0]))]);
        }

        if (!parsed || !doc.isValid())
        {
            return 0;
        }

        // Determinism invariant: querying the same immutable DOM twice yields identical counts.
        QueryResult r1 = doc.Find(sel);
        QueryResult r2 = doc.Find(sel);
        assert(r1.size() == r2.size());

        auto first = doc.FindFirst(sel);
        assert(first.has_value() == !r1.empty());

        if (!r1.empty())
        {
            const auto &n = r1[0];
            assert(n != nullptr);
            (void)n->Closest("div, root, body");
            (void)n->Find(":scope > *");
            (void)r1.Find("span, p, item");
        }
    }
    catch (const lxml2::ParseException &e)
    {
        assert(e.what() != nullptr && e.what()[0] != '\0');
    }
    catch (const lxml2::InvalidSelectorException &e)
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

    // 40% structure-aware CSS fragment mutation, 60% standard byte mutation.
    uint32_t rng = Seed ^ 0x9E3779B9u;
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;

    if ((rng % 5u) >= 2u || Size == 0)
    {
        return LLVMFuzzerMutate(Data, Size, MaxSize);
    }

    const size_t fragCount = sizeof(kCssFragments) / sizeof(kCssFragments[0]);
    const std::string_view frag(kCssFragments[(rng >> 8) % fragCount]);

    std::string out(reinterpret_cast<const char *>(Data), Size);
    // Keep leading control byte(s) intact when present.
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
    const char *combinators[] = {" ", " > ", " + ", " ~ ", ", "};
    const std::string_view sep(combinators[Seed % 5u]);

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

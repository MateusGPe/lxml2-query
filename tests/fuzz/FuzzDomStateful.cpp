#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>

#include <fuzzer/FuzzedDataProvider.h>

#include "Document.h"
#include "Exceptions.h"
#include "Node.h"
#include "QueryResult.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathContext.h"
#endif

namespace
{

constexpr const char *kCssOps[] = {
    "div", "p", "span", "a", "[id]", "[class]", ":first-child", ":last-child",
    ":empty", ":has(> span)", ":lang(en)", ":not(:empty)", "*|*", ":root",
};

#ifdef LXQ_HAS_XPATH3
constexpr const char *kXPathOps[] = {
    "//*",
    "//text()",
    "//@*",
    "//comment()",
    "//processing-instruction()",
    "count(//*)",
    "string-join(//text(), ' ')",
    "//*[1]/@* | //text()",
};
#endif

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size == 0 || size > 4096)
    {
        return 0;
    }

    FuzzedDataProvider fdp(data, size);
    const bool parseAsXml = fdp.ConsumeBool();
    const uint8_t numOps = fdp.ConsumeIntegralInRange<uint8_t>(1, 10);
    const std::string payload = fdp.ConsumeRandomLengthString(2048);

    Document doc;
    bool ok = false;
    try
    {
        ok = parseAsXml ? doc.parseXmlMemory(payload) : doc.parseMemory(payload);
    }
    catch (const lxml2::Exception &)
    {
        return 0;
    }

    if (!ok)
    {
        assert(!doc.isValid());
        return 0;
    }

    assert(doc.isValid());
    (void)doc.isHtml();

    auto docNode = doc.documentNode();
    if (docNode.has_value())
    {
        assert(docNode->IsDocument());
    }

    auto root = doc.root();
    if (root.has_value())
    {
        (void)root->TagName();
        (void)root->ChildNum();
        (void)root->Text();
    }

    for (uint8_t i = 0; i < numOps && fdp.remaining_bytes() > 0; ++i)
    {
        const uint8_t op = fdp.ConsumeIntegralInRange<uint8_t>(0, 7);
        try
        {
            switch (op)
            {
            case 0:
            {
                const char *sel = kCssOps[fdp.ConsumeIntegralInRange<size_t>(0, (sizeof(kCssOps) / sizeof(kCssOps[0])) - 1)];
                auto res = doc.Find(sel);
                if (!res.empty())
                {
                    auto n = res[0];
                    (void)n->Id();
                    (void)n->HasClass("x");
                    (void)n->Attribute("href");
                    (void)n->OwnText();
                    (void)n->OuterHtml();
                    (void)n->Closest("body, div, root");
                }
                break;
            }
            case 1:
            {
                const char *sel = kCssOps[fdp.ConsumeIntegralInRange<size_t>(0, (sizeof(kCssOps) / sizeof(kCssOps[0])) - 1)];
                auto first = doc.FindFirst(sel);
                if (first.has_value())
                {
                    auto parent = first->Parent();
                    auto prev = first->PrevSibling();
                    auto next = first->NextSibling();
                    (void)parent;
                    (void)prev;
                    (void)next;
                }
                break;
            }
            case 2:
            {
                if (root.has_value())
                {
                    auto children = root->Children();
                    for (std::size_t c = 0; c < children.size() && c < 8; ++c)
                    {
                        (void)children[c]->TagName();
                        (void)children[c]->Text();
                    }
                }
                break;
            }
            case 3:
            {
                if (root.has_value())
                {
                    (void)root->Matches("div, html, root");
                    (void)root->Find(":scope > *");
                }
                break;
            }
#ifdef LXQ_HAS_XPATH3
            case 4:
            {
                const char *xp =
                    kXPathOps[fdp.ConsumeIntegralInRange<size_t>(0, (sizeof(kXPathOps) / sizeof(kXPathOps[0])) - 1)];
                (void)doc.EvaluateXPath(xp);
                break;
            }
            case 5:
            {
                auto nodes = doc.FindXPath("//*[position() <= 5]");
                (void)nodes.size();
                break;
            }
#endif
            case 6:
            {
                if (root.has_value())
                {
                    (void)root->Attributes();
                    (void)root->ChildNum();
                }
                break;
            }
            default:
                break;
            }
        }
        catch (const lxml2::Exception &)
        {
        }
    }

    // Move semantics & teardown invariant
    Document moved = std::move(doc);
    assert(!doc.isValid());
    assert(moved.isValid());

    return 0;
}

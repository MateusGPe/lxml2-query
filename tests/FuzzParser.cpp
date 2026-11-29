#include <cstdint>
#include <cstddef>
#include <string_view>
#include "css/Parser.h"
#include "Document.h"
#include "Exceptions.h"
#include "Node.h"
#include "QueryResult.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathParser.h"
#include "xpath/XPathContext.h"
#endif

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size == 0 || size > 4096)
    {
        return 0;
    }

    std::string_view input(reinterpret_cast<const char *>(data), size);

    // 1. Fuzz CSS Selector Parser + evaluation against sample DOM
    try
    {
        SelectorPtr sel = SelectorParser::Create(input);
        if (sel)
        {
            (void)sel->toString();
            Document sampleDoc;
            if (sampleDoc.parseMemory("<div id='a' class='x y'><p data-k='v'>hi</p><span>2</span></div>"))
            {
                auto res = sampleDoc.Find(sel);
                if (!res.empty())
                {
                    (void)res[0]->Closest("div");
                    (void)res.Find("span");
                }
            }
        }
    }
    catch (const lxml2::Exception &)
    {
    }
    catch (const std::exception &)
    {
    }

    // 2. Fuzz HTML/HTML5 parsing + CSS/DOM navigation + XPath
    try
    {
        Document doc;
        if (doc.parseMemory(input))
        {
            try
            {
                auto res = doc.Find("div, p, [class], :first-child, :has(> span)");
                if (!res.empty())
                {
                    (void)res[0]->Find(":scope > *");
                    (void)res[0]->Closest("body, div");
                    (void)res.Find("a, span");
                }
#ifdef LXQ_HAS_XPATH3
                (void)doc.EvaluateXPath("//*[1]/@* | //text()");
#endif
            }
            catch (const std::exception &)
            {
            }
        }
    }
    catch (const std::exception &)
    {
    }

    // 3. Fuzz XML parsing + CSS/DOM navigation
    try
    {
        Document xmlDoc;
        if (xmlDoc.parseXmlMemory(input))
        {
            try
            {
                (void)xmlDoc.Find("*|*, :root");
#ifdef LXQ_HAS_XPATH3
                (void)xmlDoc.EvaluateXPath("//node()");
#endif
            }
            catch (const std::exception &)
            {
            }
        }
    }
    catch (const std::exception &)
    {
    }

#ifdef LXQ_HAS_XPATH3
    // 4. Fuzz XPath 3.1 Parser and Evaluator
    try
    {
        auto xp = lxml2::xpath::XPathParser::Create(input);
        if (xp)
        {
            (void)xp->toString();
        }
    }
    catch (const std::exception &)
    {
    }

    try
    {
        Document doc;
        if (doc.parseXmlMemory("<root id='1'><a b='2'>text</a><!--c--><?pi x?></root>"))
        {
            lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromDoc(doc.getDoc()));
            (void)doc.EvaluateXPath(input, ctx);
        }
    }
    catch (const std::exception &)
    {
    }
#endif

    return 0;
}

#ifndef LIBFUZZER_ACTIVE
// Standalone runner for testing the fuzz harness without libFuzzer compiler support
int main()
{
    const char sample[] = "div.test[data-attr='value']:hover > p:first-child";
    LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t *>(sample), sizeof(sample) - 1);
#ifdef LXQ_HAS_XPATH3
    const char xpathSample[] = "//a[@b = '2']/text()";
    LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t *>(xpathSample), sizeof(xpathSample) - 1);
#endif
    return 0;
}
#endif

#include <gtest/gtest.h>
#include "Document.h"
#include "Node.h"
#include "QueryResult.h"
#include "Exceptions.h"
#include "css/Parser.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathParser.h"
#include "xpath/XPathContext.h"
#endif
#include <cstdint>
#include <string>
#include <vector>

namespace lxml2query
{
namespace
{
void exerciseAllParsersAndEvaluators(const std::string &input)
{
    try
    {
        auto sel = SelectorParser::Create(input);
        if (sel)
        {
            (void)sel->toString();
            Document sample;
            if (sample.parseMemory("<div id='a' class='x y'><p>hi</p><span>2</span></div>"))
            {
                (void)sample.Find(sel);
            }
        }
    }
    catch (const std::exception &)
    {
    }

    try
    {
        Document doc;
        if (doc.parseMemory(input))
        {
            try
            {
                auto res = doc.Find("div, p, :first-child");
                if (!res.empty())
                {
                    (void)res[0]->Closest("body, div");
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

    try
    {
        Document xmlDoc;
        if (xmlDoc.parseXmlMemory(input))
        {
            (void)xmlDoc.Find("*|*");
        }
    }
    catch (const std::exception &)
    {
    }

#ifdef LXQ_HAS_XPATH3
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
        if (doc.parseXmlMemory("<root id='1'><a b='2'>text</a></root>"))
        {
            lxml2::xpath::XPathContext ctx(lxml2::xpath::NodeHandle::fromNativeDoc(doc.getNativeDoc()));
            (void)doc.EvaluateXPath(input, ctx);
        }
    }
    catch (const std::exception &)
    {
    }
#endif
}
} // namespace

TEST(FuzzRegressionTest, AdversarialCorpusAndDeterministicMutations)
{
    std::vector<std::string> corpus = {
        // Malformed UTF-8
        "\xFF\xFE\xFD",
        "div.\xC0\xAF",
        "//\xE0\x80\xAF",
        "'\xED\xA0\x80'",
        // Embedded NUL bytes
        std::string("div\0span", 8),
        std::string("[attr='a\0b']", 13),
        std::string("<table>\0<tr><td>x</td></tr></table>", 34),
        std::string("//a[@b='\0']", 11),
        // Deeply nested brackets and parentheses
        std::string(150, '(') + "1" + std::string(150, ')'),
        std::string(150, '[') + "a" + std::string(150, ']'),
        std::string(80, '{') + "}",
        // Unclosed quotes & comments
        "div[attr='unclosed",
        "div[attr=\"unclosed\\\"",
        "/* unclosed comment",
        "(: outer (: inner :) still open",
        "\"unterminated '' string",
        // Adversarial HTML5 foster-parenting & adoption agency
        "<table><div><p><b>1<i>2</b>3</i></p></div><tr><td><table><div>foster</div></table></td></tr></table>",
        "<table><select><option>1<table><tr><td>2</td></tr></table></option></select></table>",
        "<template><table><tr><td><svg><foreignObject><div>x</div></foreignObject></svg></td></tr></table></template>",
        // Malformed CSS escapes & XPath tokens
        "div.\\",
        "div.\\110000",
        "Q{urn:x",
        "1e+",
        "map { 'a' : ",
    };

    for (const auto &seed : corpus)
    {
        exerciseAllParsersAndEvaluators(seed);
    }

    // Deterministic PRNG byte-mutation pass (xorshift32) over seeds
    uint32_t rng = 0x13579BDFu;
    auto nextU32 = [&rng]() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return rng;
    };

    for (const auto &seed : corpus)
    {
        if (seed.empty())
            continue;
        for (int m = 0; m < 8; ++m)
        {
            std::string mutated = seed;
            std::size_t pos = nextU32() % mutated.size();
            mutated[pos] = static_cast<char>(nextU32() & 0xFFu);
            if ((nextU32() & 3u) == 0u && mutated.size() > 1)
            {
                mutated.erase(nextU32() % mutated.size(), 1);
            }
            exerciseAllParsersAndEvaluators(mutated);
        }
    }
    SUCCEED();
}

} // namespace lxml2query

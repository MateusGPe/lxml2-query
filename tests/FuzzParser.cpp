#include <cstdint>
#include <cstddef>
#include <string_view>
#include "css/Parser.h"
#include "Document.h"
#include "Exceptions.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size == 0 || size > 4096)
    {
        return 0;
    }

    std::string_view input(reinterpret_cast<const char *>(data), size);

    // Fuzz CSS Selector Parser
    try
    {
        SelectorPtr sel = SelectorParser::Create(input);
        if (sel)
        {
            (void)sel->toString();
        }
    }
    catch (const lxml2::Exception &)
    {
        // Expected on invalid syntax
    }
    catch (const std::exception &)
    {
        // Caught standard exceptions
    }

    // Fuzz HTML / XML parsing with sample query
    try
    {
        Document doc;
        if (doc.parseMemory(input))
        {
            try
            {
                (void)doc.Find("div, p, [class], :first-child");
            }
            catch (const std::exception &)
            {
            }
        }
    }
    catch (const std::exception &)
    {
    }

    return 0;
}

#ifndef LIBFUZZER_ACTIVE
// Standalone runner for testing the fuzz harness without libFuzzer compiler support
int main()
{
    const char sample[] = "div.test[data-attr='value']:hover > p:first-child";
    LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t *>(sample), sizeof(sample) - 1);
    return 0;
}
#endif

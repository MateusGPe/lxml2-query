#include "Document.h"
#include "QueryResult.h"
#ifdef LXQ_HAS_XPATH3
#include "xpath/XPathTypes.h"
#endif

#include <gtest/gtest.h>
#include <jsoncons/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace
{

TEST(Html5Conformance, RunCuratedHtml5ParitySuite)
{
#if !defined(LXQ_HAS_HTML5) && !defined(LXQ_BACKEND_LEXBOR)
    GTEST_SKIP() << "HTML5 conformance suite requires LXQ_HAS_HTML5 or LXQ_BACKEND_LEXBOR";
#else
    const fs::path jsonPath = LXQ_HTML5_CONFORMANCE_JSON;
    ASSERT_TRUE(fs::exists(jsonPath)) << "Missing HTML5 conformance JSON at " << jsonPath;

    std::ifstream in(jsonPath);
    ASSERT_TRUE(in.good());
    auto root = jsoncons::json::parse(in);
    ASSERT_TRUE(root.contains("cases") && root["cases"].is_array());

    size_t checked = 0;
    for (const auto &c : root["cases"].array_range())
    {
        const std::string id = c["id"].as<std::string>();
        const std::string html = c["html"].as<std::string>();

        ::Document doc;
        ASSERT_TRUE(doc.parseMemory(html)) << "Failed to parse HTML5 fixture: " << id;

        if (c.contains("css_checks") && c["css_checks"].is_array())
        {
            for (const auto &chk : c["css_checks"].array_range())
            {
                const std::string sel = chk["selector"].as<std::string>();
                const size_t expected = chk["count"].as<size_t>();
                EXPECT_EQ(doc.Find(sel).size(), expected)
                    << "CSS mismatch for case " << id << ", selector '" << sel << "'";
            }
        }

#ifdef LXQ_HAS_XPATH3
        if (c.contains("xpath_checks") && c["xpath_checks"].is_array())
        {
            for (const auto &chk : c["xpath_checks"].array_range())
            {
                const std::string expr = chk["expr"].as<std::string>();
                auto val = doc.EvaluateXPath(expr);
                if (chk.contains("expected_count"))
                {
                    ASSERT_EQ(val.size(), 1u) << "XPath count result size for " << id;
                    EXPECT_EQ(val[0].asAtomic().asInteger(), chk["expected_count"].as<int64_t>())
                        << "XPath count mismatch for case " << id << ", expr '" << expr << "'";
                }
                else if (chk.contains("expected_string"))
                {
                    ASSERT_EQ(val.size(), 1u) << "XPath string result size for " << id;
                    EXPECT_EQ(val[0].asAtomic().asString(), chk["expected_string"].as<std::string>())
                        << "XPath string mismatch for case " << id << ", expr '" << expr << "'";
                }
            }
        }
#endif
        ++checked;
    }

    EXPECT_GT(checked, 0u);
#endif
}

} // namespace

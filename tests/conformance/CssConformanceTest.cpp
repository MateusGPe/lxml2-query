#include "Document.h"
#include "Exceptions.h"
#include "Node.h"
#include "QueryResult.h"

#include <gtest/gtest.h>
#include <jsoncons/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace
{

struct CssManifest
{
    std::unordered_set<std::string> skip;
    std::unordered_set<std::string> xfail;
};

CssManifest loadManifest(const fs::path &path)
{
    CssManifest m;
    if (!fs::exists(path))
        return m;
    std::ifstream in(path);
    if (!in)
        return m;
    auto j = jsoncons::json::parse(in);
    if (j.contains("skip") && j["skip"].is_array())
    {
        for (const auto &v : j["skip"].array_range())
            m.skip.insert(v.as<std::string>());
    }
    if (j.contains("xfail") && j["xfail"].is_array())
    {
        for (const auto &v : j["xfail"].array_range())
            m.xfail.insert(v.as<std::string>());
    }
#if !defined(LXQ_BACKEND_LEXBOR) && !defined(LXQ_HAS_HTML5)
    if (j.contains("xfail_html4") && j["xfail_html4"].is_array())
    {
        for (const auto &v : j["xfail_html4"].array_range())
            m.xfail.insert(v.as<std::string>());
    }
#endif
    return m;
}

TEST(CssConformance, RunExternalSuites)
{
    const fs::path jsonPath = LXQ_CSS_CONFORMANCE_JSON;
    ASSERT_TRUE(fs::exists(jsonPath)) << "Missing CSS conformance JSON at " << jsonPath;

    const CssManifest manifest = loadManifest(LXQ_CSS_MANIFEST_PATH);
    const bool reportMode = (std::getenv("LXQ_CONFORMANCE_REPORT") != nullptr);

    std::ifstream in(jsonPath);
    ASSERT_TRUE(in.good());
    auto root = jsoncons::json::parse(in);
    ASSERT_TRUE(root.contains("cases") && root["cases"].is_array());

    size_t totalPassed = 0;
    size_t totalXfailed = 0;
    size_t totalSkipped = 0;
    size_t totalUnexpectedPass = 0;
    std::vector<std::string> currentXfailed;
    std::vector<std::string> unexpectedFailures;

    for (const auto &c : root["cases"].array_range())
    {
        const std::string id = c["id"].as<std::string>();
        const std::string mode = c["mode"].as<std::string>();
        const std::string html = c["html"].as<std::string>();
        const std::string selector = c["selector"].as<std::string>();
        const bool expectError = c.contains("expect_error") && c["expect_error"].as<bool>();

        if (manifest.skip.count(id))
        {
            ++totalSkipped;
            continue;
        }

#ifdef LXQ_BACKEND_LEXBOR
        if (mode == "xml")
        {
            ++totalSkipped;
            continue;
        }
#endif

        std::vector<std::string> expectedIds;
        if (c.contains("expected_ids") && c["expected_ids"].is_array())
        {
            for (const auto &eid : c["expected_ids"].array_range())
                expectedIds.push_back(eid.as<std::string>());
        }

        ::Document doc;
        bool parsed = (mode == "xml") ? doc.parseXmlMemory(html) : doc.parseMemory(html);
        if (!parsed)
        {
            ++totalSkipped;
            continue;
        }

        bool casePassed = false;
        std::string failReason;

        try
        {
            auto res = doc.Find(selector);
            if (expectError)
            {
                failReason = "expected ParseException, but succeeded";
            }
            else
            {
                std::vector<std::string> actualIds;
                actualIds.reserve(res.size());
                for (const auto &node : res)
                {
                    actualIds.push_back(node.Attribute("id").value_or(""));
                }
                std::sort(actualIds.begin(), actualIds.end());
                std::sort(expectedIds.begin(), expectedIds.end());
                if (actualIds == expectedIds)
                {
                    casePassed = true;
                }
                else
                {
                    failReason = "id mismatch (got " + std::to_string(actualIds.size()) +
                                 ", expected " + std::to_string(expectedIds.size()) + ")";
                }
            }
        }
        catch (const lxml2::ParseException &ex)
        {
            if (expectError)
                casePassed = true;
            else
                failReason = std::string("ParseException: ") + ex.what();
        }
        catch (const std::exception &ex)
        {
            failReason = std::string("exception: ") + ex.what();
        }

        const bool isXfail = manifest.xfail.count(id) > 0;
        if (casePassed)
        {
            if (isXfail)
            {
                ++totalUnexpectedPass;
                if (reportMode)
                    std::cout << "[XPASS] " << id << "\n";
            }
            else
            {
                ++totalPassed;
            }
        }
        else
        {
            if (isXfail)
            {
                ++totalXfailed;
                currentXfailed.push_back(id);
            }
            else
            {
                unexpectedFailures.push_back(id);
                if (reportMode && unexpectedFailures.size() <= 50)
                {
                    std::cout << "[FAIL] " << id << " | sel: " << selector << " | " << failReason << "\n";
                }
            }
        }
    }

    std::cout << "[CSS Conformance] passed=" << totalPassed
              << " xfailed=" << totalXfailed
              << " xpass=" << totalUnexpectedPass
              << " skipped=" << totalSkipped
              << " unexpected_fail=" << unexpectedFailures.size() << "\n";

    if (std::getenv("LXQ_WRITE_XFAIL") != nullptr)
    {
        std::set<std::string> allXfail(currentXfailed.begin(), currentXfailed.end());
        allXfail.insert(unexpectedFailures.begin(), unexpectedFailures.end());
        jsoncons::json out;
        out["skip"] = jsoncons::json::array();
        for (const auto &s : manifest.skip)
            out["skip"].push_back(s);
        out["xfail"] = jsoncons::json::array();
        for (const auto &x : allXfail)
            out["xfail"].push_back(x);
        std::ofstream mf(LXQ_CSS_MANIFEST_PATH);
        mf << jsoncons::pretty_print(out) << "\n";
        std::cout << "[CSS Conformance] Updated " << LXQ_CSS_MANIFEST_PATH
                  << " with " << allXfail.size() << " xfail entries.\n";
    }
    else if (!reportMode)
    {
        EXPECT_TRUE(unexpectedFailures.empty())
            << unexpectedFailures.size() << " untracked CSS failures (first: "
            << (unexpectedFailures.empty() ? "" : unexpectedFailures.front()) << ")";
        EXPECT_EQ(totalUnexpectedPass, 0u)
            << totalUnexpectedPass << " xfailed CSS tests now pass (remove from css_manifest.json)";
    }
}

} // namespace

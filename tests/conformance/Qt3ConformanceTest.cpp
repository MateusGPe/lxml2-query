#include "Document.h"
#include "Exceptions.h"
#include "xpath/XPathContext.h"
#include "xpath/XPathTypes.h"

#include <gtest/gtest.h>
#include <jsoncons/json.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace
{

std::string trim(const std::string &s)
{
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos)
        return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string normalizeWhitespace(const std::string &s)
{
    std::string out;
    bool inSpace = true;
    for (unsigned char c : s)
    {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
        {
            if (!inSpace && !out.empty())
            {
                out.push_back(' ');
                inSpace = true;
            }
        }
        else
        {
            out.push_back(static_cast<char>(c));
            inSpace = false;
        }
    }
    if (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

struct Qt3Manifest
{
    std::unordered_set<std::string> skip;
    std::unordered_set<std::string> xfail;
};

Qt3Manifest loadManifest(const fs::path &path)
{
    Qt3Manifest m;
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
    return m;
}

struct EvalOutcome
{
    bool threw{false};
    std::string errorCode;
    std::string errorWhat;
    lxml2::xpath::XdmValue value;
};

std::string valueToJoinedString(const lxml2::xpath::XdmValue &val)
{
    std::string out;
    for (size_t i = 0; i < val.size(); ++i)
    {
        if (i > 0)
            out.push_back(' ');
        out += val[i].stringValue();
    }
    return out;
}

bool evaluateAssertion(
    const jsoncons::json &assertObj,
    const EvalOutcome &outcome,
    const ::Document &stubDoc,
    const lxml2::xpath::XPathContext &baseCtx)
{
    const std::string tag = assertObj["type"].as<std::string>();

    if (tag == "all-of")
    {
        for (const auto &c : assertObj["children"].array_range())
        {
            if (!evaluateAssertion(c, outcome, stubDoc, baseCtx))
                return false;
        }
        return true;
    }
    if (tag == "any-of")
    {
        for (const auto &c : assertObj["children"].array_range())
        {
            if (evaluateAssertion(c, outcome, stubDoc, baseCtx))
                return true;
        }
        return false;
    }
    if (tag == "not")
    {
        for (const auto &c : assertObj["children"].array_range())
        {
            return !evaluateAssertion(c, outcome, stubDoc, baseCtx);
        }
        return false;
    }
    if (tag == "error")
    {
        if (!outcome.threw)
            return false;
        std::string expectedCode = assertObj.contains("code") ? assertObj["code"].as<std::string>() : "*";
        if (expectedCode.empty() || expectedCode == "*")
            return true;
        return outcome.errorCode == expectedCode;
    }

    if (outcome.threw)
        return false;

    if (tag == "assert-true")
    {
        if (outcome.value.size() != 1 || !outcome.value[0].isAtomic())
            return false;
        const auto &av = outcome.value[0].asAtomic();
        return av.type() == lxml2::xpath::AtomicType::Boolean && av.asBoolean();
    }
    if (tag == "assert-false")
    {
        if (outcome.value.size() != 1 || !outcome.value[0].isAtomic())
            return false;
        const auto &av = outcome.value[0].asAtomic();
        return av.type() == lxml2::xpath::AtomicType::Boolean && !av.asBoolean();
    }
    if (tag == "assert-empty")
    {
        return outcome.value.empty();
    }
    if (tag == "assert-count")
    {
        size_t expected = std::stoull(trim(assertObj["value"].as<std::string>()));
        return outcome.value.size() == expected;
    }
    if (tag == "assert-string-value")
    {
        std::string actual = valueToJoinedString(outcome.value);
        std::string expected = assertObj["value"].as<std::string>();
        if (assertObj.contains("normalize") && assertObj["normalize"].as<bool>())
        {
            return normalizeWhitespace(actual) == normalizeWhitespace(expected);
        }
        return actual == expected;
    }
    if (tag == "assert-eq" || tag == "assert-deep-eq")
    {
        std::string expectedExpr = assertObj["value"].as<std::string>();
        try
        {
            auto expectedVal = stubDoc.EvaluateXPath(expectedExpr, baseCtx.withoutFocus());
            return lxml2::xpath::deepEqual(outcome.value, expectedVal);
        }
        catch (...)
        {
            return false;
        }
    }
    if (tag == "assert-type")
    {
        std::string typeExpr = assertObj["value"].as<std::string>();
        try
        {
            auto ctx = baseCtx.withoutFocus();
            ctx.setVariable("result", outcome.value);
            auto check = stubDoc.EvaluateXPath("$result instance of " + typeExpr, ctx);
            return check.size() == 1 && check[0].isAtomic() &&
                   check[0].asAtomic().type() == lxml2::xpath::AtomicType::Boolean &&
                   check[0].asAtomic().asBoolean();
        }
        catch (...)
        {
            return false;
        }
    }
    if (tag == "assert")
    {
        std::string predExpr = assertObj["value"].as<std::string>();
        try
        {
            auto ctx = baseCtx.withoutFocus();
            ctx.setVariable("result", outcome.value);
            auto check = stubDoc.EvaluateXPath(predExpr, ctx);
            return check.effectiveBooleanValue();
        }
        catch (...)
        {
            return false;
        }
    }

    return false;
}

TEST(Qt3Conformance, RunXP31Suite)
{
    const fs::path qt3JsonPath = LXQ_QT3_CONFORMANCE_JSON;
    const fs::path qt3DocsDir = LXQ_QT3_DOCS_DIR;
    ASSERT_TRUE(fs::exists(qt3JsonPath)) << "Missing QT3 JSON at " << qt3JsonPath;

    const Qt3Manifest manifest = loadManifest(LXQ_QT3_MANIFEST_PATH);
    const bool reportMode = (std::getenv("LXQ_CONFORMANCE_REPORT") != nullptr);

    std::ifstream in(qt3JsonPath);
    ASSERT_TRUE(in.good());
    auto root = jsoncons::json::parse(in);
    ASSERT_TRUE(root.contains("cases") && root["cases"].is_array());

    ::Document stubDoc;
#ifdef LXQ_BACKEND_LEXBOR
    ASSERT_TRUE(stubDoc.parseMemory("<html><body><root/></body></html>"));
#else
    ASSERT_TRUE(stubDoc.parseXmlMemory("<root/>"));
#endif

    std::unordered_map<std::string, std::shared_ptr<::Document>> docCache;

    size_t totalPassed = 0;
    size_t totalXfailed = 0;
    size_t totalSkipped = 0;
    size_t totalUnexpectedPass = 0;
    std::vector<std::string> currentXfailed;
    std::vector<std::string> unexpectedFailures;

    for (const auto &c : root["cases"].array_range())
    {
        const std::string fullId = c["id"].as<std::string>();
        if (manifest.skip.count(fullId))
        {
            ++totalSkipped;
            continue;
        }

        const ::Document *targetDocPtr = &stubDoc;
        bool hasSourceDoc = false;
        if (c.contains("source") && !c["source"].is_null())
        {
            const std::string rel = c["source"].as<std::string>();
            auto it = docCache.find(rel);
            if (it == docCache.end())
            {
                auto doc = std::make_shared<::Document>();
                std::ifstream srcIn(qt3DocsDir / rel, std::ios::binary);
                bool ok = false;
                if (srcIn)
                {
                    std::ostringstream ss;
                    ss << srcIn.rdbuf();
                    ok = doc->parseXmlMemory(ss.str());
                }
                it = docCache.emplace(rel, ok ? doc : nullptr).first;
            }
            if (!it->second)
            {
                ++totalSkipped;
                continue;
            }
            targetDocPtr = it->second.get();
            hasSourceDoc = true;
        }

        const ::Document &targetDoc = *targetDocPtr;
        lxml2::xpath::XPathContext ctx =
            hasSourceDoc ? lxml2::xpath::XPathContext(lxml2::xpath::NodeHandle::fromNativeDoc(targetDoc.getNativeDoc()))
                         : lxml2::xpath::XPathContext().withoutFocus();

        if (c.contains("namespaces") && c["namespaces"].is_array())
        {
            for (const auto &ns : c["namespaces"].array_range())
                ctx.setNamespace(ns[0].as<std::string>(), ns[1].as<std::string>());
        }

        bool paramFailed = false;
        if (c.contains("params") && c["params"].is_array())
        {
            for (const auto &p : c["params"].array_range())
            {
                try
                {
                    auto pv = targetDoc.EvaluateXPath(p[1].as<std::string>(), ctx);
                    ctx.setVariable(p[0].as<std::string>(), std::move(pv));
                }
                catch (...)
                {
                    paramFailed = true;
                    break;
                }
            }
        }
        if (paramFailed)
        {
            ++totalSkipped;
            continue;
        }

        const std::string expr = c["expr"].as<std::string>();
        EvalOutcome outcome;
        try
        {
            outcome.value = targetDoc.EvaluateXPath(expr, ctx);
        }
        catch (const lxml2::XPathException &ex)
        {
            outcome.threw = true;
            outcome.errorCode = ex.code();
            outcome.errorWhat = ex.what();
        }
        catch (const std::exception &ex)
        {
            outcome.threw = true;
            outcome.errorWhat = ex.what();
        }

        const bool passed = evaluateAssertion(c["assert"], outcome, stubDoc, ctx);
        const bool isXfail = manifest.xfail.count(fullId) > 0;

        if (passed)
        {
            if (isXfail)
            {
                ++totalUnexpectedPass;
                if (reportMode)
                    std::cout << "[XPASS] " << fullId << "\n";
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
                currentXfailed.push_back(fullId);
            }
            else
            {
                unexpectedFailures.push_back(fullId);
                if (reportMode && unexpectedFailures.size() <= 50)
                {
                    std::cout << "[FAIL] " << fullId << " | expr: " << expr;
                    if (outcome.threw)
                        std::cout << " | err(" << outcome.errorCode << "): " << outcome.errorWhat;
                    std::cout << "\n";
                }
            }
        }
    }

    std::cout << "[QT3 Conformance] passed=" << totalPassed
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
        std::ofstream mf(LXQ_QT3_MANIFEST_PATH);
        mf << jsoncons::pretty_print(out) << "\n";
        std::cout << "[QT3 Conformance] Updated " << LXQ_QT3_MANIFEST_PATH
                  << " with " << allXfail.size() << " xfail entries.\n";
    }
    else if (!reportMode)
    {
        EXPECT_TRUE(unexpectedFailures.empty())
            << unexpectedFailures.size() << " untracked QT3 failures (first: "
            << (unexpectedFailures.empty() ? "" : unexpectedFailures.front()) << ")";
        EXPECT_EQ(totalUnexpectedPass, 0u)
            << totalUnexpectedPass << " xfailed QT3 tests now pass (remove from qt3_manifest.json)";
    }
}

} // namespace

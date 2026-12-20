#pragma once

#include <gtest/gtest.h>
#include "TestsUtils.hpp"

namespace lxml2query
{
    class SelectorParserTest : public ::testing::Test
    {
    protected:
        std::unique_ptr<SelectorParser> parser_;

        void SetUp() override {}

        void TearDown() override {}

        SelectorPtr Parse(std::string_view input)
        {
            return SelectorParser::Create(input);
        }

        void freeXmlNode(lxq::NativeNodePtr node)
        {
            freeNode(node);
        }
    };
} // namespace lxml2query

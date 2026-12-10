/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#pragma once

#include "xcp/XcpLogger.h"

#include <util/logger/TestConsoleLogger.h>

#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace xcp
{
class TestLogger : public ::util::logger::TestConsoleLogger
{
public:
    struct Entry
    {
        ::util::logger::Level level;
        std::string message;
    };

    TestLogger() : TestConsoleLogger(components()) { init(); }

    ~TestLogger() override { shutdown(); }

    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
    void logOutput(
        ::util::logger::ComponentInfo const&,
        ::util::logger::LevelInfo const& levelInfo,
        char const* format,
        va_list args) override
    {
        char buffer[256];
        (void)::std::vsnprintf(buffer, sizeof(buffer), format, args);
        entries.push_back({levelInfo.getLevel(), buffer});
    }

    // NOLINTEND(cppcoreguidelines-pro-type-vararg)

    std::vector<Entry> entries;

private:
    static ::etl::span<::util::logger::LoggerComponentInfo> components()
    {
        static std::array<::util::logger::LoggerComponentInfo, 1> mapping{
            {{::util::logger::XCP, "XCP", ::util::logger::LEVEL_DEBUG}}};
        return {mapping.data(), mapping.size()};
    }
};
} // namespace xcp

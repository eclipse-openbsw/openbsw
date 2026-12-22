/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "xcp/XcpConfigCheck.h"

#include <gmock/gmock.h>

#include <array>
#include <initializer_list>
#include <set>
#include <string>
#include <vector>

namespace
{
using ::xcp::ConfigError;
using ::xcp::XcpMemoryRegion;

constexpr size_t BUFFER_SIZE = 16U;

class XcpConfigCheckTest : public ::testing::Test
{
protected:
    XcpMemoryRegion region(uint32_t address, size_t size, bool writable = false)
    {
        return {address, ::etl::span<uint8_t>(_buffer.data(), size), writable};
    }

    ConfigError check(std::initializer_list<XcpMemoryRegion> regions)
    {
        _regions.assign(regions.begin(), regions.end());
        return ::xcp::checkRegions(
            ::etl::span<XcpMemoryRegion const>(_regions.data(), _regions.size()));
    }

    std::array<uint8_t, BUFFER_SIZE> _buffer{};
    std::vector<XcpMemoryRegion> _regions;
};

TEST_F(XcpConfigCheckTest, acceptsDisjointAndAdjacentRegions)
{
    EXPECT_EQ(ConfigError::NONE, check({region(0x1000U, 4U)}));
    EXPECT_EQ(
        ConfigError::NONE,
        check({region(0x1000U, 16U), region(0x1010U, 16U, true), region(0x20000U, 1U)}));
}

TEST_F(XcpConfigCheckTest, rejectsEmptyRegionList)
{
    EXPECT_EQ(ConfigError::NO_REGIONS, check({}));
}

TEST_F(XcpConfigCheckTest, rejectsRegionWithoutData)
{
    EXPECT_EQ(ConfigError::EMPTY_REGION, check({region(0x1000U, 4U), region(0x2000U, 0U)}));
}

TEST_F(XcpConfigCheckTest, regionMayEndAtTheLastAddressButNotCrossIt)
{
    EXPECT_EQ(ConfigError::NONE, check({region(0xFFFFFFF0U, 16U)}));
    EXPECT_EQ(ConfigError::REGION_OUT_OF_RANGE, check({region(0xFFFFFFF1U, 16U)}));
    EXPECT_EQ(ConfigError::REGION_OUT_OF_RANGE, check({region(0xFFFFFFFFU, 2U)}));
    EXPECT_EQ(ConfigError::NONE, check({region(0xFFFFFFFFU, 1U)}));
}

TEST_F(XcpConfigCheckTest, rejectsRegionsLargerThanTheAddressSpaceOnWideSizeTypes)
{
    if constexpr (sizeof(size_t) > 4U)
    {
        EXPECT_EQ(
            ConfigError::REGION_OUT_OF_RANGE,
            check({region(0U, static_cast<size_t>(0x100000001ULL))}));
        EXPECT_EQ(ConfigError::NONE, check({region(0U, static_cast<size_t>(0x100000000ULL))}));
    }
}

TEST_F(XcpConfigCheckTest, rejectsOverlapOfOneByteAndContainment)
{
    EXPECT_EQ(ConfigError::REGIONS_OVERLAP, check({region(0x1000U, 16U), region(0x100FU, 4U)}));
    EXPECT_EQ(ConfigError::REGIONS_OVERLAP, check({region(0x1000U, 16U), region(0x1004U, 4U)}));
    EXPECT_EQ(ConfigError::REGIONS_OVERLAP, check({region(0x1004U, 4U), region(0x1000U, 16U)}));
    EXPECT_EQ(ConfigError::REGIONS_OVERLAP, check({region(0x1000U, 4U), region(0x1000U, 4U)}));
}

TEST_F(XcpConfigCheckTest, canIdsMustBeDistinct11BitValues)
{
    EXPECT_EQ(ConfigError::NONE, ::xcp::checkCanIds(0x550U, 0x551U));
    EXPECT_EQ(ConfigError::NONE, ::xcp::checkCanIds(0U, 0x7FFU));
    EXPECT_EQ(ConfigError::CAN_ID_NOT_11_BIT, ::xcp::checkCanIds(0x800U, 0x551U));
    EXPECT_EQ(ConfigError::CAN_ID_NOT_11_BIT, ::xcp::checkCanIds(0x550U, 0x800U));
    EXPECT_EQ(ConfigError::CAN_IDS_EQUAL, ::xcp::checkCanIds(0x550U, 0x550U));
}

TEST_F(XcpConfigCheckTest, portAndPeriodMustBeNonzero)
{
    EXPECT_EQ(ConfigError::NONE, ::xcp::checkUdpPort(5555U));
    EXPECT_EQ(ConfigError::UDP_PORT_ZERO, ::xcp::checkUdpPort(0U));
    EXPECT_EQ(ConfigError::NONE, ::xcp::checkCounterPeriod(10U));
    EXPECT_EQ(ConfigError::COUNTER_PERIOD_ZERO, ::xcp::checkCounterPeriod(0U));
}

TEST(XcpConfigCheckToStringTest, everyErrorHasADistinctText)
{
    std::set<std::string> texts;
    for (uint8_t value = 0U; value <= static_cast<uint8_t>(ConfigError::COUNTER_PERIOD_ZERO);
         ++value)
    {
        texts.emplace(::xcp::toString(static_cast<ConfigError>(value)));
    }
    EXPECT_EQ(static_cast<size_t>(ConfigError::COUNTER_PERIOD_ZERO) + 1U, texts.size());
    EXPECT_STREQ("unknown error", ::xcp::toString(static_cast<ConfigError>(0xFFU)));
}
} // namespace

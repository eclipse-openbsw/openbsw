/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "xcp/XcpMemoryMap.h"

#include <gtest/gtest.h>

#include <array>

namespace
{
using ::xcp::XcpMemoryMap;
using ::xcp::XcpMemoryRegion;

class XcpMemoryMapTest : public ::testing::Test
{
protected:
    std::array<uint8_t, 8> _ram{{0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U}};
    std::array<uint8_t, 4> _rom{{0xA0U, 0xA1U, 0xA2U, 0xA3U}};
    std::array<uint8_t, 2> _top{{0xEEU, 0xFFU}};
    std::array<XcpMemoryRegion, 3> _regions{
        {{0x1000U, ::etl::span<uint8_t>(_ram.data(), _ram.size()), true},
         {0x2000U, ::etl::span<uint8_t>(_rom.data(), _rom.size()), false},
         {0xFFFFFFFEU, ::etl::span<uint8_t>(_top.data(), _top.size()), true}}};
    XcpMemoryMap _map{::etl::span<XcpMemoryRegion const>(_regions.data(), _regions.size())};
};

TEST_F(XcpMemoryMapTest, readInsideRegionCopiesData)
{
    std::array<uint8_t, 3> buffer{};
    EXPECT_EQ(
        XcpMemoryMap::Result::OK,
        _map.read(0U, 0x1005U, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
    EXPECT_EQ((std::array<uint8_t, 3>{{5U, 6U, 7U}}), buffer);
}

TEST_F(XcpMemoryMapTest, readCrossingRegionEndIsDenied)
{
    std::array<uint8_t, 4> buffer{};
    EXPECT_EQ(
        XcpMemoryMap::Result::ACCESS_DENIED,
        _map.read(0U, 0x1005U, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
}

TEST_F(XcpMemoryMapTest, readOutsideAnyRegionIsDenied)
{
    std::array<uint8_t, 1> buffer{};
    EXPECT_EQ(
        XcpMemoryMap::Result::ACCESS_DENIED,
        _map.read(0U, 0x0FFFU, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
    EXPECT_EQ(
        XcpMemoryMap::Result::ACCESS_DENIED,
        _map.read(0U, 0x1008U, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
}

TEST_F(XcpMemoryMapTest, nonZeroAddressExtensionIsDenied)
{
    std::array<uint8_t, 1> buffer{};
    EXPECT_EQ(
        XcpMemoryMap::Result::ACCESS_DENIED,
        _map.read(1U, 0x1000U, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
}

TEST_F(XcpMemoryMapTest, zeroLengthAccessIsDenied)
{
    EXPECT_EQ(XcpMemoryMap::Result::ACCESS_DENIED, _map.read(0U, 0x1000U, {}));
}

TEST_F(XcpMemoryMapTest, accessAtEndOfAddressSpaceDoesNotOverflow)
{
    std::array<uint8_t, 2> buffer{};
    EXPECT_EQ(
        XcpMemoryMap::Result::OK,
        _map.read(0U, 0xFFFFFFFFU, ::etl::span<uint8_t>(buffer.data(), 1U)));
    EXPECT_EQ(0xFFU, buffer[0U]);
    EXPECT_EQ(
        XcpMemoryMap::Result::ACCESS_DENIED,
        _map.read(0U, 0xFFFFFFFFU, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
}

TEST_F(XcpMemoryMapTest, writeToWritableRegionUpdatesMemory)
{
    std::array<uint8_t, 2> const data{{0x55U, 0x66U}};
    EXPECT_EQ(
        XcpMemoryMap::Result::OK,
        _map.write(0U, 0x1001U, ::etl::span<uint8_t const>(data.data(), data.size())));
    EXPECT_EQ(0x55U, _ram[1U]);
    EXPECT_EQ(0x66U, _ram[2U]);
}

TEST_F(XcpMemoryMapTest, writeToReadOnlyRegionIsWriteProtected)
{
    std::array<uint8_t, 1> const data{{0x55U}};
    EXPECT_EQ(
        XcpMemoryMap::Result::WRITE_PROTECTED,
        _map.write(0U, 0x2000U, ::etl::span<uint8_t const>(data.data(), data.size())));
    EXPECT_EQ(0xA0U, _rom[0U]);
}

TEST_F(XcpMemoryMapTest, writeOutsideAnyRegionIsDenied)
{
    std::array<uint8_t, 1> const data{{0x55U}};
    EXPECT_EQ(
        XcpMemoryMap::Result::ACCESS_DENIED,
        _map.write(0U, 0x3000U, ::etl::span<uint8_t const>(data.data(), data.size())));
}

class RecordingLock : public ::xcp::IXcpMemoryLock
{
public:
    void lock() override
    {
        EXPECT_FALSE(held);
        held = true;
        ++locks;
    }

    void unlock() override
    {
        EXPECT_TRUE(held);
        held = false;
    }

    bool held{false};
    int locks{0};
};

TEST_F(XcpMemoryMapTest, lockIsHeldOncePerPerformedAccess)
{
    RecordingLock lock;
    XcpMemoryMap const map{
        ::etl::span<XcpMemoryRegion const>(_regions.data(), _regions.size()), &lock};
    std::array<uint8_t, 2> buffer{};
    std::array<uint8_t, 1> const data{{0x55U}};

    EXPECT_EQ(
        XcpMemoryMap::Result::OK,
        map.read(0U, 0x1000U, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
    EXPECT_EQ(1, lock.locks);
    EXPECT_FALSE(lock.held);
    EXPECT_EQ(
        XcpMemoryMap::Result::OK,
        map.write(0U, 0x1000U, ::etl::span<uint8_t const>(data.data(), data.size())));
    EXPECT_EQ(2, lock.locks);
    EXPECT_FALSE(lock.held);
}

TEST_F(XcpMemoryMapTest, lockIsNotTakenForRejectedAccesses)
{
    RecordingLock lock;
    XcpMemoryMap const map{
        ::etl::span<XcpMemoryRegion const>(_regions.data(), _regions.size()), &lock};
    std::array<uint8_t, 1> buffer{};
    std::array<uint8_t, 1> const data{{0x55U}};

    EXPECT_EQ(
        XcpMemoryMap::Result::ACCESS_DENIED,
        map.read(0U, 0x3000U, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
    EXPECT_EQ(
        XcpMemoryMap::Result::WRITE_PROTECTED,
        map.write(0U, 0x2000U, ::etl::span<uint8_t const>(data.data(), data.size())));
    EXPECT_EQ(0, lock.locks);
}

} // namespace

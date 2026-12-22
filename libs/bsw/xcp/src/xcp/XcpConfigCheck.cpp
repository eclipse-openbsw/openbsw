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

#include "xcp/XcpMemoryMap.h"

#include <etl/span.h>

#include <cstddef>
#include <cstdint>

namespace xcp
{
namespace
{
constexpr uint64_t ADDRESS_SPACE_SIZE = 0x100000000ULL;
constexpr uint16_t MAX_CAN_ID         = 0x7FFU;

uint64_t lastAddress(XcpMemoryRegion const& region)
{
    return static_cast<uint64_t>(region.address) + (static_cast<uint64_t>(region.data.size()) - 1U);
}
} // namespace

ConfigError checkRegions(::etl::span<XcpMemoryRegion const> const& regions)
{
    if (regions.empty())
    {
        return ConfigError::NO_REGIONS;
    }
    for (XcpMemoryRegion const& region : regions)
    {
        if (region.data.empty())
        {
            return ConfigError::EMPTY_REGION;
        }
        if (static_cast<uint64_t>(region.data.size()) > ADDRESS_SPACE_SIZE
            || lastAddress(region) >= ADDRESS_SPACE_SIZE)
        {
            return ConfigError::REGION_OUT_OF_RANGE;
        }
    }
    for (size_t first = 0U; first < regions.size(); ++first)
    {
        for (size_t second = first + 1U; second < regions.size(); ++second)
        {
            if (regions[first].address <= lastAddress(regions[second])
                && regions[second].address <= lastAddress(regions[first]))
            {
                return ConfigError::REGIONS_OVERLAP;
            }
        }
    }
    return ConfigError::NONE;
}

ConfigError checkCanIds(uint16_t const commandId, uint16_t const responseId)
{
    if (commandId > MAX_CAN_ID || responseId > MAX_CAN_ID)
    {
        return ConfigError::CAN_ID_NOT_11_BIT;
    }
    return (commandId == responseId) ? ConfigError::CAN_IDS_EQUAL : ConfigError::NONE;
}

ConfigError checkUdpPort(uint16_t const port)
{
    return (port == 0U) ? ConfigError::UDP_PORT_ZERO : ConfigError::NONE;
}

ConfigError checkCounterPeriod(uint32_t const periodMs)
{
    return (periodMs == 0U) ? ConfigError::COUNTER_PERIOD_ZERO : ConfigError::NONE;
}

char const* toString(ConfigError const error)
{
    switch (error)
    {
        case ConfigError::NONE:         return "no error";
        case ConfigError::NO_REGIONS:   return "no memory regions";
        case ConfigError::EMPTY_REGION: return "memory region without data";
        case ConfigError::REGION_OUT_OF_RANGE:
            return "memory region exceeds the 32 bit address space";
        case ConfigError::REGIONS_OVERLAP:     return "memory regions overlap";
        case ConfigError::CAN_ID_NOT_11_BIT:   return "CAN identifier is not an 11 bit value";
        case ConfigError::CAN_IDS_EQUAL:       return "CAN command and response identifiers are equal";
        case ConfigError::UDP_PORT_ZERO:       return "UDP port is zero";
        case ConfigError::COUNTER_PERIOD_ZERO: return "counter period is zero";
    }
    return "unknown error";
}

} // namespace xcp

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

#include "xcp/XcpMemoryMap.h"

#include <etl/span.h>

#include <cstdint>

namespace xcp
{
/**
 * Reason why a startup setting is rejected. The checks are pure: they inspect only their
 * arguments and never touch the memory a region refers to.
 */
enum class ConfigError : uint8_t
{
    NONE,
    /** The list of regions is empty. */
    NO_REGIONS,
    /** A region has no backing memory. */
    EMPTY_REGION,
    /** A region does not fit into the 32 bit XCP address space. */
    REGION_OUT_OF_RANGE,
    /** Two regions share an address; the memory map would return the first match. */
    REGIONS_OVERLAP,
    /** A CAN identifier does not fit into 11 bits. */
    CAN_ID_NOT_11_BIT,
    /** Command and response use the same CAN identifier. */
    CAN_IDS_EQUAL,
    /** The UDP port is zero. */
    UDP_PORT_ZERO,
    /** The demo counter period is zero. */
    COUNTER_PERIOD_ZERO
};

/** Checks that the regions are usable by XcpMemoryMap: not empty, in range and disjoint. */
ConfigError checkRegions(::etl::span<XcpMemoryRegion const> const& regions);

/** Checks that both identifiers are 11 bit values and differ from each other. */
ConfigError checkCanIds(uint16_t commandId, uint16_t responseId);

/** Checks that \p port can be bound. */
ConfigError checkUdpPort(uint16_t port);

/** Checks that a periodic task has a nonzero period. */
ConfigError checkCounterPeriod(uint32_t periodMs);

/** \return a short description of \p error suitable for a log message */
char const* toString(ConfigError error);

} // namespace xcp

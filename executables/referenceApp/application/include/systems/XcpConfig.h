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

#include <busid/BusId.h>
#include <etl/span.h>
#include <xcp/XcpMemoryMap.h>
#ifdef PLATFORM_SUPPORT_ETHERNET
#include <ip/IPAddress.h>
#endif // PLATFORM_SUPPORT_ETHERNET

#include <cstdint>

namespace systems
{
/**
 * Startup settings of XCP on CAN. The defaults are the reference application's demo values.
 * Both identifiers must be distinct 11 bit values.
 */
struct XcpCanConfig
{
    /** Bus of the CAN transceiver that carries XCP. */
    uint8_t busId       = ::busid::CAN_0;
    /** Identifier of the master to slave packets. */
    uint16_t commandId  = 0x550U;
    /** Identifier of the slave to master packets. */
    uint16_t responseId = 0x551U;
};

#ifdef PLATFORM_SUPPORT_ETHERNET
/** Startup settings of XCP on UDP. The defaults are the reference application's demo values. */
struct XcpUdpConfig
{
    /** Local address the socket is bound to; the unspecified address accepts every interface. */
    ::ip::IPAddress bindAddress = ::ip::make_ip4(0U);
    /** Local port; must not be zero. */
    uint16_t port               = 5555U;
};
#endif // PLATFORM_SUPPORT_ETHERNET

/**
 * Startup settings of the memory that XCP exposes, shared by all transports.
 *
 * Everything the settings point to (the regions array, the memory behind each region, the counter
 * and the lock) is owned by the integrator and has to outlive XcpSharedMemory and the systems
 * that use it.
 */
struct XcpMemoryConfig
{
    /** Exposed memory; must not be empty, overlap or leave the 32 bit address space. */
    ::etl::span<::xcp::XcpMemoryRegion const> regions;
    /**
     * Lock held around every access to the regions and the counter. If null, an
     * async::LockType based lock is used. Supply one if other code uses the same memory.
     */
    ::xcp::IXcpMemoryLock* lock = nullptr;
    /** Optional counter that is incremented periodically; null means no counter. */
    uint32_t* counter           = nullptr;
    /** Period of the counter in milliseconds; must not be zero if there is a counter. */
    uint32_t counterPeriodMs    = 10U;
};
} // namespace systems

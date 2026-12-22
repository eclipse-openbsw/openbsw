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

#include "systems/XcpConfig.h"

#include <async/Async.h>
#include <etl/alignment.h>
#include <xcp/XcpConfigCheck.h>
#include <xcp/XcpMemoryMap.h>

#include <array>
#include <cstdint>

namespace systems
{
/**
 * Owns the memory map shared by the independent CAN and UDP lifecycle components. Each memory
 * copy and counter increment uses the same lock; a multi-command calibration update is not atomic.
 *
 * The default constructor exposes the demo layout: a read-only 32 bit counter at 0x00010000 and
 * 16 writable calibration bytes at 0x00020000, incremented every 10 ms. The counter is exposed in
 * host byte order and requires a little-endian host. The other constructor exposes the memory of
 * the given configuration instead.
 *
 * An invalid configuration is not applied: isValid() is false, the memory map is empty and the
 * systems must not start a transport.
 */
class XcpSharedMemory
{
public:
    XcpSharedMemory();
    explicit XcpSharedMemory(XcpMemoryConfig const& config);
    // The object holds references and spans into itself.
    XcpSharedMemory(XcpSharedMemory const&)            = delete;
    XcpSharedMemory& operator=(XcpSharedMemory const&) = delete;
    ::xcp::XcpMemoryMap& memoryMap();
    /** Increments the counter under the lock; does nothing if there is no counter. */
    void incrementCounter();

    bool isValid() const;
    ::xcp::ConfigError error() const;
    bool hasCounter() const;
    uint32_t counterPeriodMs() const;

private:
    class MemoryLock final : public ::xcp::IXcpMemoryLock
    {
    public:
        void lock() override { _lock.create(); }

        void unlock() override { _lock.destroy(); }

    private:
        ::etl::typed_storage<::async::LockType> _lock;
    };

    struct DemoData
    {
        uint32_t counter{0U};
        std::array<uint8_t, 16> calib{};
    };

    static ::xcp::ConfigError check(XcpMemoryConfig const& config);

    MemoryLock _defaultLock;
    DemoData _demoData;
    std::array<::xcp::XcpMemoryRegion, 2> const _demoRegions;
    XcpMemoryConfig const _config;
    ::xcp::ConfigError const _error;
    ::xcp::IXcpMemoryLock& _lock;
    ::xcp::XcpMemoryMap _memoryMap;
};
} // namespace systems

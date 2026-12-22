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

#include <etl/span.h>

#include <cstddef>
#include <cstdint>

namespace xcp
{
/**
 * Maps a range of the XCP address space (address extension 0) onto ECU memory.
 */
struct XcpMemoryRegion
{
    /** Start address as seen by the XCP master (e.g. in the A2L file). */
    uint32_t address;
    /** ECU memory backing the region. */
    ::etl::span<uint8_t> data;
    /** True if the master may write the region. */
    bool writable;
};

/**
 * Mutual exclusion between XCP memory accesses and other code that uses the same memory.
 *
 * lock() and unlock() are called in pairs around every single access and must not block for
 * long: the protected section is one memcpy.
 */
class IXcpMemoryLock
{
public:
    /** Acquires the lock; blocks until no other context holds it. */
    virtual void lock()   = 0;
    /** Releases the lock taken by the preceding lock() call. */
    virtual void unlock() = 0;

protected:
    ~IXcpMemoryLock() = default;
};

/**
 * Restricts XCP memory accesses to a fixed set of regions.
 *
 * Every access must lie completely inside one region, so the XCP master can never read or write
 * memory that the integrator has not explicitly exposed. XCP addresses are logical, which keeps
 * them 32 bit wide even on 64 bit hosts.
 *
 * If the memory is also accessed from other execution contexts, or if several transports in
 * different contexts share one map, pass an IXcpMemoryLock. Each copy then runs with the lock held,
 * and the other code has to take the same lock when it touches the memory.
 */
class XcpMemoryMap
{
public:
    /** Outcome of an access. */
    enum class Result : uint8_t
    {
        /** The access was performed. */
        OK,
        /** No region covers the whole access, or the address extension is not 0. */
        ACCESS_DENIED,
        /** The region exists but is read-only. */
        WRITE_PROTECTED
    };

    /**
     * \param regions the accessible regions; the span is not copied and must outlive the map
     * \param lock optional lock held during each copy; must outlive the map
     */
    explicit XcpMemoryMap(
        ::etl::span<XcpMemoryRegion const> const& regions, IXcpMemoryLock* lock = nullptr);

    /** Copies destination.size() bytes starting at \p address into \p destination. */
    Result read(uint8_t extension, uint32_t address, ::etl::span<uint8_t> const& destination) const;

    /** Copies \p source to the memory starting at \p address. */
    Result
    write(uint8_t extension, uint32_t address, ::etl::span<uint8_t const> const& source) const;

private:
    XcpMemoryRegion const* findRegion(uint8_t extension, uint32_t address, size_t length) const;

    ::etl::span<XcpMemoryRegion const> _regions;
    IXcpMemoryLock* _lock;
};

} // namespace xcp

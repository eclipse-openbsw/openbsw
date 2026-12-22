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

#include <etl/span.h>

#include <cstdint>
#include <cstring>

namespace xcp
{
namespace
{
class ScopedMemoryLock
{
public:
    explicit ScopedMemoryLock(IXcpMemoryLock* const lock) : _lock(lock)
    {
        if (_lock != nullptr)
        {
            _lock->lock();
        }
    }

    ~ScopedMemoryLock()
    {
        if (_lock != nullptr)
        {
            _lock->unlock();
        }
    }

    ScopedMemoryLock(ScopedMemoryLock const&)            = delete;
    ScopedMemoryLock& operator=(ScopedMemoryLock const&) = delete;
    ScopedMemoryLock(ScopedMemoryLock&&)                 = delete;
    ScopedMemoryLock& operator=(ScopedMemoryLock&&)      = delete;

private:
    IXcpMemoryLock* _lock;
};
} // namespace

XcpMemoryMap::XcpMemoryMap(
    ::etl::span<XcpMemoryRegion const> const& regions, IXcpMemoryLock* const lock)
: _regions(regions), _lock(lock)
{}

XcpMemoryRegion const*
XcpMemoryMap::findRegion(uint8_t const extension, uint32_t const address, size_t const length) const
{
    if ((extension != 0U) || (length == 0U))
    {
        return nullptr;
    }

    for (auto const& region : _regions)
    {
        if (address < region.address)
        {
            continue;
        }
        auto const offset = static_cast<size_t>(address - region.address);
        if ((offset < region.data.size()) && (length <= (region.data.size() - offset)))
        {
            return &region;
        }
    }
    return nullptr;
}

XcpMemoryMap::Result XcpMemoryMap::read(
    uint8_t const extension, uint32_t const address, ::etl::span<uint8_t> const& destination) const
{
    XcpMemoryRegion const* const region = findRegion(extension, address, destination.size());
    if (region == nullptr)
    {
        return Result::ACCESS_DENIED;
    }
    ScopedMemoryLock const lock(_lock);
    (void)::std::memcpy(
        destination.data(), &region->data[address - region->address], destination.size());
    return Result::OK;
}

XcpMemoryMap::Result XcpMemoryMap::write(
    uint8_t const extension, uint32_t const address, ::etl::span<uint8_t const> const& source) const
{
    XcpMemoryRegion const* const region = findRegion(extension, address, source.size());
    if (region == nullptr)
    {
        return Result::ACCESS_DENIED;
    }
    if (!region->writable)
    {
        return Result::WRITE_PROTECTED;
    }
    ScopedMemoryLock const lock(_lock);
    (void)::std::memcpy(&region->data[address - region->address], source.data(), source.size());
    return Result::OK;
}

} // namespace xcp

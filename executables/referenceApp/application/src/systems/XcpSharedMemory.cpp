/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "systems/XcpSharedMemory.h"

namespace systems
{
namespace
{
::etl::span<::xcp::XcpMemoryRegion const>
exposedRegions(XcpMemoryConfig const& config, ::xcp::ConfigError const error)
{
    if (error == ::xcp::ConfigError::NONE)
    {
        return config.regions;
    }
    return {};
}
} // namespace

XcpSharedMemory::XcpSharedMemory()
: _defaultLock()
, _demoData()
, _demoRegions{
      {{0x00010000U,
        ::etl::span<uint32_t, 1>(&_demoData.counter, 1U).reinterpret_as<uint8_t>(),
        false},
       {0x00020000U, ::etl::span<uint8_t>(_demoData.calib.data(), _demoData.calib.size()), true}}}
, _config{{_demoRegions.data(), _demoRegions.size()}, nullptr, &_demoData.counter, 10U}
, _error(check(_config))
, _lock(_defaultLock)
, _memoryMap(exposedRegions(_config, _error), &_lock)
{}

XcpSharedMemory::XcpSharedMemory(XcpMemoryConfig const& config)
: _defaultLock()
, _demoData()
, _demoRegions{}
, _config(config)
, _error(check(_config))
, _lock((config.lock != nullptr) ? *config.lock : static_cast<::xcp::IXcpMemoryLock&>(_defaultLock))
, _memoryMap(exposedRegions(_config, _error), &_lock)
{}

::xcp::XcpMemoryMap& XcpSharedMemory::memoryMap() { return _memoryMap; }

void XcpSharedMemory::incrementCounter()
{
    if ((_error != ::xcp::ConfigError::NONE) || (_config.counter == nullptr))
    {
        return;
    }
    _lock.lock();
    ++(*_config.counter);
    _lock.unlock();
}

bool XcpSharedMemory::isValid() const { return _error == ::xcp::ConfigError::NONE; }

::xcp::ConfigError XcpSharedMemory::error() const { return _error; }

bool XcpSharedMemory::hasCounter() const { return isValid() && (_config.counter != nullptr); }

uint32_t XcpSharedMemory::counterPeriodMs() const { return _config.counterPeriodMs; }

::xcp::ConfigError XcpSharedMemory::check(XcpMemoryConfig const& config)
{
    ::xcp::ConfigError const error = ::xcp::checkRegions(config.regions);
    if ((error == ::xcp::ConfigError::NONE) && (config.counter != nullptr))
    {
        return ::xcp::checkCounterPeriod(config.counterPeriodMs);
    }
    return error;
}
} // namespace systems

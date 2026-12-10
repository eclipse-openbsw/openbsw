/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "systems/XcpSystem.h"

#include <xcp/XcpConfigCheck.h>
#include <xcp/XcpLogger.h>

namespace systems
{
XcpSystem::XcpSystem(
    ::async::ContextType const context,
    ::can::ICanSystem& canSystem,
    XcpSharedMemory& memory,
    XcpCanConfig const& config)
: _context(context)
, _timeout()
, _canSystem(canSystem)
, _memory(memory)
, _config(config)
, _transport()
, _slave()
{
    setTransitionContext(context);
}

void XcpSystem::init() { transitionDone(); }

bool XcpSystem::canStart() const
{
    return _memory.isValid()
           && (::xcp::checkCanIds(_config.commandId, _config.responseId)
               == ::xcp::ConfigError::NONE)
           && (_canSystem.getCanTransceiver(_config.busId) != nullptr);
}

::can::ICanTransceiver* XcpSystem::selectTransceiver() const
{
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
    if (!_memory.isValid())
    {
        ::util::logger::Logger::error(
            ::util::logger::XCP,
            "XCP disabled: invalid memory configuration (%s)",
            ::xcp::toString(_memory.error()));
        return nullptr;
    }
    ::xcp::ConfigError const error = ::xcp::checkCanIds(_config.commandId, _config.responseId);
    if (error != ::xcp::ConfigError::NONE)
    {
        ::util::logger::Logger::error(
            ::util::logger::XCP,
            "XCP on CAN disabled: invalid configuration (%s)",
            ::xcp::toString(error));
        return nullptr;
    }
    ::can::ICanTransceiver* const transceiver = _canSystem.getCanTransceiver(_config.busId);
    if (transceiver == nullptr)
    {
        ::util::logger::Logger::error(
            ::util::logger::XCP,
            "XCP on CAN disabled: CAN transceiver of bus %u is unavailable",
            static_cast<unsigned>(_config.busId));
    }
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)
    return transceiver;
}

// EXAMPLE_START XcpSystem
void XcpSystem::run()
{
    bool active = false;

    ::can::ICanTransceiver* const transceiver = selectTransceiver();
    if (transceiver != nullptr)
    {
        _transport.create(*transceiver, _config.commandId, _config.responseId);
        _slave.create(*_transport, _memory.memoryMap());
        _transport->start(*_slave);
        active = true;
    }

    if (active && _memory.hasCounter())
    {
        ::async::scheduleAtFixedRate(
            _context, *this, _timeout, _memory.counterPeriodMs(), ::async::TimeUnit::MILLISECONDS);
    }
    transitionDone();
}

void XcpSystem::shutdown()
{
    _timeout.cancel();
    if (_transport.has_value())
    {
        _transport->stop();
        _slave.destroy();
        _transport.destroy();
    }
    transitionDone();
}

// EXAMPLE_END XcpSystem

void XcpSystem::execute() { _memory.incrementCounter(); }
} // namespace systems

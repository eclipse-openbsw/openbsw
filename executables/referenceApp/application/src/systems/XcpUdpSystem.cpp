/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "systems/XcpUdpSystem.h"

#include <udp/socket/AbstractDatagramSocket.h>
#include <xcp/XcpConfigCheck.h>
#include <xcp/XcpLogger.h>

namespace systems
{
XcpUdpSystem::XcpUdpSystem(
    ::async::ContextType const context,
    XcpSystem const& xcpCan,
    XcpSharedMemory& memory,
    XcpUdpConfig const& config)
: _context(context)
, _timeout()
, _xcpCan(xcpCan)
, _memory(memory)
, _config(config)
, _udpSocket()
, _udpSocketRef(_udpSocket)
, _udpTransport()
, _udpSlave()
{
    setTransitionContext(context);
}

XcpUdpSystem::XcpUdpSystem(
    ::async::ContextType const context,
    XcpSystem const& xcpCan,
    XcpSharedMemory& memory,
    ::udp::AbstractDatagramSocket& socket,
    XcpUdpConfig const& config)
: _context(context)
, _timeout()
, _xcpCan(xcpCan)
, _memory(memory)
, _config(config)
, _udpSocket()
, _udpSocketRef(socket)
, _udpTransport()
, _udpSlave()
{
    setTransitionContext(context);
}

void XcpUdpSystem::init() { transitionDone(); }

bool XcpUdpSystem::configurationUsable() const
{
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
    if (!_memory.isValid())
    {
        ::util::logger::Logger::error(
            ::util::logger::XCP,
            "XCP disabled: invalid memory configuration (%s)",
            ::xcp::toString(_memory.error()));
        return false;
    }
    ::xcp::ConfigError const error = ::xcp::checkUdpPort(_config.port);
    if (error != ::xcp::ConfigError::NONE)
    {
        ::util::logger::Logger::error(
            ::util::logger::XCP,
            "XCP on UDP disabled: invalid configuration (%s)",
            ::xcp::toString(error));
        return false;
    }
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)
    return true;
}

void XcpUdpSystem::run()
{
    if (configurationUsable())
    {
        _udpTransport.create(_udpSocketRef);
        _udpSlave.create(*_udpTransport, _memory.memoryMap());
        if (_udpTransport->start(*_udpSlave, _config.bindAddress, _config.port))
        {
            if (_memory.hasCounter() && !_xcpCan.canStart())
            {
                ::async::scheduleAtFixedRate(
                    _context,
                    *this,
                    _timeout,
                    _memory.counterPeriodMs(),
                    ::async::TimeUnit::MILLISECONDS);
                _counterScheduled = true;
            }
        }
        else
        {
            // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
            ::util::logger::Logger::error(
                ::util::logger::XCP,
                "XCP on UDP disabled: binding port %u failed",
                static_cast<unsigned>(_config.port));
            // NOLINTEND(cppcoreguidelines-pro-type-vararg)
            _udpSlave.destroy();
            _udpTransport.destroy();
        }
    }
    transitionDone();
}

void XcpUdpSystem::shutdown()
{
    if (_counterScheduled)
    {
        _timeout.cancel();
        _counterScheduled = false;
    }
    if (_udpTransport.has_value())
    {
        _udpTransport->stop();
        _udpSlave.destroy();
        _udpTransport.destroy();
    }
    transitionDone();
}

void XcpUdpSystem::execute() { _memory.incrementCounter(); }
} // namespace systems

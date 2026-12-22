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
#include "systems/XcpSharedMemory.h"
#include "systems/XcpSystem.h"

#include <async/Async.h>
#include <etl/alignment.h>
#include <lifecycle/AsyncLifecycleComponent.h>
#include <lwipSocket/udp/LwipDatagramSocket.h>
#include <xcp/XcpSlave.h>
#include <xcp/udp/XcpOnUdpTransport.h>

#include <cstdint>

namespace udp
{
class AbstractDatagramSocket;
}

namespace systems
{
/**
 * Runs UDP socket setup, teardown and lifecycle transitions in the Ethernet context.
 *
 * The local address and port come from the XcpUdpConfig, which is copied and stays fixed. An
 * invalid UDP configuration, an invalid memory configuration or a failing bind keeps XCP on UDP
 * inactive; the lifecycle transition still completes.
 *
 * The counter belongs to the CAN component whenever XCP on CAN can start (XcpSystem::canStart());
 * otherwise this component runs it, but only if the UDP transport started.
 */
class XcpUdpSystem
: public ::lifecycle::AsyncLifecycleComponent
, private ::async::RunnableType
{
public:
    /** \param xcpCan the CAN component of the same XCP instance; must outlive this component */
    XcpUdpSystem(
        ::async::ContextType context,
        XcpSystem const& xcpCan,
        XcpSharedMemory& memory,
        XcpUdpConfig const& config = XcpUdpConfig());
    XcpUdpSystem(
        ::async::ContextType context,
        XcpSystem const& xcpCan,
        XcpSharedMemory& memory,
        ::udp::AbstractDatagramSocket& socket,
        XcpUdpConfig const& config);

    void init() override;
    void run() override;
    void shutdown() override;

private:
    void execute() override;
    bool configurationUsable() const;

    ::async::ContextType const _context;
    ::async::TimeoutType _timeout;
    XcpSystem const& _xcpCan;
    XcpSharedMemory& _memory;
    XcpUdpConfig const _config;
    ::udp::LwipDatagramSocket _udpSocket;
    ::udp::AbstractDatagramSocket& _udpSocketRef;
    ::etl::typed_storage<::xcp::XcpOnUdpTransport> _udpTransport;
    ::etl::typed_storage<::xcp::XcpSlave> _udpSlave;
    bool _counterScheduled{false};
};
} // namespace systems

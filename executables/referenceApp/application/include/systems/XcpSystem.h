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

#include <async/Async.h>
#include <etl/alignment.h>
#include <lifecycle/AsyncLifecycleComponent.h>
#include <systems/ICanSystem.h>
#include <xcp/XcpSlave.h>
#include <xcp/can/XcpOnCanTransport.h>

#include <cstdint>

namespace systems
{
/**
 * Runs CAN listener registration, removal and lifecycle transitions in the CAN context.
 *
 * The CAN bus and identifiers come from the XcpCanConfig, which is copied and stays fixed. An
 * invalid CAN configuration, an invalid memory configuration or a missing transceiver keeps XCP on
 * CAN inactive; the lifecycle transition still completes.
 */
class XcpSystem
: public ::lifecycle::AsyncLifecycleComponent
, private ::async::RunnableType
{
public:
    XcpSystem(
        ::async::ContextType context,
        ::can::ICanSystem& canSystem,
        XcpSharedMemory& memory,
        XcpCanConfig const& config = XcpCanConfig());

    void init() override;
    void run() override;
    void shutdown() override;

    /**
     * \return true if run() starts XCP on CAN: the memory and CAN settings are valid and the
     * transceiver of the configured bus is available. Only reads settings that never change, so it
     * may be called from another context; XcpUdpSystem uses it to decide who owns the counter.
     */
    bool canStart() const;

private:
    void execute() override;
    /** \return the transceiver to use, or null (after logging the reason) if CAN stays inactive */
    ::can::ICanTransceiver* selectTransceiver() const;
    ::async::ContextType const _context;
    ::async::TimeoutType _timeout;
    ::can::ICanSystem& _canSystem;
    XcpSharedMemory& _memory;
    XcpCanConfig const _config;
    ::etl::typed_storage<::xcp::XcpOnCanTransport> _transport;
    ::etl::typed_storage<::xcp::XcpSlave> _slave;
};
} // namespace systems

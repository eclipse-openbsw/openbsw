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

#include <cstdint>

namespace xcp
{
/**
 * Receives XCP packets (CTOs) that a transport layer has extracted from its frames.
 */
class IXcpPacketHandler
{
public:
    IXcpPacketHandler(IXcpPacketHandler const&)            = delete;
    IXcpPacketHandler& operator=(IXcpPacketHandler const&) = delete;

    /**
     * Called for every received XCP packet. \p packet starts with the PID / command code and
     * excludes any transport layer header or tail. The span is only valid during the call.
     */
    virtual void packetReceived(::etl::span<uint8_t const> packet) = 0;

protected:
    IXcpPacketHandler()  = default;
    ~IXcpPacketHandler() = default;
};

} // namespace xcp

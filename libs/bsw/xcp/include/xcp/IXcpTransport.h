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
 * Bus specific XCP transport layer as seen by the XCP protocol layer.
 */
class IXcpTransport
{
public:
    IXcpTransport(IXcpTransport const&)            = delete;
    IXcpTransport& operator=(IXcpTransport const&) = delete;

    /**
     * Sends a single XCP packet (starting with the PID) to the connected master.
     * \return true if the packet was handed over to the bus.
     *
     * A false return only reports response delivery failure. Memory writes and
     * session state are applied by XcpSlave before this method is called and are
     * not rolled back when sending fails. Integrators must treat a lost positive
     * response as an uncertain retry: the master may retry the command, but it
     * must not assume that a memory write was prevented.
     *
     * A failed DOWNLOAD or SHORT_DOWNLOAD already advances the memory transfer address (MTA)
     * before this method is called; see XcpSlave's class documentation for how a master must
     * restore it before retrying. An implementation should log its own reason for the failure;
     * XcpSlave does not log a generic failure on top of it.
     */
    virtual bool sendPacket(::etl::span<uint8_t const> packet) = 0;

    /** Maximum length of a command transfer object (CTO) on this transport. */
    virtual uint8_t getMaxCto() const = 0;

    /** Maximum length of a data transfer object (DTO) on this transport. */
    virtual uint16_t getMaxDto() const = 0;

protected:
    IXcpTransport()  = default;
    ~IXcpTransport() = default;
};

} // namespace xcp

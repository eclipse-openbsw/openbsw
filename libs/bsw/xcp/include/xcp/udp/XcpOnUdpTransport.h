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

#include "xcp/IXcpTransport.h"
#include "xcp/XcpConstants.h"

#include <etl/span.h>
#include <ip/IPAddress.h>
#include <udp/IDataListener.h>

#include <cstdint>

namespace udp
{
class AbstractDatagramSocket;
} // namespace udp

namespace xcp
{
class IXcpPacketHandler;

/**
 * XCP on Ethernet transport layer using UDP/IP.
 *
 * Each XCP packet is preceded by a 4 byte header holding LEN and CTR (both little endian).
 * A datagram may contain several packets, which are forwarded in order until the first
 * malformed one; the remainder of that datagram is dropped. Responses are sent to the sender
 * of the last datagram whose first packet was well formed. Datagrams that are oversized or
 * whose first packet is malformed never change the destination.
 */
class XcpOnUdpTransport final
: public ::udp::IDataListener
, public IXcpTransport
{
public:
    /** Length of the LEN/CTR header in front of every packet. */
    static constexpr size_t HEADER_LENGTH = 4U;
    /** Largest command or response packet. */
    static constexpr uint8_t MAX_CTO_UDP  = static_cast<uint8_t>(MAX_CTO);
    /** Largest data packet. */
    static constexpr uint16_t MAX_DTO_UDP = MAX_CTO;
    /** Size of the receive and send buffers: one packet with header. */
    static constexpr size_t BUFFER_SIZE   = HEADER_LENGTH + MAX_CTO;

    /** \param socket used for receiving and sending; must outlive the transport */
    explicit XcpOnUdpTransport(::udp::AbstractDatagramSocket& socket);

    /**
     * Binds the socket to \p localAddress and \p port and forwards received packets to
     * \p handler.
     * \return true if the socket was bound successfully; on failure the socket is closed and the
     * data listener is detached again, so start() may be retried
     */
    bool start(IXcpPacketHandler& handler, ::ip::IPAddress const& localAddress, uint16_t port);
    /** Closes the socket and forgets the master. */
    void stop();

    /** Splits a datagram into packets and forwards them to the handler. */
    void dataReceived(
        ::udp::AbstractDatagramSocket& socket,
        ::ip::IPAddress sourceAddress,
        uint16_t sourcePort,
        ::ip::IPAddress destinationAddress,
        uint16_t length) override;

    bool sendPacket(::etl::span<uint8_t const> packet) override;
    uint8_t getMaxCto() const override;
    uint16_t getMaxDto() const override;

private:
    ::udp::AbstractDatagramSocket& _socket;
    IXcpPacketHandler* _handler;
    ::ip::IPAddress _masterAddress;
    uint16_t _masterPort;
    bool _hasMaster;
    uint16_t _txCounter;
    uint8_t _rxBuffer[BUFFER_SIZE];
    uint8_t _txBuffer[BUFFER_SIZE];
};

} // namespace xcp

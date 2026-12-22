/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "xcp/udp/XcpOnUdpTransport.h"

#include "xcp/IXcpPacketHandler.h"
#include "xcp/XcpConstants.h"
#include "xcp/XcpLogger.h"

#include <etl/span.h>
#include <ip/IPAddress.h>
#include <udp/DatagramPacket.h>
#include <udp/socket/AbstractDatagramSocket.h>
#include <util/logger/Logger.h>

#include <cstdint>
#include <cstring>

namespace xcp
{
namespace
{
// Masks and shifts to decompose a 16 bit little endian value into individual bytes.
constexpr uint32_t LOW_BYTE_MASK = 0xFFU;
constexpr uint32_t BYTE_SHIFT    = 8U;
} // namespace

XcpOnUdpTransport::XcpOnUdpTransport(::udp::AbstractDatagramSocket& socket)
: _socket(socket)
, _handler(nullptr)
, _masterAddress()
, _masterPort(0U)
, _hasMaster(false)
, _txCounter(0U)
, _rxBuffer()
, _txBuffer()
{}

bool XcpOnUdpTransport::start(
    IXcpPacketHandler& handler, ::ip::IPAddress const& localAddress, uint16_t const port)
{
    _handler   = &handler;
    _hasMaster = false;
    _txCounter = 0U;
    _socket.setDataListener(this);
    if (_socket.bind(&localAddress, port)
        != ::udp::AbstractDatagramSocket::ErrorCode::UDP_SOCKET_OK)
    {
        // A failed bind may leave a partially set up socket behind.
        _socket.close();
        _socket.setDataListener(nullptr);
        _handler = nullptr;
        return false;
    }
    return true;
}

void XcpOnUdpTransport::stop()
{
    _socket.close();
    _socket.setDataListener(nullptr);
    _handler   = nullptr;
    _hasMaster = false;
}

void XcpOnUdpTransport::dataReceived(
    ::udp::AbstractDatagramSocket& /* socket */,
    ::ip::IPAddress const sourceAddress,
    uint16_t const sourcePort,
    ::ip::IPAddress /* destinationAddress */,
    uint16_t const length)
{
    if (length > sizeof(_rxBuffer))
    {
        (void)_socket.read(nullptr, length);
        // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
        ::util::logger::Logger::warn(
            ::util::logger::XCP,
            "UDP datagram dropped: %u bytes exceed the buffer",
            static_cast<unsigned int>(length));
        // NOLINTEND(cppcoreguidelines-pro-type-vararg)
        return;
    }

    size_t const received = _socket.read(&_rxBuffer[0U], length);
    if ((_handler == nullptr) || (received == 0U))
    {
        return;
    }

    // A span avoids raw array/pointer indexing (the cppcoreguidelines bounds-safety checks only
    // target C arrays and pointers); offset is always checked against received/HEADER_LENGTH
    // below.
    ::etl::span<uint8_t const> const datagram(&_rxBuffer[0U], received);

    // The sender becomes the master only once the datagram's first packet is well formed, so
    // a malformed datagram never changes the reply destination.
    bool senderAccepted = false;
    size_t offset       = 0U;
    while (offset < received)
    {
        if ((received - offset) < HEADER_LENGTH)
        {
            // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
            ::util::logger::Logger::warn(
                ::util::logger::XCP, "UDP packet dropped: incomplete header");
            // NOLINTEND(cppcoreguidelines-pro-type-vararg)
            return;
        }
        size_t const packetLength = static_cast<size_t>(datagram[offset])
                                    | (static_cast<size_t>(datagram[offset + 1U]) << 8U);
        offset += HEADER_LENGTH;
        if ((packetLength == 0U) || (packetLength > (received - offset)))
        {
            // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
            ::util::logger::Logger::warn(
                ::util::logger::XCP,
                "UDP packet dropped: invalid length %u",
                static_cast<unsigned int>(packetLength));
            // NOLINTEND(cppcoreguidelines-pro-type-vararg)
            return;
        }
        if (!senderAccepted)
        {
            _masterAddress = sourceAddress;
            _masterPort    = sourcePort;
            _hasMaster     = true;
            senderAccepted = true;
        }
        _handler->packetReceived(datagram.subspan(offset, packetLength));
        offset += packetLength;
    }
}

bool XcpOnUdpTransport::sendPacket(::etl::span<uint8_t const> const packet)
{
    if (!_hasMaster)
    {
        // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
        ::util::logger::Logger::warn(::util::logger::XCP, "UDP send rejected: no master yet");
        // NOLINTEND(cppcoreguidelines-pro-type-vararg)
        return false;
    }
    if (packet.empty() || (packet.size() > MAX_CTO))
    {
        // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
        ::util::logger::Logger::warn(
            ::util::logger::XCP, "UDP send rejected: invalid packet length");
        // NOLINTEND(cppcoreguidelines-pro-type-vararg)
        return false;
    }

    _txBuffer[0U] = static_cast<uint8_t>(packet.size() & LOW_BYTE_MASK);
    _txBuffer[1U] = static_cast<uint8_t>(packet.size() >> BYTE_SHIFT);
    _txBuffer[2U] = static_cast<uint8_t>(_txCounter & LOW_BYTE_MASK);
    _txBuffer[3U] = static_cast<uint8_t>(_txCounter >> BYTE_SHIFT);
    (void)::std::memcpy(&_txBuffer[HEADER_LENGTH], packet.data(), packet.size());
    ++_txCounter;

    ::udp::DatagramPacket const datagram(
        &_txBuffer[0U],
        static_cast<uint16_t>(HEADER_LENGTH + packet.size()),
        _masterAddress,
        _masterPort);
    auto const result = _socket.send(datagram);
    if (result != ::udp::AbstractDatagramSocket::ErrorCode::UDP_SOCKET_OK)
    {
        // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
        ::util::logger::Logger::warn(
            ::util::logger::XCP, "UDP send failed: error %u", static_cast<unsigned int>(result));
        // NOLINTEND(cppcoreguidelines-pro-type-vararg)
        return false;
    }
    return true;
}

uint8_t XcpOnUdpTransport::getMaxCto() const { return MAX_CTO_UDP; }

uint16_t XcpOnUdpTransport::getMaxDto() const { return MAX_DTO_UDP; }

} // namespace xcp

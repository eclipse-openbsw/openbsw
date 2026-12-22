/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "xcp/can/XcpOnCanTransport.h"

#include "xcp/IXcpPacketHandler.h"
#include "xcp/XcpLogger.h"

#include <can/canframes/CANFrame.h>
#include <can/filter/IFilter.h>
#include <can/transceiver/ICanTransceiver.h>
#include <etl/span.h>
#include <util/logger/Logger.h>

#include <array>
#include <cstdint>
#include <cstring>

namespace xcp
{

XcpOnCanTransport::XcpOnCanTransport(
    ::can::ICanTransceiver& transceiver, uint16_t const rxId, uint16_t const txId)
: _transceiver(transceiver), _handler(nullptr), _rxId(rxId), _txId(txId)
{
    _filter.add(_rxId);
}

void XcpOnCanTransport::start(IXcpPacketHandler& handler)
{
    _handler = &handler;
    _transceiver.addCANFrameListener(*this);
}

void XcpOnCanTransport::stop()
{
    _transceiver.removeCANFrameListener(*this);
    _handler = nullptr;
}

void XcpOnCanTransport::frameReceived(::can::CANFrame const& canFrame)
{
    if ((_handler == nullptr) || (canFrame.getId() != _rxId))
    {
        return;
    }
    _handler->packetReceived(
        ::etl::span<uint8_t const>(canFrame.getPayload(), canFrame.getPayloadLength()));
}

::can::IFilter& XcpOnCanTransport::getFilter() { return _filter; }

bool XcpOnCanTransport::sendPacket(::etl::span<uint8_t const> const packet)
{
    if (packet.empty() || (packet.size() > MAX_CTO))
    {
        // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
        ::util::logger::Logger::warn(
            ::util::logger::XCP, "CAN send rejected: invalid packet length");
        // NOLINTEND(cppcoreguidelines-pro-type-vararg)
        return false;
    }

    ::std::array<uint8_t, MAX_CTO> payload{};
    (void)::std::memset(payload.data(), PADDING, payload.size());
    (void)::std::memcpy(payload.data(), packet.data(), packet.size());
    ::can::CANFrame const frame(_txId, payload.data(), MAX_CTO);
    auto const result = _transceiver.write(frame);
    if (result != ::can::ICanTransceiver::ErrorCode::CAN_ERR_OK)
    {
        // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
        ::util::logger::Logger::warn(
            ::util::logger::XCP, "CAN send failed: error %u", static_cast<unsigned int>(result));
        // NOLINTEND(cppcoreguidelines-pro-type-vararg)
        return false;
    }
    return true;
}

uint8_t XcpOnCanTransport::getMaxCto() const { return MAX_CTO; }

uint16_t XcpOnCanTransport::getMaxDto() const { return MAX_DTO; }

} // namespace xcp

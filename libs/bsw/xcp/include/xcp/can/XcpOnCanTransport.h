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

#include <can/filter/BitFieldFilter.h>
#include <can/framemgmt/ICANFrameListener.h>
#include <etl/span.h>

#include <cstdint>

namespace can
{
class ICanTransceiver;
} // namespace can

namespace xcp
{
class IXcpPacketHandler;

/**
 * XCP on CAN transport layer (classic CAN, 11 bit identifiers).
 *
 * Every CAN frame carries exactly one XCP packet without additional header. Frames sent by the
 * slave are padded to 8 bytes.
 */
class XcpOnCanTransport final
: public ::can::ICANFrameListener
, public IXcpTransport
{
public:
    /** Largest command or response packet: one classic CAN frame. */
    static constexpr uint8_t MAX_CTO  = 8U;
    /** Largest data packet: one classic CAN frame. */
    static constexpr uint16_t MAX_DTO = 8U;
    /** Value of the unused bytes of a frame sent by the slave. */
    static constexpr uint8_t PADDING  = 0x00U;

    /**
     * \param transceiver CAN transceiver used for commands and responses
     * \param rxId CAN identifier of master to slave packets (CMD)
     * \param txId CAN identifier of slave to master packets (RES/ERR)
     * \pre rxId and txId are 11 bit identifiers
     */
    XcpOnCanTransport(::can::ICanTransceiver& transceiver, uint16_t rxId, uint16_t txId);

    /** Registers as frame listener at the transceiver and forwards packets to \p handler. */
    void start(IXcpPacketHandler& handler);
    /** Removes the frame listener again. */
    void stop();

    /** Forwards the payload of a frame with identifier rxId to the handler. */
    void frameReceived(::can::CANFrame const& canFrame) override;
    /** Accepts only the identifier rxId. */
    ::can::IFilter& getFilter() override;

    bool sendPacket(::etl::span<uint8_t const> packet) override;
    uint8_t getMaxCto() const override;
    uint16_t getMaxDto() const override;

private:
    ::can::ICanTransceiver& _transceiver;
    ::can::BitFieldFilter _filter;
    IXcpPacketHandler* _handler;
    uint16_t const _rxId;
    uint16_t const _txId;
};

} // namespace xcp

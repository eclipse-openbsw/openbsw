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

#include "xcp/TestLogger.h"
#include "xcp/XcpMock.h"

#include <can/canframes/CANFrame.h>
#include <can/transceiver/ICanTransceiverMock.h>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <vector>

namespace
{
using ::can::CANFrame;
using ::can::ICanTransceiver;
using ::testing::_;
using ::testing::ElementsAre;
using ::testing::Invoke;
using ::testing::Ref;
using ::testing::Return;
using ::xcp::XcpOnCanTransport;

constexpr uint16_t RX_ID = 0x550U;
constexpr uint16_t TX_ID = 0x551U;

class XcpOnCanTransportTest : public ::testing::Test
{
protected:
    ::xcp::TestLogger _logger;
    ::testing::StrictMock<::can::ICanTransceiverMock> _transceiver;
    ::testing::StrictMock<::xcp::XcpPacketHandlerMock> _handler;
    XcpOnCanTransport _transport{_transceiver, RX_ID, TX_ID};
};

TEST_F(XcpOnCanTransportTest, reportsClassicCanLimits)
{
    EXPECT_EQ(8U, _transport.getMaxCto());
    EXPECT_EQ(8U, _transport.getMaxDto());
}

TEST_F(XcpOnCanTransportTest, filterAcceptsOnlyCommandId)
{
    EXPECT_TRUE(_transport.getFilter().match(RX_ID));
    EXPECT_FALSE(_transport.getFilter().match(TX_ID));
    EXPECT_FALSE(_transport.getFilter().match(0x123U));
}

TEST_F(XcpOnCanTransportTest, startAndStopRegisterListener)
{
    EXPECT_CALL(_transceiver, addCANFrameListener(Ref(_transport)));
    _transport.start(_handler);
    EXPECT_CALL(_transceiver, removeCANFrameListener(Ref(_transport)));
    _transport.stop();
}

TEST_F(XcpOnCanTransportTest, framesAreIgnoredBeforeStart)
{
    std::array<uint8_t, 2> const payload{{0xFFU, 0x00U}};
    _transport.frameReceived(CANFrame(RX_ID, payload.data(), 2U));
}

TEST_F(XcpOnCanTransportTest, commandFrameIsForwardedToHandler)
{
    EXPECT_CALL(_transceiver, addCANFrameListener(_));
    _transport.start(_handler);

    std::vector<uint8_t> received;
    EXPECT_CALL(_handler, packetReceived(_))
        .WillOnce(Invoke([&received](::etl::span<uint8_t const> packet)
                         { received.assign(packet.begin(), packet.end()); }));

    std::array<uint8_t, 8> const payload{{0xFFU, 0x00U, 0U, 0U, 0U, 0U, 0U, 0U}};
    _transport.frameReceived(CANFrame(RX_ID, payload.data(), 8U));
    EXPECT_THAT(received, ElementsAre(0xFFU, 0x00U, 0U, 0U, 0U, 0U, 0U, 0U));

    // frames with other ids are dropped even if the transceiver delivers them
    _transport.frameReceived(CANFrame(0x123U, payload.data(), 8U));

    EXPECT_CALL(_transceiver, removeCANFrameListener(_));
    _transport.stop();
    _transport.frameReceived(CANFrame(RX_ID, payload.data(), 8U));
}

TEST_F(XcpOnCanTransportTest, sendPacketPadsFrameToEightBytes)
{
    CANFrame sent;
    EXPECT_CALL(_transceiver, write(_))
        .WillOnce(Invoke(
            [&sent](CANFrame const& frame)
            {
                sent = frame;
                return ICanTransceiver::ErrorCode::CAN_ERR_OK;
            }));

    std::array<uint8_t, 2> const packet{{0xFEU, 0x20U}};
    EXPECT_TRUE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));
    EXPECT_EQ(TX_ID, sent.getId());
    ASSERT_EQ(8U, sent.getPayloadLength());
    EXPECT_THAT(
        std::vector<uint8_t>(sent.getPayload(), sent.getPayload() + 8U),
        ElementsAre(0xFEU, 0x20U, 0U, 0U, 0U, 0U, 0U, 0U));
    EXPECT_TRUE(_logger.entries.empty());
}

TEST_F(XcpOnCanTransportTest, sendPacketReportsTransceiverFailure)
{
    EXPECT_CALL(_transceiver, write(_))
        .WillOnce(Return(ICanTransceiver::ErrorCode::CAN_ERR_TX_HW_QUEUE_FULL));
    std::array<uint8_t, 1> const packet{{0xFFU}};
    EXPECT_FALSE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));
    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_WARN, _logger.entries[0U].level);
    EXPECT_EQ(
        "CAN send failed: error "
            + std::to_string(
                static_cast<unsigned int>(ICanTransceiver::ErrorCode::CAN_ERR_TX_HW_QUEUE_FULL)),
        _logger.entries[0U].message);
}

TEST_F(XcpOnCanTransportTest, sendPacketRejectsInvalidLength)
{
    std::array<uint8_t, 9> const tooLong{};
    EXPECT_FALSE(_transport.sendPacket(::etl::span<uint8_t const>(tooLong.data(), tooLong.size())));
    EXPECT_FALSE(_transport.sendPacket({}));
    ASSERT_EQ(2U, _logger.entries.size());
    for (auto const& entry : _logger.entries)
    {
        EXPECT_EQ(::util::logger::LEVEL_WARN, entry.level);
        EXPECT_EQ("CAN send rejected: invalid packet length", entry.message);
    }
}

} // namespace

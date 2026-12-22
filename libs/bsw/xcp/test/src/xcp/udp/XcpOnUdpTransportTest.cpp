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

#include "xcp/TestLogger.h"
#include "xcp/XcpMock.h"

#include <udp/socket/AbstractDatagramSocketMock.h>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <vector>

namespace
{
using ::testing::_;
using ::testing::ElementsAre;
using ::testing::Eq;
using ::testing::Invoke;
using ::testing::IsNull;
using ::testing::Pointee;
using ::testing::Return;
using ::udp::AbstractDatagramSocket;
using ::udp::DatagramPacket;
using ::xcp::XcpOnUdpTransport;

using Bytes = std::vector<uint8_t>;

constexpr uint16_t XCP_PORT    = 5555U;
constexpr uint16_t MASTER_PORT = 40000U;

class XcpOnUdpTransportTest : public ::testing::Test
{
protected:
    void start()
    {
        EXPECT_CALL(_socket, bind(Pointee(Eq(_localAddress)), XCP_PORT))
            .WillOnce(Return(AbstractDatagramSocket::ErrorCode::UDP_SOCKET_OK));
        ASSERT_TRUE(_transport.start(_handler, _localAddress, XCP_PORT));
    }

    void receive(Bytes const& datagram) { receiveFrom(_masterAddress, MASTER_PORT, datagram); }

    void receiveFrom(::ip::IPAddress const& address, uint16_t const port, Bytes const& datagram)
    {
        EXPECT_CALL(_socket, read(_, datagram.size()))
            .WillOnce(Invoke(
                [datagram](uint8_t* buffer, size_t n)
                {
                    (void)std::memcpy(buffer, datagram.data(), n);
                    return n;
                }));
        _transport.dataReceived(
            _socket, address, port, _localAddress, static_cast<uint16_t>(datagram.size()));
    }

    void expectReplyTo(::ip::IPAddress const& address, uint16_t const port)
    {
        EXPECT_CALL(_socket, send(::testing::A<DatagramPacket const&>()))
            .WillOnce(Invoke(
                [address, port](DatagramPacket const& datagram)
                {
                    EXPECT_EQ(address, datagram.getAddress());
                    EXPECT_EQ(port, datagram.getPort());
                    return AbstractDatagramSocket::ErrorCode::UDP_SOCKET_OK;
                }));
        std::array<uint8_t, 1> const packet{{0xFFU}};
        EXPECT_TRUE(
            _transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));
    }

    void expectPackets(std::vector<Bytes>& packets)
    {
        EXPECT_CALL(_handler, packetReceived(_))
            .WillRepeatedly(Invoke([&packets](::etl::span<uint8_t const> packet)
                                   { packets.emplace_back(packet.begin(), packet.end()); }));
    }

    ::xcp::TestLogger _logger;
    ::ip::IPAddress const _localAddress  = ::ip::make_ip4(192U, 168U, 0U, 201U);
    ::ip::IPAddress const _masterAddress = ::ip::make_ip4(192U, 168U, 0U, 10U);
    ::testing::StrictMock<::udp::AbstractDatagramSocketMock> _socket;
    ::testing::StrictMock<::xcp::XcpPacketHandlerMock> _handler;
    XcpOnUdpTransport _transport{_socket};
};

TEST_F(XcpOnUdpTransportTest, startBindsSocketAndRegistersListener)
{
    start();
    EXPECT_EQ(&_transport, _socket.getDataListener());
    EXPECT_EQ(255U, _transport.getMaxCto());
    EXPECT_EQ(255U, _transport.getMaxDto());
}

TEST_F(XcpOnUdpTransportTest, startReportsBindFailureAndClosesSocket)
{
    ::testing::InSequence const sequence;
    EXPECT_CALL(_socket, bind(_, _))
        .WillOnce(Return(AbstractDatagramSocket::ErrorCode::UDP_SOCKET_NOT_OK));
    EXPECT_CALL(_socket, close());
    EXPECT_FALSE(_transport.start(_handler, _localAddress, XCP_PORT));
}

TEST_F(XcpOnUdpTransportTest, failedStartDetachesListenerAndAllowsRetry)
{
    EXPECT_CALL(_socket, bind(_, _))
        .WillOnce(Return(AbstractDatagramSocket::ErrorCode::UDP_SOCKET_NOT_OK));
    EXPECT_CALL(_socket, close());
    EXPECT_FALSE(_transport.start(_handler, _localAddress, XCP_PORT));
    EXPECT_THAT(_socket.getDataListener(), IsNull());

    start();
    EXPECT_EQ(&_transport, _socket.getDataListener());
    EXPECT_CALL(_socket, close());
    _transport.stop();
    EXPECT_THAT(_socket.getDataListener(), IsNull());
}

TEST_F(XcpOnUdpTransportTest, stopClosesSocket)
{
    start();
    EXPECT_CALL(_socket, close());
    _transport.stop();
    EXPECT_THAT(_socket.getDataListener(), IsNull());
}

TEST_F(XcpOnUdpTransportTest, datagramAfterStopIsDrainedButIgnored)
{
    start();
    EXPECT_CALL(_socket, close());
    _transport.stop();

    receive({0x02U, 0x00U, 0x00U, 0x00U, 0xFFU, 0x00U});

    std::array<uint8_t, 1> const packet{{0xFFU}};
    EXPECT_FALSE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));
}

TEST_F(XcpOnUdpTransportTest, singlePacketIsForwarded)
{
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x02U, 0x00U, 0x07U, 0x00U, 0xFFU, 0x00U});
    ASSERT_EQ(1U, packets.size());
    EXPECT_THAT(packets[0U], ElementsAre(0xFFU, 0x00U));
}

TEST_F(XcpOnUdpTransportTest, concatenatedPacketsAreForwardedInOrder)
{
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU, 0x02U, 0x00U, 0x01U, 0x00U, 0xF5U, 0x04U});
    ASSERT_EQ(2U, packets.size());
    EXPECT_THAT(packets[0U], ElementsAre(0xFDU));
    EXPECT_THAT(packets[1U], ElementsAre(0xF5U, 0x04U));
}

TEST_F(XcpOnUdpTransportTest, truncatedPacketIsDropped)
{
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU, 0x05U, 0x00U, 0x01U, 0x00U, 0xF5U});
    receive({0x00U, 0x00U, 0x00U, 0x00U});
    receive({0x01U, 0x00U});
    ASSERT_EQ(1U, packets.size());
    EXPECT_THAT(packets[0U], ElementsAre(0xFDU));

    ASSERT_EQ(3U, _logger.entries.size());
    for (auto const& entry : _logger.entries)
    {
        EXPECT_EQ(::util::logger::LEVEL_WARN, entry.level);
    }
    EXPECT_EQ("UDP packet dropped: invalid length 5", _logger.entries[0U].message);
    EXPECT_EQ("UDP packet dropped: invalid length 0", _logger.entries[1U].message);
    EXPECT_EQ("UDP packet dropped: incomplete header", _logger.entries[2U].message);
}

TEST_F(XcpOnUdpTransportTest, malformedDatagramFromNewSenderKeepsReplyDestination)
{
    ::ip::IPAddress const otherAddress = ::ip::make_ip4(192U, 168U, 0U, 99U);
    constexpr uint16_t OTHER_PORT      = 41000U;
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU});

    receiveFrom(otherAddress, OTHER_PORT, {0x00U, 0x00U, 0x00U, 0x00U});
    receiveFrom(otherAddress, OTHER_PORT, {0x01U, 0x00U});
    receiveFrom(otherAddress, OTHER_PORT, {0x05U, 0x00U, 0x00U, 0x00U, 0xFDU});
    EXPECT_EQ(1U, packets.size());
    expectReplyTo(_masterAddress, MASTER_PORT);
}

TEST_F(XcpOnUdpTransportTest, malformedFirstSenderIsNotAccepted)
{
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x00U, 0x00U, 0x00U, 0x00U});
    EXPECT_TRUE(packets.empty());

    std::array<uint8_t, 1> const packet{{0xFFU}};
    EXPECT_FALSE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));
}

TEST_F(XcpOnUdpTransportTest, validDatagramFromNewSenderChangesReplyDestination)
{
    ::ip::IPAddress const otherAddress = ::ip::make_ip4(192U, 168U, 0U, 99U);
    constexpr uint16_t OTHER_PORT      = 41000U;
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU});
    receiveFrom(otherAddress, OTHER_PORT, {0x01U, 0x00U, 0x00U, 0x00U, 0xFDU});
    EXPECT_EQ(2U, packets.size());
    expectReplyTo(otherAddress, OTHER_PORT);
}

TEST_F(XcpOnUdpTransportTest, validPrefixBeforeMalformedTailAcceptsSender)
{
    ::ip::IPAddress const otherAddress = ::ip::make_ip4(192U, 168U, 0U, 99U);
    constexpr uint16_t OTHER_PORT      = 41000U;
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU});

    receiveFrom(
        otherAddress, OTHER_PORT, {0x01U, 0x00U, 0x00U, 0x00U, 0xF5U, 0x05U, 0x00U, 0x01U, 0x00U});
    ASSERT_EQ(2U, packets.size());
    EXPECT_THAT(packets[1U], ElementsAre(0xF5U));
    expectReplyTo(otherAddress, OTHER_PORT);
}

TEST_F(XcpOnUdpTransportTest, oversizedDatagramIsSkipped)
{
    start();
    uint16_t const length = static_cast<uint16_t>(XcpOnUdpTransport::BUFFER_SIZE + 1U);
    EXPECT_CALL(_socket, read(IsNull(), length)).WillOnce(Return(length));
    _transport.dataReceived(_socket, _masterAddress, MASTER_PORT, _localAddress, length);
    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_WARN, _logger.entries[0U].level);
    EXPECT_EQ("UDP datagram dropped: 260 bytes exceed the buffer", _logger.entries[0U].message);
}

TEST_F(XcpOnUdpTransportTest, sendPacketWithoutMasterFails)
{
    start();
    std::array<uint8_t, 1> const packet{{0xFFU}};
    EXPECT_FALSE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));
    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_WARN, _logger.entries[0U].level);
    EXPECT_EQ("UDP send rejected: no master yet", _logger.entries[0U].message);
}

TEST_F(XcpOnUdpTransportTest, sendPacketAddsHeaderAndRepliesToMaster)
{
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU});

    std::vector<Bytes> datagrams;
    EXPECT_CALL(_socket, send(::testing::A<DatagramPacket const&>()))
        .Times(2)
        .WillRepeatedly(Invoke(
            [this, &datagrams](DatagramPacket const& datagram)
            {
                EXPECT_EQ(_masterAddress, datagram.getAddress());
                EXPECT_EQ(MASTER_PORT, datagram.getPort());
                datagrams.emplace_back(
                    datagram.getData(), datagram.getData() + datagram.getLength());
                return AbstractDatagramSocket::ErrorCode::UDP_SOCKET_OK;
            }));

    std::array<uint8_t, 2> const packet{{0xFEU, 0x20U}};
    EXPECT_TRUE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));
    EXPECT_TRUE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), 1U)));

    ASSERT_EQ(2U, datagrams.size());
    EXPECT_THAT(datagrams[0U], ElementsAre(0x02U, 0x00U, 0x00U, 0x00U, 0xFEU, 0x20U));
    EXPECT_THAT(datagrams[1U], ElementsAre(0x01U, 0x00U, 0x01U, 0x00U, 0xFEU));
    EXPECT_TRUE(_logger.entries.empty());
}

TEST_F(XcpOnUdpTransportTest, sendPacketReportsSocketFailure)
{
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU});

    EXPECT_CALL(_socket, send(::testing::A<DatagramPacket const&>()))
        .WillOnce(Return(AbstractDatagramSocket::ErrorCode::UDP_SOCKET_NOT_OK));
    std::array<uint8_t, 1> const packet{{0xFFU}};
    EXPECT_FALSE(_transport.sendPacket(::etl::span<uint8_t const>(packet.data(), packet.size())));

    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_WARN, _logger.entries[0U].level);
    EXPECT_EQ(
        "UDP send failed: error "
            + std::to_string(
                static_cast<unsigned int>(AbstractDatagramSocket::ErrorCode::UDP_SOCKET_NOT_OK)),
        _logger.entries[0U].message);
}

TEST_F(XcpOnUdpTransportTest, sendPacketRejectsInvalidLength)
{
    start();
    std::vector<Bytes> packets;
    expectPackets(packets);
    receive({0x01U, 0x00U, 0x00U, 0x00U, 0xFDU});

    std::array<uint8_t, 256> const tooLong{};
    EXPECT_FALSE(_transport.sendPacket(::etl::span<uint8_t const>(tooLong.data(), tooLong.size())));
    EXPECT_FALSE(_transport.sendPacket({}));
    ASSERT_EQ(2U, _logger.entries.size());
    for (auto const& entry : _logger.entries)
    {
        EXPECT_EQ(::util::logger::LEVEL_WARN, entry.level);
        EXPECT_EQ("UDP send rejected: invalid packet length", entry.message);
    }
}

} // namespace

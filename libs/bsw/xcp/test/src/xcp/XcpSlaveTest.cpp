/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "xcp/XcpSlave.h"

#include "xcp/TestLogger.h"
#include "xcp/XcpMock.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <initializer_list>
#include <vector>

namespace
{
using namespace ::xcp;
using ::testing::_;
using ::testing::ElementsAre;
using ::testing::Invoke;
using ::testing::NiceMock;
using ::testing::Return;

using Bytes = std::vector<uint8_t>;

class XcpSlaveTest : public ::testing::Test
{
protected:
    XcpSlaveTest()
    {
        ON_CALL(_transport, getMaxCto()).WillByDefault(Return(8U));
        ON_CALL(_transport, getMaxDto()).WillByDefault(Return(8U));
        ON_CALL(_transport, sendPacket(_))
            .WillByDefault(Invoke(
                [this](::etl::span<uint8_t const> packet)
                {
                    _responses.emplace_back(packet.begin(), packet.end());
                    return true;
                }));
    }

    void send(std::initializer_list<uint8_t> const packet)
    {
        Bytes const bytes(packet);
        _slave.packetReceived(::etl::span<uint8_t const>(bytes.data(), bytes.size()));
    }

    Bytes const& lastResponse() const { return _responses.back(); }

    void connect()
    {
        send({cmd::CONNECT, 0x00U});
        _responses.clear();
    }

    TestLogger _logger;
    std::array<uint8_t, 8> _ram{{0x10U, 0x11U, 0x12U, 0x13U, 0x14U, 0x15U, 0x16U, 0x17U}};
    std::array<uint8_t, 4> _rom{{0xA0U, 0xA1U, 0xA2U, 0xA3U}};
    std::array<XcpMemoryRegion, 2> _regions{
        {{0x1000U, ::etl::span<uint8_t>(_ram.data(), _ram.size()), true},
         {0x2000U, ::etl::span<uint8_t>(_rom.data(), _rom.size()), false}}};
    XcpMemoryMap _memoryMap{::etl::span<XcpMemoryRegion const>(_regions.data(), _regions.size())};
    NiceMock<XcpTransportMock> _transport;
    std::vector<Bytes> _responses;
    XcpSlave _slave{_transport, _memoryMap};
};

TEST_F(XcpSlaveTest, disconnectedSlaveIgnoresAllButConnect)
{
    send({cmd::GET_STATUS});
    send({cmd::UPLOAD, 1U});
    send({0xC0U});
    EXPECT_TRUE(_responses.empty());
    EXPECT_FALSE(_slave.isConnected());
}

TEST_F(XcpSlaveTest, emptyPacketIsIgnored)
{
    _slave.packetReceived({});
    EXPECT_TRUE(_responses.empty());
}

TEST_F(XcpSlaveTest, logsSessionTransitionsAtInfo)
{
    send({cmd::CONNECT, 0U});
    send({cmd::DISCONNECT});

    ASSERT_EQ(2U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_INFO, _logger.entries[0U].level);
    EXPECT_EQ("CONNECT", _logger.entries[0U].message);
    EXPECT_EQ(::util::logger::LEVEL_INFO, _logger.entries[1U].level);
    EXPECT_EQ("DISCONNECT", _logger.entries[1U].message);
}

TEST_F(XcpSlaveTest, logsErrorsWithCurrentCommandAtDebug)
{
    send({cmd::CONNECT});
    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_DEBUG, _logger.entries[0U].level);
    EXPECT_EQ("Command 0xFF failed with error 0x21", _logger.entries[0U].message);

    connect();
    _logger.entries.clear();
    send({cmd::UPLOAD});
    send({0xC0U});
    ASSERT_EQ(2U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_DEBUG, _logger.entries[0U].level);
    EXPECT_EQ("Command 0xF5 failed with error 0x21", _logger.entries[0U].message);
    EXPECT_EQ(::util::logger::LEVEL_DEBUG, _logger.entries[1U].level);
    EXPECT_EQ("Command 0xC0 failed with error 0x20", _logger.entries[1U].message);
}

TEST_F(XcpSlaveTest, ignoredPacketsAndSuccessfulPollingDoNotLog)
{
    send({cmd::GET_STATUS});
    _slave.packetReceived({});
    EXPECT_TRUE(_logger.entries.empty());

    connect();
    _logger.entries.clear();
    send({cmd::GET_STATUS});
    send({cmd::SHORT_UPLOAD, 1U, 0U, 0U, 0U, 0x10U, 0U, 0U});
    EXPECT_TRUE(_logger.entries.empty());
}

TEST_F(XcpSlaveTest, connectReportsCapabilitiesOfCanTransport)
{
    send({cmd::CONNECT, 0x00U});
    EXPECT_TRUE(_slave.isConnected());
    ASSERT_EQ(1U, _responses.size());
    EXPECT_THAT(lastResponse(), ElementsAre(0xFFU, 0x01U, 0x80U, 8U, 8U, 0U, 0x01U, 0x01U));
}

TEST_F(XcpSlaveTest, connectReportsLargeMaxCtoAndMaxDtoInIntelOrder)
{
    ON_CALL(_transport, getMaxCto()).WillByDefault(Return(255U));
    ON_CALL(_transport, getMaxDto()).WillByDefault(Return(0x0123U));
    send({cmd::CONNECT, 0x00U});
    EXPECT_THAT(lastResponse(), ElementsAre(0xFFU, 0x01U, 0x80U, 255U, 0x23U, 0x01U, 0x01U, 0x01U));
}

TEST_F(XcpSlaveTest, connectWithoutModeIsSyntaxError)
{
    send({cmd::CONNECT});
    EXPECT_FALSE(_slave.isConnected());
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
}

TEST_F(XcpSlaveTest, connectWhileConnectedResetsMta)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x04U, 0x10U, 0U, 0U});
    EXPECT_EQ(0x1004U, _slave.getMtaAddress());
    send({cmd::CONNECT, 0x00U});
    EXPECT_EQ(0U, _slave.getMtaAddress());
    EXPECT_TRUE(_slave.isConnected());
}

TEST_F(XcpSlaveTest, disconnectEndsSession)
{
    connect();
    send({cmd::DISCONNECT});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES));
    EXPECT_FALSE(_slave.isConnected());

    _responses.clear();
    send({cmd::GET_STATUS});
    EXPECT_TRUE(_responses.empty());
}

TEST_F(XcpSlaveTest, getStatusReportsIdleUnlockedSession)
{
    connect();
    send({cmd::GET_STATUS});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES, 0U, 0U, 0U, 0U, 0U));
}

TEST_F(XcpSlaveTest, synchIsAnsweredWithSynchError)
{
    connect();
    send({cmd::SYNCH});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNCH));
}

TEST_F(XcpSlaveTest, unknownCommandIsRejected)
{
    connect();
    send({0xC0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_UNKNOWN));
}

TEST_F(XcpSlaveTest, getCommModeInfoReportsDriverVersion)
{
    connect();
    send({cmd::GET_COMM_MODE_INFO});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES, 0U, 0U, 0U, 0U, 0U, 0U, DRIVER_VERSION));
}

TEST_F(XcpSlaveTest, getIdReportsNoIdentification)
{
    connect();
    send({cmd::GET_ID, 1U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES, 0U, 0U, 0U, 0U, 0U, 0U, 0U));

    send({cmd::GET_ID});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
}

TEST_F(XcpSlaveTest, setMtaRequiresFullAddress)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x00U, 0x10U, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
}

TEST_F(XcpSlaveTest, uploadReadsFromMtaAndAdvancesIt)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x01U, 0x10U, 0U, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES));

    send({cmd::UPLOAD, 3U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES, 0x11U, 0x12U, 0x13U));
    EXPECT_EQ(0x1004U, _slave.getMtaAddress());

    send({cmd::UPLOAD, 4U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES, 0x14U, 0x15U, 0x16U, 0x17U));
}

TEST_F(XcpSlaveTest, uploadLengthMustFitIntoCto)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x00U, 0x10U, 0U, 0U});
    send({cmd::UPLOAD, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::OUT_OF_RANGE));
    send({cmd::UPLOAD, 8U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::OUT_OF_RANGE));
    send({cmd::UPLOAD});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
}

TEST_F(XcpSlaveTest, uploadOfUnmappedMemoryIsDeniedAndKeepsMta)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x06U, 0x10U, 0U, 0U});
    send({cmd::UPLOAD, 3U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::ACCESS_DENIED));
    EXPECT_EQ(0x1006U, _slave.getMtaAddress());
}

TEST_F(XcpSlaveTest, uploadWithAddressExtensionIsDenied)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 1U, 0x00U, 0x10U, 0U, 0U});
    send({cmd::UPLOAD, 1U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::ACCESS_DENIED));
}

TEST_F(XcpSlaveTest, shortUploadReadsGivenAddress)
{
    connect();
    send({cmd::SHORT_UPLOAD, 2U, 0U, 0U, 0x02U, 0x20U, 0U, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES, 0xA2U, 0xA3U));
    EXPECT_EQ(0x2004U, _slave.getMtaAddress());

    send({cmd::SHORT_UPLOAD, 2U, 0U, 0U, 0x02U, 0x20U, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
}

TEST_F(XcpSlaveTest, downloadWritesAtMtaAndAdvancesIt)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x02U, 0x10U, 0U, 0U});
    send({cmd::DOWNLOAD, 2U, 0xC0U, 0xC1U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES));
    EXPECT_EQ(0xC0U, _ram[2U]);
    EXPECT_EQ(0xC1U, _ram[3U]);
    EXPECT_EQ(0x1004U, _slave.getMtaAddress());

    send({cmd::DOWNLOAD, 1U, 0xC2U});
    EXPECT_EQ(0xC2U, _ram[4U]);
}

TEST_F(XcpSlaveTest, downloadUpdateIsNotRolledBackWhenResponseSendFails)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x02U, 0x10U, 0U, 0U});
    ON_CALL(_transport, sendPacket(_)).WillByDefault(Return(false));

    send({cmd::DOWNLOAD, 1U, 0xC3U});

    EXPECT_EQ(0xC3U, _ram[2U]);
    EXPECT_EQ(0x1003U, _slave.getMtaAddress());
}

TEST_F(XcpSlaveTest, downloadToReadOnlyRegionIsWriteProtected)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x00U, 0x20U, 0U, 0U});
    send({cmd::DOWNLOAD, 1U, 0x55U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::WRITE_PROTECTED));
    EXPECT_EQ(0xA0U, _rom[0U]);
}

TEST_F(XcpSlaveTest, downloadToUnmappedMemoryIsDenied)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x00U, 0x30U, 0U, 0U});
    send({cmd::DOWNLOAD, 1U, 0x55U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::ACCESS_DENIED));
}

TEST_F(XcpSlaveTest, downloadValidatesLength)
{
    connect();
    send({cmd::SET_MTA, 0U, 0U, 0U, 0x00U, 0x10U, 0U, 0U});
    send({cmd::DOWNLOAD, 7U, 1U, 2U, 3U, 4U, 5U, 6U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::OUT_OF_RANGE));
    send({cmd::DOWNLOAD, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::OUT_OF_RANGE));
    send({cmd::DOWNLOAD, 3U, 1U, 2U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
    send({cmd::DOWNLOAD});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
    EXPECT_EQ(0x10U, _ram[0U]);
    EXPECT_EQ(0x1000U, _slave.getMtaAddress());
}

TEST_F(XcpSlaveTest, shortDownloadDoesNotFitIntoCanCto)
{
    connect();
    send({cmd::SHORT_DOWNLOAD, 1U, 0U, 0U, 0x00U, 0x10U, 0U, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::OUT_OF_RANGE));
}

TEST_F(XcpSlaveTest, shortDownloadWritesGivenAddressOnLargeCto)
{
    ON_CALL(_transport, getMaxCto()).WillByDefault(Return(255U));
    connect();
    send({cmd::SHORT_DOWNLOAD, 2U, 0U, 0U, 0x06U, 0x10U, 0U, 0U, 0xD6U, 0xD7U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::RES));
    EXPECT_EQ(0xD6U, _ram[6U]);
    EXPECT_EQ(0xD7U, _ram[7U]);
    EXPECT_EQ(0x1008U, _slave.getMtaAddress());

    send({cmd::SHORT_DOWNLOAD, 2U, 0U, 0U, 0x06U, 0x10U, 0U, 0U, 0xD6U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
    send({cmd::SHORT_DOWNLOAD, 2U, 0U, 0U, 0x06U, 0x10U, 0U});
    EXPECT_THAT(lastResponse(), ElementsAre(pid::ERR, err::CMD_SYNTAX));
    EXPECT_EQ(0x1008U, _slave.getMtaAddress());
}

TEST_F(XcpSlaveTest, uploadUsesFullLargeCto)
{
    std::array<uint8_t, 254> big{};
    big[253U] = 0x5AU;
    std::array<XcpMemoryRegion, 1> const regions{
        {{0x0U, ::etl::span<uint8_t>(big.data(), big.size()), false}}};
    XcpMemoryMap const map(::etl::span<XcpMemoryRegion const>(regions.data(), regions.size()));
    NiceMock<XcpTransportMock> transport;
    ON_CALL(transport, getMaxCto()).WillByDefault(Return(255U));
    Bytes response;
    EXPECT_CALL(transport, sendPacket(_))
        .WillRepeatedly(Invoke(
            [&response](::etl::span<uint8_t const> packet)
            {
                response.assign(packet.begin(), packet.end());
                return true;
            }));
    XcpSlave slave(transport, map);

    std::array<uint8_t, 2> const connectCmd{{cmd::CONNECT, 0U}};
    slave.packetReceived(::etl::span<uint8_t const>(connectCmd.data(), connectCmd.size()));
    std::array<uint8_t, 8> const shortUpload{{cmd::SHORT_UPLOAD, 254U, 0U, 0U, 0U, 0U, 0U, 0U}};
    slave.packetReceived(::etl::span<uint8_t const>(shortUpload.data(), shortUpload.size()));

    ASSERT_EQ(255U, response.size());
    EXPECT_EQ(pid::RES, response[0U]);
    EXPECT_EQ(0x5AU, response[254U]);
}

} // namespace

/********************************************************************************
 * Copyright (c) 2024 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "can/SocketCanTransceiver.h"

#include <can/CanLogger.h>
#include <can/canframes/CANFrame.h>
#include <util/logger/ComponentMappingMock.h>
#include <util/logger/LoggerOutputMock.h>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <signal.h>

#include <cstdio>
#include <string>

namespace
{

using namespace ::testing;
using ::util::logger::CAN;
using ::util::logger::ComponentInfo;
using ::util::logger::ComponentMappingMock;
using ::util::logger::Level;
using ::util::logger::LevelInfo;
using ::util::logger::Logger;
using ::util::logger::LoggerOutputMock;

// Name of a SocketCAN interface that does not exist, so that open() fails deterministically
// either at socket() (CAN not supported) or at ioctl(SIOCGIFINDEX) (no such interface).
char const* const NON_EXISTING_INTERFACE = "nonexistent0";

bool isSignalBlocked(int const signal)
{
    sigset_t current;
    sigemptyset(&current);
    pthread_sigmask(SIG_BLOCK, nullptr, &current);
    return sigismember(&current, signal) == 1;
}

class SocketCanTransceiverLoggingTest : public Test
{
protected:
    SocketCanTransceiverLoggingTest()
    {
        EXPECT_CALL(_mapping, isEnabled(CAN, _)).WillRepeatedly(Return(true));
        EXPECT_CALL(_mapping, getComponentInfo(CAN)).WillRepeatedly(Return(ComponentInfo(CAN)));
        EXPECT_CALL(_mapping, getLevelInfo(_))
            .WillRepeatedly(Invoke(
                [](Level level)
                { return LevelInfo(&LevelInfo::getDefaultTable()[static_cast<size_t>(level)]); }));
        Logger::init(_mapping, _output);
    }

    ~SocketCanTransceiverLoggingTest() override { Logger::shutdown(); }

    StrictMock<ComponentMappingMock> _mapping;
    StrictMock<LoggerOutputMock> _output;
};

/**
 * \desc
 * Verifies that a newly constructed SocketCanTransceiver is in state CLOSED.
 */
TEST(SocketCanTransceiverTest, transceiver_creation)
{
    ::can::SocketCanTransceiver::DeviceConfig config{
        "vcan0",
        {},
        false,  /*enableCanFd*/
        false}; /*enableBitRateSwitch*/
    ::can::SocketCanTransceiver transceiver{config};
    EXPECT_EQ(transceiver.getState(), ::can::ICanTransceiver::State::CLOSED);
}

/**
 * \desc
 * Verifies that open() on a non-existing SocketCAN interface reports CAN_ERR_INIT_FAILED,
 * stays in state INITIALIZED and does not accept frames for transmission.
 */
TEST(SocketCanTransceiverTest, open_fails_on_non_existing_interface)
{
    ::can::SocketCanTransceiver::DeviceConfig config{
        NON_EXISTING_INTERFACE,
        {},
        false,  /*enableCanFd*/
        false}; /*enableBitRateSwitch*/
    ::can::SocketCanTransceiver transceiver{config};
    ASSERT_EQ(transceiver.init(), ::can::ICanTransceiver::ErrorCode::CAN_ERR_OK);

    EXPECT_EQ(transceiver.open(), ::can::ICanTransceiver::ErrorCode::CAN_ERR_INIT_FAILED);
    EXPECT_EQ(transceiver.getState(), ::can::ICanTransceiver::State::INITIALIZED);
    EXPECT_EQ(
        transceiver.write(::can::CANFrame()),
        ::can::ICanTransceiver::ErrorCode::CAN_ERR_ILLEGAL_STATE);

    // A failed open() can be retried, it does not leave the transceiver in an illegal state.
    EXPECT_EQ(transceiver.open(), ::can::ICanTransceiver::ErrorCode::CAN_ERR_INIT_FAILED);
}

/**
 * \desc
 * Verifies that the error of a failing open() is logged with signals unmasked. The ThreadX
 * Linux port preempts threads with SIGUSR1 while holding its internal lock; the logger may
 * enter the RTOS, so logging with SIGUSR1 blocked can deadlock.
 */
TEST_F(SocketCanTransceiverLoggingTest, open_failure_is_logged_with_signals_unmasked)
{
    ASSERT_FALSE(isSignalBlocked(SIGUSR1));

    ::can::SocketCanTransceiver::DeviceConfig config{
        NON_EXISTING_INTERFACE,
        {},
        false,  /*enableCanFd*/
        false}; /*enableBitRateSwitch*/
    ::can::SocketCanTransceiver transceiver{config};
    ASSERT_EQ(transceiver.init(), ::can::ICanTransceiver::ErrorCode::CAN_ERR_OK);

    std::string message;
    EXPECT_CALL(_output, logOutput(_, _, _, _))
        .WillOnce(Invoke(
            [&message](ComponentInfo const&, LevelInfo const& level, char const* format, va_list ap)
            {
                EXPECT_FALSE(isSignalBlocked(SIGUSR1));
                EXPECT_EQ(level.getLevel(), ::util::logger::LEVEL_ERROR);
                char buffer[128];
                int const size = vsnprintf(buffer, sizeof(buffer), format, ap);
                ASSERT_GE(size, 0);
                message = buffer;
            }));

    EXPECT_EQ(transceiver.open(), ::can::ICanTransceiver::ErrorCode::CAN_ERR_INIT_FAILED);
    EXPECT_THAT(message, HasSubstr("Failed to"));
    EXPECT_THAT(message, HasSubstr(NON_EXISTING_INTERFACE));
    EXPECT_FALSE(isSignalBlocked(SIGUSR1));
}

} // namespace

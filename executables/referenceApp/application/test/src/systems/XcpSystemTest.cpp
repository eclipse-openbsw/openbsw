/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "systems/XcpSystem.h"
#include "systems/XcpUdpSystem.h"

#include <async/AsyncMock.h>
#include <async/LockMock.h>
#include <async/TimeoutMock.h>
#include <can/canframes/CANFrame.h>
#include <can/transceiver/ICanTransceiverMock.h>
#include <lifecycle/LifecycleComponentCallbackMock.h>
#include <udp/socket/AbstractDatagramSocketMock.h>
#include <xcp/TestLogger.h>

#include <gmock/gmock.h>

#include <array>
#include <initializer_list>
#include <vector>

namespace
{
using ::testing::_;
using ::testing::Invoke;
using ::testing::Eq;
using ::testing::IsNull;
using ::testing::Pointee;
using ::testing::Ref;
using ::testing::Return;
using ::testing::StrictMock;

class CanSystemMock : public ::can::ICanSystem
{
public:
    MOCK_METHOD(::can::ICanTransceiver*, getCanTransceiver, (uint8_t busId), (override));
};

class XcpSystemTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _system.initCallback(_callback);
        EXPECT_CALL(_callback, transitionDone(Ref(_system)));
        _system.init();
    }

    void start()
    {
        EXPECT_CALL(_canSystem, getCanTransceiver(::busid::CAN_0)).WillOnce(Return(&_transceiver));
        EXPECT_CALL(_transceiver, addCANFrameListener(_))
            .WillOnce(
                Invoke([this](::can::ICANFrameListener& listener) { _listener = &listener; }));
        EXPECT_CALL(
            _async, scheduleAtFixedRate(CONTEXT, _, _, 10U, ::async::TimeUnit::MILLISECONDS))
            .WillOnce(Invoke(
                [this](
                    ::async::ContextType,
                    ::async::RunnableType& runnable,
                    ::async::TimeoutType& timeout,
                    uint32_t,
                    ::async::TimeUnitType)
                {
                    _cyclic           = &runnable;
                    _scheduledTimeout = &timeout;
                }));
        EXPECT_CALL(_callback, transitionDone(Ref(_system)));
        _system.run();
    }

    void stop()
    {
        EXPECT_CALL(_timeout, cancel(Ref(*_scheduledTimeout)));
        EXPECT_CALL(_transceiver, removeCANFrameListener(Ref(*_listener)));
        EXPECT_CALL(_callback, transitionDone(Ref(_system)));
        _system.shutdown();
        _listener         = nullptr;
        _cyclic           = nullptr;
        _scheduledTimeout = nullptr;
    }

    void exchange(std::initializer_list<uint8_t> command, std::initializer_list<uint8_t> response)
    {
        ASSERT_NE(nullptr, _listener);
        EXPECT_CALL(_transceiver, write(_))
            .WillOnce(Invoke(
                [response](::can::CANFrame const& frame)
                {
                    EXPECT_EQ(0x551U, frame.getId());
                    EXPECT_EQ(
                        std::vector<uint8_t>(response),
                        std::vector<uint8_t>(
                            frame.getPayload(), frame.getPayload() + frame.getPayloadLength()));
                    return ::can::ICanTransceiver::ErrorCode::CAN_ERR_OK;
                }));
        _listener->frameReceived(
            ::can::CANFrame(0x550U, command.begin(), static_cast<uint8_t>(command.size())));
    }

    static constexpr ::async::ContextType CONTEXT = 2U;
    ::xcp::TestLogger _logger;
    StrictMock<::async::AsyncMock> _async;
    ::testing::NiceMock<::async::LockMock> _lock;
    StrictMock<::async::TimeoutMock> _timeout;
    StrictMock<CanSystemMock> _canSystem;
    StrictMock<::can::ICanTransceiverMock> _transceiver;
    StrictMock<::lifecycle::LifecycleComponentCallbackMock> _callback;
    ::systems::XcpSharedMemory _memory;
    ::systems::XcpSystem _system{CONTEXT, _canSystem, _memory};
    ::can::ICANFrameListener* _listener{nullptr};
    ::async::RunnableType* _cyclic{nullptr};
    ::async::TimeoutType* _scheduledTimeout{nullptr};
};

TEST_F(XcpSystemTest, missingTransceiverLogsErrorWithoutStartingCanOrCounter)
{
    EXPECT_CALL(_canSystem, getCanTransceiver(::busid::CAN_0)).WillOnce(Return(nullptr));
    EXPECT_CALL(_callback, transitionDone(Ref(_system))).Times(2);
    _system.run();
    EXPECT_CALL(_timeout, cancel(_));
    _system.shutdown();

    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_ERROR, _logger.entries[0U].level);
    EXPECT_EQ(
        "XCP on CAN disabled: CAN transceiver of bus 2 is unavailable",
        _logger.entries[0U].message);
}

TEST_F(XcpSystemTest, shutdownCancelsCounterAndRestartCreatesDisconnectedSlave)
{
    start();
    exchange({0xFFU, 0U}, {0xFFU, 1U, 0x80U, 8U, 8U, 0U, 1U, 1U});
    stop();
    start();
    std::array<uint8_t, 1> const status{{0xFDU}};
    _listener->frameReceived(::can::CANFrame(0x550U, status.data(), status.size()));
    exchange({0xFFU, 0U}, {0xFFU, 1U, 0x80U, 8U, 8U, 0U, 1U, 1U});
    stop();
}

TEST_F(XcpSystemTest, memoryAccessesAndCounterIncrementHoldTheLock)
{
    start();
    exchange({0xFFU, 0U}, {0xFFU, 1U, 0x80U, 8U, 8U, 0U, 1U, 1U});

    ::testing::Sequence readSequence;
    EXPECT_CALL(_lock, lock()).InSequence(readSequence);
    EXPECT_CALL(_lock, unlock()).InSequence(readSequence);
    exchange({0xF4U, 4U, 0U, 0U, 0U, 0U, 1U, 0U}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    ::testing::Mock::VerifyAndClearExpectations(&_lock);

    ::testing::Sequence counterSequence;
    EXPECT_CALL(_lock, lock()).InSequence(counterSequence);
    EXPECT_CALL(_lock, unlock()).InSequence(counterSequence);
    _cyclic->execute();
    ::testing::Mock::VerifyAndClearExpectations(&_lock);

    // A rejected access does not touch the memory and takes no lock.
    EXPECT_CALL(_lock, lock()).Times(0);
    exchange({0xF4U, 1U, 0U, 0U, 0U, 0U, 3U, 0U}, {0xFEU, 0x24U, 0U, 0U, 0U, 0U, 0U, 0U});
    stop();
}

TEST_F(XcpSystemTest, exposesReadOnlyCyclicCounterAndWritableCalibrationOnly)
{
    start();
    exchange({0xFFU, 0U}, {0xFFU, 1U, 0x80U, 8U, 8U, 0U, 1U, 1U});
    exchange({0xF4U, 4U, 0U, 0U, 0U, 0U, 1U, 0U}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    _cyclic->execute();
    _cyclic->execute();
    exchange({0xF4U, 4U, 0U, 0U, 0U, 0U, 1U, 0U}, {0xFFU, 2U, 0U, 0U, 0U, 0U, 0U, 0U});

    exchange({0xF6U, 0U, 0U, 0U, 0U, 0U, 1U, 0U}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF0U, 1U, 0xAAU}, {0xFEU, 0x23U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF4U, 1U, 0U, 0U, 0U, 0U, 2U, 0U}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF6U, 0U, 0U, 0U, 0U, 0U, 2U, 0U}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF0U, 1U, 0xAAU}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF4U, 1U, 0U, 0U, 0U, 0U, 2U, 0U}, {0xFFU, 0xAAU, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF4U, 2U, 0U, 0U, 15U, 0U, 2U, 0U}, {0xFEU, 0x24U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF4U, 1U, 0U, 0U, 0U, 0U, 3U, 0U}, {0xFEU, 0x24U, 0U, 0U, 0U, 0U, 0U, 0U});
    stop();
}

constexpr uint8_t CUSTOM_BUS         = 5U;
constexpr uint16_t CUSTOM_COMMAND_ID = 0x560U;
constexpr uint16_t CUSTOM_RESPONSE   = 0x561U;
constexpr uint32_t CUSTOM_COUNTER_MS = 25U;
constexpr uint32_t CUSTOM_RAM_ADDR   = 0x40000000U;
constexpr uint32_t CUSTOM_ROM_ADDR   = 0x00000100U;

class CountingLock final : public ::xcp::IXcpMemoryLock
{
public:
    void lock() override { ++locks; }

    void unlock() override { ++unlocks; }

    int locks{0};
    int unlocks{0};
};

class XcpSystemConfigTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _system.initCallback(_callback);
        EXPECT_CALL(_callback, transitionDone(Ref(_system)));
        _system.init();
    }

    ::systems::XcpMemoryConfig memoryConfig()
    {
        _regions[0U] = {CUSTOM_ROM_ADDR, ::etl::span<uint8_t>(_rom.data(), _rom.size()), false};
        _regions[1U] = {CUSTOM_RAM_ADDR, ::etl::span<uint8_t>(_ram.data(), _ram.size()), true};
        return {{_regions.data(), _regions.size()}, &_customLock, &_counter, CUSTOM_COUNTER_MS};
    }

    void expectStart()
    {
        EXPECT_CALL(_canSystem, getCanTransceiver(CUSTOM_BUS)).WillOnce(Return(&_transceiver));
        EXPECT_CALL(_transceiver, addCANFrameListener(_))
            .WillOnce(
                Invoke([this](::can::ICANFrameListener& listener) { _listener = &listener; }));
        EXPECT_CALL(
            _async,
            scheduleAtFixedRate(CONTEXT, _, _, CUSTOM_COUNTER_MS, ::async::TimeUnit::MILLISECONDS))
            .WillOnce(Invoke([this](
                                 ::async::ContextType,
                                 ::async::RunnableType& runnable,
                                 ::async::TimeoutType&,
                                 uint32_t,
                                 ::async::TimeUnitType) { _cyclic = &runnable; }));
        EXPECT_CALL(_callback, transitionDone(Ref(_system)));
        _system.run();
    }

    void send(uint16_t id, std::initializer_list<uint8_t> command)
    {
        _listener->frameReceived(
            ::can::CANFrame(id, command.begin(), static_cast<uint8_t>(command.size())));
    }

    void exchange(std::initializer_list<uint8_t> command, std::initializer_list<uint8_t> response)
    {
        EXPECT_CALL(_transceiver, write(_))
            .WillOnce(Invoke(
                [response](::can::CANFrame const& frame)
                {
                    EXPECT_EQ(CUSTOM_RESPONSE, frame.getId());
                    EXPECT_EQ(
                        std::vector<uint8_t>(response),
                        std::vector<uint8_t>(
                            frame.getPayload(), frame.getPayload() + frame.getPayloadLength()));
                    return ::can::ICanTransceiver::ErrorCode::CAN_ERR_OK;
                }));
        send(CUSTOM_COMMAND_ID, command);
    }

    static constexpr ::async::ContextType CONTEXT = 2U;
    ::xcp::TestLogger _logger;
    StrictMock<::async::AsyncMock> _async;
    ::testing::NiceMock<::async::LockMock> _lock;
    StrictMock<::async::TimeoutMock> _timeout;
    StrictMock<CanSystemMock> _canSystem;
    StrictMock<::can::ICanTransceiverMock> _transceiver;
    StrictMock<::lifecycle::LifecycleComponentCallbackMock> _callback;
    CountingLock _customLock;
    uint32_t _counter{0U};
    std::array<uint8_t, 4> _rom{{1U, 2U, 3U, 4U}};
    std::array<uint8_t, 8> _ram{};
    std::array<::xcp::XcpMemoryRegion, 2> _regions{};
    ::systems::XcpSharedMemory _memory{memoryConfig()};
    ::systems::XcpSystem _system{
        CONTEXT, _canSystem, _memory, {CUSTOM_BUS, CUSTOM_COMMAND_ID, CUSTOM_RESPONSE}};
    ::can::ICANFrameListener* _listener{nullptr};
    ::async::RunnableType* _cyclic{nullptr};
};

TEST_F(XcpSystemConfigTest, configuredIdsAreUsedAndTheDefaultIdsStaySilent)
{
    expectStart();
    // No write is expected for the old command ID: the transceiver mock is strict.
    send(0x550U, {0xFFU, 0U});
    exchange({0xFFU, 0U}, {0xFFU, 1U, 0x80U, 8U, 8U, 0U, 1U, 1U});
    EXPECT_CALL(_timeout, cancel(_));
    EXPECT_CALL(_transceiver, removeCANFrameListener(_));
    EXPECT_CALL(_callback, transitionDone(Ref(_system)));
    _system.shutdown();
}

TEST_F(XcpSystemConfigTest, configuredRegionsAndPermissionsApply)
{
    expectStart();
    exchange({0xFFU, 0U}, {0xFFU, 1U, 0x80U, 8U, 8U, 0U, 1U, 1U});

    exchange({0xF4U, 4U, 0U, 0U, 0x00U, 0x01U, 0U, 0U}, {0xFFU, 1U, 2U, 3U, 4U, 0U, 0U, 0U});
    exchange({0xF6U, 0U, 0U, 0U, 0x00U, 0x01U, 0U, 0U}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF0U, 1U, 0xAAU}, {0xFEU, 0x23U, 0U, 0U, 0U, 0U, 0U, 0U});

    exchange({0xF6U, 0U, 0U, 0U, 0x00U, 0x00U, 0x00U, 0x40U}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    exchange({0xF0U, 1U, 0xAAU}, {0xFFU, 0U, 0U, 0U, 0U, 0U, 0U, 0U});
    EXPECT_EQ(0xAAU, _ram[0U]);

    // The demo addresses are not exposed by this configuration.
    exchange({0xF4U, 1U, 0U, 0U, 0x00U, 0x00U, 0x01U, 0U}, {0xFEU, 0x24U, 0U, 0U, 0U, 0U, 0U, 0U});
    EXPECT_CALL(_timeout, cancel(_));
    EXPECT_CALL(_transceiver, removeCANFrameListener(_));
    EXPECT_CALL(_callback, transitionDone(Ref(_system)));
    _system.shutdown();
}

TEST_F(XcpSystemConfigTest, configuredLockAndCounterPeriodAreUsed)
{
    expectStart();
    exchange({0xFFU, 0U}, {0xFFU, 1U, 0x80U, 8U, 8U, 0U, 1U, 1U});
    EXPECT_CALL(_lock, lock()).Times(0);

    exchange({0xF4U, 4U, 0U, 0U, 0x00U, 0x01U, 0U, 0U}, {0xFFU, 1U, 2U, 3U, 4U, 0U, 0U, 0U});
    EXPECT_EQ(1, _customLock.locks);
    _cyclic->execute();
    EXPECT_EQ(1U, _counter);
    EXPECT_EQ(2, _customLock.locks);
    EXPECT_EQ(_customLock.locks, _customLock.unlocks);
    EXPECT_CALL(_timeout, cancel(_));
    EXPECT_CALL(_transceiver, removeCANFrameListener(_));
    EXPECT_CALL(_callback, transitionDone(Ref(_system)));
    _system.shutdown();
}

TEST_F(XcpSystemConfigTest, missingTransceiverOfTheConfiguredBusKeepsCanInactive)
{
    EXPECT_CALL(_canSystem, getCanTransceiver(CUSTOM_BUS)).WillOnce(Return(nullptr));
    EXPECT_CALL(_callback, transitionDone(Ref(_system))).Times(2);
    _system.run();
    EXPECT_CALL(_timeout, cancel(_));
    _system.shutdown();

    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(
        "XCP on CAN disabled: CAN transceiver of bus 5 is unavailable",
        _logger.entries[0U].message);
}

class XcpSystemInvalidConfigTest : public ::testing::Test
{
protected:
    void expectTransition(::systems::XcpSystem& system)
    {
        ::testing::Mock::VerifyAndClearExpectations(&_callback);
        EXPECT_CALL(_callback, transitionDone(Ref(system)));
    }

    void runAndShutdown(::systems::XcpSystem& system)
    {
        system.initCallback(_callback);
        expectTransition(system);
        system.init();
        // No transceiver lookup, listener, timer or counter is expected: the mocks are strict.
        expectTransition(system);
        system.run();
        expectTransition(system);
        EXPECT_CALL(_timeout, cancel(_));
        system.shutdown();
        ::testing::Mock::VerifyAndClearExpectations(&_callback);
    }

    static constexpr ::async::ContextType CONTEXT = 2U;
    ::xcp::TestLogger _logger;
    StrictMock<::async::AsyncMock> _async;
    ::testing::NiceMock<::async::LockMock> _lock;
    StrictMock<::async::TimeoutMock> _timeout;
    StrictMock<CanSystemMock> _canSystem;
    StrictMock<::can::ICanTransceiverMock> _transceiver;
    StrictMock<::lifecycle::LifecycleComponentCallbackMock> _callback;
};

TEST_F(XcpSystemInvalidConfigTest, overlappingRegionsStartNothing)
{
    std::array<uint8_t, 8> data{};
    std::array<::xcp::XcpMemoryRegion, 2> const regions{
        {{0x1000U, ::etl::span<uint8_t>(data.data(), 8U), false},
         {0x1004U, ::etl::span<uint8_t>(data.data(), 4U), true}}};
    uint32_t counter = 0U;
    ::systems::XcpSharedMemory memory({{regions.data(), regions.size()}, nullptr, &counter, 10U});
    ASSERT_FALSE(memory.isValid());
    ::systems::XcpSystem system(CONTEXT, _canSystem, memory);
    runAndShutdown(system);

    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(::util::logger::LEVEL_ERROR, _logger.entries[0U].level);
    EXPECT_EQ(
        "XCP disabled: invalid memory configuration (memory regions overlap)",
        _logger.entries[0U].message);
    memory.incrementCounter();
    EXPECT_EQ(0U, counter);

    // The invalid map is empty: nothing can be read or written, not even the configured regions.
    std::array<uint8_t, 4> buffer{};
    EXPECT_EQ(
        ::xcp::XcpMemoryMap::Result::ACCESS_DENIED,
        memory.memoryMap().read(0U, 0x1000U, ::etl::span<uint8_t>(buffer.data(), buffer.size())));
    EXPECT_EQ(
        ::xcp::XcpMemoryMap::Result::ACCESS_DENIED,
        memory.memoryMap().write(
            0U, 0x1004U, ::etl::span<uint8_t const>(buffer.data(), buffer.size())));
    EXPECT_FALSE(memory.hasCounter());
    EXPECT_EQ((std::array<uint8_t, 8>{}), data);
}

TEST_F(XcpSystemInvalidConfigTest, zeroCounterPeriodStartsNothing)
{
    std::array<uint8_t, 8> data{};
    std::array<::xcp::XcpMemoryRegion, 1> const regions{
        {{0x1000U, ::etl::span<uint8_t>(data.data(), 8U), true}}};
    uint32_t counter = 0U;
    ::systems::XcpSharedMemory memory({{regions.data(), regions.size()}, nullptr, &counter, 0U});
    EXPECT_EQ(::xcp::ConfigError::COUNTER_PERIOD_ZERO, memory.error());
    ::systems::XcpSystem system(CONTEXT, _canSystem, memory);
    runAndShutdown(system);
    EXPECT_EQ(1U, _logger.entries.size());
}

TEST_F(XcpSystemInvalidConfigTest, withoutCounterOrWithoutRegionsTheMemoryIsHandledExplicitly)
{
    std::array<uint8_t, 8> data{};
    std::array<::xcp::XcpMemoryRegion, 1> const regions{
        {{0x1000U, ::etl::span<uint8_t>(data.data(), 8U), true}}};
    ::systems::XcpSharedMemory withoutCounter({{regions.data(), regions.size()}});
    EXPECT_TRUE(withoutCounter.isValid());
    EXPECT_FALSE(withoutCounter.hasCounter());
    ::systems::XcpSharedMemory withoutRegions{::systems::XcpMemoryConfig()};
    EXPECT_EQ(::xcp::ConfigError::NO_REGIONS, withoutRegions.error());
}

TEST_F(XcpSystemInvalidConfigTest, validMemoryWithoutCounterStartsCanButNoTimer)
{
    std::array<uint8_t, 8> data{};
    std::array<::xcp::XcpMemoryRegion, 1> const regions{
        {{0x1000U, ::etl::span<uint8_t>(data.data(), 8U), true}}};
    ::systems::XcpSharedMemory memory({{regions.data(), regions.size()}});
    ::systems::XcpSystem system(CONTEXT, _canSystem, memory);
    system.initCallback(_callback);

    expectTransition(system);
    system.init();

    // The strict AsyncMock has no scheduleAtFixedRate expectation: a timer would fail the test.
    EXPECT_CALL(_canSystem, getCanTransceiver(::busid::CAN_0)).WillOnce(Return(&_transceiver));
    ::can::ICANFrameListener* listener = nullptr;
    EXPECT_CALL(_transceiver, addCANFrameListener(_))
        .WillOnce(Invoke([&listener](::can::ICANFrameListener& added) { listener = &added; }));
    expectTransition(system);
    system.run();
    EXPECT_NE(nullptr, listener);

    expectTransition(system);
    EXPECT_CALL(_timeout, cancel(_));
    EXPECT_CALL(_transceiver, removeCANFrameListener(_));
    system.shutdown();
    ::testing::Mock::VerifyAndClearExpectations(&_callback);
}

TEST_F(XcpSystemInvalidConfigTest, canStartDependsOnSettingsAndTransceiver)
{
    ::systems::XcpSharedMemory memory;
    ::systems::XcpSystem available(CONTEXT, _canSystem, memory);
    EXPECT_CALL(_canSystem, getCanTransceiver(::busid::CAN_0)).WillOnce(Return(&_transceiver));
    EXPECT_TRUE(available.canStart());

    ::systems::XcpSystem noTransceiver(CONTEXT, _canSystem, memory);
    EXPECT_CALL(_canSystem, getCanTransceiver(::busid::CAN_0)).WillOnce(Return(nullptr));
    EXPECT_FALSE(noTransceiver.canStart());

    // Invalid settings are rejected before the transceiver is looked up (strict mock).
    ::systems::XcpSystem invalidIds(CONTEXT, _canSystem, memory, {2U, 0x550U, 0x550U});
    EXPECT_FALSE(invalidIds.canStart());
    ::systems::XcpSharedMemory invalidMemory{::systems::XcpMemoryConfig()};
    ::systems::XcpSystem invalidMemoryOwner(CONTEXT, _canSystem, invalidMemory);
    EXPECT_FALSE(invalidMemoryOwner.canStart());
}

TEST_F(XcpSystemInvalidConfigTest, invalidCanIdsKeepCanInactiveAndNeverLookUpTheTransceiver)
{
    ::systems::XcpSharedMemory memory;
    ::systems::XcpSystem system(CONTEXT, _canSystem, memory, {2U, 0x800U, 0x551U});
    runAndShutdown(system);

    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(
        "XCP on CAN disabled: invalid configuration (CAN identifier is not an 11 bit value)",
        _logger.entries[0U].message);
}

TEST_F(XcpSystemInvalidConfigTest, equalCanIdsAreRejected)
{
    ::systems::XcpSharedMemory memory;
    ::systems::XcpSystem system(CONTEXT, _canSystem, memory, {2U, 0x550U, 0x550U});
    runAndShutdown(system);
    ASSERT_EQ(1U, _logger.entries.size());
    EXPECT_EQ(
        "XCP on CAN disabled: invalid configuration (CAN command and response identifiers are "
        "equal)",
        _logger.entries[0U].message);
}

class XcpUdpSystemTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _can.initCallback(_canCallback);
        EXPECT_CALL(_canCallback, transitionDone(Ref(_can)));
        _can.init();
        _udp.initCallback(_udpCallback);
        EXPECT_CALL(_udpCallback, transitionDone(Ref(_udp)));
        _udp.init();
    }

    static constexpr ::async::ContextType CONTEXT = 2U;
    ::xcp::TestLogger _logger;
    ::testing::NiceMock<::async::LockMock> _lock;
    StrictMock<CanSystemMock> _canSystem;
    StrictMock<::can::ICanTransceiverMock> _transceiver;
    StrictMock<::lifecycle::LifecycleComponentCallbackMock> _canCallback;
    StrictMock<::lifecycle::LifecycleComponentCallbackMock> _udpCallback;
    ::systems::XcpSharedMemory _memory;
    ::systems::XcpSystem _can{CONTEXT, _canSystem, _memory};
    StrictMock<::udp::AbstractDatagramSocketMock> _socket;
    ::systems::XcpUdpSystem _udp{
        CONTEXT,
        _can,
        _memory,
        _socket,
        {::ip::make_ip4(192U, 168U, 0U, 201U), 5555U}};
};

TEST_F(XcpUdpSystemTest, bindFailureLeavesUdpInactiveAndShutdownCompletes)
{
    EXPECT_CALL(_socket, bind(_, 5555U))
        .WillOnce(Return(::udp::AbstractDatagramSocket::ErrorCode::UDP_SOCKET_NOT_OK));
    EXPECT_CALL(_socket, close());
    EXPECT_CALL(_udpCallback, transitionDone(Ref(_udp)));
    _udp.run();
    EXPECT_THAT(_socket.getDataListener(), IsNull());

    EXPECT_CALL(_udpCallback, transitionDone(Ref(_udp)));
    _udp.shutdown();
}

TEST_F(XcpUdpSystemTest, shutdownAndRestartCleanlyRebindsTheSocket)
{
    EXPECT_CALL(_canSystem, getCanTransceiver(::busid::CAN_0)).WillOnce(Return(&_transceiver));
    EXPECT_CALL(_socket, bind(_, 5555U))
        .WillOnce(Return(::udp::AbstractDatagramSocket::ErrorCode::UDP_SOCKET_OK));
    EXPECT_CALL(_udpCallback, transitionDone(Ref(_udp)));
    _udp.run();
    EXPECT_NE(nullptr, _socket.getDataListener());

    EXPECT_CALL(_socket, close());
    EXPECT_CALL(_udpCallback, transitionDone(Ref(_udp)));
    _udp.shutdown();
    EXPECT_THAT(_socket.getDataListener(), IsNull());

    EXPECT_CALL(_canSystem, getCanTransceiver(::busid::CAN_0)).WillOnce(Return(&_transceiver));
    EXPECT_CALL(_socket, bind(_, 5555U))
        .WillOnce(Return(::udp::AbstractDatagramSocket::ErrorCode::UDP_SOCKET_OK));
    EXPECT_CALL(_udpCallback, transitionDone(Ref(_udp)));
    _udp.run();

    EXPECT_CALL(_socket, close());
    EXPECT_CALL(_udpCallback, transitionDone(Ref(_udp)));
    _udp.shutdown();
}
} // namespace

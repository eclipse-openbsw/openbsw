/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/UdsEventManager.h"
#include "uds/DtcRecord.h"
#include "uds/FaultManagementConfig.h"
#include "uds/FaultManager.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::uds;

constexpr uint32_t EVENT_ID = 0x222222U;

EventConfig makeConfig(
    uint32_t eventId, DebounceAlgorithmType type, uint16_t failThr = 1U, uint16_t passThr = 1U)
{
    EventConfig config{};
    config.eventId        = eventId;
    config.debounceType   = type;
    config.failThreshold  = failThr;
    config.passThreshold  = passThr;
    config.agingThreshold = FaultManagementConfig::DEFAULT_AGING_THRESHOLD;
    return config;
}

/** registerEvent() succeeds for a new eventId and rejects a duplicate registration. */
TEST(UdsEventManagerTest, RegisterEventRejectsDuplicate)
{
    UdsEventManager cut;
    EXPECT_TRUE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::IMMEDIATE)));
    EXPECT_FALSE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::IMMEDIATE)));
}

/** registerEvent() fails once FaultManagementConfig::MAX_EVENTS entries are registered. */
TEST(UdsEventManagerTest, RegisterEventFailsWhenTableFull)
{
    UdsEventManager cut;
    for (uint16_t i = 0U; i < FaultManagementConfig::MAX_EVENTS; ++i)
    {
        ASSERT_TRUE(cut.registerEvent(makeConfig(i + 1U, DebounceAlgorithmType::IMMEDIATE)));
    }

    EXPECT_FALSE(cut.registerEvent(
        makeConfig(FaultManagementConfig::MAX_EVENTS + 1U, DebounceAlgorithmType::IMMEDIATE)));
}

/** setEventStatus() on an unregistered eventId is a safe no-op. */
TEST(UdsEventManagerTest, SetEventStatusOnUnregisteredEventIsNoOp)
{
    UdsEventManager cut;
    cut.setEventStatus(EVENT_ID, true); // must not crash without registration
}

/** A nullptr FaultManager (standalone debounce testing) must not crash on qualification. */
TEST(UdsEventManagerTest, SetEventStatusToleratesNullFaultManager)
{
    UdsEventManager cut(nullptr);
    ASSERT_TRUE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::IMMEDIATE)));
    cut.setEventStatus(EVENT_ID, true);
}

/** IMMEDIATE debounce qualifies on the very first failure report and notifies FaultManager. */
TEST(UdsEventManagerTest, ImmediateDebounceNotifiesFaultManagerOnFirstFailure)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);
    UdsEventManager cut(&faultManager);
    ASSERT_TRUE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::IMMEDIATE)));

    cut.setEventStatus(EVENT_ID, true);

    EXPECT_NE(0U, faultManager.getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);
}

/** COUNTER debounce must not notify FaultManager until failThreshold is reached. */
TEST(UdsEventManagerTest, CounterDebounceDefersNotificationUntilThreshold)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);
    UdsEventManager cut(&faultManager);
    ASSERT_TRUE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::COUNTER, 3U, 1U)));

    cut.setEventStatus(EVENT_ID, true);
    cut.setEventStatus(EVENT_ID, true);
    EXPECT_EQ(0U, faultManager.getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);

    cut.setEventStatus(EVENT_ID, true);
    EXPECT_NE(0U, faultManager.getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);
}

/** A suppressed event must not debounce or notify FaultManager at all. */
TEST(UdsEventManagerTest, SuppressedEventIsIgnored)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);
    UdsEventManager cut(&faultManager);
    ASSERT_TRUE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::IMMEDIATE)));

    cut.setEventSuppression(EVENT_ID, true);
    EXPECT_TRUE(cut.isEventSuppressed(EVENT_ID));
    cut.setEventStatus(EVENT_ID, true);

    EXPECT_EQ(0U, faultManager.getDtcStatus(EVENT_ID));
}

/** Clearing suppression re-enables debouncing for subsequent reports. */
TEST(UdsEventManagerTest, ClearingSuppressionReenablesDebounce)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);
    UdsEventManager cut(&faultManager);
    ASSERT_TRUE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::IMMEDIATE)));
    cut.setEventSuppression(EVENT_ID, true);
    cut.setEventSuppression(EVENT_ID, false);
    EXPECT_FALSE(cut.isEventSuppressed(EVENT_ID));

    cut.setEventStatus(EVENT_ID, true);

    EXPECT_NE(0U, faultManager.getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);
}

/** mainFunction() drives TIME_BASED events with elapsed time and notifies on qualification. */
TEST(UdsEventManagerTest, MainFunctionQualifiesTimeBasedEvent)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);
    UdsEventManager cut(&faultManager);
    ASSERT_TRUE(
        cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::TIME_BASED, 100U, 50U)));

    cut.setEventStatus(EVENT_ID, true); // marks direction as failing (elapsedMs=0 on this path)
    cut.mainFunction(60U);
    EXPECT_EQ(0U, faultManager.getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);

    cut.mainFunction(60U);
    EXPECT_NE(0U, faultManager.getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);
}

/** mainFunction() must not drive IMMEDIATE/COUNTER events (only TIME_BASED accumulates ms). */
TEST(UdsEventManagerTest, MainFunctionDoesNotAffectCounterEvent)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);
    UdsEventManager cut(&faultManager);
    ASSERT_TRUE(cut.registerEvent(makeConfig(EVENT_ID, DebounceAlgorithmType::COUNTER, 3U, 1U)));

    cut.setEventStatus(EVENT_ID, true);
    cut.mainFunction(1000U);
    cut.mainFunction(1000U);

    EXPECT_EQ(0U, faultManager.getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);
}

/** onOperationCycleEnd() forwards to a wired FaultManager without crashing when unwired. */
TEST(UdsEventManagerTest, OnOperationCycleStartAndEndTolerateNullFaultManager)
{
    UdsEventManager cut(nullptr);
    cut.onOperationCycleStart();
    cut.onOperationCycleEnd();
}

} // namespace

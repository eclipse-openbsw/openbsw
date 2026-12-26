/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/DiagManager.h"
#include "uds/DtcRecord.h"

#include <etl/array.h>
#include <gtest/gtest.h>

namespace
{
using namespace ::uds;

constexpr uint32_t EVENT_ID          = 0x333333U;
constexpr uint16_t FUNCTION_ID       = 0x10U;

EventConfig makeImmediateConfig(uint32_t eventId)
{
    EventConfig config{};
    config.eventId        = eventId;
    config.debounceType   = DebounceAlgorithmType::IMMEDIATE;
    config.failThreshold  = 1U;
    config.passThreshold  = 1U;
    config.agingThreshold = FaultManagementConfig::DEFAULT_AGING_THRESHOLD;
    return config;
}

/**
 * NOTE: DiagManager's UdsEventManager sub-object is constructed with the address of
 * its sibling FaultManager sub-object (see DiagManager::DiagManager()), so a DiagManager
 * is not safely copyable/movable: an implicitly generated copy/move would leave the
 * copy's UdsEventManager pointing at the *original* object's FaultManager. Every test
 * below therefore constructs/initialises its own DiagManager in place and never
 * returns one by value.
 */

/** reportFault() debounces through UdsEventManager and confirms via FaultManager. */
TEST(DiagManagerTest, ReportFaultConfirmsDtcForImmediateEvent)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));

    cut.reportFault(EVENT_ID, true);

    EXPECT_NE(0U, cut.faultStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);
}

/** clearFault() reports a pass signal, healing TEST_FAILED but keeping CONFIRMED_DTC. */
TEST(DiagManagerTest, ClearFaultClearsTestFailedBit)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));
    cut.reportFault(EVENT_ID, true);

    cut.clearFault(EVENT_ID);

    EXPECT_EQ(0U, cut.faultStatus(EVENT_ID) & DtcStatusBits::TEST_FAILED);
}

/** faultCount() reflects the number of confirmed DTCs known to FaultManager. */
TEST(DiagManagerTest, GetFaultCountReflectsConfirmedDtcs)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));
    EXPECT_EQ(0U, cut.faultCount());

    cut.reportFault(EVENT_ID, true);

    EXPECT_EQ(1U, cut.faultCount());
}

/** clearAllDtcs() empties the fault list exposed via getDtcList(). */
TEST(DiagManagerTest, ClearAllDtcsEmptiesDtcList)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));
    cut.reportFault(EVENT_ID, true);

    EXPECT_TRUE(cut.clearAllDtcs());

    etl::array<uint8_t, 32> buffer{};
    uint16_t length = 0U;
    EXPECT_EQ(
        0U, cut.getDtcList(0xFFU, buffer.data(), static_cast<uint16_t>(buffer.size()), length));
}

/** Disabling DTC setting ($85) prevents new confirmations from registering. */
TEST(DiagManagerTest, SetDtcSettingDisabledPreventsConfirmation)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));
    cut.dtcSettingEnabled(false);

    cut.reportFault(EVENT_ID, true);

    EXPECT_EQ(0U, cut.faultStatus(EVENT_ID));
}

/** Feature inhibition: a function becomes disallowed once its mapped DTC is confirmed. */
TEST(DiagManagerTest, FunctionIsInhibitedWhenMappedDtcConfirmed)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));

    InhibitionEntry entry{};
    entry.functionId = FUNCTION_ID;
    entry.inhibitingDtcIds.push_back(EVENT_ID);
    ASSERT_TRUE(cut.registerInhibitionEntry(entry));
    EXPECT_TRUE(cut.isFunctionAllowed(FUNCTION_ID));

    cut.reportFault(EVENT_ID, true);

    EXPECT_FALSE(cut.isFunctionAllowed(FUNCTION_ID));
}

/** Event suppression toggles through to UdsEventManager and blocks debounce updates. */
TEST(DiagManagerTest, EventSuppressionBlocksReportFault)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));

    cut.setEventSuppression(EVENT_ID, true);
    EXPECT_TRUE(cut.isEventSuppressed(EVENT_ID));
    cut.reportFault(EVENT_ID, true);

    EXPECT_EQ(0U, cut.faultStatus(EVENT_ID));
}

/** Health telemetry increment/getter pairs delegate correctly to FaultManager. */
TEST(DiagManagerTest, HealthTelemetryCountersDelegateToFaultManager)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);

    cut.incrementWatchdogResetCount();
    cut.incrementUnexpectedResetCount();
    cut.incrementStackOverflowCount();

    EXPECT_EQ(1U, cut.watchdogResetCount());
    EXPECT_EQ(1U, cut.unexpectedResetCount());
    EXPECT_EQ(1U, cut.stackOverflowCount());
}

/** storageFillPercent() delegates to FaultManager and reflects registered records. */
TEST(DiagManagerTest, StorageFillPercentDelegatesToFaultManager)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));

    cut.reportFault(EVENT_ID, true);

    EXPECT_EQ(cut.faultManager().getStorageFillPercent(), cut.storageFillPercent());
}

/** registerFaultNotification() rejects nullptr and enforces MAX_NOTIFICATION_CALLBACKS. */
TEST(DiagManagerTest, RegisterFaultNotificationEnforcesLimitsAndRejectsNull)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    EXPECT_FALSE(cut.registerFaultNotification(nullptr));

    for (uint8_t i = 0U; i < DiagManager::MAX_NOTIFICATION_CALLBACKS; ++i)
    {
        EXPECT_TRUE(
            cut.registerFaultNotification([](uint32_t /*eventId*/, uint8_t /*newStatus*/) {}));
    }

    EXPECT_FALSE(cut.registerFaultNotification([](uint32_t /*eventId*/, uint8_t /*newStatus*/) {}));
}

/**
 * Fixture providing a fresh recording-callback target per test instead of shared
 * mutable globals, so test order/isolation does not depend on manual resets.
 */
class DiagManagerNotificationTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _notifiedEventId = 0U;
        _notifiedStatus  = 0U;
        _callCount       = 0U;
    }

    static void recordingCallback(uint32_t eventId, uint8_t newStatus)
    {
        _notifiedEventId = eventId;
        _notifiedStatus  = newStatus;
        ++_callCount;
    }

    static uint32_t _notifiedEventId;
    static uint8_t _notifiedStatus;
    static uint32_t _callCount;
};

uint32_t DiagManagerNotificationTest::_notifiedEventId = 0U;
uint8_t DiagManagerNotificationTest::_notifiedStatus   = 0U;
uint32_t DiagManagerNotificationTest::_callCount       = 0U;

/** notifyFaultStatus() invokes every registered callback exactly once, with the given args. */
TEST_F(DiagManagerNotificationTest, NotifyFaultStatusInvokesRegisteredCallback)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerFaultNotification(&recordingCallback));

    cut.notifyFaultStatus(EVENT_ID, DtcStatusBits::CONFIRMED_DTC);

    EXPECT_EQ(1U, _callCount);
    EXPECT_EQ(EVENT_ID, _notifiedEventId);
    EXPECT_EQ(DtcStatusBits::CONFIRMED_DTC, _notifiedStatus);
}

/** eventManager()/faultManager() expose the same sub-components reportFault() drives. */
TEST(DiagManagerTest, SubComponentAccessorsExposeLiveState)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.eventManager().registerEvent(makeImmediateConfig(EVENT_ID)));

    cut.reportFault(EVENT_ID, true);

    EXPECT_NE(0U, cut.faultManager().getDtcStatus(EVENT_ID) & DtcStatusBits::CONFIRMED_DTC);
}

/** onOperationCycleEnd() forwards through to FaultManager's aging/healing logic. */
TEST(DiagManagerTest, OperationCycleEndHealsAfterAgingThreshold)
{
    DiagManager cut;
    cut.init(nullptr, nullptr);
    ASSERT_TRUE(cut.registerEvent(makeImmediateConfig(EVENT_ID)));
    cut.reportFault(EVENT_ID, true);
    cut.clearFault(EVENT_ID);

    cut.onOperationCycleStart();
    for (uint16_t cycle = 0U; cycle < FaultManagementConfig::DEFAULT_AGING_THRESHOLD; ++cycle)
    {
        cut.onOperationCycleEnd();
    }

    EXPECT_EQ(0U, cut.faultStatus(EVENT_ID));
}

} // namespace

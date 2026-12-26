/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/InhibitionTable.h"
#include "uds/FaultManager.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::uds;

constexpr uint16_t FUNCTION_ID    = 0x100U;
constexpr uint32_t INHIBITING_DTC = 0x111111U;

/**
 * A function with no registered inhibition entry is allowed by default, even
 * before InhibitionTable::init() has wired a FaultManager.
 */
TEST(InhibitionTableTest, UnregisteredFunctionIsAllowedByDefault)
{
    InhibitionTable cut;
    EXPECT_TRUE(cut.isAllowed(FUNCTION_ID));
}

/**
 * A registered function is allowed while none of its inhibiting DTCs are confirmed.
 */
TEST(InhibitionTableTest, RegisteredFunctionAllowedWhenNoDtcConfirmed)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);

    InhibitionTable cut;
    cut.init(faultManager);

    InhibitionEntry entry{};
    entry.functionId = FUNCTION_ID;
    entry.inhibitingDtcIds.push_back(INHIBITING_DTC);
    ASSERT_TRUE(cut.registerEntry(entry));

    EXPECT_TRUE(cut.isAllowed(FUNCTION_ID));
}

/**
 * A registered function must be inhibited (isAllowed == false) once any of its
 * mapped DTCs reaches the confirmedDTC state.
 */
TEST(InhibitionTableTest, RegisteredFunctionInhibitedWhenDtcConfirmed)
{
    FaultManager faultManager;
    faultManager.init(nullptr, nullptr);
    faultManager.onEventConfirmed(INHIBITING_DTC);

    InhibitionTable cut;
    cut.init(faultManager);

    InhibitionEntry entry{};
    entry.functionId = FUNCTION_ID;
    entry.inhibitingDtcIds.push_back(INHIBITING_DTC);
    ASSERT_TRUE(cut.registerEntry(entry));

    EXPECT_FALSE(cut.isAllowed(FUNCTION_ID));
}

/**
 * Registering the same functionId twice must fail.
 */
TEST(InhibitionTableTest, DuplicateFunctionIdRegistrationFails)
{
    InhibitionTable cut;

    InhibitionEntry entry{};
    entry.functionId = FUNCTION_ID;
    ASSERT_TRUE(cut.registerEntry(entry));

    EXPECT_FALSE(cut.registerEntry(entry));
}

/**
 * registerEntry() must reject new entries once MAX_INHIBITION_ENTRIES is reached.
 */
TEST(InhibitionTableTest, RegisterEntryFailsWhenTableFull)
{
    InhibitionTable cut;

    for (uint16_t i = 0U; i < MAX_INHIBITION_ENTRIES; ++i)
    {
        InhibitionEntry entry{};
        entry.functionId = i;
        ASSERT_TRUE(cut.registerEntry(entry));
    }

    InhibitionEntry overflow{};
    overflow.functionId = static_cast<uint16_t>(MAX_INHIBITION_ENTRIES);
    EXPECT_FALSE(cut.registerEntry(overflow));
}

} // namespace

/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/DebounceCounter.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::uds;

constexpr uint16_t FAIL_THRESHOLD = 3U;
constexpr uint16_t PASS_THRESHOLD = 2U;

/** Below failThreshold, repeated failure reports stay in PREFAILED. */
TEST(DebounceCounterTest, AccumulatesPrefailedBelowThreshold)
{
    DebounceCounter cut(FAIL_THRESHOLD, PASS_THRESHOLD);

    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 0U));
    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 0U));
}

/** Reaching failThreshold consecutive failure reports qualifies FAILED. */
TEST(DebounceCounterTest, QualifiesFailedAtThreshold)
{
    DebounceCounter cut(FAIL_THRESHOLD, PASS_THRESHOLD);

    cut.update(true, 0U);
    cut.update(true, 0U);
    EXPECT_EQ(EventStatus::FAILED, cut.update(true, 0U));
}

/** Once FAILED, reaching passThreshold consecutive pass reports qualifies PASSED. */
TEST(DebounceCounterTest, QualifiesPassedAtThresholdAfterFailed)
{
    DebounceCounter cut(FAIL_THRESHOLD, PASS_THRESHOLD);
    cut.update(true, 0U);
    cut.update(true, 0U);
    cut.update(true, 0U); // -> FAILED

    cut.update(false, 0U);
    EXPECT_EQ(EventStatus::PASSED, cut.update(false, 0U));
}

/** A pass report resets the fail counter; direction must restart accumulation from zero. */
TEST(DebounceCounterTest, PassReportResetsFailAccumulation)
{
    DebounceCounter cut(FAIL_THRESHOLD, PASS_THRESHOLD);
    cut.update(true, 0U);
    cut.update(true, 0U); // 2 of 3 towards FAILED

    cut.update(false, 0U); // direction change -> restart as PREPASSED/accumulate pass

    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 0U));
    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 0U));
}

/** reset() returns the algorithm to its initial PREPASSED/zero-counter state. */
TEST(DebounceCounterTest, ResetRestartsAccumulation)
{
    DebounceCounter cut(FAIL_THRESHOLD, PASS_THRESHOLD);
    cut.update(true, 0U);
    cut.update(true, 0U);
    cut.update(true, 0U); // -> FAILED

    cut.reset();

    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 0U));
}

} // namespace

/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/DebounceTimeBased.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::uds;

constexpr uint16_t FAIL_THRESHOLD_MS = 100U;
constexpr uint16_t PASS_THRESHOLD_MS = 50U;

/** Below failThresholdMs, accumulated failure time stays in PREFAILED. */
TEST(DebounceTimeBasedTest, AccumulatesPrefailedBelowThreshold)
{
    DebounceTimeBased cut(FAIL_THRESHOLD_MS, PASS_THRESHOLD_MS);
    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 60U));
}

/** Reaching failThresholdMs accumulated failure time qualifies FAILED. */
TEST(DebounceTimeBasedTest, QualifiesFailedAtThreshold)
{
    DebounceTimeBased cut(FAIL_THRESHOLD_MS, PASS_THRESHOLD_MS);
    cut.update(true, 60U);
    EXPECT_EQ(EventStatus::FAILED, cut.update(true, 60U));
}

/** Once FAILED, reaching passThresholdMs accumulated pass time qualifies PASSED. */
TEST(DebounceTimeBasedTest, QualifiesPassedAtThresholdAfterFailed)
{
    DebounceTimeBased cut(FAIL_THRESHOLD_MS, PASS_THRESHOLD_MS);
    cut.update(true, 60U);
    cut.update(true, 60U); // -> FAILED

    EXPECT_EQ(EventStatus::PASSED, cut.update(false, 60U));
}

/** A direction change resets the opposite accumulator (fail time is discarded on pass). */
TEST(DebounceTimeBasedTest, DirectionChangeResetsOppositeAccumulator)
{
    DebounceTimeBased cut(FAIL_THRESHOLD_MS, PASS_THRESHOLD_MS);
    cut.update(true, 90U); // 90/100 ms towards FAILED

    cut.update(false, 10U); // direction change; fail accumulator resets to 0

    // Needs the full failThresholdMs again, not just the remaining 10ms, to qualify FAILED.
    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 90U));
}

/** The accumulator saturates at the threshold and does not overflow with large elapsed steps. */
TEST(DebounceTimeBasedTest, AccumulatorSaturatesAtThreshold)
{
    DebounceTimeBased cut(FAIL_THRESHOLD_MS, PASS_THRESHOLD_MS);
    EXPECT_EQ(EventStatus::FAILED, cut.update(true, 60000U));
    EXPECT_EQ(EventStatus::FAILED, cut.update(true, 60000U));
}

/** reset() returns the algorithm to its initial PREPASSED/zero-accumulator state. */
TEST(DebounceTimeBasedTest, ResetRestartsAccumulation)
{
    DebounceTimeBased cut(FAIL_THRESHOLD_MS, PASS_THRESHOLD_MS);
    cut.update(true, 60U);
    cut.update(true, 60U); // -> FAILED

    cut.reset();

    EXPECT_EQ(EventStatus::PREFAILED, cut.update(true, 60U));
}

} // namespace

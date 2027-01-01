/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/DebounceImmediate.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::uds;

/** A single failure report immediately qualifies as FAILED (no accumulation). */
TEST(DebounceImmediateTest, SingleFailureReportIsImmediatelyFailed)
{
    DebounceImmediate cut;
    EXPECT_EQ(EventStatus::FAILED, cut.update(true, 0U));
}

/** A single pass report immediately qualifies as PASSED (no accumulation). */
TEST(DebounceImmediateTest, SinglePassReportIsImmediatelyPassed)
{
    DebounceImmediate cut;
    EXPECT_EQ(EventStatus::PASSED, cut.update(false, 0U));
}

/** Repeated alternating reports toggle FAILED/PASSED on every single call. */
TEST(DebounceImmediateTest, AlternatingReportsToggleEveryCall)
{
    DebounceImmediate cut;
    EXPECT_EQ(EventStatus::FAILED, cut.update(true, 0U));
    EXPECT_EQ(EventStatus::PASSED, cut.update(false, 0U));
    EXPECT_EQ(EventStatus::FAILED, cut.update(true, 0U));
}

/** reset() does not throw and leaves the algorithm usable for further updates. */
TEST(DebounceImmediateTest, ResetLeavesAlgorithmUsable)
{
    DebounceImmediate cut;
    (void)cut.update(true, 0U);
    cut.reset();
    EXPECT_EQ(EventStatus::PASSED, cut.update(false, 0U));
}

} // namespace

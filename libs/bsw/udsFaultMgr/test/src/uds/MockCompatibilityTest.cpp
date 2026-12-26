/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/FaultStorageMock.h"
#include "uds/TimeProviderMock.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace
{
using namespace ::uds;
using namespace ::testing;

/**
 * Exercise every method of FaultStorageMock once, confirming the mock stays
 * compatible with the IFaultStorage interface it implements.
 */
TEST(MockCompatibilityTest, FaultStorageMockImplementsAllMethods)
{
    StrictMock<FaultStorageMock> mock;
    DtcRecord record{};
    FreezeFrameRecord freezeFrame{};

    EXPECT_CALL(mock, readDtcRecord(0U, _)).WillOnce(Return(true));
    EXPECT_CALL(mock, writeDtcRecord(0U, _)).WillOnce(Return(true));
    EXPECT_CALL(mock, readFreezeFrame(0U, _)).WillOnce(Return(true));
    EXPECT_CALL(mock, writeFreezeFrame(0U, _)).WillOnce(Return(true));
    EXPECT_CALL(mock, eraseAll()).WillOnce(Return(true));

    EXPECT_TRUE(mock.readDtcRecord(0U, record));
    EXPECT_TRUE(mock.writeDtcRecord(0U, record));
    EXPECT_TRUE(mock.readFreezeFrame(0U, freezeFrame));
    EXPECT_TRUE(mock.writeFreezeFrame(0U, freezeFrame));
    EXPECT_TRUE(mock.eraseAll());
}

/**
 * Exercise every method of TimeProviderMock once, confirming the mock stays
 * compatible with the ITimeProvider interface it implements.
 */
TEST(MockCompatibilityTest, TimeProviderMockImplementsAllMethods)
{
    StrictMock<TimeProviderMock> mock;

    EXPECT_CALL(mock, isSynchronized()).WillOnce(Return(true));
    EXPECT_CALL(mock, getNanoseconds()).WillOnce(Return(42U));

    EXPECT_TRUE(mock.isSynchronized());
    EXPECT_EQ(42U, mock.getNanoseconds());
}

} // namespace

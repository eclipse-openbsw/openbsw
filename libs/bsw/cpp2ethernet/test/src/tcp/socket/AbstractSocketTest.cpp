/********************************************************************************
 * Copyright (c) 2025 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "tcp/socket/AbstractSocketMock.h"
#include "tcp/DataListenerMock.h"
#include "tcp/DataSendNotificationListenerMock.h"
#include "tcp/socket/AbstractSocketMock.h"

#include <gtest/gtest.h>

using namespace ::testing;

using namespace tcp;

namespace
{
TEST(AbstractSocketTest, DefaultConstructor)
{
    StrictMock<AbstractSocketMock> s;

    ASSERT_EQ(nullptr, s.getDataListener());
    ASSERT_EQ(nullptr, s.getSendNotificationListener());

    StrictMock<DataListenerMock> listener;

    s.setDataListener(&listener);
    ASSERT_EQ(&listener, s.getDataListener());

    StrictMock<DataSendNotificationListenerMock> sendListener;
    s.setSendNotificationListener(&sendListener);

    ASSERT_EQ(&sendListener, s.getSendNotificationListener());
}

} // anonymous namespace

TEST(AbstractSocketMockTest, ReadsDataInjectedBeforeAnyRead)
{
    ::testing::NiceMock<::tcp::AbstractSocketMock> socket;
    uint8_t const data[] = {1, 2, 3};
    uint8_t buffer[3]    = {};

    socket.inject(data);

    EXPECT_EQ(3U, socket.readImplementation(buffer, 3U));
    EXPECT_EQ(3, buffer[2]);
}

TEST(AbstractSocketMockTest, NothingLeftAfterReadingAll)
{
    ::testing::NiceMock<::tcp::AbstractSocketMock> socket;
    uint8_t const data[] = {1, 2, 3};
    uint8_t buffer[3]    = {};

    socket.readImplementation(nullptr, 0U); // avoids the first bug
    socket.inject(data);
    socket.readImplementation(buffer, 3U);

    EXPECT_EQ(0U, socket.readImplementation(buffer, 1U));
}

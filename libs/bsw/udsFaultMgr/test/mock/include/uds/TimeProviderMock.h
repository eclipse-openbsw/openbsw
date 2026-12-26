/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#pragma once
#include "uds/ITimeProvider.h"

#include <gmock/gmock.h>

namespace uds
{

/**
 * gmock double for ITimeProvider, used by udsFaultMgr's own unit tests.
 * Deliberately not `final`: StrictMock/NiceMock wrap it via inheritance.
 */
struct TimeProviderMock : public ITimeProvider
{
    MOCK_METHOD(uint64_t, getNanoseconds, (), (const, override));
    MOCK_METHOD(bool, isSynchronized, (), (const, override));
};

} // namespace uds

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
#include "uds/DtcRecord.h"
#include "uds/IFaultStorage.h"

#include <gmock/gmock.h>

namespace uds
{

/**
 * gmock double for IFaultStorage, used by udsFaultMgr's own unit tests.
 * Deliberately not `final`: StrictMock/NiceMock wrap it via inheritance.
 */
struct FaultStorageMock : public IFaultStorage
{
    MOCK_METHOD(bool, readDtcRecord, (uint8_t index, DtcRecord& out), (override));
    MOCK_METHOD(bool, writeDtcRecord, (uint8_t index, DtcRecord const& record), (override));
    MOCK_METHOD(bool, readFreezeFrame, (uint8_t index, FreezeFrameRecord& out), (override));
    MOCK_METHOD(
        bool, writeFreezeFrame, (uint8_t index, FreezeFrameRecord const& record), (override));
    MOCK_METHOD(bool, eraseAll, (), (override));
};

} // namespace uds

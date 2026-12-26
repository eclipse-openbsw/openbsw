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
#include "uds/IDebounceAlgorithm.h"

#include <gmock/gmock.h>

namespace uds
{

struct IDebounceAlgorithmMock : public IDebounceAlgorithm
{
    MOCK_METHOD(EventStatus, update, (bool isFailed, uint16_t elapsedMs), (override));
    MOCK_METHOD(void, reset, (), (override));
};

} // namespace uds

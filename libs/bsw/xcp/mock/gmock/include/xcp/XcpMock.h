/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#pragma once

#include "xcp/IXcpPacketHandler.h"
#include "xcp/IXcpTransport.h"

#include <gmock/gmock.h>

namespace xcp
{
class XcpTransportMock : public IXcpTransport
{
public:
    MOCK_METHOD(bool, sendPacket, (::etl::span<uint8_t const>), (override));
    MOCK_METHOD(uint8_t, getMaxCto, (), (const, override));
    MOCK_METHOD(uint16_t, getMaxDto, (), (const, override));
};

class XcpPacketHandlerMock : public IXcpPacketHandler
{
public:
    MOCK_METHOD(void, packetReceived, (::etl::span<uint8_t const>), (override));
};

} // namespace xcp

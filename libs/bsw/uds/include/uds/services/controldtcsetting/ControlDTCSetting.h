/********************************************************************************
 * Copyright (c) 2024 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#pragma once

#include "uds/base/Service.h"

namespace uds
{
class DiagManager;

/**
 * UDS service ControlDTCSetting (0x85).
 * When DiagManager is wired, ON/OFF state is forwarded to FaultManager
 * which gates all DTC confirmations.
 */
class ControlDTCSetting final : public Service
{
public:
    enum class DtcMode : uint8_t
    {
        CONTROL_DTC_SETTING_ON  = 0x01,
        CONTROL_DTC_SETTING_OFF = 0x02
    };

    explicit ControlDTCSetting();

    /** Enable suppress-positive-response handling. Call during UdsSystem::init(). */
    void init();

    /** Wire DiagManager backend. Call during UdsSystem::init(). */
    void setDiagManager(DiagManager* diagMgr) { _diagManager = diagMgr; }

private:
    static uint8_t const EXPECTED_REQUEST_LENGTH = 1U;
    static uint8_t const RESPONSE_LENGTH         = 1U;

    DiagReturnCode::Type process(
        IncomingDiagConnection& connection,
        uint8_t const* request,
        uint16_t requestLength) override;

    DiagManager* _diagManager;
};

} // namespace uds

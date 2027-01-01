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

#include "uds/base/Service.h"

namespace uds
{

class DiagManager;

/**
 * UDS service ClearDiagnosticInformation (0x14).
 *
 * Handles the groupOfDTC parameter:
 * - groupOfDTC 0xFFFFFF (all DTCs): delegates to DiagManager::clearAllDtcs()
 *   which clears the RAM table and storage.
 * - any other group returns NRC 0x31 (requestOutOfRange)
 *
 * Without a wired DiagManager, stub behaviour is retained for backwards
 * compatibility.
 */
class ClearDiagnosticInformation final : public Service
{
public:
    explicit ClearDiagnosticInformation();

    /** Set up the default NRC. Call during UdsSystem::init(). */
    void init();

    /** Wire DiagManager backend. Call during UdsSystem::init(). */
    void setDiagManager(DiagManager* diagMgr) { _diagManager = diagMgr; }

private:
    static uint8_t const EXPECTED_REQUEST_LENGTH = 3U;
    static uint8_t const RESPONSE_LENGTH         = 0U;
    static uint32_t const GROUP_ALL_DTCS         = 0xFFFFFFU;

    DiagReturnCode::Type process(
        IncomingDiagConnection& connection,
        uint8_t const* request,
        uint16_t requestLength) override;

    DiagManager* _diagManager;
};

} // namespace uds

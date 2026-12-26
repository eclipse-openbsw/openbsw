/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "uds/services/cleardiagnosticinformation/ClearDiagnosticInformation.h"

#include "uds/DiagManager.h"
#include "uds/connection/IncomingDiagConnection.h"
#include "uds/session/DiagSession.h"

#include <etl/span.h>

namespace uds
{

ClearDiagnosticInformation::ClearDiagnosticInformation()
: Service(
    ServiceId::CLEAR_DIAGNOSTIC_INFORMATION,
    EXPECTED_REQUEST_LENGTH,
    RESPONSE_LENGTH,
    DiagSession::ALL_SESSIONS())
, _diagManager(nullptr)
{}

void ClearDiagnosticInformation::init()
{
    setDefaultDiagReturnCode(DiagReturnCode::ISO_REQUEST_OUT_OF_RANGE);
}

DiagReturnCode::Type ClearDiagnosticInformation::process(
    IncomingDiagConnection& connection, uint8_t const* const request, uint16_t const requestLength)
{
    ::etl::span<uint8_t const> const requestView(request, requestLength);
    uint32_t const groupOfDTC = (static_cast<uint32_t>(requestView[0U]) << 16)
                                | (static_cast<uint32_t>(requestView[1U]) << 8)
                                | static_cast<uint32_t>(requestView[2U]);

    switch (groupOfDTC)
    {
        case GROUP_ALL_DTCS:
        {
            // Delegate to DiagManager if wired — clears RAM table + storage
            if (_diagManager != nullptr)
            {
                (void)_diagManager->clearAllDtcs();
            }
            PositiveResponse& response = connection.releaseRequestGetResponse();
            (void)connection.sendPositiveResponseInternal(response.getLength(), *this);
            return DiagReturnCode::OK;
        }
        // Additional groupOfDTC values (powertrain, chassis, body, network) are
        // reserved for project-specific DiagManager extension.
        default:
        {
            return DiagReturnCode::ISO_REQUEST_OUT_OF_RANGE;
        }
    }
}

} // namespace uds

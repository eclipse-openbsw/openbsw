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

#include "uds/FaultManagementConfig.h"
#include "uds/base/Service.h"

namespace uds
{
class IncomingDiagConnection;
class DiagManager;

/**
 * UDS service ReadDTCInformation (0x19).
 *
 * Backed by DiagManager/FaultManager for real DTC data
 * Supported sub-functions:
 *   0x02 — ReportDTCByStatusMask
 *   0x04 — ReportDTCSnapshotRecordByDTCNumber
 *   0x06 — ReportDTCExtendedDataRecordByDTCNumber
 *   0x0A — ReportSupportedDTCs
 */
class ReadDTCInformation final : public Service
{
public:
    enum class SubFunction : uint8_t
    {
        REPORT_DTC_BY_STATUS_MASK                     = 0x02,
        REPORT_DTC_SNAPSHOT_RECORD_BY_DTC_NUMBER      = 0x04,
        REPORT_DTC_EXTENDED_DATA_RECORD_BY_DTC_NUMBER = 0x06,
        REPORT_SUPPORTED_DTCS                         = 0x0A
    };

    explicit ReadDTCInformation();

    /** Set up the default NRC. Call during UdsSystem::init(). */
    void init();

    /**
     * Wire the DiagManager backend. Call during UdsSystem::init() before addDiagJobs().
     * When set, all sub-functions use real FaultManager data.
     * Without it, a safe stub response is returned.
     */
    void setDiagManager(DiagManager* diagMgr) { _diagManager = diagMgr; }

private:
    DiagReturnCode::Type verify(uint8_t const* request, uint16_t requestLength) override;

    DiagReturnCode::Type process(
        IncomingDiagConnection& connection,
        uint8_t const* request,
        uint16_t requestLength) override;

    DiagReturnCode::Type handleReportByStatusMask(
        IncomingDiagConnection& connection, uint8_t const request[], uint16_t requestLength);

    DiagReturnCode::Type handleReportSnapshotByDTCNumber(
        IncomingDiagConnection& connection, uint8_t const request[], uint16_t requestLength);

    DiagReturnCode::Type handleReportExtendedDataByDTCNumber(
        IncomingDiagConnection& connection, uint8_t const request[], uint16_t requestLength);

    DiagReturnCode::Type handleReportSupportedDTCs(
        IncomingDiagConnection& connection, uint8_t const request[], uint16_t requestLength);

    DiagManager* _diagManager;
};

} // namespace uds

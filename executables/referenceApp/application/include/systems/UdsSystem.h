/********************************************************************************
 * Copyright (c) 2024 Accenture
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#pragma once

#include "lifecycle/AsyncLifecycleComponent.h"
#include "uds/DiagDispatcher.h"
#include "uds/DiagManager.h"
#include "uds/DummySessionPersistence.h"
#include "uds/ReadIdentifierPot.h"
#include "uds/UdsLifecycleConnector.h"
#include "uds/async/AsyncDiagHelper.h"
#include "uds/async/AsyncDiagJob.h"
#include "uds/jobs/ReadIdentifierFromMemory.h"
#include "uds/jobs/WriteIdentifierToMemory.h"
#include "uds/services/cleardiagnosticinformation/ClearDiagnosticInformation.h"
#include "uds/services/controldtcsetting/ControlDTCSetting.h"
#include "uds/services/readactivesession/ReadActiveSessionDiagnosticInformation.h"

#ifdef PLATFORM_SUPPORT_UDS_DEMO_SERVICES
#include "uds/DemoClearDtc.h"
#include "uds/DemoControlDtcSetting.h"
#include "uds/DemoDtcManager.h"
#include "uds/DemoReadDtcInfo.h"
#include "uds/DemoRoutine.h"
#include "uds/DemoSecurityAccess.h"
#include "uds/DemoWriteVin.h"
#include "uds/services/ecureset/ECUReset.h"
#include "uds/services/ecureset/HardReset.h"
#endif

#include "uds/services/communicationcontrol/CommunicationControl.h"
#include "uds/services/readdata/ReadDataByIdentifier.h"
#include "uds/services/readdtcinformation/ReadDTCInformation.h"
#include "uds/services/routinecontrol/RequestRoutineResults.h"
#include "uds/services/routinecontrol/RoutineControl.h"
#include "uds/services/routinecontrol/StartRoutine.h"
#include "uds/services/routinecontrol/StopRoutine.h"
#include "uds/services/sessioncontrol/DiagnosticSessionControl.h"
#include "uds/services/testerpresent/TesterPresent.h"
#include "uds/services/writedata/WriteDataByIdentifier.h"

#include <async/Async.h>
#include <async/IRunnable.h>
#include <etl/singleton_base.h>

namespace lifecycle
{
class LifecycleManager;
}

namespace transport
{
class ITransportSystem;
}

namespace uds
{
class UdsSystem final
: public lifecycle::AsyncLifecycleComponent
, public ::etl::singleton_base<UdsSystem>
, private ::async::IRunnable
{
public:
    UdsSystem(
        lifecycle::LifecycleManager& lifecycleManager,
        transport::ITransportSystem& transportSystem,
        ::async::ContextType context,
        uint16_t udsAddress);

    void init() override;
    void run() override;
    void shutdown() override;

    DiagDispatcher& getUdsDispatcher();

    IAsyncDiagHelper& getAsyncDiagHelper();

    IDiagSessionManager& getDiagSessionManager();

    DiagnosticSessionControl& getDiagnosticSessionControl();

    CommunicationControl& getCommunicationControl();

    ReadDataByIdentifier& getReadDataByIdentifier();

private:
    void addDiagJobs();
    void removeDiagJobs();
    void shutdownComplete(transport::AbstractTransportLayer&);
    void execute() override;

    UdsLifecycleConnector _udsLifecycleConnector;

    transport::ITransportSystem& _transportSystem;
    DummySessionPersistence _dummySessionPersistence;

    DiagJobRoot _jobRoot;
    DiagnosticSessionControl _diagnosticSessionControl;
    ClearDiagnosticInformation _clearDiagnosticInformation;
    CommunicationControl _communicationControl;
    DiagnosisConfiguration _udsConfiguration;
    ::etl::pool<IncomingDiagConnection, 5> _connectionPool;
    ::etl::queue<TransportJob, 16> _sendJobQueue;
    DiagDispatcher _udsDispatcher;
    uds::declare::AsyncDiagHelper<5> _asyncDiagHelper;

    ReadDataByIdentifier _readDataByIdentifier;
    WriteDataByIdentifier _writeDataByIdentifier;
    RoutineControl _routineControl;
    StartRoutine _startRoutine;
    StopRoutine _stopRoutine;
    RequestRoutineResults _requestRoutineResults;
    ReadIdentifierFromMemory _read22Cf01;
    ReadIdentifierPot _read22Cf02;
    WriteIdentifierToMemory _write2eCf03;
#ifdef PLATFORM_SUPPORT_UDS_DEMO_SERVICES
    ReadIdentifierFromMemory _readF190;
    DemoWriteVin _writeF190;
    ReadIdentifierFromMemory _readF195;
    ReadIdentifierFromMemory _readF18C;
    ReadIdentifierFromMemory _readF193;
    ReadIdentifierFromMemory _readF18A;
    ReadIdentifierFromMemory _readF180;
#endif
    TesterPresent _testerPresent;
    ReadDTCInformation _readDTCInformation;
    DiagManager _diagManager;
    ControlDTCSetting _controlDtcSettingReal;
    ReadActiveSessionDiagnosticInformation _read22F186;
#ifdef PLATFORM_SUPPORT_UDS_DEMO_SERVICES
    ECUReset _ecuReset;
    HardReset _hardReset;
    DemoSecurityAccess _securityAccess;
    DemoDtcManager _dtcManager;
    DemoClearDtc _clearDtc;
    DemoReadDtcInfo _readDtcInfo;
    DemoControlDtcSetting _controlDtcSetting;
    DemoRoutine _routineFF00;
    DemoRoutine _routineFF01;
    DemoRoutine _routineFF02;
#endif

    ::async::ContextType _context;
    ::async::TimeoutType _timeout;
};
} // namespace uds

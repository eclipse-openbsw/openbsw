/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "uds/services/readdtcinformation/ReadDTCInformation.h"

#include "uds/DiagManager.h"
#include "uds/connection/IncomingDiagConnectionMock.h"
#include "uds/session/ApplicationDefaultSession.h"
#include "uds/session/DiagSessionManagerMock.h"

#include <etl/span.h>
#include <transport/TransportMessageWithBuffer.h>

#include <array>

#include <gmock/gmock.h>

namespace
{
using namespace ::uds;
using namespace ::testing;
using namespace ::transport::test;

class ReadDTCInformationTest : public ::testing::Test
{
public:
    ReadDTCInformationTest()
    : fReadDTCInformation(), fIncomingDiagConnection(::async::CONTEXT_INVALID), fSessionManager()
    {}

    void SetUp() override
    {
        fReadDTCInformation.setDefaultDiagSessionManager(fSessionManager);
        // Wire a real DiagManager (RAM-only, no storage backend) so tests exercise the
        // production code path instead of the "no DiagManager wired" stub path.
        fDiagManager.init();
        fReadDTCInformation.setDiagManager(&fDiagManager);
    }

protected:
    ReadDTCInformation fReadDTCInformation;
    StrictMock<IncomingDiagConnectionMock> fIncomingDiagConnection;
    StrictMock<DiagSessionManagerMock> fSessionManager;
    DiagManager fDiagManager;
};

/** Valid status-mask request for sub-function 0x02 returns a positive response. */
TEST_F(ReadDTCInformationTest, execute_with_subfunction_0x02_and_valid_status_mask_should_return_OK)
{
    std::array<uint8_t, 3U> request = {
        0x19U, // ReadDTCInformation SID
        0x02U, // reportDTCByStatusMask
        0xFFU  // DTCStatusMask
    };

    TransportMessageWithBuffer pRequest(
        0xF1U, 0x10U, ::etl::span<uint8_t const>(request.data(), request.size()), 0U);

    fIncomingDiagConnection.requestMessage = pRequest.get();

    EXPECT_CALL(fSessionManager, getActiveSession())
        .WillRepeatedly(ReturnRef(DiagSession::APPLICATION_DEFAULT_SESSION()));

    EXPECT_CALL(fSessionManager, acceptedJob(_, _, _, _))
        .WillRepeatedly(Return(uds::DiagReturnCode::OK));

    EXPECT_EQ(
        DiagReturnCode::OK,
        fReadDTCInformation.execute(fIncomingDiagConnection, request.data(), request.size()));
}

/** Sub-function 0x02 request missing the status-mask byte is rejected as malformed. */
TEST_F(
    ReadDTCInformationTest,
    execute_with_subfunction_0x02_without_status_mask_should_return_ISO_INVALID_FORMAT)
{
    std::array<uint8_t, 2U> request = {
        0x19U, // ReadDTCInformation SID
        0x02U  // reportDTCByStatusMask (no DTCStatusMask)
    };

    TransportMessageWithBuffer pRequest(
        0xF1U, 0x10U, ::etl::span<uint8_t const>(request.data(), request.size()), 0U);

    fIncomingDiagConnection.requestMessage = pRequest.get();

    EXPECT_CALL(fSessionManager, getActiveSession())
        .WillRepeatedly(ReturnRef(DiagSession::APPLICATION_DEFAULT_SESSION()));

    EXPECT_CALL(fSessionManager, acceptedJob(_, _, _, _))
        .WillRepeatedly(Return(uds::DiagReturnCode::OK));

    EXPECT_EQ(
        DiagReturnCode::ISO_INVALID_FORMAT,
        fReadDTCInformation.execute(fIncomingDiagConnection, request.data(), request.size()));
}

/** Request without a sub-function byte is rejected as malformed. */
TEST_F(ReadDTCInformationTest, execute_without_subfunction_should_return_ISO_INVALID_FORMAT)
{
    std::array<uint8_t, 1U> request = {
        0x19U // ReadDTCInformation SID
    };

    TransportMessageWithBuffer pRequest(
        0xF1U, 0x10U, ::etl::span<uint8_t const>(request.data(), request.size()), 0U);

    fIncomingDiagConnection.requestMessage = pRequest.get();

    EXPECT_CALL(fSessionManager, getActiveSession())
        .WillRepeatedly(ReturnRef(DiagSession::APPLICATION_DEFAULT_SESSION()));

    EXPECT_CALL(fSessionManager, acceptedJob(_, _, _, _))
        .WillRepeatedly(Return(uds::DiagReturnCode::OK));

    EXPECT_EQ(
        DiagReturnCode::ISO_INVALID_FORMAT,
        fReadDTCInformation.execute(fIncomingDiagConnection, request.data(), request.size()));
}

/** Sub-function 0x04 (freeze frame) for an unknown DTC returns requestOutOfRange. */
TEST_F(
    ReadDTCInformationTest,
    execute_with_subfunction_0x04_and_unknown_DTC_should_return_ISO_REQUEST_OUT_OF_RANGE)
{
    // Full request: [SID | subFunc | DTC_Hi | DTC_Mid | DTC_Lo | recordNumber]
    std::array<uint8_t, 6U> request
        = {0x19U,  // ReadDTCInformation SID
           0x04U,  // reportDTCSnapshotRecordByDTCNumber
           0x12U,  // DTC high byte
           0x34U,  // DTC middle byte
           0x56U,  // DTC low byte
           0xFFU}; // record number (all records)

    TransportMessageWithBuffer pRequest(
        0xF1U, 0x10U, ::etl::span<uint8_t const>(request.data(), request.size()), 0U);

    fIncomingDiagConnection.requestMessage = pRequest.get();

    EXPECT_CALL(fSessionManager, getActiveSession())
        .WillRepeatedly(ReturnRef(DiagSession::APPLICATION_DEFAULT_SESSION()));

    EXPECT_CALL(fSessionManager, acceptedJob(_, _, _, _))
        .WillRepeatedly(Return(uds::DiagReturnCode::OK));

    // DiagManager is wired but has no fault records - DTC 0x123456 is unknown.
    EXPECT_EQ(
        DiagReturnCode::ISO_REQUEST_OUT_OF_RANGE,
        fReadDTCInformation.execute(fIncomingDiagConnection, request.data(), request.size()));
}

/** Sub-function 0x06 (extended data) for an unknown DTC returns requestOutOfRange. */
TEST_F(
    ReadDTCInformationTest,
    execute_with_subfunction_0x06_and_unknown_DTC_should_return_ISO_REQUEST_OUT_OF_RANGE)
{
    // Full request: [SID | subFunc | DTC_Hi | DTC_Mid | DTC_Lo | recordNumber]
    std::array<uint8_t, 6U> request
        = {0x19U,  // ReadDTCInformation SID
           0x06U,  // reportDTCExtendedDataRecordByDTCNumber
           0x12U,  // DTC high byte
           0x34U,  // DTC middle byte
           0x56U,  // DTC low byte
           0xFFU}; // record number (all records)

    TransportMessageWithBuffer pRequest(
        0xF1U, 0x10U, ::etl::span<uint8_t const>(request.data(), request.size()), 0U);

    fIncomingDiagConnection.requestMessage = pRequest.get();

    EXPECT_CALL(fSessionManager, getActiveSession())
        .WillRepeatedly(ReturnRef(DiagSession::APPLICATION_DEFAULT_SESSION()));

    EXPECT_CALL(fSessionManager, acceptedJob(_, _, _, _))
        .WillRepeatedly(Return(uds::DiagReturnCode::OK));

    // DiagManager is wired but has no fault records - DTC 0x123456 is unknown.
    EXPECT_EQ(
        DiagReturnCode::ISO_REQUEST_OUT_OF_RANGE,
        fReadDTCInformation.execute(fIncomingDiagConnection, request.data(), request.size()));
}

/** Sub-function 0x0A (supported DTCs) returns a positive response. */
TEST_F(ReadDTCInformationTest, execute_with_subfunction_0x0A_should_return_OK)
{
    std::array<uint8_t, 2U> request = {
        0x19U, // ReadDTCInformation SID
        0x0AU  // reportSupportedDTCs
    };

    TransportMessageWithBuffer pRequest(
        0xF1U, 0x10U, ::etl::span<uint8_t const>(request.data(), request.size()), 0U);

    fIncomingDiagConnection.requestMessage = pRequest.get();

    EXPECT_CALL(fSessionManager, getActiveSession())
        .WillRepeatedly(ReturnRef(DiagSession::APPLICATION_DEFAULT_SESSION()));

    EXPECT_CALL(fSessionManager, acceptedJob(_, _, _, _))
        .WillRepeatedly(Return(uds::DiagReturnCode::OK));

    EXPECT_EQ(
        DiagReturnCode::OK,
        fReadDTCInformation.execute(fIncomingDiagConnection, request.data(), request.size()));
}

/** Unknown sub-function value is rejected as unsupported. */
TEST_F(
    ReadDTCInformationTest,
    execute_with_unsupported_subfunction_should_return_ISO_SUBFUNCTION_NOT_SUPPORTED)
{
    std::array<uint8_t, 3U> request
        = {0x19U, // ReadDTCInformation SID
           0x00U, // unsupported subfunction
           0xFFU};

    TransportMessageWithBuffer pRequest(
        0xF1U, 0x10U, ::etl::span<uint8_t const>(request.data(), request.size()), 0U);

    fIncomingDiagConnection.requestMessage = pRequest.get();

    EXPECT_CALL(fSessionManager, getActiveSession())
        .WillRepeatedly(ReturnRef(DiagSession::APPLICATION_DEFAULT_SESSION()));

    EXPECT_CALL(fSessionManager, acceptedJob(_, _, _, _))
        .WillRepeatedly(Return(uds::DiagReturnCode::OK));

    EXPECT_EQ(
        DiagReturnCode::ISO_SUBFUNCTION_NOT_SUPPORTED,
        fReadDTCInformation.execute(fIncomingDiagConnection, request.data(), request.size()));
}

} // anonymous namespace

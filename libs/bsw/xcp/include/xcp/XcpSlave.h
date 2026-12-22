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
#include "xcp/XcpConstants.h"
#include "xcp/XcpMemoryMap.h"

#include <etl/span.h>

#include <cstdint>

namespace xcp
{
class IXcpTransport;

/**
 * Transport independent XCP slave protocol layer.
 *
 * Supported commands: CONNECT, DISCONNECT, GET_STATUS, SYNCH, GET_COMM_MODE_INFO, GET_ID,
 * SET_MTA, UPLOAD, SHORT_UPLOAD, DOWNLOAD and SHORT_DOWNLOAD. Multi-byte parameters use Intel
 * (little endian) byte order and the address granularity is BYTE. Memory accesses are limited to
 * the regions of the given XcpMemoryMap. Every command is answered synchronously from within
 * packetReceived().
 *
 * Retrying a lost response: a successful DOWNLOAD or SHORT_DOWNLOAD writes the memory and
 * advances the memory transfer address (MTA, see getMtaAddress()) before its response is handed
 * to the transport (see IXcpTransport::sendPacket()). If that send fails, the master does not
 * receive the positive response but the write and the MTA advance already happened. Replaying
 * the same DOWNLOAD without first restoring the original MTA with SET_MTA would therefore write
 * to the address following the original one instead of retrying it. A master that wants to
 * retry after a missing response must first send SET_MTA with the address it used for the
 * original DOWNLOAD; a missing response does not by itself mean the original write failed.
 */
class XcpSlave final : public IXcpPacketHandler
{
public:
    /**
     * \param transport sends the responses; must outlive the slave
     * \param memoryMap restricts the memory accesses; must outlive the slave
     */
    XcpSlave(IXcpTransport& transport, XcpMemoryMap const& memoryMap);

    void packetReceived(::etl::span<uint8_t const> packet) override;

    /** True between CONNECT and DISCONNECT. */
    bool isConnected() const { return _connected; }

    /** Address of the next UPLOAD or DOWNLOAD (the memory transfer address). */
    uint32_t getMtaAddress() const { return _mtaAddress; }

    /** Address extension of the memory transfer address. */
    uint8_t getMtaExtension() const { return _mtaExtension; }

private:
    void handleConnect(::etl::span<uint8_t const> const& packet);
    void handleDisconnect();
    void handleGetStatus();
    void handleGetCommModeInfo();
    void handleGetId(::etl::span<uint8_t const> const& packet);
    void handleSetMta(::etl::span<uint8_t const> const& packet);
    void handleUpload(::etl::span<uint8_t const> const& packet);
    void handleShortUpload(::etl::span<uint8_t const> const& packet);
    void handleDownload(::etl::span<uint8_t const> const& packet);
    void handleShortDownload(::etl::span<uint8_t const> const& packet);

    void upload(uint8_t extension, uint32_t address, uint8_t length);
    void download(uint8_t extension, uint32_t address, ::etl::span<uint8_t const> const& data);

    void sendResponse(size_t length);
    void sendOk();
    void sendError(uint8_t errorCode);

    uint8_t getMaxCto() const;

    IXcpTransport& _transport;
    XcpMemoryMap const& _memoryMap;
    uint32_t _mtaAddress;
    uint8_t _mtaExtension;
    uint8_t _command;
    bool _connected;
    uint8_t _response[MAX_CTO];
};

} // namespace xcp

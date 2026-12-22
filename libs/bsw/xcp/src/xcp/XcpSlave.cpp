/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "xcp/XcpSlave.h"

#include "xcp/IXcpTransport.h"
#include "xcp/XcpConstants.h"
#include "xcp/XcpLogger.h"
#include "xcp/XcpMemoryMap.h"

#include <etl/span.h>
#include <util/logger/Logger.h>

#include <cstddef>
#include <cstdint>

namespace
{
// Offsets of the address extension and address in SET_MTA, SHORT_UPLOAD and SHORT_DOWNLOAD.
constexpr size_t ADDRESS_EXTENSION_OFFSET = 3U;
constexpr size_t ADDRESS_OFFSET           = 4U;
constexpr size_t ADDRESSED_CMD_LENGTH     = 8U;

// Bit shifts to decompose a little endian 32 bit value into its four bytes.
constexpr uint32_t BYTE_1_SHIFT = 8U;
constexpr uint32_t BYTE_2_SHIFT = 16U;
constexpr uint32_t BYTE_3_SHIFT = 24U;

// Mask to extract the low byte of a 16 bit little endian value.
constexpr uint32_t LOW_BYTE_MASK = 0xFFU;

// Byte offsets within the CONNECT response: MAX_DTO high byte (low byte is byte 4, which is not
// flagged as a magic number), PROTOCOL_LAYER_VERSION and TRANSPORT_LAYER_VERSION, and the fixed
// response length (eight bytes because of the wire format, not because of MIN_CTO).
constexpr size_t CONNECT_MAX_DTO_HIGH_BYTE_OFFSET = 5U;
constexpr size_t CONNECT_PROTOCOL_VERSION_OFFSET  = 6U;
constexpr size_t CONNECT_TRANSPORT_VERSION_OFFSET = 7U;
constexpr size_t CONNECT_RESPONSE_LENGTH          = 8U;

// Byte offset and fixed length of the GET_STATUS response.
constexpr size_t GET_STATUS_SESSION_CONFIG_ID_OFFSET = 5U;
constexpr size_t GET_STATUS_RESPONSE_LENGTH          = 6U;

// Byte offsets within the GET_COMM_MODE_INFO response (MIN_ST, QUEUE_SIZE and DRIVER_VERSION)
// and its fixed response length (eight bytes because of the wire format, not MIN_CTO).
constexpr size_t COMM_MODE_MIN_ST_OFFSET         = 5U;
constexpr size_t COMM_MODE_QUEUE_SIZE_OFFSET     = 6U;
constexpr size_t COMM_MODE_DRIVER_VERSION_OFFSET = 7U;
constexpr size_t COMM_MODE_INFO_RESPONSE_LENGTH  = 8U;

// Byte offsets of the last three bytes of the (always zero) identification length reported by
// GET_ID (byte 4 is not flagged as a magic number), and its fixed response length (eight bytes
// because of the wire format, not MIN_CTO).
constexpr size_t GET_ID_LENGTH_BYTE_2_OFFSET = 5U;
constexpr size_t GET_ID_LENGTH_BYTE_3_OFFSET = 6U;
constexpr size_t GET_ID_LENGTH_BYTE_4_OFFSET = 7U;
constexpr size_t GET_ID_RESPONSE_LENGTH      = 8U;

uint32_t readLe32(::etl::span<uint8_t const> const& data, size_t const offset)
{
    return static_cast<uint32_t>(data[offset])
           | (static_cast<uint32_t>(data[offset + 1U]) << BYTE_1_SHIFT)
           | (static_cast<uint32_t>(data[offset + 2U]) << BYTE_2_SHIFT)
           | (static_cast<uint32_t>(data[offset + 3U]) << BYTE_3_SHIFT);
}
} // namespace

namespace xcp
{

XcpSlave::XcpSlave(IXcpTransport& transport, XcpMemoryMap const& memoryMap)
: _transport(transport)
, _memoryMap(memoryMap)
, _mtaAddress(0U)
, _mtaExtension(0U)
, _command(0U)
, _connected(false)
, _response()
{}

void XcpSlave::packetReceived(::etl::span<uint8_t const> const packet)
{
    if (packet.empty())
    {
        return;
    }

    uint8_t const command = packet[0U];
    _command              = command;
    if (command == cmd::CONNECT)
    {
        handleConnect(packet);
        return;
    }

    // A disconnected slave silently ignores everything but CONNECT.
    if (!_connected)
    {
        return;
    }

    switch (command)
    {
        case cmd::DISCONNECT:         handleDisconnect(); break;
        case cmd::GET_STATUS:         handleGetStatus(); break;
        case cmd::SYNCH:              sendError(err::CMD_SYNCH); break;
        case cmd::GET_COMM_MODE_INFO: handleGetCommModeInfo(); break;
        case cmd::GET_ID:             handleGetId(packet); break;
        case cmd::SET_MTA:            handleSetMta(packet); break;
        case cmd::UPLOAD:             handleUpload(packet); break;
        case cmd::SHORT_UPLOAD:       handleShortUpload(packet); break;
        case cmd::DOWNLOAD:           handleDownload(packet); break;
        case cmd::SHORT_DOWNLOAD:     handleShortDownload(packet); break;
        default:                      sendError(err::CMD_UNKNOWN); break;
    }
}

void XcpSlave::handleConnect(::etl::span<uint8_t const> const& packet)
{
    if (packet.size() < 2U)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    _connected    = true;
    _mtaAddress   = 0U;
    _mtaExtension = 0U;

    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
    ::util::logger::Logger::info(::util::logger::XCP, "CONNECT");
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)

    uint16_t const maxDto                       = _transport.getMaxDto();
    _response[0U]                               = pid::RES;
    _response[1U]                               = resource::CAL_PAG;
    _response[2U]                               = commModeBasic::OPTIONAL_INFO;
    _response[3U]                               = getMaxCto();
    _response[4U]                               = static_cast<uint8_t>(maxDto & LOW_BYTE_MASK);
    _response[CONNECT_MAX_DTO_HIGH_BYTE_OFFSET] = static_cast<uint8_t>(maxDto >> BYTE_1_SHIFT);
    _response[CONNECT_PROTOCOL_VERSION_OFFSET]  = PROTOCOL_LAYER_VERSION;
    _response[CONNECT_TRANSPORT_VERSION_OFFSET] = TRANSPORT_LAYER_VERSION;
    sendResponse(CONNECT_RESPONSE_LENGTH);
}

void XcpSlave::handleDisconnect()
{
    _connected = false;
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
    ::util::logger::Logger::info(::util::logger::XCP, "DISCONNECT");
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)
    sendOk();
}

void XcpSlave::handleGetStatus()
{
    _response[0U] = pid::RES;
    _response[1U] = 0U; // session status
    _response[2U] = 0U; // resource protection status: nothing locked
    _response[3U] = 0U;
    _response[4U] = 0U;                                  // session configuration id, low byte
    _response[GET_STATUS_SESSION_CONFIG_ID_OFFSET] = 0U; // session configuration id, high byte
    sendResponse(GET_STATUS_RESPONSE_LENGTH);
}

void XcpSlave::handleGetCommModeInfo()
{
    _response[0U] = pid::RES;
    _response[1U] = 0U;
    _response[2U] = 0U; // COMM_MODE_OPTIONAL: no master block mode, no interleaved mode
    _response[3U] = 0U;
    _response[4U] = 0U;                              // MAX_BS
    _response[COMM_MODE_MIN_ST_OFFSET]         = 0U; // MIN_ST
    _response[COMM_MODE_QUEUE_SIZE_OFFSET]     = 0U; // QUEUE_SIZE
    _response[COMM_MODE_DRIVER_VERSION_OFFSET] = DRIVER_VERSION;
    sendResponse(COMM_MODE_INFO_RESPONSE_LENGTH);
}

void XcpSlave::handleGetId(::etl::span<uint8_t const> const& packet)
{
    if (packet.size() < 2U)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    // No identification is available yet, which is reported with length 0.
    _response[0U]                          = pid::RES;
    _response[1U]                          = 0U;
    _response[2U]                          = 0U;
    _response[3U]                          = 0U;
    _response[4U]                          = 0U;
    _response[GET_ID_LENGTH_BYTE_2_OFFSET] = 0U;
    _response[GET_ID_LENGTH_BYTE_3_OFFSET] = 0U;
    _response[GET_ID_LENGTH_BYTE_4_OFFSET] = 0U;
    sendResponse(GET_ID_RESPONSE_LENGTH);
}

void XcpSlave::handleSetMta(::etl::span<uint8_t const> const& packet)
{
    if (packet.size() < ADDRESSED_CMD_LENGTH)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    _mtaExtension = packet[ADDRESS_EXTENSION_OFFSET];
    _mtaAddress   = readLe32(packet, ADDRESS_OFFSET);
    sendOk();
}

void XcpSlave::handleUpload(::etl::span<uint8_t const> const& packet)
{
    if (packet.size() < 2U)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    upload(_mtaExtension, _mtaAddress, packet[1U]);
}

void XcpSlave::handleShortUpload(::etl::span<uint8_t const> const& packet)
{
    if (packet.size() < ADDRESSED_CMD_LENGTH)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    upload(packet[ADDRESS_EXTENSION_OFFSET], readLe32(packet, ADDRESS_OFFSET), packet[1U]);
}

void XcpSlave::handleDownload(::etl::span<uint8_t const> const& packet)
{
    if (packet.size() < 2U)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    uint8_t const length = packet[1U];
    if ((length == 0U) || (length > (getMaxCto() - 2U)))
    {
        sendError(err::OUT_OF_RANGE);
        return;
    }
    if (packet.size() < (2U + static_cast<size_t>(length)))
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    download(_mtaExtension, _mtaAddress, packet.subspan(2U, length));
}

void XcpSlave::handleShortDownload(::etl::span<uint8_t const> const& packet)
{
    if (packet.size() < ADDRESSED_CMD_LENGTH)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    uint8_t const length = packet[1U];
    if ((length == 0U) || (length > (getMaxCto() - ADDRESSED_CMD_LENGTH)))
    {
        sendError(err::OUT_OF_RANGE);
        return;
    }
    if (packet.size() < (ADDRESSED_CMD_LENGTH + static_cast<size_t>(length)))
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    download(
        packet[ADDRESS_EXTENSION_OFFSET],
        readLe32(packet, ADDRESS_OFFSET),
        packet.subspan(ADDRESSED_CMD_LENGTH, length));
}

void XcpSlave::upload(uint8_t const extension, uint32_t const address, uint8_t const length)
{
    if ((length == 0U) || (length > (getMaxCto() - 1U)))
    {
        sendError(err::OUT_OF_RANGE);
        return;
    }

    if (_memoryMap.read(extension, address, ::etl::span<uint8_t>(&_response[1U], length))
        != XcpMemoryMap::Result::OK)
    {
        sendError(err::ACCESS_DENIED);
        return;
    }

    _mtaExtension = extension;
    _mtaAddress   = address + length;
    _response[0U] = pid::RES;
    sendResponse(1U + static_cast<size_t>(length));
}

void XcpSlave::download(
    uint8_t const extension, uint32_t const address, ::etl::span<uint8_t const> const& data)
{
    switch (_memoryMap.write(extension, address, data))
    {
        case XcpMemoryMap::Result::OK:
        {
            _mtaExtension = extension;
            _mtaAddress   = address + static_cast<uint32_t>(data.size());
            sendOk();
            break;
        }
        case XcpMemoryMap::Result::WRITE_PROTECTED:
        {
            sendError(err::WRITE_PROTECTED);
            break;
        }
        default:
        {
            sendError(err::ACCESS_DENIED);
            break;
        }
    }
}

void XcpSlave::sendResponse(size_t const length)
{
    // Failures are logged by the transport (see IXcpTransport::sendPacket()), not here, to avoid
    // a duplicate, less specific warning for the same event.
    (void)_transport.sendPacket(::etl::span<uint8_t const>(&_response[0U], length));
}

void XcpSlave::sendOk()
{
    _response[0U] = pid::RES;
    sendResponse(1U);
}

void XcpSlave::sendError(uint8_t const errorCode)
{
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
    ::util::logger::Logger::debug(
        ::util::logger::XCP,
        "Command 0x%02X failed with error 0x%02X",
        static_cast<unsigned int>(_command),
        static_cast<unsigned int>(errorCode));
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)
    _response[0U] = pid::ERR;
    _response[1U] = errorCode;
    sendResponse(2U);
}

uint8_t XcpSlave::getMaxCto() const
{
    uint8_t const maxCto = _transport.getMaxCto();
    return (maxCto < MIN_CTO) ? static_cast<uint8_t>(MIN_CTO) : maxCto;
}

} // namespace xcp

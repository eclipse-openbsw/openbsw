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
#include "xcp/XcpLogger.h"

namespace
{
// Offsets of the address extension and address in SET_MTA, SHORT_UPLOAD and SHORT_DOWNLOAD.
constexpr size_t ADDRESS_EXTENSION_OFFSET = 3U;
constexpr size_t ADDRESS_OFFSET           = 4U;
constexpr size_t ADDRESSED_CMD_LENGTH     = 8U;

uint32_t readLe32(::etl::span<uint8_t const> const data, size_t const offset)
{
    return static_cast<uint32_t>(data[offset]) | (static_cast<uint32_t>(data[offset + 1U]) << 8U)
           | (static_cast<uint32_t>(data[offset + 2U]) << 16U)
           | (static_cast<uint32_t>(data[offset + 3U]) << 24U);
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

void XcpSlave::handleConnect(::etl::span<uint8_t const> const packet)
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

    uint16_t const maxDto = _transport.getMaxDto();
    _response[0U]         = pid::RES;
    _response[1U]         = resource::CAL_PAG;
    _response[2U]         = commModeBasic::OPTIONAL_INFO;
    _response[3U]         = getMaxCto();
    _response[4U]         = static_cast<uint8_t>(maxDto & 0xFFU);
    _response[5U]         = static_cast<uint8_t>(maxDto >> 8U);
    _response[6U]         = PROTOCOL_LAYER_VERSION;
    _response[7U]         = TRANSPORT_LAYER_VERSION;
    sendResponse(8U);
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
    _response[4U] = 0U; // session configuration id
    _response[5U] = 0U;
    sendResponse(6U);
}

void XcpSlave::handleGetCommModeInfo()
{
    _response[0U] = pid::RES;
    _response[1U] = 0U;
    _response[2U] = 0U; // COMM_MODE_OPTIONAL: no master block mode, no interleaved mode
    _response[3U] = 0U;
    _response[4U] = 0U; // MAX_BS
    _response[5U] = 0U; // MIN_ST
    _response[6U] = 0U; // QUEUE_SIZE
    _response[7U] = DRIVER_VERSION;
    sendResponse(8U);
}

void XcpSlave::handleGetId(::etl::span<uint8_t const> const packet)
{
    if (packet.size() < 2U)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    // No identification is available yet, which is reported with length 0.
    _response[0U] = pid::RES;
    _response[1U] = 0U;
    _response[2U] = 0U;
    _response[3U] = 0U;
    _response[4U] = 0U;
    _response[5U] = 0U;
    _response[6U] = 0U;
    _response[7U] = 0U;
    sendResponse(8U);
}

void XcpSlave::handleSetMta(::etl::span<uint8_t const> const packet)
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

void XcpSlave::handleUpload(::etl::span<uint8_t const> const packet)
{
    if (packet.size() < 2U)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    upload(_mtaExtension, _mtaAddress, packet[1U]);
}

void XcpSlave::handleShortUpload(::etl::span<uint8_t const> const packet)
{
    if (packet.size() < ADDRESSED_CMD_LENGTH)
    {
        sendError(err::CMD_SYNTAX);
        return;
    }

    upload(packet[ADDRESS_EXTENSION_OFFSET], readLe32(packet, ADDRESS_OFFSET), packet[1U]);
}

void XcpSlave::handleDownload(::etl::span<uint8_t const> const packet)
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

void XcpSlave::handleShortDownload(::etl::span<uint8_t const> const packet)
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
    uint8_t const extension, uint32_t const address, ::etl::span<uint8_t const> const data)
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
    if (!_transport.sendPacket(::etl::span<uint8_t const>(&_response[0U], length)))
    {
        ::util::logger::Logger::warn(::util::logger::XCP, "XCP response send failed");
    }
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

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

#include <cstddef>
#include <cstdint>

/**
 * Constants of the ASAM MCD-1 XCP protocol layer (version 1.x).
 */
namespace xcp
{
/** Packet identifiers of slave to master packets. */
namespace pid
{
constexpr uint8_t RES  = 0xFFU; ///< Positive response.
constexpr uint8_t ERR  = 0xFEU; ///< Error response, followed by an error code.
constexpr uint8_t EV   = 0xFDU; ///< Event packet.
constexpr uint8_t SERV = 0xFCU; ///< Service request packet.
} // namespace pid

/** Command codes of master to slave command packets. */
namespace cmd
{
constexpr uint8_t CONNECT            = 0xFFU; ///< Start a session.
constexpr uint8_t DISCONNECT         = 0xFEU; ///< End the session.
constexpr uint8_t GET_STATUS         = 0xFDU; ///< Query the session status.
constexpr uint8_t SYNCH              = 0xFCU; ///< Resynchronize command processing.
constexpr uint8_t GET_COMM_MODE_INFO = 0xFBU; ///< Query optional communication modes.
constexpr uint8_t GET_ID             = 0xFAU; ///< Query an identification string.
constexpr uint8_t SET_MTA            = 0xF6U; ///< Set the memory transfer address.
constexpr uint8_t UPLOAD             = 0xF5U; ///< Read from the memory transfer address.
constexpr uint8_t SHORT_UPLOAD       = 0xF4U; ///< Read from an explicit address.
constexpr uint8_t DOWNLOAD           = 0xF0U; ///< Write to the memory transfer address.
constexpr uint8_t SHORT_DOWNLOAD     = 0xEDU; ///< Write to an explicit address.
} // namespace cmd

/** Error codes sent in an ERR packet. */
namespace err
{
constexpr uint8_t CMD_SYNCH       = 0x00U; ///< Answer to SYNCH.
constexpr uint8_t CMD_BUSY        = 0x10U; ///< Slave is busy.
constexpr uint8_t CMD_UNKNOWN     = 0x20U; ///< Unknown or unsupported command.
constexpr uint8_t CMD_SYNTAX      = 0x21U; ///< Command is too short or malformed.
constexpr uint8_t OUT_OF_RANGE    = 0x22U; ///< A parameter is out of range, e.g. the length.
constexpr uint8_t WRITE_PROTECTED = 0x23U; ///< The memory is read-only.
constexpr uint8_t ACCESS_DENIED   = 0x24U; ///< The memory is not accessible.
constexpr uint8_t ACCESS_LOCKED   = 0x25U; ///< The resource is protected by seed and key.
constexpr uint8_t SEQUENCE        = 0x29U; ///< Command sent in the wrong order.
constexpr uint8_t GENERIC         = 0x31U; ///< Any other error.
} // namespace err

/** Bits of the RESOURCE parameter of the CONNECT response. */
namespace resource
{
constexpr uint8_t CAL_PAG = 0x01U; ///< Calibration and page switching.
constexpr uint8_t DAQ     = 0x04U; ///< Cyclic measurement.
constexpr uint8_t STIM    = 0x08U; ///< Stimulation.
constexpr uint8_t PGM     = 0x10U; ///< Programming.
} // namespace resource

/** Bits of the COMM_MODE_BASIC parameter of the CONNECT response. */
namespace commModeBasic
{
constexpr uint8_t BYTE_ORDER_MOTOROLA = 0x01U; ///< Set if multi-byte values are big endian.
constexpr uint8_t SLAVE_BLOCK_MODE    = 0x40U; ///< Set if the slave supports block transfer.
constexpr uint8_t OPTIONAL_INFO       = 0x80U; ///< Set if GET_COMM_MODE_INFO is available.
} // namespace commModeBasic

constexpr uint8_t PROTOCOL_LAYER_VERSION
    = 0x01U; ///< Protocol layer version in the CONNECT response.
constexpr uint8_t TRANSPORT_LAYER_VERSION
    = 0x01U;                              ///< Transport layer version in the CONNECT response.
constexpr uint8_t DRIVER_VERSION = 0x10U; ///< Driver version in GET_COMM_MODE_INFO.

/** Smallest MAX_CTO / MAX_DTO allowed by the specification. */
constexpr size_t MIN_CTO = 8U;
/** Largest MAX_CTO allowed by the specification (MAX_CTO is a BYTE). */
constexpr size_t MAX_CTO = 255U;

} // namespace xcp

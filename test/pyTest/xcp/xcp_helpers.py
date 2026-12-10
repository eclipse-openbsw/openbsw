# *******************************************************************************
# Copyright (c) 2026 Contributors to the Eclipse Foundation
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""
xcp_helpers.py - helpers for XCP integration tests.

Pure helpers plus two small clients that talk to the XCP slave of the reference
app. Nothing here needs a running target, so it can be unit-tested with a fake
bus / local UDP socket (see test_xcp_helpers.py). Fixtures live in xcp_fixtures.py.

Values must stay in sync with XcpSystem.cpp and XcpConfig.h.

API overview
------------
Constants     CMD_ID, RES_ID, UDP_PORT, MEASUREMENT_ADDR, CALIB_ADDR, CALIB_SIZE
Code classes  Pid, Cmd, Err, Resource (plain int attributes)
Builders      connect() disconnect() get_status() synch() get_comm_mode_info()
              get_id() set_mta() upload() short_upload() download()
              short_download() le32()
Parsers       parse_connect() -> ConnectInfo
UDP framing   frame(packet, ctr) split_packets(datagram)
Clients       XcpCanClient(bus)          one XCP packet per CAN frame
              XcpUdpClient(host, port)   LEN/CTR header per packet

Client API (both clients)
    send(packet)                 send without waiting
    recv(timeout=None)           next response packet, or None on timeout
    command(packet, timeout)     drain stale input, send, recv -> bytes | None
    request(packet, data_len=0)  positive response data after the PID;
                                 raises XcpError on ERR, timeout or short answer
    connect(mode=0)              CONNECT, returns and stores ConnectInfo
    disconnect()

Notes
    * A CAN response is always 8 bytes long (the slave pads), so compare
      `response[:n]`. UDP responses have their exact length.
    * A disconnected slave does not answer anything but CONNECT:
      command() returns None for those, it does not raise.
"""

from __future__ import annotations

import socket
import struct
import time
from typing import List, NamedTuple, Optional, Tuple

import can

# --- Reference application defaults -------------------------------------------
CMD_ID = 0x550  # master -> slave
RES_ID = 0x551  # slave -> master
UDP_PORT = 5555
CAN_MAX_CTO = 8
UDP_MAX_CTO = 255

MEASUREMENT_ADDR = 0x00010000  # read-only, uint32 counter
MEASUREMENT_SIZE = 4
CALIB_ADDR = 0x00020000  # writable, uint8[16]
CALIB_SIZE = 16

DEFAULT_TIMEOUT_S = 0.5
_DRAIN_LIMIT = 1000


class Pid:
    """Packet identifiers of slave to master packets."""

    RES = 0xFF
    ERR = 0xFE
    EV = 0xFD
    SERV = 0xFC


class Cmd:
    """Command codes."""

    CONNECT = 0xFF
    DISCONNECT = 0xFE
    GET_STATUS = 0xFD
    SYNCH = 0xFC
    GET_COMM_MODE_INFO = 0xFB
    GET_ID = 0xFA
    SET_MTA = 0xF6
    UPLOAD = 0xF5
    SHORT_UPLOAD = 0xF4
    DOWNLOAD = 0xF0
    SHORT_DOWNLOAD = 0xED


class Err:
    """Error codes of an ERR packet."""

    CMD_SYNCH = 0x00
    CMD_BUSY = 0x10
    CMD_UNKNOWN = 0x20
    CMD_SYNTAX = 0x21
    OUT_OF_RANGE = 0x22
    WRITE_PROTECTED = 0x23
    ACCESS_DENIED = 0x24
    ACCESS_LOCKED = 0x25
    SEQUENCE = 0x29
    GENERIC = 0x31


class Resource:
    """Bits of the RESOURCE byte of the CONNECT response."""

    CAL_PAG = 0x01
    DAQ = 0x04
    STIM = 0x08
    PGM = 0x10


class XcpError(Exception):
    """No response, an ERR packet, or a malformed response.

    `code` is the XCP error code for an ERR packet, otherwise None.
    """

    def __init__(self, message: str, code: Optional[int] = None, response=None):
        super().__init__(message)
        self.code = code
        self.response = None if response is None else bytes(response)


# --- packet builders ----------------------------------------------------------
def _byte(value: int, name: str = "value") -> int:
    if not 0 <= value <= 0xFF:
        raise ValueError(f"{name} {value} does not fit into one byte")
    return value


def le32(value: int) -> bytes:
    """32 bit little endian (Intel byte order, as announced in CONNECT)."""
    if not 0 <= value <= 0xFFFFFFFF:
        raise ValueError(f"{value} is not a 32 bit unsigned value")
    return struct.pack("<I", value)


def connect(mode: int = 0) -> bytes:
    return bytes([Cmd.CONNECT, _byte(mode, "mode")])


def disconnect() -> bytes:
    return bytes([Cmd.DISCONNECT])


def get_status() -> bytes:
    return bytes([Cmd.GET_STATUS])


def synch() -> bytes:
    return bytes([Cmd.SYNCH])


def get_comm_mode_info() -> bytes:
    return bytes([Cmd.GET_COMM_MODE_INFO])


def get_id(id_type: int = 0) -> bytes:
    return bytes([Cmd.GET_ID, _byte(id_type, "id_type")])


def set_mta(address: int, ext: int = 0) -> bytes:
    return bytes([Cmd.SET_MTA, 0, 0, _byte(ext, "ext")]) + le32(address)


def upload(length: int) -> bytes:
    return bytes([Cmd.UPLOAD, _byte(length, "length")])


def short_upload(length: int, address: int, ext: int = 0) -> bytes:
    return bytes([Cmd.SHORT_UPLOAD, _byte(length, "length"), 0, _byte(ext, "ext")]) + le32(
        address
    )


def download(data: bytes) -> bytes:
    data = bytes(data)
    return bytes([Cmd.DOWNLOAD, _byte(len(data), "length")]) + data


def short_download(address: int, data: bytes, ext: int = 0) -> bytes:
    data = bytes(data)
    header = bytes([Cmd.SHORT_DOWNLOAD, _byte(len(data), "length"), 0, _byte(ext, "ext")])
    return header + le32(address) + data


# --- response parsing ---------------------------------------------------------
class ConnectInfo(NamedTuple):
    resource: int
    comm_mode_basic: int
    max_cto: int
    max_dto: int
    protocol_layer_version: int
    transport_layer_version: int


def parse_connect(response: bytes) -> ConnectInfo:
    """Parse a positive CONNECT response (Intel byte order, i.e. COMM_MODE_BASIC bit 0 clear)."""
    if len(response) < 8 or response[0] != Pid.RES:
        raise ValueError(f"not a CONNECT response: {bytes(response).hex(' ')}")
    return ConnectInfo(
        resource=response[1],
        comm_mode_basic=response[2],
        max_cto=response[3],
        max_dto=response[4] | (response[5] << 8),
        protocol_layer_version=response[6],
        transport_layer_version=response[7],
    )


# --- XCP on Ethernet framing --------------------------------------------------
HEADER_LEN = 4


def frame(packet: bytes, ctr: int) -> bytes:
    """Prefix `packet` with the LEN/CTR header (both 16 bit little endian)."""
    if len(packet) > 0xFFFF:
        raise ValueError("packet too long for the LEN field")
    return struct.pack("<HH", len(packet), ctr & 0xFFFF) + bytes(packet)


def split_packets(datagram: bytes) -> List[Tuple[int, bytes]]:
    """Split a datagram into [(ctr, packet), ...]. Raises ValueError if malformed."""
    packets = []
    offset = 0
    while offset < len(datagram):
        if len(datagram) - offset < HEADER_LEN:
            raise ValueError("truncated XCP header")
        length, ctr = struct.unpack_from("<HH", datagram, offset)
        offset += HEADER_LEN
        if length == 0 or length > len(datagram) - offset:
            raise ValueError(f"bad LEN {length} with {len(datagram) - offset} bytes left")
        packets.append((ctr, bytes(datagram[offset : offset + length])))
        offset += length
    return packets


# --- clients ------------------------------------------------------------------
class _XcpClient:
    """Common behaviour; subclasses implement send(), recv() and drain()."""

    def __init__(self, timeout: float = DEFAULT_TIMEOUT_S):
        self.timeout = timeout
        self.connect_info: Optional[ConnectInfo] = None

    def send(self, packet: bytes) -> None:
        raise NotImplementedError

    def recv(self, timeout: Optional[float] = None) -> Optional[bytes]:
        raise NotImplementedError

    def drain(self) -> None:
        raise NotImplementedError

    def close(self) -> None:
        pass

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
        return False

    def command(self, packet: bytes, timeout: Optional[float] = None) -> Optional[bytes]:
        self.drain()
        self.send(packet)
        return self.recv(timeout)

    def request(self, packet: bytes, data_len: int = 0, timeout: Optional[float] = None) -> bytes:
        response = self.command(packet, timeout)
        if response is None:
            raise XcpError(f"no response to {bytes(packet).hex(' ')}")
        if len(response) == 0:
            raise XcpError(f"empty response to {bytes(packet).hex(' ')}", response=response)
        if response[0] == Pid.ERR:
            code = response[1] if len(response) > 1 else None
            raise XcpError(
                f"ERR {code if code is None else format(code, '#04x')} for {bytes(packet).hex(' ')}",
                code=code,
                response=response,
            )
        if response[0] != Pid.RES:
            raise XcpError(f"unexpected PID {response[0]:#04x}", response=response)
        if len(response) < 1 + data_len:
            raise XcpError(
                f"response too short ({len(response)} bytes, need {1 + data_len})",
                response=response,
            )
        return bytes(response[1 : 1 + data_len])

    def connect(self, mode: int = 0) -> ConnectInfo:
        payload = self.request(connect(mode), data_len=7)
        self.connect_info = parse_connect(bytes([Pid.RES]) + payload)
        return self.connect_info

    def disconnect(self) -> None:
        self.request(disconnect())


class XcpCanClient(_XcpClient):
    """XCP on CAN: one packet per frame, 11 bit identifiers, requests padded to 8 bytes.

    `bus` is a python-can bus (or anything with send()/recv(timeout=)). The caller owns it.
    """

    def __init__(self, bus, cmd_id: int = CMD_ID, res_id: int = RES_ID, timeout: float = DEFAULT_TIMEOUT_S):
        super().__init__(timeout)
        self._bus = bus
        self._cmd_id = cmd_id
        self._res_id = res_id

    def send(self, packet: bytes) -> None:
        if not 1 <= len(packet) <= CAN_MAX_CTO:
            raise ValueError(f"CAN packets must be 1..{CAN_MAX_CTO} bytes, got {len(packet)}")
        data = bytes(packet).ljust(CAN_MAX_CTO, b"\x00")
        self._bus.send(can.Message(arbitration_id=self._cmd_id, data=data, is_extended_id=False))

    def recv(self, timeout: Optional[float] = None) -> Optional[bytes]:
        deadline = time.monotonic() + (self.timeout if timeout is None else timeout)
        while True:
            msg = self._bus.recv(timeout=max(deadline - time.monotonic(), 0.0))
            if msg is None:
                return None
            if msg.arbitration_id == self._res_id and not msg.is_extended_id:
                return bytes(msg.data)
            if time.monotonic() >= deadline:
                return None

    def drain(self) -> None:
        for _ in range(_DRAIN_LIMIT):
            if self._bus.recv(timeout=0) is None:
                break


class XcpUdpClient(_XcpClient):
    """XCP on UDP: every packet carries a LEN/CTR header; one UDP socket connected to the slave."""

    def __init__(self, host: str, port: int = UDP_PORT, timeout: float = DEFAULT_TIMEOUT_S):
        super().__init__(timeout)
        self.host = host
        self.port = port
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._sock.connect((host, port))
        self._ctr = 0
        self.slave_ctr: Optional[int] = None  # CTR of the last received packet

    def close(self) -> None:
        self._sock.close()

    def send(self, packet: bytes) -> None:
        self.send_raw(frame(packet, self._ctr))
        self._ctr = (self._ctr + 1) & 0xFFFF

    def send_raw(self, datagram: bytes) -> None:
        """Send bytes unchanged, e.g. to test malformed headers."""
        self._sock.send(bytes(datagram))

    def recv_datagram(self, timeout: Optional[float] = None) -> Optional[bytes]:
        t = self.timeout if timeout is None else timeout
        try:
            if t > 0:
                self._sock.settimeout(t)
            else:
                self._sock.setblocking(False)
            return self._sock.recv(65535)
        except (socket.timeout, BlockingIOError):
            return None
        except ConnectionError:  # ICMP port unreachable: nothing is listening
            return None

    def recv(self, timeout: Optional[float] = None) -> Optional[bytes]:
        datagram = self.recv_datagram(timeout)
        if datagram is None:
            return None
        try:
            packets = split_packets(datagram)
        except ValueError as exc:
            raise XcpError(f"malformed datagram from slave: {exc}", response=datagram)
        if not packets:
            return None
        self.slave_ctr, packet = packets[0]
        return packet

    def drain(self) -> None:
        for _ in range(_DRAIN_LIMIT):
            if self.recv_datagram(0) is None:
                break

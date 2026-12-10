# *******************************************************************************
# Copyright (c) 2026 Contributors to the Eclipse Foundation
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""End-to-end XCP on CAN checks against the POSIX reference application."""

import time

import pytest
import udsoncan
from udsoncan import services as uds

from conftest import EXPECTED_CF01_PAYLOAD, SUPPORTED_DID, hexlify
from xcp_fixtures import xcp_can, xcp_can_connected  # noqa: F401
from xcp_helpers import (
    CALIB_ADDR,
    CALIB_SIZE,
    MEASUREMENT_ADDR,
    Err,
    Pid,
    connect,
    disconnect,
    download,
    get_status,
    set_mta,
    short_upload,
    synch,
    upload,
)


def _expect_error(client, packet, code):
    response = client.command(packet)
    assert response is not None
    assert response[:2] == bytes([Pid.ERR, code])


def test_connect_response(xcp_can):
    response = xcp_can.command(connect())
    assert response == bytes.fromhex("ff 01 80 08 08 00 01 01")
    assert xcp_can.command(disconnect())[0] == Pid.RES


def test_commands_are_ignored_while_disconnected(xcp_can):
    assert xcp_can.command(get_status(), timeout=0.1) is None

    xcp_can.connect()
    assert xcp_can.command(disconnect())[0] == Pid.RES
    assert xcp_can.command(get_status(), timeout=0.1) is None


def test_get_status(xcp_can_connected):
    response = xcp_can_connected.command(get_status())
    assert response is not None
    assert response[:6] == bytes.fromhex("ff 00 00 00 00 00")


def test_synch_and_unknown_command(xcp_can_connected):
    _expect_error(xcp_can_connected, synch(), Err.CMD_SYNCH)
    _expect_error(xcp_can_connected, bytes([0x00]), Err.CMD_UNKNOWN)


def test_short_upload_counter_increases(xcp_can_connected):
    client = xcp_can_connected
    first = client.command(short_upload(4, MEASUREMENT_ADDR))
    assert first is not None and first[0] == Pid.RES
    first_value = int.from_bytes(first[1:5], "little")

    deadline = time.monotonic() + 1.0
    while time.monotonic() < deadline:
        time.sleep(0.01)
        second = client.command(short_upload(4, MEASUREMENT_ADDR))
        assert second is not None and second[0] == Pid.RES
        delta = (int.from_bytes(second[1:5], "little") - first_value) & 0xFFFFFFFF
        if 0 < delta < 0x80000000:
            return
    pytest.fail("counter did not increase within one second")


def test_calibration_download_and_upload_round_trip(xcp_can_connected):
    client = xcp_can_connected
    calibration = bytes(range(1, 13))

    assert client.command(set_mta(CALIB_ADDR))[0] == Pid.RES
    first = client.command(upload(6))
    second = client.command(upload(6))
    assert first is not None and second is not None
    assert first[0] == Pid.RES and second[0] == Pid.RES
    original = first[1:7] + second[1:7]

    try:
        assert client.command(set_mta(CALIB_ADDR))[0] == Pid.RES
        assert client.command(download(calibration[:6]))[0] == Pid.RES
        assert client.command(download(calibration[6:]))[0] == Pid.RES

        assert client.command(set_mta(CALIB_ADDR))[0] == Pid.RES
        first = client.command(upload(6))
        second = client.command(upload(6))
        assert first is not None and second is not None
        assert first[0] == Pid.RES and second[0] == Pid.RES
        assert first[1:7] + second[1:7] == calibration
    finally:
        assert client.command(set_mta(CALIB_ADDR))[0] == Pid.RES
        assert client.command(download(original[:6]))[0] == Pid.RES
        assert client.command(download(original[6:]))[0] == Pid.RES


def test_memory_access_errors(xcp_can_connected):
    client = xcp_can_connected

    assert client.command(set_mta(MEASUREMENT_ADDR))[0] == Pid.RES
    _expect_error(client, download(b"\x01"), Err.WRITE_PROTECTED)

    assert client.command(set_mta(0x00030000))[0] == Pid.RES
    _expect_error(client, upload(1), Err.ACCESS_DENIED)

    assert client.command(set_mta(CALIB_ADDR + CALIB_SIZE - 1))[0] == Pid.RES
    _expect_error(client, upload(2), Err.ACCESS_DENIED)


def test_upload_length_must_fit_can_cto(xcp_can_connected):
    client = xcp_can_connected
    assert client.command(set_mta(CALIB_ADDR))[0] == Pid.RES
    _expect_error(client, upload(8), Err.OUT_OF_RANGE)


def test_uds_read_works_while_xcp_is_connected(xcp_can_connected, uds_client_factory):
    client = uds_client_factory.create(0x7E0, 0x7E8)
    try:
        request = uds.ReadDataByIdentifier.make_request(
            [SUPPORTED_DID], {SUPPORTED_DID: udsoncan.AsciiCodec(4)}
        )
        response = client.send_request(request)
        assert hexlify(response.get_payload()) == EXPECTED_CF01_PAYLOAD
    finally:
        client.close()

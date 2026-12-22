# *******************************************************************************
# Copyright (c) 2026 Contributors to the Eclipse Foundation
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""End-to-end XCP on UDP checks against the POSIX reference application."""

import pytest

from xcp_fixtures import xcp_udp, xcp_udp_connected  # noqa: F401
from xcp_helpers import (
    CALIB_ADDR,
    CALIB_SIZE,
    MEASUREMENT_ADDR,
    UDP_MAX_CTO,
    Err,
    Pid,
    XcpUdpClient,
    connect,
    disconnect,
    download,
    frame,
    get_status,
    parse_connect,
    set_mta,
    short_download,
    short_upload,
    synch,
    upload,
)

NO_RESPONSE_TIMEOUT_S = 0.2


def _expect_error(client, packet, code):
    response = client.command(packet)
    assert response == bytes([Pid.ERR, code])


def test_connect_response(xcp_udp):
    response = xcp_udp.command(connect())
    assert response == bytes.fromhex("ff 01 80 ff ff 00 01 01")
    info = parse_connect(response)
    assert info.max_cto == 0xFF
    assert info.max_dto == 0x00FF
    assert xcp_udp.command(disconnect()) == bytes([Pid.RES])


def test_commands_are_ignored_while_disconnected(xcp_udp):
    assert xcp_udp.command(get_status(), timeout=NO_RESPONSE_TIMEOUT_S) is None

    xcp_udp.connect()
    assert xcp_udp.command(disconnect()) == bytes([Pid.RES])
    assert xcp_udp.command(get_status(), timeout=NO_RESPONSE_TIMEOUT_S) is None


def test_get_status_has_exact_length(xcp_udp_connected):
    assert xcp_udp_connected.command(get_status()) == bytes.fromhex("ff 00 00 00 00 00")


def test_synch_and_unknown_command(xcp_udp_connected):
    _expect_error(xcp_udp_connected, synch(), Err.CMD_SYNCH)
    _expect_error(xcp_udp_connected, bytes([0x00]), Err.CMD_UNKNOWN)


def test_slave_counter_increments_per_response(xcp_udp_connected):
    client = xcp_udp_connected
    counters = []
    for _ in range(3):
        assert client.command(get_status()) is not None
        counters.append(client.slave_ctr)
    assert counters[1] == (counters[0] + 1) & 0xFFFF
    assert counters[2] == (counters[1] + 1) & 0xFFFF


def test_two_commands_in_one_datagram_are_answered_in_order(xcp_udp_connected):
    client = xcp_udp_connected
    client.drain()
    client.send_raw(frame(get_status(), 100) + frame(synch(), 101))

    first = client.recv()
    first_ctr = client.slave_ctr
    second = client.recv()
    second_ctr = client.slave_ctr

    assert first == bytes.fromhex("ff 00 00 00 00 00")
    assert second == bytes([Pid.ERR, Err.CMD_SYNCH])
    assert second_ctr == (first_ctr + 1) & 0xFFFF
    assert client.recv(timeout=NO_RESPONSE_TIMEOUT_S) is None


def test_short_download_and_short_upload_round_trip(xcp_udp_connected):
    client = xcp_udp_connected
    pattern = bytes(range(0xA0, 0xA0 + CALIB_SIZE))

    # 24 bytes: does not fit into a CAN frame
    assert client.command(short_download(CALIB_ADDR, pattern)) == bytes([Pid.RES])
    response = client.command(short_upload(CALIB_SIZE, CALIB_ADDR))
    assert response == bytes([Pid.RES]) + pattern

    assert client.command(short_download(CALIB_ADDR, bytes(CALIB_SIZE))) == bytes([Pid.RES])


def test_download_and_upload_with_mta_round_trip(xcp_udp_connected):
    client = xcp_udp_connected
    pattern = bytes(range(1, CALIB_SIZE + 1))

    assert client.command(set_mta(CALIB_ADDR)) == bytes([Pid.RES])
    assert client.command(download(pattern)) == bytes([Pid.RES])
    assert client.command(set_mta(CALIB_ADDR)) == bytes([Pid.RES])
    # one UPLOAD of CALIB_SIZE bytes is possible only because MAX_CTO is 255
    assert client.command(upload(CALIB_SIZE)) == bytes([Pid.RES]) + pattern

    assert client.command(short_download(CALIB_ADDR, bytes(CALIB_SIZE))) == bytes([Pid.RES])


def test_memory_access_errors(xcp_udp_connected):
    client = xcp_udp_connected

    assert client.command(set_mta(MEASUREMENT_ADDR)) == bytes([Pid.RES])
    _expect_error(client, download(b"\x01"), Err.WRITE_PROTECTED)

    assert client.command(set_mta(0x00030000)) == bytes([Pid.RES])
    _expect_error(client, upload(1), Err.ACCESS_DENIED)

    assert client.command(set_mta(CALIB_ADDR + CALIB_SIZE - 1)) == bytes([Pid.RES])
    _expect_error(client, upload(2), Err.ACCESS_DENIED)

    _expect_error(client, short_download(CALIB_ADDR + 1, bytes(CALIB_SIZE)), Err.ACCESS_DENIED)


def test_upload_length_must_fit_udp_cto(xcp_udp_connected):
    client = xcp_udp_connected
    assert client.command(set_mta(CALIB_ADDR)) == bytes([Pid.RES])
    _expect_error(client, upload(UDP_MAX_CTO), Err.OUT_OF_RANGE)


@pytest.mark.parametrize(
    "datagram",
    [
        pytest.param(bytes.fromhex("00 00 00 00"), id="len-zero"),
        pytest.param(bytes.fromhex("05 00 07 00 fd"), id="len-exceeds-payload"),
        pytest.param(bytes.fromhex("01 00"), id="two-byte-datagram"),
        pytest.param(bytes.fromhex("01 00 07"), id="three-byte-datagram"),
    ],
)
def test_malformed_datagram_gets_no_response_and_slave_stays_functional(xcp_udp_connected, datagram):
    client = xcp_udp_connected
    client.drain()
    client.send_raw(datagram)
    assert client.recv(timeout=NO_RESPONSE_TIMEOUT_S) is None

    assert client.command(get_status()) == bytes.fromhex("ff 00 00 00 00 00")


def test_malformed_tail_does_not_stop_the_valid_first_packet(xcp_udp_connected):
    client = xcp_udp_connected
    client.drain()
    client.send_raw(frame(get_status(), 1) + bytes.fromhex("09 00 02 00 fd"))

    assert client.recv() == bytes.fromhex("ff 00 00 00 00 00")
    assert client.recv(timeout=NO_RESPONSE_TIMEOUT_S) is None
    assert client.command(get_status()) == bytes.fromhex("ff 00 00 00 00 00")


def test_malformed_datagram_from_other_sender_does_not_take_over_the_session(xcp_udp_connected):
    client = xcp_udp_connected
    other = XcpUdpClient(client.host, client.port)
    try:
        other.send_raw(bytes.fromhex("00 00 00 00"))
        assert other.recv(timeout=NO_RESPONSE_TIMEOUT_S) is None

        assert client.command(get_status()) == bytes.fromhex("ff 00 00 00 00 00")
        assert other.recv(timeout=NO_RESPONSE_TIMEOUT_S) is None
    finally:
        other.close()


def test_response_goes_to_the_sender_of_the_last_valid_datagram(xcp_udp_connected):
    client = xcp_udp_connected
    other = XcpUdpClient(client.host, client.port)
    try:
        # The slave has one session: the other sender becomes the reply destination.
        assert other.command(get_status()) == bytes.fromhex("ff 00 00 00 00 00")
        assert client.recv(timeout=NO_RESPONSE_TIMEOUT_S) is None

        assert client.command(get_status()) == bytes.fromhex("ff 00 00 00 00 00")
    finally:
        other.close()

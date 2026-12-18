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
Unit tests of xcp_helpers.py and xcp_fixtures.py. They need no target: CAN uses a fake
bus, UDP a slave thread on 127.0.0.1, and `target_session` is replaced by a fake.

    cd test/pyTest && pytest xcp -k helpers
"""

import socket
import threading
import time
from collections import deque

import can
import pytest

import xcp_fixtures as xf
import xcp_helpers as x
from xcp_fixtures import xcp_can, xcp_can_connected, xcp_udp, xcp_udp_connected  # noqa: F401


@pytest.fixture(scope="session", autouse=True)
def once_per_pytest_run():
    """Overrides the conftest fixture: these tests must not start a target."""
    yield 1


@pytest.fixture(autouse=True)
def fresh_probe_cache(monkeypatch):
    monkeypatch.setattr(xf, "_xcp_available", {})


# --- fakes --------------------------------------------------------------------
class FakeBus:
    """recv() returns queued frames and None as soon as the queue is empty."""

    def __init__(self, responder=None):
        self.sent = []
        self.rx = deque()
        self.filters = None
        self.is_shutdown = False
        self._responder = responder

    def send(self, msg):
        self.sent.append(msg)
        if self._responder:
            self.rx.extend(self._responder(msg))

    def recv(self, timeout=None):
        return self.rx.popleft() if self.rx else None

    def set_filters(self, filters):
        self.filters = filters

    def shutdown(self):
        self.is_shutdown = True


def can_frame(data, arbitration_id=x.RES_ID, extended=False):
    return can.Message(
        arbitration_id=arbitration_id,
        data=bytes(data).ljust(8, b"\x00"),
        is_extended_id=extended,
    )


class FakeUdpSlave:
    """Answers each packet through handler(packet) -> list of response packets."""

    def __init__(self, handler):
        self._handler = handler
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._sock.bind(("127.0.0.1", 0))
        self._sock.settimeout(0.1)
        self.port = self._sock.getsockname()[1]
        self.received = []
        self._ctr = 0
        self._stop = False
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def _run(self):
        while not self._stop:
            try:
                data, addr = self._sock.recvfrom(65535)
            except socket.timeout:
                continue
            except OSError:
                return
            self.received.append(data)
            for _, packet in x.split_packets(data):
                for response in self._handler(packet):
                    self._sock.sendto(x.frame(response, self._ctr), addr)
                    self._ctr += 1

    def close(self):
        self._stop = True
        self._thread.join()
        self._sock.close()


@pytest.fixture()
def udp_slave_factory():
    slaves = []

    def make(handler):
        slaves.append(FakeUdpSlave(handler))
        return slaves[-1]

    yield make
    for slave in slaves:
        slave.close()


CONNECT_RESPONSE = bytes([0xFF, 0x01, 0x80, 0x08, 0x08, 0x00, 0x01, 0x01])


# --- builders and parsers -----------------------------------------------------
def test_helpers_le32_is_little_endian():
    assert x.le32(0x00010000) == bytes([0x00, 0x00, 0x01, 0x00])
    assert x.le32(0xAABBCCDD) == bytes([0xDD, 0xCC, 0xBB, 0xAA])


@pytest.mark.parametrize("value", [-1, 0x100000000])
def test_helpers_le32_rejects_out_of_range(value):
    with pytest.raises(ValueError):
        x.le32(value)


@pytest.mark.parametrize(
    "packet, expected",
    [
        (x.connect(), "ff 00"),
        (x.connect(1), "ff 01"),
        (x.disconnect(), "fe"),
        (x.get_status(), "fd"),
        (x.synch(), "fc"),
        (x.get_comm_mode_info(), "fb"),
        (x.get_id(), "fa 00"),
        (x.set_mta(x.CALIB_ADDR), "f6 00 00 00 00 00 02 00"),
        (x.set_mta(0x12345678, ext=1), "f6 00 00 01 78 56 34 12"),
        (x.upload(3), "f5 03"),
        (x.short_upload(4, x.MEASUREMENT_ADDR), "f4 04 00 00 00 00 01 00"),
        (x.download(b"\x01\x02"), "f0 02 01 02"),
        (x.short_download(x.CALIB_ADDR, b"\xaa"), "ed 01 00 00 00 00 02 00 aa"),
    ],
)
def test_helpers_packet_builders(packet, expected):
    assert packet.hex(" ") == expected


def test_helpers_builders_reject_values_that_do_not_fit_a_byte():
    with pytest.raises(ValueError):
        x.upload(256)
    with pytest.raises(ValueError):
        x.connect(-1)
    with pytest.raises(ValueError):
        x.download(bytes(256))
    with pytest.raises(ValueError):
        x.set_mta(0, ext=256)


def test_helpers_download_allows_empty_data_for_negative_tests():
    assert x.download(b"") == bytes([x.Cmd.DOWNLOAD, 0])


def test_helpers_parse_connect():
    info = x.parse_connect(CONNECT_RESPONSE)
    assert info == x.ConnectInfo(
        resource=x.Resource.CAL_PAG,
        comm_mode_basic=0x80,
        max_cto=8,
        max_dto=8,
        protocol_layer_version=1,
        transport_layer_version=1,
    )


def test_helpers_parse_connect_reads_max_dto_little_endian():
    assert x.parse_connect(bytes([0xFF, 1, 0x80, 255, 0x23, 0x01, 1, 1])).max_dto == 0x0123


@pytest.mark.parametrize("response", [b"", bytes([0xFF, 0x01]), bytes([0xFE, 0x20] + [0] * 6)])
def test_helpers_parse_connect_rejects_other_packets(response):
    with pytest.raises(ValueError):
        x.parse_connect(response)


# --- UDP framing --------------------------------------------------------------
def test_helpers_frame_header_is_little_endian_len_ctr():
    assert x.frame(b"\xff\x00", 0x0102).hex(" ") == "02 00 02 01 ff 00"
    assert x.frame(b"\xfd", 0x10001)[2:4] == b"\x01\x00"  # CTR wraps


def test_helpers_split_packets_returns_all_packets_in_order():
    datagram = x.frame(b"\xfd", 1) + x.frame(b"\xf5\x04", 2)
    assert x.split_packets(datagram) == [(1, b"\xfd"), (2, b"\xf5\x04")]


@pytest.mark.parametrize(
    "datagram",
    [
        b"\x01\x00",  # header cut off
        b"\x00\x00\x00\x00",  # LEN = 0
        b"\x05\x00\x00\x00\xfd",  # LEN larger than payload
    ],
)
def test_helpers_split_packets_rejects_malformed_datagrams(datagram):
    with pytest.raises(ValueError):
        x.split_packets(datagram)


# --- CAN client ---------------------------------------------------------------
def test_helpers_can_client_pads_to_eight_bytes_on_the_command_id():
    bus = FakeBus()
    x.XcpCanClient(bus).send(x.get_status())
    msg = bus.sent[0]
    assert msg.arbitration_id == x.CMD_ID
    assert not msg.is_extended_id
    assert bytes(msg.data) == bytes([0xFD] + [0] * 7)


@pytest.mark.parametrize("packet", [b"", bytes(9)])
def test_helpers_can_client_rejects_invalid_packet_length(packet):
    with pytest.raises(ValueError):
        x.XcpCanClient(FakeBus()).send(packet)


def test_helpers_can_client_command_returns_the_padded_response_frame():
    bus = FakeBus(lambda msg: [can_frame(CONNECT_RESPONSE)])
    assert x.XcpCanClient(bus).command(x.connect()) == CONNECT_RESPONSE


def test_helpers_can_client_ignores_frames_with_other_ids():
    bus = FakeBus(
        lambda msg: [
            can_frame(b"\x11", arbitration_id=0x123),
            can_frame(b"\x22", arbitration_id=x.RES_ID, extended=True),
            can_frame(b"\xff"),
        ]
    )
    assert x.XcpCanClient(bus).command(x.get_status())[0] == 0xFF


def test_helpers_can_client_command_returns_none_on_timeout():
    assert x.XcpCanClient(FakeBus(), timeout=0.01).command(x.get_status()) is None


def test_helpers_can_client_drops_stale_frames_before_sending():
    bus = FakeBus(lambda msg: [can_frame(b"\xff\x01")])
    bus.rx.append(can_frame(b"\xfe\x20"))  # left over from an earlier test
    assert x.XcpCanClient(bus).command(x.get_status())[:2] == b"\xff\x01"


def test_helpers_can_request_returns_data_after_the_pid():
    bus = FakeBus(lambda msg: [can_frame(b"\xff\x11\x12\x13")])
    assert x.XcpCanClient(bus).request(x.upload(3), data_len=3) == b"\x11\x12\x13"


def test_helpers_can_request_raises_with_the_error_code():
    bus = FakeBus(lambda msg: [can_frame(bytes([0xFE, x.Err.ACCESS_DENIED]))])
    with pytest.raises(x.XcpError) as info:
        x.XcpCanClient(bus).request(x.upload(1))
    assert info.value.code == x.Err.ACCESS_DENIED
    assert info.value.response[:2] == bytes([0xFE, 0x24])


def test_helpers_can_request_raises_without_code_on_timeout():
    with pytest.raises(x.XcpError) as info:
        x.XcpCanClient(FakeBus(), timeout=0.01).request(x.get_status())
    assert info.value.code is None


def test_helpers_can_request_raises_if_the_response_is_too_short():
    bus = FakeBus(lambda msg: [can_frame(b"\xff")])
    with pytest.raises(x.XcpError):
        x.XcpCanClient(bus).request(x.upload(1), data_len=8)  # a CAN frame has only 7 data bytes


def test_helpers_can_request_raises_xcp_error_for_an_empty_response():
    empty = can.Message(arbitration_id=x.RES_ID, data=b"", is_extended_id=False)
    bus = FakeBus(lambda msg: [empty])
    with pytest.raises(x.XcpError, match="empty response") as info:
        x.XcpCanClient(bus).request(x.get_status())
    assert info.value.code is None


def test_helpers_can_request_rejects_unknown_pids():
    bus = FakeBus(lambda msg: [can_frame(b"\xfd\x00")])
    with pytest.raises(x.XcpError):
        x.XcpCanClient(bus).request(x.get_status())


def test_helpers_can_connect_parses_and_stores_the_connect_info():
    bus = FakeBus(lambda msg: [can_frame(CONNECT_RESPONSE)])
    client = x.XcpCanClient(bus)
    info = client.connect()
    assert info.max_cto == 8
    assert client.connect_info == info


def test_helpers_can_disconnect_expects_a_positive_response():
    bus = FakeBus(lambda msg: [can_frame(b"\xff")])
    x.XcpCanClient(bus).disconnect()
    assert bus.sent[0].data[0] == x.Cmd.DISCONNECT


# --- UDP client ---------------------------------------------------------------
def test_helpers_udp_client_sends_len_ctr_header_with_incrementing_ctr(udp_slave_factory):
    slave = udp_slave_factory(lambda packet: [b"\xff"])
    with x.XcpUdpClient("127.0.0.1", slave.port) as client:
        client.command(x.get_status())
        client.command(x.synch())
    assert slave.received[0].hex(" ") == "01 00 00 00 fd"
    assert slave.received[1].hex(" ") == "01 00 01 00 fc"


def test_helpers_udp_client_returns_the_packet_and_remembers_the_slave_ctr(udp_slave_factory):
    slave = udp_slave_factory(lambda packet: [CONNECT_RESPONSE])
    with x.XcpUdpClient("127.0.0.1", slave.port) as client:
        assert client.command(x.connect()) == CONNECT_RESPONSE
        assert client.slave_ctr == 0
        client.command(x.connect())
        assert client.slave_ctr == 1


def test_helpers_udp_client_command_returns_none_on_timeout(udp_slave_factory):
    slave = udp_slave_factory(lambda packet: [])
    with x.XcpUdpClient("127.0.0.1", slave.port, timeout=0.05) as client:
        assert client.command(x.get_status()) is None


def test_helpers_udp_client_returns_none_if_nobody_listens():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))
    port = sock.getsockname()[1]
    sock.close()
    with x.XcpUdpClient("127.0.0.1", port, timeout=0.2) as client:
        assert client.command(x.connect()) is None


def test_helpers_udp_client_send_raw_keeps_the_datagram_unchanged(udp_slave_factory):
    slave = udp_slave_factory(lambda packet: [b"\xff"])
    datagram = x.frame(b"\xfd", 7) + x.frame(b"\xfc", 8)
    with x.XcpUdpClient("127.0.0.1", slave.port) as client:
        client.send_raw(datagram)
        first = client.recv_datagram()
        second = client.recv_datagram()
    assert slave.received == [datagram]
    assert x.split_packets(first) == [(0, b"\xff")]
    assert x.split_packets(second) == [(1, b"\xff")]


def test_helpers_udp_client_drops_stale_datagrams_before_sending(udp_slave_factory):
    slave = udp_slave_factory(lambda packet: [bytes([0xFF, packet[0]])])
    with x.XcpUdpClient("127.0.0.1", slave.port) as client:
        client.send_raw(x.frame(b"\xfd", 0))
        time.sleep(0.2)  # let the stale answer arrive
        assert client.command(x.synch()) == bytes([0xFF, x.Cmd.SYNCH])


def test_helpers_udp_client_recv_raises_for_a_malformed_datagram():
    server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server.bind(("127.0.0.1", 0))
    with x.XcpUdpClient("127.0.0.1", server.getsockname()[1]) as client:
        client.send_raw(b"\x00")
        _, addr = server.recvfrom(100)
        server.sendto(b"\x05\x00\x00\x00\xff", addr)
        with pytest.raises(x.XcpError):
            client.recv()
    server.close()


# --- fixtures (target_session replaced by a fake) -----------------------------
def slave_answer(first_byte):
    """What a minimal XCP slave answers: CONNECT and DISCONNECT only."""
    if first_byte == x.Cmd.CONNECT:
        return CONNECT_RESPONSE
    if first_byte == x.Cmd.DISCONNECT:
        return b"\xff"
    return None


def can_responder(msg):
    answer = slave_answer(msg.data[0])
    return [] if answer is None else [can_frame(answer)]


def udp_handler(packet):
    answer = slave_answer(packet[0])
    return [] if answer is None else [answer]


class FakeTargetInfo:
    socketcan = {"channel": "fake"}

    def __init__(self, udp_port):
        self.eth = {"ip_address": "127.0.0.1", "xcp_port": udp_port}


class FakeSession:
    target_name = "fake"

    def __init__(self, udp_port):
        self.target_info = FakeTargetInfo(udp_port)
        self.buses = []

    def capserial(self):
        return self

    def wait_for_boot_complete(self):
        return True

    def can_bus(self):
        self.buses.append(FakeBus(can_responder))
        return self.buses[-1]

    def target_ip_address(self):
        return "127.0.0.1"


@pytest.fixture()
def target_session(udp_slave_factory):
    return FakeSession(udp_slave_factory(udp_handler).port)


def test_helpers_fixture_xcp_can_probes_then_hands_over_a_filtered_client(xcp_can, target_session):
    bus = target_session.buses[0]
    assert bus.filters == [{"can_id": x.RES_ID, "can_mask": 0x7FF}]
    assert xcp_can.command(x.connect()) == CONNECT_RESPONSE
    assert [m.data[0] for m in bus.sent] == [x.Cmd.CONNECT, x.Cmd.DISCONNECT, x.Cmd.CONNECT]


def test_helpers_fixture_xcp_can_connected_has_connect_info(xcp_can_connected):
    assert xcp_can_connected.connect_info.max_cto == 8


def test_helpers_fixture_xcp_udp_uses_the_configured_port(xcp_udp):
    assert xcp_udp.command(x.connect()) == CONNECT_RESPONSE


def test_helpers_fixture_xcp_udp_connected_has_connect_info(xcp_udp_connected):
    assert xcp_udp_connected.connect_info.max_dto == 8


def test_helpers_require_xcp_skips_if_the_slave_is_silent(monkeypatch):
    monkeypatch.delenv(xf.XCP_REQUIRED_ENV, raising=False)
    with pytest.raises(pytest.skip.Exception):
        xf._require_xcp("t", "can", x.XcpCanClient(FakeBus(), timeout=0.01))


def test_helpers_require_xcp_fails_instead_of_skipping_if_required(monkeypatch):
    monkeypatch.setenv(xf.XCP_REQUIRED_ENV, "1")
    with pytest.raises(pytest.fail.Exception):
        xf._require_xcp("t", "can", x.XcpCanClient(FakeBus(), timeout=0.01))


def test_helpers_require_xcp_probes_once_per_target_and_transport():
    bus = FakeBus(can_responder)
    client = x.XcpCanClient(bus)
    xf._require_xcp("t", "can", client)
    probes = len(bus.sent)
    xf._require_xcp("t", "can", client)
    assert len(bus.sent) == probes


def test_helpers_probe_treats_an_empty_can_response_as_no_answer():
    empty = can.Message(arbitration_id=x.RES_ID, data=b"", is_extended_id=False)
    client = x.XcpCanClient(FakeBus(lambda msg: [empty]), timeout=0.01)
    assert xf._probe(client) is False


@pytest.mark.parametrize(
    "fixture_name, missing",
    [("xcp_can", "socketcan"), ("xcp_udp", "eth")],
)
def test_helpers_fixture_skips_without_transport_configuration(
    request, monkeypatch, target_session, fixture_name, missing
):
    monkeypatch.delenv(xf.XCP_REQUIRED_ENV, raising=False)
    setattr(target_session.target_info, missing, None)
    with pytest.raises(pytest.skip.Exception):
        request.getfixturevalue(fixture_name)


@pytest.mark.parametrize(
    "fixture_name, missing",
    [("xcp_can", "socketcan"), ("xcp_udp", "eth")],
)
def test_helpers_fixture_fails_without_transport_configuration_if_required(
    request, monkeypatch, target_session, fixture_name, missing
):
    monkeypatch.setenv(xf.XCP_REQUIRED_ENV, "1")
    setattr(target_session.target_info, missing, None)
    with pytest.raises(pytest.fail.Exception, match=missing):
        request.getfixturevalue(fixture_name)
    assert target_session.buses == []


class DisconnectClient:
    def __init__(self, error=None):
        self.error = error
        self.sent = []

    def send(self, packet):
        self.sent.append(packet)
        if self.error is not None:
            raise self.error


@pytest.mark.parametrize(
    "error", [OSError("socket closed"), can.CanError("bus off"), x.XcpError("bad frame")]
)
def test_helpers_quiet_disconnect_logs_expected_transport_failures(error, caplog):
    with caplog.at_level("WARNING", logger=xf.__name__):
        xf._quiet_disconnect(DisconnectClient(error))
    assert type(error).__name__ in caplog.text
    assert str(error) in caplog.text


def test_helpers_quiet_disconnect_does_not_hide_unexpected_failures():
    with pytest.raises(RuntimeError, match="unexpected internal failure"):
        xf._quiet_disconnect(DisconnectClient(RuntimeError("unexpected internal failure")))


@pytest.mark.parametrize("error", [None, OSError("socket closed")])
def test_helpers_teardown_cleans_up_after_disconnect(error):
    client = DisconnectClient(error)
    cleaned = []
    with xf._disconnect_then_cleanup(client, lambda: cleaned.append(True)):
        pass
    assert client.sent == [x.disconnect()]
    assert cleaned == [True]


def test_helpers_teardown_cleans_up_even_if_disconnect_raises_unexpectedly():
    cleaned = []
    with pytest.raises(RuntimeError, match="unexpected internal failure"):
        with xf._disconnect_then_cleanup(
            DisconnectClient(RuntimeError("unexpected internal failure")),
            lambda: cleaned.append(True),
        ):
            pass
    assert cleaned == [True]

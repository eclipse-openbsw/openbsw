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
xcp_fixtures.py - pytest fixtures for XCP integration tests.

conftest.py is shared with all other test areas, so these fixtures are not
registered there. Import them in the test module instead:

    from xcp_fixtures import xcp_can, xcp_udp  # noqa: F401

Fixtures (all depend on `target_session`, so tests run once per target)
    xcp_can            XcpCanClient on the target's SocketCAN channel, not connected
    xcp_udp            XcpUdpClient to the target's [eth] ip_address, not connected
    xcp_can_connected  xcp_can after CONNECT (client.connect_info is set)
    xcp_udp_connected  xcp_udp after CONNECT

Every fixture sends a fire-and-forget DISCONNECT on teardown.

Optional target configuration: `[eth] xcp_port = 5555` overrides the UDP port.

Targets that do not answer XCP (e.g. a board build without PLATFORM_SUPPORT_XCP)
make the test skip. Set XCP_REQUIRED=1 to fail instead, e.g. in CI for posix; this also
applies to a target without socketcan/eth configuration.
"""

import contextlib
import logging
import os

import can
import pytest

from xcp_helpers import (
    RES_ID,
    UDP_PORT,
    Pid,
    XcpCanClient,
    XcpError,
    XcpUdpClient,
    connect,
    disconnect,
)

XCP_REQUIRED_ENV = "XCP_REQUIRED"
_PROBE_ATTEMPTS = 3

_log = logging.getLogger(__name__)

# (target name, transport) -> bool, probed once per pytest run
_xcp_available = {}


def _probe(client):
    """True if the slave answers CONNECT. Leaves the slave disconnected."""
    for _ in range(_PROBE_ATTEMPTS):
        response = client.command(connect())
        if response and response[0] == Pid.RES:  # an empty response is not an answer
            client.command(disconnect())  # wait for the answer so it cannot leak into the test
            return True
    return False


def _connect(client):
    """CONNECT, retrying while a just restarted target does not answer yet."""
    for _ in range(_PROBE_ATTEMPTS - 1):
        if client.command(connect()):
            break
    client.connect()


def _skip_or_fail(message):
    if os.environ.get(XCP_REQUIRED_ENV) == "1":
        pytest.fail(message, pytrace=False)
    pytest.skip(message)


def _require_xcp(target_name, transport, client):
    key = (target_name, transport)
    if key not in _xcp_available:
        _xcp_available[key] = _probe(client)
    if not _xcp_available[key]:
        _skip_or_fail(f"target '{target_name}' does not answer XCP on {transport}")


def _quiet_disconnect(client):
    """Best-effort DISCONNECT. Transport failures are logged; anything else propagates."""
    try:
        client.send(disconnect())
    except (OSError, can.CanError, XcpError) as exc:
        _log.warning("XCP DISCONNECT during teardown failed: %s: %s", type(exc).__name__, exc)


@contextlib.contextmanager
def _disconnect_then_cleanup(client, cleanup):
    """Best-effort DISCONNECT on exit, then `cleanup()` even if the DISCONNECT raised."""
    with contextlib.ExitStack() as stack:
        stack.callback(cleanup)
        stack.callback(_quiet_disconnect, client)
        yield


@pytest.fixture()
def xcp_can(target_session):
    assert target_session.capserial().wait_for_boot_complete()
    if not target_session.target_info.socketcan:
        _skip_or_fail(f"target '{target_session.target_name}' has no socketcan configuration")
    bus = target_session.can_bus()
    client = XcpCanClient(bus)
    with _disconnect_then_cleanup(client, bus.shutdown):
        bus.set_filters([{"can_id": RES_ID, "can_mask": 0x7FF}])
        _require_xcp(target_session.target_name, "can", client)
        yield client


@pytest.fixture()
def xcp_udp(target_session):
    assert target_session.capserial().wait_for_boot_complete()
    if not target_session.target_info.eth:
        _skip_or_fail(f"target '{target_session.target_name}' has no eth configuration")
    client = XcpUdpClient(
        target_session.target_ip_address(),
        target_session.target_info.eth.get("xcp_port", UDP_PORT),
    )
    with _disconnect_then_cleanup(client, client.close):
        _require_xcp(target_session.target_name, "udp", client)
        yield client


@pytest.fixture()
def xcp_can_connected(xcp_can):
    _connect(xcp_can)
    return xcp_can


@pytest.fixture()
def xcp_udp_connected(xcp_udp):
    _connect(xcp_udp)
    return xcp_udp

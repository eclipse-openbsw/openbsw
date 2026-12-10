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
Interoperability of the XCP slave with the third-party master pyxcp.

pyxcp is optional (it is not in requirements.txt): the tests are skipped if it is not
installed. They run pyxcp_session.py with a generated pyxcp configuration, once per transport.
"""

import importlib.util
import subprocess
import sys
from pathlib import Path

import pytest

from xcp_fixtures import xcp_can, xcp_udp  # noqa: F401
from xcp_helpers import CMD_ID, RES_ID, UDP_PORT

SESSION_SCRIPT = Path(__file__).with_name("pyxcp_session.py")
SESSION_TIMEOUT_S = 60

pytestmark = pytest.mark.skipif(
    importlib.util.find_spec("pyxcp") is None, reason="pyxcp is not installed"
)


def _run_pyxcp_session(config_text, tmp_path):
    config = tmp_path / "pyxcp_config.py"
    config.write_text("c = get_config()  # noqa: F821\n" + config_text)
    result = subprocess.run(
        [sys.executable, str(SESSION_SCRIPT), "-c", str(config)],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=SESSION_TIMEOUT_S,
    )
    assert result.returncode == 0, f"pyxcp session failed:\n{result.stdout}\n{result.stderr}"


def test_pyxcp_over_can(xcp_can, target_session, tmp_path):
    channel = target_session.target_info.socketcan["channel"]
    _run_pyxcp_session(
        f"""
c.Transport.layer = "CAN"
c.Transport.Can.interface = "socketcan"
c.Transport.Can.channel = "{channel}"
c.Transport.Can.can_id_master = {CMD_ID:#x}
c.Transport.Can.can_id_slave = {RES_ID:#x}
c.Transport.Can.max_dlc_required = False
""",
        tmp_path,
    )


def test_pyxcp_over_udp(xcp_udp, target_session, tmp_path):
    port = target_session.target_info.eth.get("xcp_port", UDP_PORT)
    _run_pyxcp_session(
        f"""
c.Transport.layer = "ETH"
c.Transport.Eth.host = "{target_session.target_ip_address()}"
c.Transport.Eth.port = {port}
c.Transport.Eth.protocol = "UDP"
""",
        tmp_path,
    )

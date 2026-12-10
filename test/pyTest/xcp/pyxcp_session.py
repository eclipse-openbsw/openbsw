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
pyxcp session against the reference application, run by test_xcp_pyxcp.py as a subprocess
(pyxcp parses sys.argv and keeps global configuration state). Not a test module itself.

    python pyxcp_session.py -c <pyxcp configuration file>

Exits with 0 if every check passed.
"""

import struct
import time

from pyxcp.cmdline import ArgumentParser

COUNTER_ADDR = 0x00010000
CALIB_ADDR = 0x00020000
CALIB_SIZE = 16


def read(x, address, length):
    # One response carries at most MAX_CTO - 1 bytes and the slave has no block transfer.
    chunk = x.slaveProperties.maxCto - 1
    data = b""
    for offset in range(0, length, chunk):
        data += bytes(x.shortUpload(min(chunk, length - offset), address + offset))
    return data


def write(x, address, data):
    # DOWNLOAD carries at most MAX_CTO - 2 bytes and advances the MTA.
    chunk = x.slaveProperties.maxCto - 2
    x.setMta(address)
    for offset in range(0, len(data), chunk):
        x.download(data[offset : offset + chunk])


def main():
    ap = ArgumentParser(description="OpenBSW XCP pyxcp session")
    with ap.run() as x:
        x.connect()
        try:
            status = x.getStatus()
            assert status is not None, "GET_STATUS failed"

            first = struct.unpack("<I", read(x, COUNTER_ADDR, 4))[0]
            time.sleep(0.2)
            second = struct.unpack("<I", read(x, COUNTER_ADDR, 4))[0]
            assert second > first, f"counter does not increment ({first} -> {second})"

            pattern = bytes(range(1, CALIB_SIZE + 1))
            write(x, CALIB_ADDR, pattern)
            x.setMta(CALIB_ADDR)
            chunk = x.slaveProperties.maxCto - 1
            uploaded = bytes(x.upload(min(chunk, CALIB_SIZE)))
            assert uploaded == pattern[: len(uploaded)], "upload after setMta does not match"
            assert read(x, CALIB_ADDR, CALIB_SIZE) == pattern, "calibration round trip failed"
        finally:
            write(x, CALIB_ADDR, bytes(CALIB_SIZE))
            x.disconnect()
    print("pyxcp session passed")


if __name__ == "__main__":
    main()

/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

// XcpUdpSystem owns a real ::udp::LwipDatagramSocket, so this test executable links the
// real lwip stack. lwip's sys_now() calls getSystemTimeMs32Bit(), which none of these tests
// exercise or verify; this stub satisfies the linker without pulling in the full bsp mock.

#include <cstdint>

extern "C" uint32_t getSystemTimeMs32Bit(void) { return 0U; }

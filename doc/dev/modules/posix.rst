..
   *******************************************************************************
   Copyright (c) 2024 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

Posix
=====

Reference application CAN configuration
---------------------------------------

The ``posix-freertos`` and ``posix-threadx`` presets use classic CAN on
``vcan0``. To build FreeRTOS with an FD-enabled CAN transceiver, use::

    cmake --preset posix-freertos-canfd
    cmake --build --preset posix-freertos-canfd

``PLATFORM_CAN0_USE_FD`` defaults to ``OFF`` and respects explicit CMake cache
values. Both configurations enable the reference application's XCP CAN demo:
commands use identifier ``0x550`` and responses use ``0x551``. XCP packets remain
eight bytes maximum, including with the FD-enabled transceiver.

BSP
---

.. toctree::
    :maxdepth: 1
    :glob:

    ../../../platforms/posix/bsp/**/doc/index

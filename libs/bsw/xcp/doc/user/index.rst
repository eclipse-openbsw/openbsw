..
   *******************************************************************************
   Copyright (c) 2026 Contributors to the Eclipse Foundation

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

User Documentation
==================

This page shows how to add an XCP slave to an application. The concepts are described in
:ref:`xcp`.

Integration
-----------

An XCP slave is made of three objects:

1. an ``XcpMemoryMap`` that lists the memory the master may access,
2. a transport (``XcpOnCanTransport`` or ``XcpOnUdpTransport``),
3. an ``XcpSlave`` that connects the transport and the memory map.

``XcpSlave`` and the transport only keep references, so the objects they refer to must outlive
them. With one transport they can be members of one lifecycle component. If separate transport
components share a map, its owner and backing data must outlive both components. The transports
and slaves are best created in ``run()`` and destroyed in ``shutdown()``, as shown in
:ref:`xcp_lifecycle_example`. The lifecycle manager initializes a level only once, but it may run
and shut down components several times.

Memory map
++++++++++

.. code-block:: cpp

    #include <xcp/XcpMemoryMap.h>

    // Data the master may inspect and change.
    static uint8_t calibData[16];
    // Data the master may only read.
    static uint32_t counter;

    static ::xcp::XcpMemoryRegion const regions[] = {
        {0x00010000U, ::etl::span<uint8_t>(reinterpret_cast<uint8_t*>(&counter), sizeof(counter)), false},
        {0x00020000U, ::etl::span<uint8_t>(calibData), true},
    };

    ::xcp::XcpMemoryMap memoryMap{::etl::span<::xcp::XcpMemoryRegion const>(regions)};

The addresses ``0x00010000`` and ``0x00020000`` are the addresses the master uses. They are
independent of where ``counter`` and ``calibData`` are located in memory.

XCP on CAN
++++++++++

.. code-block:: cpp

    #include <xcp/XcpSlave.h>
    #include <xcp/can/XcpOnCanTransport.h>

    // rxId: identifier of commands from the master, txId: identifier of the responses
    ::xcp::XcpOnCanTransport canTransport{*canTransceiver, 0x550U, 0x551U};
    ::xcp::XcpSlave canSlave{canTransport, memoryMap};

    // lifecycle run(): the CAN transceiver must be open
    canTransport.start(canSlave);

    // lifecycle shutdown()
    canTransport.stop();

``start()`` adds the transport as a frame listener to the transceiver and ``stop()`` removes it
again. The listener only accepts the identifier ``rxId``.

XCP on UDP
++++++++++

.. code-block:: cpp

    #include <xcp/XcpLogger.h>
    #include <xcp/XcpSlave.h>
    #include <xcp/udp/XcpOnUdpTransport.h>

    #include <lwipSocket/udp/LwipDatagramSocket.h>

    ::udp::LwipDatagramSocket socket;
    ::xcp::XcpOnUdpTransport udpTransport{socket};
    ::xcp::XcpSlave udpSlave{udpTransport, memoryMap};

    // lifecycle run(): the network interface must be up
    if (!udpTransport.start(udpSlave, ::ip::make_ip4(0U), 5555U))
    {
        // The transport has detached itself from the socket again. Continue without XCP on UDP;
        // start() may be called again later.
        ::util::logger::Logger::error(::util::logger::XCP, "XCP on UDP disabled: bind failed");
    }

    // lifecycle shutdown()
    udpTransport.stop();

CAN and UDP can be used at the same time. Use one ``XcpSlave`` per transport and let both refer to
the same memory map. The reference application does so when Ethernet is available.

Lost responses and retries
++++++++++++++++++++++++++

A successful ``DOWNLOAD`` or ``SHORT_DOWNLOAD`` writes the memory and advances the memory
transfer address (MTA) before its response reaches ``sendPacket()``. If that send fails, the
write already happened even though the master never sees the positive response. A master that
retries after a missing response must first restore the original MTA with ``SET_MTA``; replaying
the same ``DOWNLOAD`` without doing so would write to the address following the original one. A
missing response does not by itself mean the original write failed.

Adding another transport
++++++++++++++++++++++++

A new transport implements ``IXcpTransport``. For every XCP packet it receives it calls
``IXcpPacketHandler::packetReceived()`` with the packet without any header of the transport. The
slave then calls ``sendPacket()`` with each response. A transport implementation should log its
own reason when ``sendPacket()`` fails; ``XcpSlave`` does not log a generic failure on top of it.

.. _xcp_lifecycle_example:

Lifecycle example: reference application
----------------------------------------

The reference application contains separate ``XcpSystem`` (CAN) and
``XcpUdpSystem`` (UDP, when ``PLATFORM_SUPPORT_ETHERNET`` is set) lifecycle components, both added
at level 6 when ``PLATFORM_SUPPORT_XCP`` is enabled. The POSIX CAN system is registered at level 2
and Ethernet starts at level 5, so the transceiver and network interface are available before XCP
runs. ``XcpSystem`` runs its lifecycle and CAN listener operations in ``TASK_CAN``;
``XcpUdpSystem`` runs socket setup/teardown and UDP callbacks in ``TASK_ETHERNET``, as required by
the lwIP socket API.

.. sourceinclude:: ../../../executables/referenceApp/application/src/systems/XcpSystem.cpp
    :language: c++
    :start-after: EXAMPLE_START XcpSystem
    :end-before: EXAMPLE_END XcpSystem

The shared ``XcpSharedMemory`` exposes two demo regions by default: a read-only 32-bit counter at
address ``0x00010000`` and 16 writable calibration bytes at address ``0x00020000``. The counter
increments every 10 ms. CAN commands use identifier ``0x550`` and responses ``0x551``; UDP binds
port 5555. Each transport has an independent session and both use the same memory map. If the CAN
transceiver is unavailable or the UDP bind fails, the corresponding component logs an error and the
other transport can continue (an invalid memory configuration, see below, stops both). The memory
map and counter increment use the same ``IXcpMemoryLock``, so an individual read or write is not
torn across the CAN and Ethernet contexts. When CAN cannot start, the UDP component owns the
counter timer. A calibration update spanning several commands is not atomic: writes from two
masters can still be mixed.

The components are registered like this; the default constructors use the values above:

.. sourceinclude:: ../../../executables/referenceApp/application/src/app/app.cpp
    :language: c++
    :start-after: EXAMPLE_START XcpWiring
    :end-before: EXAMPLE_END XcpWiring

The POSIX presets ``posix-freertos`` and ``posix-threadx`` use classic CAN. The preset
``posix-freertos-canfd`` builds with a CAN FD capable ``CAN_0`` transceiver; XCP still uses 8 byte
packets there.

.. _xcp_startup_configuration:

Startup configuration
---------------------

The integrator can change the CAN bus and identifiers, the UDP address and port, the exposed memory
and the period of the demo counter without editing the module. The settings are plain structures
from ``systems/XcpConfig.h`` whose members default to the demo values. They are passed to the
constructors before the lifecycle starts; each component copies them, and they stay fixed for the
lifetime of the system. Settings cannot be changed while XCP runs.

.. list-table::
   :header-rows: 1
   :widths: 25 20 55

   * - Structure
     - Passed to
     - Settings and defaults
   * - ``XcpCanConfig``
     - ``XcpSystem``
     - ``busId`` (``CAN_0``), ``commandId`` (``0x550``), ``responseId`` (``0x551``)
   * - ``XcpUdpConfig``
     - ``XcpUdpSystem``
     - ``bindAddress`` (any address), ``port`` (5555)
   * - ``XcpMemoryConfig``
     - ``XcpSharedMemory``
     - ``regions``, ``lock``, ``counter``, ``counterPeriodMs`` (10); no default regions: the default
       constructor of ``XcpSharedMemory`` exposes the demo layout instead

.. code-block:: cpp

    #include <array>
    #include <systems/XcpConfig.h>

    static uint32_t customCounter = 0U;
    static std::array<uint8_t, 32> customCalibration{};
    static std::array<::xcp::XcpMemoryRegion, 2> const customRegions{
        {{0x40000000U,
          ::etl::span<uint8_t>(customCalibration.data(), customCalibration.size()),
          true},
         {0x40001000U,
          ::etl::span<uint32_t, 1>(&customCounter, 1U).reinterpret_as<uint8_t>(),
          false}}};

    ::systems::XcpMemoryConfig customMemory;
    customMemory.regions =
        ::etl::span<::xcp::XcpMemoryRegion const>(customRegions.data(), customRegions.size());
    customMemory.counter         = &customCounter;
    customMemory.counterPeriodMs = 20U;

    ::systems::XcpCanConfig customCan;
    customCan.commandId  = 0x560U;
    customCan.responseId = 0x561U;

    ::systems::XcpUdpConfig customUdp;
    customUdp.port = 5556U;

The structures are then passed to ``XcpSharedMemory(customMemory)``, ``XcpSystem(context,
canSystem, sharedMemory, customCan)`` and ``XcpUdpSystem(context, xcpSystem, sharedMemory,
customUdp)``. The UDP component receives the CAN component instead of the CAN settings: it asks
``XcpSystem::canStart()`` whether XCP on CAN runs, and only takes over the counter timer when it
does not.

Lifetimes
+++++++++

Everything a configuration points to belongs to the integrator and has to outlive
``XcpSharedMemory`` and both systems: the array of regions, the memory behind each region, the
counter and a supplied lock. This is the contract of ``XcpMemoryMap``. In the reference application
all of it has static storage duration. Execution contexts are not configurable: CAN runs in
``TASK_CAN`` and UDP in ``TASK_ETHERNET``.

If the exposed memory is also used by other code or other contexts, supply an ``IXcpMemoryLock``
in ``XcpMemoryConfig::lock`` and take the same lock in that code. Without one, an
``async::LockType`` based lock is used. The counter is incremented under the same lock.

Validation and failures
+++++++++++++++++++++++

The rules that do not depend on the running system are checked by ``checkRegions()``,
``checkCanIds()``, ``checkUdpPort()`` and ``checkCounterPeriod()`` in ``xcp/XcpConfigCheck.h``:
there is at least one region, every region has memory and fits into the 32 bit address space,
regions do not overlap (the memory map would return the first match), both CAN identifiers are
distinct 11 bit values, the UDP port is not zero, and the period of a counter is not zero.
Invalid settings are never replaced by defaults. Instead the affected part stays inactive, an error
is logged and the lifecycle transition still completes:

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Problem
     - Effect
   * - Invalid ``XcpMemoryConfig``
     - Nothing starts: no transport and no counter, because both transports share the memory.
   * - Invalid CAN identifiers, or no transceiver for ``busId``
     - XCP on CAN stays inactive; UDP can still run.
   * - UDP port zero, or the bind fails (address not local, port in use)
     - XCP on UDP stays inactive; CAN can still run.

A transport that starts is therefore always fully configured. The counter runs only if the memory
settings are valid, a counter is configured and at least one transport started.

Logging
-------

The module logs with the logger component ``XCP``, declared in ``xcp/XcpLogger.h``. An application
has to register the component in its logger configuration, for example with
``LOGGER_COMPONENT_MAPPING_INFO(_DEBUG, XCP, ...)`` as the reference application does.

.. list-table::
   :header-rows: 1
   :widths: 15 85

   * - Level
     - Messages
   * - Info
     - ``CONNECT`` and ``DISCONNECT``.
   * - Debug
     - Every error response, with the command code and the error code.
   * - Warning
     - A CAN or UDP packet that could not be sent (transceiver or socket error, invalid length),
       and a UDP datagram or packet that was dropped (too large, incomplete header, invalid length).

Trying it with virtual interfaces
---------------------------------

On Linux, an application with the identifiers of the examples above can be tested with a virtual
CAN interface and the tools of ``can-utils``:

.. code-block:: bash

    sudo modprobe vcan
    sudo ip link add dev vcan0 type vcan
    sudo ip link set vcan0 mtu 16
    sudo ip link set up vcan0

Start the application (for the reference application see :ref:`setup_posix_build`; the
``posix-freertos`` preset already contains XCP on CAN) and send commands from a second terminal:

.. code-block:: bash

    candump vcan0 &
    cansend vcan0 550#FF00      # CONNECT
    cansend vcan0 550#FE        # DISCONNECT

The response to ``CONNECT`` is ``551#FF01800808000101``: positive response, CAL/PAG resource,
``MAX_CTO`` 8, ``MAX_DTO`` 8 and version 1 of the protocol and the transport layer.

For XCP on UDP, the application needs a network interface. The script
``tools/enet/bring-up-ethernet.sh`` sets up the virtual interface used by the reference
application. A ``CONNECT`` can then be sent from Python:

.. code-block:: python

    import socket

    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(1)
    # header: LEN = 2, CTR = 0, then the packet FF 00
    s.sendto(bytes([2, 0, 0, 0, 0xFF, 0x00]), ("192.168.0.201", 5555))
    print(s.recvfrom(300)[0].hex(" "))

A tool such as `pyxcp <https://github.com/christoph2/pyxcp>`_ can be used as a complete master.
pyxcp is optional external software, licensed under LGPL-3.0-or-later. It is not bundled by
this module and is not a build or runtime dependency.

Unit tests
----------

The tests of the module are built with the unit test configuration:

.. code-block:: bash

    cmake --preset tests-posix-debug
    cmake --build --preset tests-posix-debug --target xcpTest
    ctest --preset tests-posix-debug -L xcpTest

With Bazel:

.. code-block:: bash

    bazel test //libs/bsw/xcp:xcp_test

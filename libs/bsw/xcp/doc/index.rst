..
   *******************************************************************************
   Copyright (c) 2026 Contributors to the Eclipse Foundation

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _xcp:

xcp - Measurement and Calibration
=================================

Overview
--------

XCP is a protocol that lets a measurement and calibration tool (the *master*) read and write the
memory of an ECU (the *slave*) while the ECU is running. It is standardized by ASAM as
*ASAM MCD-1 XCP*. The standard itself is not part of this repository, and this documentation
describes the behavior of the implementation, not conformance to the standard.

The ``xcp`` module provides the slave side:

* a transport independent protocol layer that decodes commands and builds responses
  (``XcpSlave``),
* a memory map that decides which parts of the ECU memory the master may access
  (``XcpMemoryMap``),
* XCP on CAN (``XcpOnCanTransport``) and XCP on Ethernet using UDP (``XcpOnUdpTransport``).

Unlike ``docan``, XCP on CAN does not use ISO 15765-2 segmentation and therefore does not depend on
``docan`` or ``transport``: every XCP packet is carried in exactly one CAN frame.

Features
--------

The module implements a small subset of XCP that is sufficient for polling based calibration:
connect, read and write memory, query status. Multi-byte parameters use Intel (little endian) byte
order and the address granularity is one byte.

.. list-table:: Supported commands
   :header-rows: 1
   :widths: 25 12 63

   * - Command
     - Code
     - Behaviour
   * - ``CONNECT``
     - ``0xFF``
     - Starts a session and resets the memory transfer address (MTA). The response announces the
       CAL/PAG resource, ``MAX_CTO``, ``MAX_DTO`` and protocol and transport layer version 1.
   * - ``DISCONNECT``
     - ``0xFE``
     - Ends the session.
   * - ``GET_STATUS``
     - ``0xFD``
     - Reports an idle session without DAQ and without protected resources.
   * - ``SYNCH``
     - ``0xFC``
     - Answered with the error ``ERR_CMD_SYNCH``.
   * - ``GET_COMM_MODE_INFO``
     - ``0xFB``
     - Reports that neither block mode nor interleaved mode is available.
   * - ``GET_ID``
     - ``0xFA``
     - Reports that no identification string is available (length 0).
   * - ``SET_MTA``
     - ``0xF6``
     - Sets the MTA to an address and address extension.
   * - ``UPLOAD``
     - ``0xF5``
     - Reads 1 to ``MAX_CTO - 1`` bytes at the MTA and advances the MTA.
   * - ``SHORT_UPLOAD``
     - ``0xF4``
     - Like ``UPLOAD`` with an explicit address. Also advances the MTA.
   * - ``DOWNLOAD``
     - ``0xF0``
     - Writes 1 to ``MAX_CTO - 2`` bytes at the MTA and advances the MTA.
   * - ``SHORT_DOWNLOAD``
     - ``0xED``
     - Like ``DOWNLOAD`` with an explicit address, 1 to ``MAX_CTO - 8`` bytes. With the 8 byte
       packets of classic CAN no data fits, so this command is only usable on UDP.

``MAX_CTO`` is the size of the largest command or response packet (a *command transfer object*).
It is 8 on CAN and 255 on UDP.

Behaviour of the slave:

* A slave that is not connected ignores everything except ``CONNECT``; it does not answer.
* A command that is shorter than required is answered with ``ERR_CMD_SYNTAX``, an unknown command
  with ``ERR_CMD_UNKNOWN`` and an invalid length with ``ERR_OUT_OF_RANGE``.
* Memory accesses are checked against the memory map (see below). An access outside the map is
  answered with ``ERR_ACCESS_DENIED``, a write to a read-only region with ``ERR_WRITE_PROTECTED``.

Not implemented yet: cyclic measurement (DAQ), resource protection by seed and key, calibration
page switching, checksums, block transfer, programming and a second master at the same time.

Architecture
------------

.. uml:: xcp_architecture.puml
    :scale: 100%

``XcpSlave`` is the protocol layer. It implements ``IXcpPacketHandler`` and sends its responses
through an ``IXcpTransport``. A transport hands every received packet to the handler and reports
its limits (``getMaxCto()``, ``getMaxDto()``). This separation means that the same protocol code
serves CAN and UDP, and that further transports can be added without changing ``XcpSlave``.

Each transport needs its own ``XcpSlave`` instance, so the sessions on CAN and on UDP are
independent. Several slaves may share one ``XcpMemoryMap``.

A command is processed completely inside ``IXcpPacketHandler::packetReceived()``, and the response
is sent from there as well:

.. uml:: xcp_sequence.puml
    :scale: 100%

Memory map
----------

XCP addresses are 32 bit values that the master takes from its description of the ECU (the A2L
file). They are *logical* addresses and are mapped to real memory by the integrator, so the same
description works on 32 bit and 64 bit targets.

An ``XcpMemoryMap`` is built from a list of ``XcpMemoryRegion``\ s. Each region has a start
address, the memory behind it and a flag whether it is writable. A read or write is only allowed if
it lies completely inside one region and uses address extension 0. This way the master can never
reach memory that the integrator has not exposed explicitly.

An ``XcpMemoryMap`` can be given an optional ``IXcpMemoryLock``. It is locked around each
accepted copy and not for rejected accesses; see :ref:`xcp_execution_context`.

XCP on CAN
----------

``XcpOnCanTransport`` registers as a ``::can::ICANFrameListener`` at an ``ICanTransceiver``.

* The master sends commands on the CAN identifier given as ``rxId`` and the slave answers on
  ``txId``. Both are 11 bit identifiers.
* A frame carries one packet. Frames of the slave are always padded with ``0x00`` to 8 bytes. The
  length of a response depends on the command and not on the length of the request: for example,
  a two byte ``UPLOAD`` request is answered with the response code followed by the requested number
  of data bytes, and a positive acknowledge consists of one byte. A master has to use the
  response length that belongs to the command and ignore the padding.
* ``MAX_CTO`` and ``MAX_DTO`` are 8. CAN FD is not supported.
* Frames with another identifier are ignored.

XCP on UDP
----------

``XcpOnUdpTransport`` uses an ``::udp::AbstractDatagramSocket``.

* Each packet is preceded by a 4 byte header with the packet length (``LEN``) and a counter
  (``CTR``), both 16 bit little endian. A datagram may contain several packets, which are processed
  in order.
* The slave counts its own ``CTR`` from 0 for every packet it sends. The counter of the master is
  read but not checked.
* Packets of a datagram are processed in order. If a packet is malformed (length 0, a length that
  exceeds the datagram, or an incomplete header), it and the rest of the datagram are dropped;
  packets in front of it have already been processed.
* Responses go to the source address and port of the last datagram whose first packet was well
  formed. A datagram that is dropped as a whole (too large or malformed first packet) never
  changes this destination. No master address has to be configured, but only one master is
  supported at a time.
* ``MAX_CTO`` and ``MAX_DTO`` are 255. A datagram that is larger than one packet with header is
  dropped.
* If ``start()`` fails because the socket cannot be bound, the transport detaches itself from the
  socket again, so ``start()`` can be called again later.

.. _xcp_execution_context:

Execution context
-----------------

The module does not create tasks or timers. Commands are executed in the context in which the
transport delivers a frame or datagram, that is, in the context of the CAN transceiver listener or
of the socket. Data that is exposed through the memory map and also accessed from another task is
read and written by the slave with plain memory copies. If the memory map is created without an
``IXcpMemoryLock``, these copies are not synchronized: such data must then only be accessed from
the same execution context as the transport (for example the same async context). Pass an
``IXcpMemoryLock`` to ``XcpMemoryMap`` to hold a lock during each copy; the application code that
touches the same memory has to take the same lock, and the lock must only be held for a short time
because it is taken for every single access. The size or type of the data does not make an
unsynchronized access from another task safe. Several transports that run in different contexts
and share one memory map need the lock as well.

The UDP transport calls the socket API (``bind()``, ``close()``, ``send()``) from ``start()``,
``stop()`` and the datagram callback. If the socket API is not thread-safe, as with lwIP, call
``start()`` and ``stop()`` from the context in which the socket delivers datagrams.

Security
--------

XCP has no access control in the protocol layer beyond the optional seed and key mechanism, which is
not implemented yet. The memory map is therefore the only protection: expose as little as
necessary, mark everything that must not change as read-only, and do not enable the module on
platforms where an unauthenticated master must not reach the data.

References
----------

* *ASAM MCD-1 XCP*, Part 2 (Protocol Layer Specification) and Part 3 (Transport Layer
  Specifications), available from ASAM. This module has not been verified against them.

.. toctree::
   :maxdepth: 2

   user/index

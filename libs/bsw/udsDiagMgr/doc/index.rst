..
   *******************************************************************************
   Copyright (c) 2026 KPIT Technologies Ltd

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _udsDiagMgr:

udsDiagMgr - Diagnostic Manager
================================

Overview
--------

``udsDiagMgr`` provides ``DiagManager``, the single entry point for diagnostic
functionality in an application. It is used by application components to
report faults, by the UDS services $14 (ClearDiagnosticInformation), $19
(ReadDTCInformation) and $85 (ControlDTCSetting) to query and control DTC
state, by ReadDataByIdentifier ($22) to expose health telemetry DIDs, and by
cloud or service-tool diagnostic backends.

Features
--------

The module offers:

- Fault reporting (``reportFault``, ``clearFault``) and DTC status/count
  queries for application components.
- Event registration with a debounce configuration, forwarded to
  ``UdsEventManager``.
- UDS query APIs consumed by $14/$19/$85: DTC list retrieval, freeze frame and
  extended data retrieval, clearing all DTCs, and enabling/disabling DTC
  setting.
- A feature-inhibition interface so application functions can be disabled
  while a mapped DTC is confirmed.
- A suppression mask to mute individual events at runtime.
- System health telemetry counters (watchdog resets, unexpected resets,
  stack-overflow events, storage fill percentage).
- Fault notification callbacks invoked whenever a DTC status changes.

Architecture
------------

``DiagManager`` owns ``UdsEventManager`` and ``FaultManager`` as static,
heap-free value members. ``init()`` is kept separate from construction: since
``DiagManager`` is typically a static/global object, its constructor runs
during static initialization before storage and time-provider drivers are
guaranteed to be available. ``init()`` performs the storage load and CRC
validation and must be called during ``UdsSystem::init()``, after platform
drivers are up. ``mainFunction()`` must be called periodically (every 10 ms)
from ``UdsSystem::execute()`` to drive time-based debounce algorithms and
health telemetry bookkeeping.

``DiagManager`` is not thread-safe: all methods must be called from a single
task, the UDS task in the reference integration. Reporting faults from other
tasks or ISRs requires routing them through a middleware queue processed on
the UDS task.

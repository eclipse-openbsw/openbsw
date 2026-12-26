..
   *******************************************************************************
   Copyright (c) 2026 KPIT Technologies Ltd

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _udsFaultMgr:

udsFaultMgr - Fault Manager
============================

Overview
--------

``udsFaultMgr`` provides ``FaultManager``, which owns the DTC lifecycle:
status tracking, freeze frame and extended data capture, aging/healing,
CRC-protected storage persistence and feature inhibition. It is driven by
``UdsEventManager`` qualification callbacks and queried by ``DiagManager`` to
serve the UDS $14/$19/$85 services.

Features
--------

The module offers:

- DTC status tracking via ``onEventConfirmed``/``onEventPassed``/
  ``onEventPrefailed`` callbacks invoked by ``UdsEventManager``.
- Freeze frame and extended data capture at first confirmation of a DTC.
- Aging and healing of DTCs over operation cycles, including compaction of
  healed slots out of the in-RAM/NVM tables.
- CRC-protected persistence of DTC records to a pluggable ``IFaultStorage``
  backend, with redundant backup slots.
- UDS query APIs consumed by ``DiagManager`` for $14 (clear), $19 (DTC list,
  freeze frame, extended data, status) and $85 (enable/disable DTC setting).
- System health telemetry counters: watchdog resets, unexpected resets,
  stack-overflow events and storage integrity errors.
- An ``InhibitionTable`` mapping function IDs to DTCs, used to disable
  application functions while a mapped DTC is confirmed.

Architecture
------------

DTC and freeze frame records are held in fixed-size ``etl::array`` tables
(``MAX_DTC_RECORDS``), with no heap usage. Each record is CRC-protected;
``init()`` loads persisted records from the configured ``IFaultStorage``
backend and validates their CRC before use, so it must be called only once
platform storage and time-provider drivers are available (during
``UdsSystem::init()`` via ``DiagManager::init()``).

``FaultManager`` is not thread-safe and must only be driven from the UDS task
(via ``DiagManager``), the same task that owns ``UdsEventManager``. Concurrent
calls from other tasks are not synchronized.

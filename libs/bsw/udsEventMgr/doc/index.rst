..
   *******************************************************************************
   Copyright (c) 2026 KPIT Technologies Ltd

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _udsEventMgr:

udsEventMgr - UDS Event Manager
================================

Overview
--------

``udsEventMgr`` provides ``UdsEventManager``, the debounce and event-state
engine used by ``DiagManager``. It receives raw pass/fail signals reported by
application components and turns them into qualified (confirmed/healed)
events by applying a per-event debounce algorithm, notifying ``FaultManager``
once a debounce threshold is crossed.

Features
--------

The module offers:

- Event registration with a debounce configuration (``EventConfig``):
  debounce algorithm selection, fail/pass thresholds and an aging threshold.
- Three selectable debounce algorithms: Immediate, Counter-based and
  Time-based.
- Raw event reporting (``setEventStatus``) applying the configured debounce
  algorithm and forwarding qualification transitions to ``FaultManager``.
- A periodic ``mainFunction()`` to drive time-based debounce accumulation.
- Operation cycle start/end notifications, forwarded to ``FaultManager``.
- Runtime event suppression (set/query) independent of debounce state.

Architecture
------------

Each registered event is tracked in an ``EventEntry`` holding its
configuration, current status, active/suppressed flags and the debounce
algorithm instance. The concrete debounce algorithm (``DebounceImmediate``,
``DebounceCounter`` or ``DebounceTimeBased``) is stored inline in a tagged
union (``etl::variant``) selected at ``registerEvent()`` time, so storage
stays static with no heap usage.

``UdsEventManager`` is constructed with an optional ``FaultManager*``
dependency, wired in at construction instead of a separate init step, so the
object is always fully usable once constructed. When no ``FaultManager`` is
supplied (for example in standalone debounce testing), ``setEventStatus()``
still debounces but has nowhere to report qualification to.

``UdsEventManager`` is not thread-safe and must only be driven from the UDS
task (via ``DiagManager``). Reporting events from other tasks requires a
middleware queue drained on the UDS task.

..
   *******************************************************************************
   Copyright (c) 2026 BMW AG

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

Modeling Data Units
===================

This page shows what to write in the deployment model.

Data units
----------

.. literalinclude:: ../examples/deployment.yaml
   :language: yaml
   :start-after: [signal-data-unit-start]
   :end-before: [signal-data-unit-end]
   :prepend: dataUnits:

Signals are packed in the order listed, big-endian, MSB first. For example, a
16-bit signal with bytes ``AD BE`` reads as ``0xADBE``.

Data types
----------

``uint8_t``, ``uint16_t``, ``uint32_t``, ``uint64_t`` and ``bool`` work out of
the box. For anything else, add an entry to the top-level ``datatypes`` list:

.. list-table::
   :header-rows: 1

   * - ``kind``
     - Fields
     - Use for
   * - ``integer``
     - ``underlyingType``, ``bitLength``
     - Unsigned values narrower than their C++ type.
   * - ``array``
     - ``element_type``, ``length``
     - Fixed-size arrays of unsigned values.
   * - ``enum``
     - ``type``, ``bitLength``
     - Named values.
   * - ``bitset``
     - ``type``
     - Named flags.

.. literalinclude:: ../examples/deployment.yaml
   :language: yaml
   :start-after: [signal-datatypes-start]
   :end-before: [signal-datatypes-end]

The C++ type of an ``enum`` or ``bitset`` datatype is declared in a type module
(``typeModules``) as an ``EnumTypeDef`` or ``BitfieldTypeDef``; ``type`` is its
fully qualified name. A bitset is read from ``bitSize`` bits, and each discrete
whose ``value`` is a single bit is one named flag:

.. literalinclude:: ../examples/deployment.yaml
   :language: yaml
   :start-after: [signal-type-module-start]
   :end-before: [signal-type-module-end]
   :dedent: 2

Signed integers and floating-point signals are not supported.

Physical values
+++++++++++++++

An ``integer`` datatype can convert between raw and physical values with
``phyTranslation`` (see ``Speed`` above).

Physical value = ``raw * scalingFactor + offset``.

.. _data-unit-pdu:

PDUs (bus communication)
------------------------

To send a data unit over a bus, give it a unique ``pdu_id``. Without a
``transmission`` block, nothing is sent automatically.

Automatic transmission
++++++++++++++++++++++

.. literalinclude:: ../examples/deployment.yaml
   :language: yaml
   :start-after: [signal-pdu-start]
   :end-before: [signal-pdu-end]
   :dedent: 4

* ``writer_cluster``: the cluster that owns the writer. Requires
  ``writerInclude``.
* ``modeFalse`` / ``modeTrue``: two transmission modes. ``modeFalse`` is active
  at startup; switch from code with ``setActiveCondition()``. An empty
  strategy list sends nothing.
* ``cyclic``: sends when the mode starts, then every ``ms`` milliseconds.
* ``event``: sends when an event happens. See below.
* ``enqueue_retry_attempts``: how often a send is tried when the queue is full.

Also set the top-level ``outbound_pdu_queue_size``.

Events
++++++

An event happens when at least one signal with ``trigger_on_change: true`` changes (like
``gear`` above), or when you call ``triggerPduEvent()``.

* The first event sends right away.
* Then ``debounce_ms`` starts. Events during this time are combined into one
  send when it ends.
* After each event send, the PDU can be repeated ``repetitions`` times (if configured), every
  ``repetition_cycle`` ms. Repetitions don't restart ``debounce_ms``.
* Switching modes drops waiting events and repetitions of the old mode.

.. note::
   Cyclic sends keep their own timing. Event sends don't shift them. If both
   are due at the same time, the PDU is sent only once.

Mocks for unit tests
--------------------

To get a mockable reader, set ``generation_mode: mock`` (or pass
``--generation-mode mock`` to the generator) and add ``readerMockInclude``:

.. literalinclude:: ../examples/deployment.yaml
   :language: yaml
   :start-after: [signal-mock-start]
   :end-before: [signal-mock-end]
   :prepend: dataUnits:

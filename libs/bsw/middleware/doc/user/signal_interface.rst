.. *******************************************************************************
  Copyright (c) 2026 BMW AG

  This program and the accompanying materials are made available under the
  terms of the Apache License Version 2.0 which is available at
  https://www.apache.org/licenses/LICENSE-2.0

  SPDX-License-Identifier: Apache-2.0
  *******************************************************************************

Data Unit Signal Interface
==========================

Data units map typed signals to shared-memory byte payloads. A data unit used
for bus communication is a :ref:`PDU <data-unit-pdu>`.

Configuration
-------------

Configure a payload size, namespace, headers and signals:

.. code-block:: yaml

   dataUnits:
     - name: SampleDataUnit
       size: 2
       namespace: example::signal
       headers:
         common: example/signal/SampleDataUnitCommon.h
         reader: example/signal/SampleDataUnitReader.h
         writer: example/signal/SampleDataUnitWriter.h
       signals:
         - {name: checksum, datatype: uint8_t}
         - {name: value, datatype: uint8_t}

``headers.common`` and ``headers.reader`` are required. ``headers.writer``
is optional; mock generation also requires ``headers.reader_mock``.

Reader and writer
+++++++++++++++++

``<DataUnitName>Reader`` takes an ``IQualifier*``; ``read()`` snapshots the
data, applies the qualifier if supplied, and returns all decoded signals. Check
the qualification before using them.

The writer stages values with ``write()`` or per-signal setters;
``commit()`` stores them in shared memory. The default constructor stages all bits set (``0b1``);
the other takes initial values. A data unit must have no more than one writer. Multiple writers
results in undefined behaviour.

For tests, ``generation_mode: mock`` or ``--generation-mode mock`` makes the
reader delegate to a registered ``<DataUnitName>ReaderMock`` without qualifying.

Data types
----------

Signals reference datatypes by name. ``uint8_t``, ``uint16_t``, ``uint32_t``,
``uint64_t`` and ``bool`` are built in with their natural widths. Define other
types in the top-level ``datatypes`` list:

* ``integer``: unsigned ``type`` and ``bit_length``.
* ``array``: ``element_type`` and ``length``.
* ``enum``: ``type``, ``bit_length`` and ``parameters``. Decoded values are not
  checked against their enumerators.
* ``bitset``: ``type``, ``bit_length`` and ``bits`` with ``test<Name>()`` accessors.

.. code-block:: yaml

   datatypes:
     - name: UInt5
       namespace: example::signal
       kind: integer
       type: uint8_t
       bit_length: 5

Enum and bitset types are generated in ``middleware/sig/Datatypes.h``, in
their configured namespace.

Signed integers and floating-point signals are unsupported. Signals must fit
the payload and their underlying type; enum values and bitset bits must fit
their configured signal width.

Phy translation of signals
++++++++++++++++++++++++++

Integer datatypes may define ``phy_translation`` with finite ``offset`` and
nonzero, finite ``scaling_factor``. The generated ``<signalName>ToPhysical()``
returns ``raw * scaling_factor + offset`` as a ``double``; the signal itself
remains raw. Qualify before converting.

``write<SignalName>FromPhysical()`` applies the inverse, saturates to the wire
range and truncates fractions.

Bit mappings
------------

The datatype's ``bit_length`` specifies it's bit width. Only big-endian
byte order and MSB-first bit order are supported. A 16-bit signal reads
``AD BE`` as ``0xADBE``; arrays preserve element order without byte-swapping.

.. _data-unit-pdu:

PDU (bus communication)
-----------------------

For bus communication, assign a unique ``uint32_t`` ``pdu_id``.
The ID alone does not schedule a send; ``commit()`` only stores the payload.

Automatic Transmission
++++++++++++++++++++++

Set ``transmission`` to schedule PDU IDs.
Up to two transmission modes can be set and switched between using a boolean condition,
by calling ``setActiveCondition(bool)``:

* **Mode False**: the transmission mode when the condition is false.
* **Mode True**: the transmission mode when the condition is true.

Each mode can be composed of one or more strategies:

* **Cyclic**: sends on mode entry and every ``ms`` ticks.
* **Event**: sends on a triggering event with optional debounce and repetitions.
  Signals can be configured to trigger events on change by setting the ``trigger_on_change`` attribute.
  Events during debounce coalesce until ``debounce_ms`` since the last initial event send.
  Repetitions do not restart debounce.

.. note::
   You can manually trigger an event should you wish it by calling ``triggerPduEvent()``.

.. code-block:: yaml

   outbound_pdu_queue_size: 10
   dataUnits:
     - name: SampleDataUnit
       # ... Add the remaining fields from the configuration above.
       pdu_id: 123
       writer_cluster: Cluster0
       transmission:
         enqueue_retry_attempts: 5
         modeFalse:
           strategies:
             - cyclic: {ms: 100}
             - event: {debounce_ms: 20, repetitions: 2, repetition_cycle: 50}
         modeTrue:
           strategies: []

``modeFalse`` starts active; ``setActiveCondition(bool)`` switches modes and
cancels the previous mode's pending work. An unchanged condition does not;
inactive debounce timers remain frozen. An empty strategy list sends nothing.
Entering to a no transmission mode also cancels pending outbound queue retries.

All strategies run each tick; simultaneous requests produce one ID notification.
If the outbound queue is full, each failed enqueue attempt increments its
lost-message statistic. The writer retries on subsequent ticks up to
``enqueue_retry_attempts`` total attempts per scheduled send, including the first
attempt. If another strategy schedules the PDU while a retry is pending, the
requests coalesce and the attempt counter resets. The broker reads the latest
committed payload from shared memory. Call ``commit()`` before the broker
processes the PDU ID to make new values available
for that send.

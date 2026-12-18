..
   *******************************************************************************
   Copyright (c) 2026 BMW AG

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

Using Data Units in C++
=======================

This page shows how to use the generated code. Examples use the
``vehicleStatus`` data unit from :doc:`signal_model`.

Signal struct
-------------

``<DataUnitName>Common.h`` holds a plain struct with one member per signal,
for example ``vehicleStatus`` with ``speed``, ``gear`` and ``lights``.

Enum and bitset types live in the header of their type module, which the
common header includes when it is listed in the data unit's ``typeIncludes``.
Bitsets have a ``test<BitName>()`` accessor per bit, for
example ``lights.testLeft()``.

Reading signals
---------------

The reader takes a qualifier. A qualifier is your class that implements
``middleware::sig::core::IQualifier`` and decides if the data is valid
(for example, by checking a checksum). The example uses a simple
``Qualifier``.

.. literalinclude:: ../examples/release/signal_app.h
   :language: cpp
   :start-after: [signal-reader-start]
   :end-before: [signal-reader-end]
   :dedent: 4

.. literalinclude:: ../examples/release/signal_app.h
   :language: cpp
   :start-after: [signal-read-start]
   :end-before: [signal-read-end]
   :dedent: 4

``read()`` returns all signals at once. Always check your qualifier before you
use the values.

.. warning::
   ``read()`` can be expensive. Call it once, keep the result in a local
   variable, and use that.

Writing signals
---------------

Only one writer may exist per data unit.

.. literalinclude:: ../examples/release/signal_app.h
   :language: cpp
   :start-after: [signal-writer-start]
   :end-before: [signal-writer-end]
   :dedent: 4

.. literalinclude:: ../examples/release/signal_app.h
   :language: cpp
   :start-after: [signal-write-start]
   :end-before: [signal-write-end]
   :dedent: 4

Staged changes are not visible until ``commit()`` is called.

.. warning::
   ``commit()`` can be expensive. Write all signals first, then call it once.

Physical values
+++++++++++++++

Signals with ``phyTranslation`` get conversion helpers, as used above:
``<signal>ToPhysical()`` for reading and ``write<Signal>FromPhysical()`` for
writing.

``write<Signal>FromPhysical()`` clamps to the signal range and drops fractions.

Sending PDUs
------------

With ``transmission`` configured, sending is automatic. Additionally, you can:

.. literalinclude:: ../examples/release/signal_app.h
   :language: cpp
   :start-after: [signal-transmission-start]
   :end-before: [signal-transmission-end]
   :dedent: 4

``commit()`` alone never sends.

.. note::
   Writing a changed ``trigger_on_change`` signal requests a send right away,
   even before ``commit()``. Always call ``commit()`` before your code returns,
   or the send may carry old values.

Testing with the reader mock
----------------------------

With a mock reader, ``read()`` returns whatever you tell the mock:

.. literalinclude:: ../examples/test/pdu_reader_mock_unit_test_example.cpp
   :language: cpp
   :start-after: using Qualifier
   :end-before: } // namespace

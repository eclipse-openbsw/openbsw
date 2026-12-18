..
   *******************************************************************************
   Copyright (c) 2026 BMW AG

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

Signal Interface
================

Signal-based communication shares typed signals through **data units**: a
fixed-size byte payload with named signals inside. A data unit sent over a bus
is a **PDU**.

You describe data units in the deployment model. The generator then creates,
per data unit:

* ``<DataUnitName>Common.h`` with a struct holding all signals.
* ``<DataUnitName>Reader.h`` to read the signals.
* ``<DataUnitName>Writer.h`` (optional) to write the signals.
* ``<DataUnitName>ReaderMock.h`` (optional) for unit tests.

.. toctree::
   :maxdepth: 1

   signal_model
   signal_usage

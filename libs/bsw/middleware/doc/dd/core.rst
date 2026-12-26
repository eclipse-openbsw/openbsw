..
   *******************************************************************************
   Copyright (c) 2026 BMW AG

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

Core
====

The core software unit of the middleware provides the key algorithms needed for the communication between applications.

Middleware Message
------------------

Middleware is a service-oriented message passing system. The ``Message`` class is its fundamental unit of communication.
This class consists of a header and a payload.
The header has the following information:

* Service ID - identifies the service to which the message belongs.
* Member ID - identifies the specific member function of the service that is being invoked.
* Request ID - identifies the specific request being made.
* Instance ID - identifies the instance of the service (multiple instances may exist).
* Source cluster ID - identifies the cluster from which the message originated.
* Destination Cluster ID - identifies the cluster to which the message is being sent.
* Address ID - identifies the recipient of the message within the destination cluster.

The middleware services' nodes will be scattered across different clusters in the ECU.
This means that messages can travel between clusters. Each ``Message`` must carry information about its origin and destination.
Additionally, a message may have several possible recipients. Each recipient needs a unique identifier after system initialization.
To this end, the header contains the source cluster ID, target cluster ID, and address ID fields.

Finally, the payload contains the actual data being transmitted. The message
capacity is defined by ``Message::MAX_PAYLOAD_SIZE`` as
``Message::MAX_MESSAGE_SIZE - sizeof(Message::Header) - sizeof(uint32_t)``.
With the current 64-byte message layout, this capacity is 48 bytes.
Payloads that fit and are trivially copyable are stored in the message's
internal buffer. Larger or non-trivial payloads are copy-constructed into
middleware-managed external storage, and the message records an external
payload offset and the ``hasExternalPayload`` flag. ``Message`` also supports
an ``ErrorState`` payload for error responses.

Data Unit
---------

A data unit is a fixed-size shared-memory slot containing the latest signal
payload. The deployment defines its size; generated readers and writers
serialize and deserialize its signals. Unlike a ``Message``, its payload is
not queued. A data unit used for bus communication is a PDU.

Each data unit may have multiple readers but **at most one writer**. A core
lock protects a write on the local core, but does not serialize writers across
cores. Multiple writers can corrupt the payload and sequence counter, resulting
in undefined behavior.

See :doc:`../user/signal_interface` for configuration and generated interfaces.

Sequence Lock
-------------

``DataUnit`` uses an atomic sequence counter to protect its non-atomic payload:

* ``store()`` increments the counter to an odd value, copies the payload, then
  increments it again to an even value. An odd counter means a write is in
  progress.
* ``load()`` reads the counter, retries while it is odd, copies the payload,
  and reads the counter again. If both reads match, the copy is consistent.
  Otherwise a write overlapped the copy and the reader retries.

Readers do not block the writer, but may spin while a write is in progress.
``load()`` returns the snapshot's sequence number for detecting changes.

Platform Obligations
--------------------

The platform must provide these functions in ``middleware::concurrency``:

* ``atomicThreadFence()`` orders payload accesses against the counter across
  cores, like ``std::atomic_thread_fence(std::memory_order_acq_rel)``.
  Hardware that reorders accesses requires a hardware barrier.
* ``spinLockOptimization()`` is called on each ``load()`` retry. It can provide
  a CPU or scheduler yield to reduce spinning.

The qualifier interface used by generated readers is described in
:doc:`../integration/integrating_middleware_into_ecu`.

PDU Broker
----------

``PduBrokerConnection`` connects bus PDUs to shared memory:

* **Transmit:** transmission strategies queue PDU IDs. ``processTransmissions()``
  drains them in FIFO order and passes the latest snapshot to
  ``IPduTxSink::submit()``. ``commit()`` stores the payload; it does not queue
  an ID. The sink must consume or copy the snapshot before returning.
* **Receive:** ``onReceive()`` stores a received payload by ID. It returns
  ``false`` for an unknown ID or an incorrect payload size.

The sink owns transmission backlog, retries and drops, and makes drops
observable. Unknown queued IDs are discarded. The broker uses the generated
``getPduAccessTable()``, sorted by ID, to find PDUs by binary search. Its
function pointers resolve shared-memory slots per process.

See :ref:`data-unit-pdu` for PDU configuration and transmission strategies.

Thread Safety
+++++++++++++

The broker is the single consumer of the PDU ID queue. ``onReceive()`` and
``processTransmissions()`` must be called from the same context. A data unit
received from the bus must not have another writer (see `Data Unit`_).

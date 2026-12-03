/********************************************************************************
 * Copyright (c) 2024 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#pragma once

#include <can/transceiver/AbstractCANTransceiver.h>
#include <io/MemoryQueue.h>

#include <etl/atomic.h>

namespace can
{

/**
 * The implementation of ICanTransceiver using Linux SocketCAN stack
 *
 * The class assumes that all its methods except write(), the constructor, and the destructor are
 * run in the same task context. The deviation from this can result in unobvious UBs.
 * The transceiver state change detection is currently not implemented,
 * the corresponding callback is never called.
 */
class SocketCanTransceiver final : public AbstractCANTransceiver
{
public:
    /**
     * The transceiver device (static) configuration
     *
     * The instance of this class is provided to SocketCanTransceiver constructor
     * and is kept by reference during the lifetime of the constructed object.
     */
    struct DeviceConfig
    {
        char const* name;         /// SocketCAN interface name
        uint8_t busId;            /// currently not used
        bool enableCanFd;         /// open the socket in CAN FD mode and send frames as FD
        bool enableBitRateSwitch; /// use Bit Rate Switch (data-phase bitrate) on TX FD frames
    };

    explicit SocketCanTransceiver(DeviceConfig const& config);

    SocketCanTransceiver(SocketCanTransceiver const&)            = delete;
    SocketCanTransceiver& operator=(SocketCanTransceiver const&) = delete;

    ICanTransceiver::ErrorCode init() final;
    ICanTransceiver::ErrorCode open() final;
    ICanTransceiver::ErrorCode open(CANFrame const& frame) final;
    ICanTransceiver::ErrorCode close() final;
    void shutdown() final;

    ICanTransceiver::ErrorCode write(CANFrame const& frame) final;
    ICanTransceiver::ErrorCode write(CANFrame const& frame, ICANFrameSentListener& listener) final;

    ICanTransceiver::ErrorCode mute() final;
    ICanTransceiver::ErrorCode unmute() final;

    uint32_t getBaudrate() const final;
    uint16_t getHwQueueTimeout() const final;

    /**
     * This function is supposed to be run periodically.
     * The callbacks registered with the ICanTransceiver will be triggered from inside this call.
     */
    void run(int maxSentPerRun, int maxReceivedPerRun);

private:
    static constexpr size_t TX_NUM_ELEMENTS       = 16U;
    static constexpr size_t TX_ELEMENT_SIZE_BYTES = sizeof(CANFrame) + sizeof(void*);

    using ElementSizeType = uint16_t;
    static constexpr size_t TX_QUEUE_SIZE_BYTES
        = TX_NUM_ELEMENTS * (TX_ELEMENT_SIZE_BYTES + sizeof(ElementSizeType));

    // NOTE: internally also the size of each element is stored, which is reflected in the total
    // queue size but not in the configured element size
    using TxQueue = ::io::MemoryQueue<TX_QUEUE_SIZE_BYTES, TX_ELEMENT_SIZE_BYTES, ElementSizeType>;

    ICanTransceiver::ErrorCode writeImpl(CANFrame const& frame, ICANFrameSentListener* listener);

    // These functions are making system calls and shall be signal-masked. They must not call into
    // the RTOS (e.g. logger, listeners): with the RTOS port's signals blocked, a preemption
    // request can never be acknowledged while the RTOS lock is held, which deadlocks (ThreadX).
    // guardedOpen() returns the failed step (nullptr on success) for logging by the caller.
    char const* guardedOpen(int& error);
    void guardedClose();

    TxQueue _txQueue;
    ::io::MemoryQueueReader<TxQueue> _txReader;
    ::io::MemoryQueueWriter<TxQueue> _txWriter;

    DeviceConfig const& _config;

    int _fileDescriptor;

    ::etl::atomic_bool _writable;
};

} // namespace can

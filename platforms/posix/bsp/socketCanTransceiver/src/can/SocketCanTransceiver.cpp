/********************************************************************************
 * Copyright (c) 2024 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "can/SocketCanTransceiver.h"

#include <can/CanLogger.h>
#include <can/canframes/ICANFrameSentListener.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <etl/char_traits.h>
#include <etl/error_handler.h>
#include <etl/memory.h>
#include <etl/span.h>
#include <etl/type_traits.h>
#include <etl/utility.h>
#include <sys/types.h>

static_assert(
    ::etl::is_standard_layout<::can::CANFrame>::value
        && ::etl::is_trivially_destructible<::can::CANFrame>::value,
    "check for UB while passing through TxQueue");

namespace can
{

using ::util::logger::CAN;
using ::util::logger::Logger;

namespace
{

template<typename F>
void signalGuarded(F&& function)
{
    sigset_t set, oldSet;
    sigfillset(&set);
    pthread_sigmask(SIG_SETMASK, &set, &oldSet);
    ::etl::forward<F>(function)();
    pthread_sigmask(SIG_SETMASK, &oldSet, nullptr);
}

} // namespace

// needed if ODR-used
size_t const SocketCanTransceiver::TX_QUEUE_SIZE_BYTES;

SocketCanTransceiver::SocketCanTransceiver(DeviceConfig const& config)
: AbstractCANTransceiver(config.busId)
, _txQueue()
, _txReader(_txQueue)
, _txWriter(_txQueue)
, _config(config)
, _fileDescriptor(-1)
, _writable(false)
{}

ICanTransceiver::ErrorCode SocketCanTransceiver::init()
{
    if (!isInState(State::CLOSED))
    {
        return ErrorCode::CAN_ERR_ILLEGAL_STATE;
    }
    setState(State::INITIALIZED);
    return ErrorCode::CAN_ERR_OK;
}

ICanTransceiver::ErrorCode SocketCanTransceiver::open()
{
    if (!isInState(State::INITIALIZED))
    {
        return ErrorCode::CAN_ERR_ILLEGAL_STATE;
    }
    int error              = 0;
    char const* failedStep = nullptr;
    signalGuarded([this, &error, &failedStep] { failedStep = guardedOpen(error); });
    if (failedStep != nullptr)
    {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): Logger API is variadic by design.
        Logger::error(
            CAN,
            "[SocketCanTransceiver] Failed to %s (node=%s, error=%d)",
            failedStep,
            _config.name,
            error);
        return ErrorCode::CAN_ERR_INIT_FAILED;
    }
    setState(State::OPEN);
    _writable.store(true);
    return ErrorCode::CAN_ERR_OK;
}

ICanTransceiver::ErrorCode SocketCanTransceiver::open(CANFrame const& /* frame */)
{
    ETL_ASSERT_FAIL(ETL_ERROR_GENERIC("not implemented"));
    return ErrorCode::CAN_ERR_ILLEGAL_STATE;
}

ICanTransceiver::ErrorCode SocketCanTransceiver::close()
{
    if (!isInState(State::OPEN) && !isInState(State::MUTED))
    {
        return ErrorCode::CAN_ERR_ILLEGAL_STATE;
    }
    signalGuarded([this] { guardedClose(); });
    _writable.store(false);
    setState(State::CLOSED);
    return ErrorCode::CAN_ERR_OK;
}

void SocketCanTransceiver::shutdown() {}

ICanTransceiver::ErrorCode SocketCanTransceiver::write(CANFrame const& frame)
{
    return writeImpl(frame, nullptr);
}

ICanTransceiver::ErrorCode
SocketCanTransceiver::write(CANFrame const& frame, ICANFrameSentListener& listener)
{
    return writeImpl(frame, &listener);
}

ICanTransceiver::ErrorCode
SocketCanTransceiver::writeImpl(CANFrame const& frame, ICANFrameSentListener* listener)
{
    if (!_writable.load(::etl::memory_order_relaxed))
    {
        return ErrorCode::CAN_ERR_ILLEGAL_STATE;
    }
    auto memory = _txWriter.allocate(TX_ELEMENT_SIZE_BYTES);
    if (memory.size() < TX_ELEMENT_SIZE_BYTES)
    {
        return ErrorCode::CAN_ERR_TX_HW_QUEUE_FULL;
    }
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): byte-wise copy into the TxQueue
    ::etl::mem_copy(reinterpret_cast<uint8_t const*>(&frame), sizeof(frame), memory.data());
    ::etl::mem_copy(
        reinterpret_cast<uint8_t const*>(&listener), sizeof(void*), memory.data() + sizeof(frame));
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    _txWriter.commit();
    return ErrorCode::CAN_ERR_OK;
}

ICanTransceiver::ErrorCode SocketCanTransceiver::mute()
{
    if (!isInState(State::OPEN))
    {
        return ErrorCode::CAN_ERR_ILLEGAL_STATE;
    }
    _writable.store(false);
    setState(State::MUTED);
    return ErrorCode::CAN_ERR_OK;
}

ICanTransceiver::ErrorCode SocketCanTransceiver::unmute()
{
    if (!isInState(State::MUTED))
    {
        return ErrorCode::CAN_ERR_ILLEGAL_STATE;
    }
    setState(State::OPEN);
    _writable.store(true);
    return ErrorCode::CAN_ERR_OK;
}

uint32_t SocketCanTransceiver::getBaudrate() const { return 500000U; }

uint16_t SocketCanTransceiver::getHwQueueTimeout() const { return 1U; }

char const* SocketCanTransceiver::guardedOpen(int& error)
{
    char const* const name = _config.name;
    int const fd           = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (fd < 0)
    {
        error = errno;
        return "create socket";
    }

    struct ifreq ifr;
    etl::strncpy(ifr.ifr_name, name, sizeof(ifr.ifr_name) / sizeof(ifr.ifr_name[0]));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): POSIX ioctl arg type depends on request.
    if (ioctl(fd, SIOCGIFINDEX, &ifr) < 0)
    {
        error = errno;
        ::close(fd);
        return "ioctl socket";
    }

    if (_config.enableCanFd)
    {
        int const enable_canfd = 1;
        if (setsockopt(fd, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enable_canfd, sizeof(enable_canfd)) < 0)
        {
            error = errno;
            ::close(fd);
            return "setsockopt socket";
        }
    }

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): POSIX fcntl arg type depends on cmd.
    if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0)
    {
        error = errno;
        ::close(fd);
        return "switch to non-blocking mode";
    }

    struct sockaddr_can addr;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): byte-wise zero-fill
    ::etl::mem_set(reinterpret_cast<uint8_t*>(&addr), sizeof(addr), static_cast<uint8_t>(0));
    addr.can_family  = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): POSIX bind() requires sockaddr*
    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
    {
        error = errno;
        ::close(fd);
        return "bind socket";
    }

    _fileDescriptor = fd;
    return nullptr;
}

void SocketCanTransceiver::guardedClose()
{
    ::close(_fileDescriptor);
    _fileDescriptor = -1;
}

void SocketCanTransceiver::run(int maxSentPerRun, int maxReceivedPerRun)
{
    // Only the system calls are signal-masked: the listeners and the logger may enter the RTOS
    // critical section, which must not happen while the RTOS port's signals are blocked.
    // MUTED condition does not affect the messages already in the write queue;
    // the idea is that once we confirmed that we had accepted the message for delivery,
    // we shall try to deliver it.
    for (int count = 0; count < maxSentPerRun; ++count)
    {
        auto memory = _txReader.peek();
        if (memory.size() < TX_ELEMENT_SIZE_BYTES)
        {
            break;
        }
        CANFrame canFrame;
        // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): byte-wise copy from the TxQueue
        ::etl::mem_copy(memory.data(), sizeof(canFrame), reinterpret_cast<uint8_t*>(&canFrame));
        ICANFrameSentListener* listener = nullptr;
        ::etl::mem_copy(
            memory.data() + sizeof(canFrame), sizeof(void*), reinterpret_cast<uint8_t*>(&listener));
        // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
        _txReader.release();

        uint8_t const length = static_cast<uint8_t>(canFrame.getPayloadLength());
        bool const sendAsFd  = _config.enableCanFd;

        // canfd_frame is layout-compatible with can_frame for the fields we set
        // (can_id, len, data); byte 5 (flags) maps to can_frame::__pad for
        // classical frames and must remain 0, which the zero-fill guarantees.
        canfd_frame outFrame;
        ::etl::mem_set(
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): byte-wise zero-fill
            reinterpret_cast<uint8_t*>(&outFrame),
            sizeof(outFrame),
            static_cast<uint8_t>(0));
        outFrame.can_id = canFrame.getId();
        outFrame.len    = length;
        if (sendAsFd && _config.enableBitRateSwitch)
        {
            outFrame.flags |= CANFD_BRS;
        }
        ::etl::mem_copy(canFrame.getPayload(), length, outFrame.data);

        // MTU selects the on-wire frame type: CAN_MTU for classical, CANFD_MTU for FD.
        size_t const mtu     = sendAsFd ? CANFD_MTU : CAN_MTU;
        ssize_t bytesWritten = 0;
        signalGuarded([this, &outFrame, mtu, &bytesWritten]
                      { bytesWritten = ::write(_fileDescriptor, &outFrame, mtu); });
        if (bytesWritten != static_cast<ssize_t>(mtu))
        {
            break;
        }
        if (listener != nullptr)
        {
            listener->canFrameSent(canFrame);
        }
        notifySentListeners(canFrame);
    }

    for (int count = 0; count < maxReceivedPerRun; ++count)
    {
        canfd_frame inFrame;
        ::etl::mem_set(
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): byte-wise zero-fill
            reinterpret_cast<uint8_t*>(&inFrame),
            sizeof(inFrame),
            static_cast<uint8_t>(0));
        ssize_t bytesRead = 0;
        signalGuarded([this, &inFrame, &bytesRead]
                      { bytesRead = ::read(_fileDescriptor, &inFrame, CANFD_MTU); });
        if (bytesRead < 0)
        {
            break;
        }
        if (bytesRead != CAN_MTU && bytesRead != CANFD_MTU)
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): Logger API is variadic by design.
            Logger::warn(
                CAN,
                "[SocketCanTransceiver] discarded frame with unexpected size=%d",
                static_cast<int>(bytesRead));
            continue;
        }

        CANFrame canFrame;
        canFrame.setId(inFrame.can_id);
        canFrame.setPayload(inFrame.data, inFrame.len);
        canFrame.setTimestamp(0);

        notifyListeners(canFrame);
    }
}

} // namespace can

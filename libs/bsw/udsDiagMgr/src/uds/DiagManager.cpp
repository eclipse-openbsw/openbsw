/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/DiagManager.h"
#include "uds/IFaultStorage.h"
#include "uds/ITimeProvider.h"
#include "uds/InhibitionTable.h"
#include "uds/UdsEventManager.h"

#include <etl/array.h>
#include <cstddef>
#include <cstdint>

namespace uds
{

// _eventManager is constructed with the address of _faultManager, which is declared
// right after it: taking that address is safe before _faultManager itself has run its
// constructor (the pointer is only stored, never dereferenced until later), and it
// gives UdsEventManager a fully usable FaultManager dependency from construction
// onward instead of a separate, order-dependent init() call.
DiagManager::DiagManager() : _eventManager(&_faultManager) {}

void DiagManager::init(IFaultStorage* storage, ITimeProvider* timeProvider)
{
    _faultManager.init(storage, timeProvider);
}

void DiagManager::mainFunction() { _eventManager.mainFunction(MAIN_FUNCTION_INTERVAL_MS); }

// -------------------------------------------------------------------------
// Fault Reporting
// -------------------------------------------------------------------------

void DiagManager::reportFault(uint32_t eventId, bool isFailed)
{
    _eventManager.setEventStatus(eventId, isFailed);
}

void DiagManager::clearFault(uint32_t eventId)
{
    // Report pass to debounce the event back to PASSED state
    _eventManager.setEventStatus(eventId, false);
}

uint8_t DiagManager::faultStatus(uint32_t eventId) const
{
    return _faultManager.getDtcStatus(eventId);
}

uint32_t DiagManager::faultCount() const
{
    // Count records with confirmedDTC bit set
    static constexpr uint16_t QUERY_BUFFER_SIZE = 4U; // 1 entry probe
    static constexpr uint8_t CONFIRMED_DTC_MASK = 0x08U;
    etl::array<uint8_t, QUERY_BUFFER_SIZE> probe{0U, 0U, 0U, 0U};
    uint16_t len = 0U;
    return static_cast<uint32_t>(_faultManager.getDtcList(
        CONFIRMED_DTC_MASK, probe.data(), static_cast<uint16_t>(probe.size()), len));
}

bool DiagManager::registerEvent(EventConfig const& config)
{
    return _eventManager.registerEvent(config);
}

// -------------------------------------------------------------------------
// UDS Query APIs
// -------------------------------------------------------------------------

uint8_t DiagManager::getDtcList(
    uint8_t statusMask, uint8_t* outBuffer, uint16_t bufferSize, uint16_t& outLength) const
{
    return _faultManager.getDtcList(statusMask, outBuffer, bufferSize, outLength);
}

bool DiagManager::getFreezeFrame(
    uint32_t dtcId,
    uint8_t recordNumber,
    uint8_t* outBuffer,
    uint16_t bufferSize,
    uint16_t& outLength) const
{
    return _faultManager.getFreezeFrame(dtcId, recordNumber, outBuffer, bufferSize, outLength);
}

bool DiagManager::getExtendedData(
    uint32_t dtcId,
    uint8_t recordNumber,
    uint8_t* outBuffer,
    uint16_t bufferSize,
    uint16_t& outLength) const
{
    return _faultManager.getExtendedData(dtcId, recordNumber, outBuffer, bufferSize, outLength);
}

bool DiagManager::clearAllDtcs() { return _faultManager.clearAllDtcs(); }

void DiagManager::dtcSettingEnabled(bool enabled) { _faultManager.setDtcSettingEnabled(enabled); }

// -------------------------------------------------------------------------
// Feature Inhibition
// -------------------------------------------------------------------------

bool DiagManager::isFunctionAllowed(uint16_t functionId) const
{
    return _faultManager.getInhibitionTable().isAllowed(functionId);
}

bool DiagManager::registerInhibitionEntry(InhibitionEntry const& entry)
{
    return _faultManager.getInhibitionTable().registerEntry(entry);
}

// -------------------------------------------------------------------------
// Suppression
// -------------------------------------------------------------------------

void DiagManager::setEventSuppression(uint32_t eventId, bool suppress)
{
    _eventManager.setEventSuppression(eventId, suppress);
}

bool DiagManager::isEventSuppressed(uint32_t eventId) const
{
    return _eventManager.isEventSuppressed(eventId);
}

// -------------------------------------------------------------------------
// Health Telemetry
// -------------------------------------------------------------------------

uint32_t DiagManager::watchdogResetCount() const { return _faultManager.getWatchdogResetCount(); }

uint32_t DiagManager::unexpectedResetCount() const
{
    return _faultManager.getUnexpectedResetCount();
}

uint32_t DiagManager::stackOverflowCount() const { return _faultManager.getStackOverflowCount(); }

uint8_t DiagManager::storageFillPercent() const { return _faultManager.getStorageFillPercent(); }

void DiagManager::incrementWatchdogResetCount() { _faultManager.incrementWatchdogResetCount(); }

void DiagManager::incrementUnexpectedResetCount() { _faultManager.incrementUnexpectedResetCount(); }

void DiagManager::incrementStackOverflowCount() { _faultManager.incrementStackOverflowCount(); }

// -------------------------------------------------------------------------
// Fault Notification
// -------------------------------------------------------------------------

bool DiagManager::registerFaultNotification(FaultNotificationCallback callback)
{
    if (_callbacks.full() || callback == nullptr)
    {
        return false;
    }
    _callbacks.push_back(callback);
    return true;
}

void DiagManager::notifyFaultStatus(uint32_t eventId, uint8_t newStatus)
{
    for (FaultNotificationCallback const& callback : _callbacks)
    {
        callback(eventId, newStatus);
    }
}

// -------------------------------------------------------------------------
// Operation Cycle
// -------------------------------------------------------------------------

void DiagManager::onOperationCycleStart() { _eventManager.onOperationCycleStart(); }

void DiagManager::onOperationCycleEnd()
{
    _eventManager.onOperationCycleEnd(); // also calls FaultManager::onOperationCycleEnd()
}

} // namespace uds

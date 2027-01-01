/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/UdsEventManager.h"
#include "uds/DebounceCounter.h"
#include "uds/DebounceImmediate.h"
#include "uds/DebounceTimeBased.h"
#include "uds/FaultManager.h"
#include "uds/IDebounceAlgorithm.h"
#include <etl/variant.h>
#include <cstddef>
#include <cstdint>

namespace uds
{

UdsEventManager::UdsEventManager(FaultManager* faultManager)
: _events(), _eventCount(0U), _faultManager(faultManager)
{}

bool UdsEventManager::registerEvent(EventConfig const& config)
{
    if (_eventCount >= MAX_EVENTS)
    {
        return false;
    }
    // Prevent duplicate registration
    if (findEvent(config.eventId) != nullptr)
    {
        return false;
    }

    EventEntry& entry = _events[_eventCount];
    entry.config      = config;
    entry.status      = EventStatus::PREPASSED;
    entry.active      = true;
    entry.suppressed  = false;

    // Construct the selected algorithm in place; the variant's active alternative
    // becomes the single source of truth for "which algorithm is active".
    switch (config.debounceType)
    {
        case DebounceAlgorithmType::COUNTER:
            entry.algo.emplace<DebounceCounter>(config.failThreshold, config.passThreshold);
            break;
        case DebounceAlgorithmType::TIME_BASED:
            entry.algo.emplace<DebounceTimeBased>(config.failThreshold, config.passThreshold);
            break;
        case DebounceAlgorithmType::IMMEDIATE:
        // HYSTERESIS is not yet implemented; fall back to immediate qualification.
        case DebounceAlgorithmType::HYSTERESIS:
        default:                                entry.algo.emplace<DebounceImmediate>(); break;
    }
    ++_eventCount;
    return true;
}

void UdsEventManager::setEventStatus(uint32_t eventId, bool isFailed)
{
    EventEntry* entry = findEvent(eventId);
    if (entry == nullptr || !entry->active)
    {
        return;
    }
    if (entry->suppressed)
    {
        return;
    }

    EventStatus const prev = entry->status;
    EventStatus const next = algorithm(*entry).update(isFailed, 0U);
    entry->status          = next;

    if (_faultManager == nullptr)
    {
        return;
    }

    // Notify FaultManager only on state transitions
    if (prev != EventStatus::FAILED && next == EventStatus::FAILED)
    {
        _faultManager->onEventConfirmed(eventId);
    }
    else if (prev != EventStatus::PASSED && next == EventStatus::PASSED)
    {
        _faultManager->onEventPassed(eventId);
    }
    else if (next == EventStatus::PREFAILED || next == EventStatus::PREPASSED)
    {
        _faultManager->onEventPrefailed(eventId, isFailed);
    }
}

void UdsEventManager::mainFunction(uint16_t elapsedMs)
{
    // Drive time-based debounce with elapsed time
    for (::std::size_t i = 0U; i < _eventCount; ++i)
    {
        EventEntry& entry = _events[i];
        if (!entry.active || entry.suppressed)
        {
            continue;
        }
        if (!::etl::holds_alternative<DebounceTimeBased>(entry.algo))
        {
            continue;
        }

        bool const isInFailDir
            = (entry.status == EventStatus::PREFAILED || entry.status == EventStatus::FAILED);
        EventStatus const prev = entry.status;
        EventStatus const next
            = ::etl::get<DebounceTimeBased>(entry.algo).update(isInFailDir, elapsedMs);
        entry.status = next;

        if (_faultManager != nullptr)
        {
            if (prev != EventStatus::FAILED && next == EventStatus::FAILED)
            {
                _faultManager->onEventConfirmed(entry.config.eventId);
            }
            else if (prev != EventStatus::PASSED && next == EventStatus::PASSED)
            {
                _faultManager->onEventPassed(entry.config.eventId);
            }
        }
    }
}

void UdsEventManager::onOperationCycleStart()
{
    // Per-cycle flags reset is handled in FaultManager::onOperationCycleEnd
}

void UdsEventManager::onOperationCycleEnd()
{
    if (_faultManager != nullptr)
    {
        _faultManager->onOperationCycleEnd();
    }
}

bool UdsEventManager::isEventSuppressed(uint32_t eventId) const
{
    EventEntry const* entry = findEvent(eventId);
    return (entry != nullptr) && entry->suppressed;
}

void UdsEventManager::setEventSuppression(uint32_t eventId, bool suppress)
{
    EventEntry* entry = findEvent(eventId);
    if (entry != nullptr)
    {
        entry->suppressed = suppress;
        if (suppress)
        {
            algorithm(*entry).reset();
        }
    }
}

UdsEventManager::EventEntry* UdsEventManager::findEvent(uint32_t eventId)
{
    for (::std::size_t i = 0U; i < _eventCount; ++i)
    {
        if (_events[i].active && _events[i].config.eventId == eventId)
        {
            return &_events[i];
        }
    }
    return nullptr;
}

UdsEventManager::EventEntry const* UdsEventManager::findEvent(uint32_t eventId) const
{
    for (::std::size_t i = 0U; i < _eventCount; ++i)
    {
        if (_events[i].active && _events[i].config.eventId == eventId)
        {
            return &_events[i];
        }
    }
    return nullptr;
}

IDebounceAlgorithm& UdsEventManager::algorithm(EventEntry& entry)
{
    // The variant's active alternative is the single source of truth for which
    // concrete algorithm is in use (see EventEntry::algo).
    if (::etl::holds_alternative<DebounceCounter>(entry.algo))
    {
        return ::etl::get<DebounceCounter>(entry.algo);
    }
    if (::etl::holds_alternative<DebounceTimeBased>(entry.algo))
    {
        return ::etl::get<DebounceTimeBased>(entry.algo);
    }
    return ::etl::get<DebounceImmediate>(entry.algo);
}

} // namespace uds

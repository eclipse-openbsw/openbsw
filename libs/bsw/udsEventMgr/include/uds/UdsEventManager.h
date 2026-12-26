/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#pragma once

#include "uds/DebounceCounter.h"
#include "uds/DebounceImmediate.h"
#include "uds/DebounceTimeBased.h"
#include "uds/FaultManagementConfig.h"
#include "uds/IDebounceAlgorithm.h"
#include <etl/array.h>
#include <etl/variant.h>
#include <cstddef>
#include <cstdint>

namespace uds
{

class FaultManager;

/**
 * Per-event debounce configuration — registered at application init time.
 */
struct EventConfig
{
    uint32_t eventId;                   ///< OEM-specific event/DTC ID
    DebounceAlgorithmType debounceType; ///< Selected debounce algorithm
    uint16_t failThreshold;             ///< Cycles (counter) or ms (time-based) to confirm fail
    uint16_t passThreshold;             ///< Cycles or ms to confirm pass/heal
    uint8_t agingThreshold;             ///< Operation cycles before auto-clear
};

/**
 * UdsEventManager: raw event processing, debounce, and qualification.
 *
 * Receives pass/fail signals from application components via DiagManager and drives FaultManager
 * when debounce thresholds are crossed.
 *
 * Static allocation only. No heap.
 *
 * \note Not thread-safe. Must only be driven from the UDS task (via DiagManager).
 *       Reporting events from other tasks requires a middleware queue drained on
 *       the UDS task; this class does not provide that queuing itself.
 */
class UdsEventManager final
{
public:
    /**
     * \param faultManager  Dependency notified on debounce qualification, wired here
     *                      instead of a separate init() so construction always leaves
     *                      the object fully usable. May be nullptr (e.g. standalone
     *                      debounce testing); setEventStatus() then still debounces,
     *                      it simply has nowhere to report qualification to.
     */
    explicit UdsEventManager(FaultManager* faultManager = nullptr);

    /**
     * Register an event with its debounce configuration.
     * Must be called before setEventStatus() for a given eventId.
     * \return true if registered successfully; false if table full or duplicate
     */
    bool registerEvent(EventConfig const& config);

    /**
     * Report raw event signal from an application component.
     * Applies the configured debounce algorithm and notifies FaultManager on qualification.
     * \param eventId   Registered event/DTC ID
     * \param isFailed  true = failure condition active; false = condition resolved
     */
    void setEventStatus(uint32_t eventId, bool isFailed);

    /**
     * Periodic main function — drives time-based debounce accumulation.
     * Call every 10 ms from DiagManager::mainFunction().
     * \param elapsedMs  Milliseconds since last call (typically 10)
     */
    void mainFunction(uint16_t elapsedMs);

    /** Signal start of an operation cycle. */
    void onOperationCycleStart();

    /** Signal end of operation cycle — forwards to FaultManager. */
    void onOperationCycleEnd();

    /** Returns true if the event is currently suppressed. */
    bool isEventSuppressed(uint32_t eventId) const;

    /** Set/clear runtime suppression for an event. */
    void setEventSuppression(uint32_t eventId, bool suppress);

private:
    static constexpr uint8_t MAX_EVENTS = FaultManagementConfig::MAX_EVENTS;

    /** Inline, statically-allocated storage for whichever concrete algorithm is active. */
    using DebounceAlgo = ::etl::variant<DebounceImmediate, DebounceCounter, DebounceTimeBased>;

    /**
     * Per-event state. The debounce algorithm object is stored inline (static allocation)
     * in a tagged union; the variant's own active alternative is the single source of
     * truth for which algorithm is in use (config.debounceType drives selection at
     * registerEvent() time but is not itself queried afterwards).
     */
    struct EventEntry
    {
        EventConfig config{};
        EventStatus status{EventStatus::PREPASSED};
        bool active{false};
        bool suppressed{false};
        DebounceAlgo algo{};
    };

    ::etl::array<EventEntry, MAX_EVENTS> _events;
    ::std::size_t _eventCount;
    FaultManager* _faultManager;

    EventEntry* findEvent(uint32_t eventId);
    EventEntry const* findEvent(uint32_t eventId) const;
    static IDebounceAlgorithm& algorithm(EventEntry& entry);
};

} // namespace uds

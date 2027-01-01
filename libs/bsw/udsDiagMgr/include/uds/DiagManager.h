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

#include "uds/FaultManagementConfig.h"
#include "uds/FaultManager.h"
#include "uds/IFaultStorage.h"
#include "uds/ITimeProvider.h"
#include "uds/UdsEventManager.h"
#include <etl/array.h>
#include <etl/vector.h>
#include <cstdint>

namespace uds
{

/**
 * DiagManager — Diagnostic Manager Façade
 *
 * Single entry point used by:
 *   - Application components (reportFault, isFunctionAllowed)
 *   - UDS services $14, $19, $85 (clear, read, control)
 *   - ReadDataByIdentifier $22 health telemetry DIDs
 *   - Cloud / service tool diagnostic backends
 *
 * Owns UdsEventManager and FaultManager as value members (static allocation).
 * No heap usage. Call init() during UdsSystem::init() before any other method.
 *
 * \note Not thread-safe. All methods (reportFault(), mainFunction(), the UDS query
 *       APIs, etc.) must be called from a single task — the UDS task in the reference
 *       integration. Reporting faults from other tasks/ISRs requires routing them
 *       through a middleware queue processed on the UDS task; this class does not
 *       provide that queuing itself.
 *
 * Architecture reference: ArchitectureReferences.md §DiagManager
 */
class DiagManager final
{
public:
    using FaultNotificationCallback = void (*)(uint32_t eventId, uint8_t newStatus);

    static constexpr uint8_t MAX_NOTIFICATION_CALLBACKS = 4U;

    // -------------------------------------------------------------------------
    // Lifecycle
    // -------------------------------------------------------------------------
    DiagManager();

    /**
     * Initialise DiagManager and its sub-components.
     * \param storage     Storage backend (may be nullptr for RAM-only builds)
     * \param timeProvider  Platform time source (implements ITimeProvider)
     *
     * Deliberately kept as a separate init() rather than constructor parameters:
     * DiagManager is typically a static/global object, so its constructor runs
     * during static initialization, before storage/time-provider drivers are
     * guaranteed to be up. init()'s storage load does real I/O and CRC
     * validation, which must happen later, during UdsSystem::init(). This is
     * unlike UdsEventManager's FaultManager* dependency (constructor-injected),
     * which is a plain pointer wire-up with no I/O.
     */
    void init(IFaultStorage* storage = nullptr, ITimeProvider* timeProvider = nullptr);

    /**
     * Periodic main function. Call every 10 ms from UdsSystem::execute().
     * Drives time-based debounce algorithms and health telemetry bookkeeping.
     */
    void mainFunction();

    // -------------------------------------------------------------------------
    // Fault Reporting API — used by application components
    // -------------------------------------------------------------------------

    /**
     * Report a raw fault/pass signal for a registered event.
     * \param eventId   OEM-specific event/DTC ID
     * \param isFailed  true = failure condition detected; false = condition resolved
     */
    void reportFault(uint32_t eventId, bool isFailed);

    /**
     * Directly clear fault state for a single event (e.g. SW-commanded clear).
     */
    void clearFault(uint32_t eventId);

    /**
     * Get the ISO 14229-1 Annex B DTC status byte for a given event/DTC ID.
     * Returns 0x00 if the event has no active DTC record.
     */
    uint8_t faultStatus(uint32_t eventId) const;

    /**
     * Get the total number of confirmed DTCs currently stored.
     */
    uint32_t faultCount() const;

    // -------------------------------------------------------------------------
    // Event Registration (must be called before reportFault for an eventId)
    // -------------------------------------------------------------------------

    /**
     * Register an event with its debounce configuration.
     * Typically called during application init before UdsSystem::run().
     */
    bool registerEvent(EventConfig const& config);

    // -------------------------------------------------------------------------
    // UDS Query APIs — used by $14, $19, $85 services
    // -------------------------------------------------------------------------

    /**
     * Fill \p outBuffer with all DTCs matching \p statusMask.
     * Format per entry: [DTC_Hi, DTC_Mid, DTC_Lo, StatusByte] (4 bytes).
     * \param statusMask  ISO 14229-1 DTC status mask (e.g. 0x09 = confirmed+testFailed)
     * \param outBuffer   Caller-provided buffer to receive entries
     * \param bufferSize  Size of \p outBuffer in bytes
     * \param outLength   Set to the number of bytes written on return
     * \return Number of DTC entries written
     */
    uint8_t getDtcList(
        uint8_t statusMask, uint8_t* outBuffer, uint16_t bufferSize, uint16_t& outLength) const;

    /**
     * Fill \p outBuffer with freeze frame data for the given DTC.
     * \return true if data was found and copied; false otherwise
     */
    bool getFreezeFrame(
        uint32_t dtcId,
        uint8_t recordNumber,
        uint8_t* outBuffer,
        uint16_t bufferSize,
        uint16_t& outLength) const;

    /**
     * Fill \p outBuffer with extended data for the given DTC.
     * Contains dual timestamps + counters.
     * \return true if data was found and copied; false otherwise
     */
    bool getExtendedData(
        uint32_t dtcId,
        uint8_t recordNumber,
        uint8_t* outBuffer,
        uint16_t bufferSize,
        uint16_t& outLength) const;

    /**
     * Clear all DTC records from RAM and storage.
     * Called by ClearDiagnosticInformation ($14).
     * \return true on success
     */
    bool clearAllDtcs();

    /**
     * Enable or disable DTC setting ($85 ControlDTCSetting).
     * When disabled, no new DTCs are confirmed.
     */
    void dtcSettingEnabled(bool enabled);

    // -------------------------------------------------------------------------
    // Feature Inhibition Interface
    // -------------------------------------------------------------------------

    /**
     * Query whether a software function is permitted to execute.
     * Returns false if any DTC mapped to \p functionId in the InhibitionTable
     * is in confirmedDTC state.
     * Returns true by default for unregistered function IDs.
     */
    bool isFunctionAllowed(uint16_t functionId) const;

    /**
     * Register a function-to-DTC inhibition mapping.
     * \return true if registered; false if table full
     */
    bool registerInhibitionEntry(InhibitionEntry const& entry);

    // -------------------------------------------------------------------------
    // Suppression Mask
    // -------------------------------------------------------------------------

    /**
     * Set suppression for a specific event at runtime.
     * Suppression mask persisted by project integrator via IFaultStorage extension.
     */
    void setEventSuppression(uint32_t eventId, bool suppress);

    /**
     * Check whether an event is currently suppressed.
     */
    bool isEventSuppressed(uint32_t eventId) const;

    // -------------------------------------------------------------------------
    // System Health Telemetry
    // -------------------------------------------------------------------------

    /** \{ Telemetry counter accessors for $22 DID read-back */
    uint32_t watchdogResetCount() const;
    uint32_t unexpectedResetCount() const;
    uint32_t stackOverflowCount() const;
    uint8_t storageFillPercent() const;
    /** \} */

    /** Increment telemetry counters — called by safety/watchdog handlers */
    void incrementWatchdogResetCount();
    void incrementUnexpectedResetCount();
    void incrementStackOverflowCount();

    // -------------------------------------------------------------------------
    // Fault Notification
    // -------------------------------------------------------------------------

    /**
     * Register a callback to be invoked when a DTC status changes.
     * Up to MAX_NOTIFICATION_CALLBACKS callbacks supported.
     */
    bool registerFaultNotification(FaultNotificationCallback callback);

    /**
     * Notify all registered callbacks of a DTC status change.
     * Called internally by FaultManager (via DiagManager) after any status update.
     */
    void notifyFaultStatus(uint32_t eventId, uint8_t newStatus);

    // -------------------------------------------------------------------------
    // Operation Cycle Control
    // -------------------------------------------------------------------------

    /**
     * Signal start of an operation cycle (e.g. ignition-on).
     */
    void onOperationCycleStart();

    /**
     * Signal end of an operation cycle (e.g. ignition-off).
     * Drives aging/healing logic inside FaultManager.
     */
    void onOperationCycleEnd();

    // -------------------------------------------------------------------------
    // Sub-component accessors (for UDS service wiring in UdsSystem)
    // -------------------------------------------------------------------------
    UdsEventManager& eventManager() { return _eventManager; }

    FaultManager& faultManager() { return _faultManager; }

    FaultManager const& faultManager() const { return _faultManager; }

private:
    static constexpr uint16_t MAIN_FUNCTION_INTERVAL_MS = 10U;

    UdsEventManager _eventManager;
    FaultManager _faultManager;

    etl::vector<FaultNotificationCallback, MAX_NOTIFICATION_CALLBACKS> _callbacks;
};

} // namespace uds

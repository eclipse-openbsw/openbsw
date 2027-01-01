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
#include <etl/array.h>
#include <etl/vector.h>
#include <cstdint>

namespace uds
{

class FaultManager;

constexpr uint8_t MAX_INHIBITING_DTCS_PER_FUNCTION = 4U;
constexpr uint8_t MAX_INHIBITION_ENTRIES           = 32U;

/**
 * Compile/init-time entry mapping a software function to the DTCs that inhibit it.
 *
 */
struct InhibitionEntry
{
    uint16_t functionId{0U}; ///< Software function ID
    etl::vector<uint32_t, MAX_INHIBITING_DTCS_PER_FUNCTION> inhibitingDtcIds; ///< Inhibiting DTCs
};

/**
 * InhibitionTable: feature inhibition logic
 * Checks whether a software function is allowed to execute based on
 * the confirmedDTC status of its dependent DTCs.
 */
class InhibitionTable final
{
public:
    InhibitionTable();

    void init(FaultManager& faultManager);

    /**
     * Register a function-to-DTC inhibition mapping.
     * \return true if registered; false if table full or functionId duplicate
     */
    bool registerEntry(InhibitionEntry const& entry);

    /**
     * Query whether a function is allowed to execute.
     * Returns false if any inhibiting DTC is in confirmedDTC state.
     * Returns true by default for unregistered functionIds
     */
    bool isAllowed(uint16_t functionId) const;

private:
    etl::vector<InhibitionEntry, MAX_INHIBITION_ENTRIES> _entries;
    FaultManager* _faultManager;
};

} // namespace uds

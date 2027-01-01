/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/InhibitionTable.h"
#include "uds/DtcRecord.h"
#include "uds/FaultManager.h"

#include <algorithm>
#include <cstdint>

namespace uds
{

InhibitionTable::InhibitionTable() : _faultManager(nullptr) {}

void InhibitionTable::init(FaultManager& faultManager) { _faultManager = &faultManager; }

bool InhibitionTable::registerEntry(InhibitionEntry const& entry)
{
    if (_entries.full())
    {
        return false;
    }
    // Prevent duplicate functionId
    for (InhibitionEntry const& existing : _entries)
    {
        if (existing.functionId == entry.functionId)
        {
            return false;
        }
    }
    _entries.push_back(entry);
    return true;
}

bool InhibitionTable::isAllowed(uint16_t functionId) const
{
    if (_faultManager == nullptr)
    {
        return true; // Safe default: allow when not wired
    }
    for (InhibitionEntry const& entry : _entries)
    {
        if (entry.functionId == functionId)
        {
            return std::all_of(
                entry.inhibitingDtcIds.begin(),
                entry.inhibitingDtcIds.end(),
                [this](uint32_t const dtcId)
                {
                    uint8_t const status = _faultManager->getDtcStatus(dtcId);
                    return (status & DtcStatusBits::CONFIRMED_DTC) == 0U;
                });
        }
    }
    return true; // Not registered — allow by default
}

} // namespace uds

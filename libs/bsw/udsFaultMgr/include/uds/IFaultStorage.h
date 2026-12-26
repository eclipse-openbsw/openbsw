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
#include <cstdint>

namespace uds
{
struct DtcRecord;
struct FreezeFrameRecord;

/**
 * Abstract storage interface for DTC records.
 * Decouples FaultManager from physical storage driver.
 * The primary record occupies slot [index]; the redundant backup copy
 * occupies slot [index + MAX_DTC_RECORDS]
 */
class IFaultStorage
{
public:
    /**
     * Read the DTC record persisted at \p index.
     * \return true if a record was found and copied to \p out; false otherwise
     */
    virtual bool readDtcRecord(uint8_t index, DtcRecord& out) = 0;

    /**
     * Persist \p record at \p index.
     * \return true on success
     */
    virtual bool writeDtcRecord(uint8_t index, DtcRecord const& record) = 0;

    /**
     * Read the freeze frame persisted at \p index.
     * \return true if a freeze frame was found and copied to \p out; false otherwise
     */
    virtual bool readFreezeFrame(uint8_t index, FreezeFrameRecord& out) = 0;

    /**
     * Persist \p record (freeze frame) at \p index.
     * \return true on success
     */
    virtual bool writeFreezeFrame(uint8_t index, FreezeFrameRecord const& record) = 0;

    /**
     * Erase all persisted DTC records and freeze frames.
     * \return true on success
     */
    virtual bool eraseAll() = 0;

protected:
    // CPP-024: interface destructors are protected and non-virtual; callers must
    // never own/delete an IFaultStorage through a base-class pointer.
    ~IFaultStorage() = default;
};

} // namespace uds

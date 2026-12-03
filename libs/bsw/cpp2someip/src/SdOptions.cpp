/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "someip/SdOptions.h"
#include "someip/SdConstants.h"

#include <etl/unaligned_type.h>

namespace someip
{
bool SdOptions::init(::etl::span<uint8_t const> const& payload, size_t const entriesLength)
{
    constexpr size_t entriesOffset
        = static_cast<size_t>(SdConstants::SD_ENTRIES_LENGTH_OFFSET)
          + static_cast<size_t>(SdConstants::SD_ENTRIES_LENGTH_FIELD_LENGTH);
    if (payload.size() < entriesOffset)
    {
        return false;
    }
    // Options start after the entries, so we need to check that the payload is large enough to
    // contain the entries.
    if ((payload.size() - entriesOffset) < entriesLength)
    {
        return false;
    }
    // Options length field is located after the entries, so we need to check that the payload is
    // large enough to contain it.
    size_t const optionsLengthOffset = entriesOffset + entriesLength;
    if ((payload.size() - static_cast<uint16_t>(SdConstants::SD_OPTIONS_LENGTH_FIELD_LENGTH))
        < optionsLengthOffset)
    {
        return false;
    }
    // Read the options length field and check that the payload is large enough to contain the
    // options.
    uint32_t const optionsLength = ::etl::be_uint32_t(&payload[optionsLengthOffset]);
    size_t const optionsPosition
        = optionsLengthOffset + static_cast<uint16_t>(SdConstants::SD_OPTIONS_LENGTH_FIELD_LENGTH);
    if (payload.size() - optionsPosition < optionsLength)
    {
        return false;
    }

    if (optionsPosition == payload.size())
    {
        _optionsData = decltype(_optionsData)();
    }
    else
    {
        _optionsData = payload.subspan(optionsPosition, optionsLength);
    }

    return true;
}

void SdOptions::readIndexValues(::etl::span<uint8_t const> const& entry)
{
    _options1Index = entry[static_cast<uint16_t>(SdConstants::SD_OPTIONS_1_INDEX_OFFSET)];
    _options2Index = entry[static_cast<uint16_t>(SdConstants::SD_OPTIONS_2_INDEX_OFFSET)];
    _options1Num   = entry[static_cast<uint16_t>(SdConstants::SD_OPTIONS_NUM_OFFSET)]
                   >> static_cast<uint8_t>(4U);
    _options2Num = entry[static_cast<uint16_t>(SdConstants::SD_OPTIONS_NUM_OFFSET)]
                   & static_cast<uint8_t>(0x0FU);
}

} // namespace someip

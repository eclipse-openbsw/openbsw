/********************************************************************************
 * Copyright (c) 2026 KPIT Technologies Ltd
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "uds/FaultManager.h"
#include "uds/DtcRecord.h"
#include "uds/FaultManagementConfig.h"
#include "uds/IFaultStorage.h"

#include <etl/array.h>
#include <gtest/gtest.h>

namespace
{
using namespace ::uds;

/**
 * In-memory IFaultStorage double. Unlike a gmock expectation list, this keeps real
 * state across calls so round-trip (write -> re-init -> read) regression tests are
 * possible, e.g. for the NVM-compaction and CRC-payload-size bugs flagged in review.
 */
class FakeFaultStorage : public IFaultStorage
{
public:
    static constexpr uint8_t SLOT_COUNT
        = static_cast<uint8_t>(2U * FaultManagementConfig::MAX_DTC_RECORDS);

    bool readDtcRecord(uint8_t index, DtcRecord& out) override
    {
        if ((index >= SLOT_COUNT) || !_dtcWritten[index])
        {
            return false;
        }
        out = _dtcRecords[index];
        return true;
    }

    bool writeDtcRecord(uint8_t index, DtcRecord const& record) override
    {
        if (index >= SLOT_COUNT)
        {
            return false;
        }
        _dtcRecords[index] = record;
        _dtcWritten[index] = true;
        return true;
    }

    bool readFreezeFrame(uint8_t index, FreezeFrameRecord& out) override
    {
        if ((index >= FaultManagementConfig::MAX_DTC_RECORDS) || !_ffWritten[index])
        {
            return false;
        }
        out = _freezeFrames[index];
        return true;
    }

    bool writeFreezeFrame(uint8_t index, FreezeFrameRecord const& record) override
    {
        if (index >= FaultManagementConfig::MAX_DTC_RECORDS)
        {
            return false;
        }
        _freezeFrames[index] = record;
        _ffWritten[index]    = true;
        return true;
    }

    bool eraseAll() override
    {
        _dtcWritten.fill(false);
        _ffWritten.fill(false);
        return true;
    }

    /** Test accessor: whether a DTC id is still present (and considered written) at a slot. */
    uint32_t dtcIdAt(uint8_t index) const
    {
        return _dtcWritten[index] ? _dtcRecords[index].dtcId : 0U;
    }

private:
    etl::array<DtcRecord, SLOT_COUNT> _dtcRecords{};
    etl::array<bool, SLOT_COUNT> _dtcWritten{};
    etl::array<FreezeFrameRecord, FaultManagementConfig::MAX_DTC_RECORDS> _freezeFrames{};
    etl::array<bool, FaultManagementConfig::MAX_DTC_RECORDS> _ffWritten{};
};

constexpr uint32_t DTC_A = 0x123456U;
constexpr uint32_t DTC_B = 0xABCDEFU;

/**
 * A freshly initialised FaultManager with no storage reports no DTCs and allows
 * DTC setting by default.
 */
TEST(FaultManagerTest, InitWithNullStorageStartsEmpty)
{
    FaultManager cut;
    cut.init(nullptr, nullptr);

    etl::array<uint8_t, 32> buffer{};
    uint16_t length = 0U;
    EXPECT_EQ(
        0U, cut.getDtcList(0xFFU, buffer.data(), static_cast<uint16_t>(buffer.size()), length));
    EXPECT_TRUE(cut.isDtcSettingEnabled());
}

/**
 * onEventConfirmed() must set TEST_FAILED and CONFIRMED_DTC on first call and must not
 * do so when DTC setting has been disabled via setDtcSettingEnabled(false) (UDS $85).
 */
TEST(FaultManagerTest, OnEventConfirmedSetsFailedAndConfirmedBits)
{
    FaultManager cut;
    cut.init(nullptr, nullptr);

    cut.onEventConfirmed(DTC_A);

    uint8_t const status = cut.getDtcStatus(DTC_A);
    EXPECT_NE(0U, status & DtcStatusBits::TEST_FAILED);
    EXPECT_NE(0U, status & DtcStatusBits::CONFIRMED_DTC);
    EXPECT_NE(0U, status & DtcStatusBits::PENDING_DTC);
}

/**
 * onEventConfirmed() must not record a DTC while DTC setting has been disabled
 * via setDtcSettingEnabled(false) (UDS $85).
 */
TEST(FaultManagerTest, OnEventConfirmedIsIgnoredWhenDtcSettingDisabled)
{
    FaultManager cut;
    cut.init(nullptr, nullptr);
    cut.setDtcSettingEnabled(false);

    cut.onEventConfirmed(DTC_A);

    EXPECT_EQ(0U, cut.getDtcStatus(DTC_A));
}

/**
 * onEventPassed() clears TEST_FAILED but must keep CONFIRMED_DTC set; healing only
 * happens through aging in onOperationCycleEnd(), not immediately on a single pass report.
 */
TEST(FaultManagerTest, OnEventPassedClearsTestFailedButKeepsConfirmed)
{
    FaultManager cut;
    cut.init(nullptr, nullptr);
    cut.onEventConfirmed(DTC_A);

    cut.onEventPassed(DTC_A);

    uint8_t const status = cut.getDtcStatus(DTC_A);
    EXPECT_EQ(0U, status & DtcStatusBits::TEST_FAILED);
    EXPECT_NE(0U, status & DtcStatusBits::CONFIRMED_DTC);
}

/**
 * A DTC that stops failing must auto-heal (CONFIRMED_DTC cleared, record removed) after
 * exactly FaultManagementConfig::DEFAULT_AGING_THRESHOLD consecutive clean operation cycles.
 */
TEST(FaultManagerTest, OnOperationCycleEndHealsAfterAgingThreshold)
{
    FaultManager cut;
    cut.init(nullptr, nullptr);
    cut.onEventConfirmed(DTC_A);
    cut.onEventPassed(DTC_A);

    for (uint16_t cycle = 0U; cycle < FaultManagementConfig::DEFAULT_AGING_THRESHOLD; ++cycle)
    {
        cut.onOperationCycleEnd();
    }

    EXPECT_EQ(0U, cut.getDtcStatus(DTC_A));
}

/**
 * clearAllDtcs() must empty the DTC list and (when storage is attached) erase it too.
 */
TEST(FaultManagerTest, ClearAllDtcsEmptiesList)
{
    FakeFaultStorage storage;
    FaultManager cut;
    cut.init(&storage, nullptr);
    cut.onEventConfirmed(DTC_A);

    EXPECT_TRUE(cut.clearAllDtcs());

    etl::array<uint8_t, 32> buffer{};
    uint16_t length = 0U;
    EXPECT_EQ(
        0U, cut.getDtcList(0xFFU, buffer.data(), static_cast<uint16_t>(buffer.size()), length));
}

/**
 * Regression test for the "assumes crc32 is the last 4 bytes of DtcRecord" review
 * comment (FaultManager.cpp:504 / :48, rolandreichweinbmw): DtcRecord has trailing
 * alignment padding after crc32 (uint64_t timestamp members force 8-byte struct
 * alignment). A CRC payload size derived from sizeof(DtcRecord) instead of
 * offsetof(DtcRecord, crc32) would fold the crc32 field itself (and/or the padding)
 * into the hashed payload, so a record would fail its own CRC check immediately
 * after the very first storage round-trip. Confirms a confirmed DTC survives a
 * write -> reload cycle through a fresh FaultManager instance.
 */
TEST(FaultManagerTest, ConfirmedDtcSurvivesStorageRoundTrip)
{
    FakeFaultStorage storage;
    {
        FaultManager cut;
        cut.init(&storage, nullptr);
        cut.onEventConfirmed(DTC_A);
    }

    FaultManager reloaded;
    reloaded.init(&storage, nullptr);

    uint8_t const status = reloaded.getDtcStatus(DTC_A);
    EXPECT_NE(0U, status & DtcStatusBits::CONFIRMED_DTC);
}

/**
 * Regression test for the NVM healed-entry retention bug (FaultManager.cpp:249,
 * matthiaskessler/rolandreichweinbmw): onOperationCycleEnd() compacts healed (dtcId==0)
 * slots out of the in-RAM table, but previously never re-wrote the shifted survivor to
 * its new storage slot nor erased the vacated tail slot. On the next init(), the stale
 * tail slot's contents were read back as a "valid" resurrected record. This test drives
 * DTC_A to healed (removed) while DTC_B stays confirmed, then verifies via a brand new
 * FaultManager instance over the same storage that DTC_A does NOT reappear and DTC_B
 * is still present.
 */
TEST(FaultManagerTest, HealedDtcDoesNotResurrectFromNvmAfterCompaction)
{
    FakeFaultStorage storage;
    {
        FaultManager cut;
        cut.init(&storage, nullptr);
        cut.onEventConfirmed(DTC_A);
        cut.onEventConfirmed(DTC_B);
        cut.onEventPassed(DTC_A); // DTC_A will age out; DTC_B keeps re-occurring

        for (uint16_t cycle = 0U; cycle < FaultManagementConfig::DEFAULT_AGING_THRESHOLD; ++cycle)
        {
            cut.onEventConfirmed(DTC_B); // keep DTC_B's aging counter reset every cycle
            cut.onOperationCycleEnd();
        }
    }

    FaultManager reloaded;
    reloaded.init(&storage, nullptr);

    EXPECT_EQ(0U, reloaded.getDtcStatus(DTC_A));
    EXPECT_NE(0U, reloaded.getDtcStatus(DTC_B) & DtcStatusBits::CONFIRMED_DTC);
}

/**
 * getStorageFillPercent() reflects the proportion of MAX_DTC_RECORDS slots in use.
 */
TEST(FaultManagerTest, StorageFillPercentReflectsRecordCount)
{
    FaultManager cut;
    cut.init(nullptr, nullptr);
    cut.onEventConfirmed(DTC_A);

    uint8_t const expected = static_cast<uint8_t>(
        100U / static_cast<uint32_t>(FaultManagementConfig::MAX_DTC_RECORDS));
    EXPECT_EQ(expected, cut.getStorageFillPercent());
}

/**
 * Health telemetry counters start at zero and increment one at a time.
 */
TEST(FaultManagerTest, TelemetryCountersIncrement)
{
    FaultManager cut;
    cut.init(nullptr, nullptr);

    EXPECT_EQ(0U, cut.getWatchdogResetCount());
    cut.incrementWatchdogResetCount();
    cut.incrementUnexpectedResetCount();
    cut.incrementStackOverflowCount();

    EXPECT_EQ(1U, cut.getWatchdogResetCount());
    EXPECT_EQ(1U, cut.getUnexpectedResetCount());
    EXPECT_EQ(1U, cut.getStackOverflowCount());
}

} // namespace

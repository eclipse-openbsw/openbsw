/********************************************************************************
 * Copyright (c) 2026 BMW AG
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#pragma once

#include <features/communication/vehicleStatusCommon.h>
#include <features/communication/vehicleStatusReader.h>
#include <features/communication/vehicleStatusTypes.h>
#include <features/communication/vehicleStatusWriter.h>
#include <middleware/sig/qualifier.h>

#include <cstdint>

namespace application
{

using features::communication::Gear;
using features::communication::Lights;
using features::communication::vehicleStatus;
using features::communication::vehicleStatusReader;
using features::communication::vehicleStatusWriter;
using middleware::sig::integration::Qualifier;

class SignalReaderApp
{
public:
    // [signal-read-start]
    void run()
    {
        vehicleStatus const data = reader_.read();
        if (qualifier_.getQualification() == Qualifier::Qualification::Ok)
        {
            speedKmh_  = data.speedToPhysical();
            parked_    = (data.gear == Gear::Park);
            leftLight_ = data.lights.testLeft();
        }
    }

    // [signal-read-end]

private:
    // [signal-reader-start]
    Qualifier qualifier_{};
    vehicleStatusReader reader_{&qualifier_};
    // [signal-reader-end]

    double speedKmh_{0.0};
    bool parked_{false};
    bool leftLight_{false};
};

class SignalWriterApp
{
public:
    // [signal-write-start]
    void run()
    {
        writer_.writeSpeedFromPhysical(88.5);
        writer_.writeGear(Gear::Drive);
        writer_.writeLights(Lights{0b01U});
        writer_.commit();
    }

    // [signal-write-end]

    // [signal-transmission-start]
    void onIgnitionChanged(bool const ignitionOn)
    {
        writer_.setActiveCondition(ignitionOn); // switch between modeFalse and modeTrue
    }

    void onUrgentChange()
    {
        writer_.triggerPduEvent(); // request an event send, respecting debounce
    }

    // [signal-transmission-end]

private:
    // [signal-writer-start]
    vehicleStatusWriter writer_{}; // all bits set until you write and commit
    // [signal-writer-end]
};

} // namespace application

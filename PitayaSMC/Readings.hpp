//
//  Readings.hpp
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//
//  When a number that a driver has published is a reading. No kernel in it, so that the tests run it on a Mac.
//  The drivers and PitayaSMC have agreed on the properties; each is there or not, and one that is not there means: not known now.
//

#pragma once

#include <stdint.h>

namespace pitaya {

/// A number that may be missing
struct Reading {
    bool good = false;
    uint32_t value = 0;
};

/// What one driver's properties say at this moment, as they are
struct Published {
    Reading temperature; // Temperature, thousandths of a degree Celsius
    Reading rotation;    // FanRPM, turns in a minute
    Reading fault;       // FanFaultCode
    Reading fans;        // FanCount
    Reading quiet;       // FanQuiet
};

/// The properties are read one by one while their driver may be writing them, so an old code can stand beside a new number. That does no harm, as a number that is none tells it by itself:
/// a temperature is 0 then, and a rotation above kFastest.
/// FanFaultCode
enum : uint32_t { kNoFault, kNoTemperature, kStrangeTemperature, kFanStands, kStrangeRotation };

constexpr uint32_t kHottest = 125000, kFastest = 20000;

inline Reading
temperature(const Published &published)
{
    const bool failed = published.fault.good && (published.fault.value == kNoTemperature || published.fault.value == kStrangeTemperature);
    const uint32_t value = published.temperature.value;
    return published.temperature.good && !failed && value != 0 && value <= kHottest ? Reading { true, value } : Reading {}; // 0: it could not be read
}

/// 0 is a reading, too: the fan stands
inline Reading
rotation(const Published &published)
{
    const bool failed = published.fault.good && published.fault.value == kStrangeRotation;
    return published.rotation.good && !failed && published.rotation.value <= kFastest ? published.rotation : Reading {};
}

/// How many fans there are. The fan's driver alone can tell a fan that stands from one that is not there, so its word is taken.
inline Reading
fans(const Published &published)
{
    return published.fans.good && published.fans.value <= UINT8_MAX ? published.fans : Reading {};
}

/// Whether a wish for quiet is in force. Missing: the driver does not know such wishes.
inline Reading
quiet(const Published &published)
{
    return published.quiet.good && published.quiet.value <= 1 ? published.quiet : Reading {};
}

/// What is true at this moment, from all drivers together
struct Readings {
    Reading temperature, rotation, fans, quiet;

    /// The first driver that has a reading is taken. The temperature may be one driver's and the fan another's; what is said of the fan is all of the same one, and a fault of one driver spoils nothing of another's.
    void
    add(const Published &driver)
    {
        if (!temperature.good) {
            temperature = pitaya::temperature(driver);
        }
        if (!fans.good && pitaya::fans(driver).good) {
            fans = pitaya::fans(driver);
            rotation = pitaya::rotation(driver);
            quiet = pitaya::quiet(driver);
        }
    }

    bool isComplete() const { return temperature.good && fans.good; }
};

} // namespace pitaya

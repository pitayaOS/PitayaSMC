//
//  ReadingsTests.mm
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//

#import <XCTest/XCTest.h>
#include <utility>
#include "../PitayaSMC/Readings.hpp"

using namespace pitaya;

@interface ReadingsTests : XCTestCase
@end

@implementation ReadingsTests

- (void)setUp
{
    self.continueAfterFailure = NO; // else a mistake is told some 100,000 times
}

- (void)testWhatIsNotThereIsNoReading
{
    const Published nothing;
    XCTAssertFalse(temperature(nothing).good || rotation(nothing).good || fans(nothing).good || quiet(nothing).good);
}

/// Which faults spoil which reading; 5: a code that nobody has agreed on
- (void)testFaults
{
    for (uint32_t code = 0; code <= 5; code++) {
        const Published now = { .temperature = { true, 50000 }, .rotation = { true, 2400 }, .fault = { true, code }, .fans = { true, 1 }, .quiet = { true, 0 } };
        XCTAssertEqual(temperature(now).good, code != 1 && code != 2);
        XCTAssertEqual(rotation(now).good, code != 4);
        XCTAssertTrue(fans(now).good && quiet(now).good);
    }
}

/// What a driver publishes with a fault is no reading beside any code, also one from before or after.
- (void)testABadNumberNeedsNoCode
{
    for (uint32_t code = 0; code <= 5; code++) {
        for (bool there : { false, true }) {
            const Published now = { .temperature = { true, 0 }, .rotation = { true, 20001 }, .fault = { there, code } };
            XCTAssertFalse(temperature(now).good || rotation(now).good);
        }
    }
}

- (void)testTwoDrivers
{
    const Published sensor = { .temperature = { true, 50000 } }, fan = { .rotation = { true, 2400 }, .fault = { true, kNoTemperature }, .fans = { true, 1 }, .quiet = { true, 1 } },
                    second = { .temperature = { true, 60000 }, .rotation = { true, 1000 }, .fault = { true, kNoFault }, .fans = { true, 2 } };
    for (int order = 0; order < 2; order++) {
        Readings all;
        XCTAssertFalse(all.isComplete());
        all.add(order ? fan : sensor);
        XCTAssertFalse(all.isComplete());
        all.add(order ? sensor : fan);
        XCTAssertTrue(all.isComplete());
        all.add(second); // comes too late for anything
        XCTAssertTrue(all.temperature.good && all.temperature.value == 50000 && all.rotation.value == 2400 && all.fans.value == 1 && all.quiet.good && all.quiet.value == 1);
    }
    Readings all;
    all.add(second);
    all.add(fan); // the first knows no wishes: what the second says of its own fan is not taken for it
    XCTAssertTrue(all.fans.value == 2 && !all.quiet.good);
}

- (void)testLimits
{
    Published now;
    for (auto [value, good] : { std::pair { 0u, false }, { 1u, true }, { 125000u, true }, { 125001u, false }, { 0xffffffffu, false } }) {
        now.temperature = { true, value };
        XCTAssertEqual(temperature(now).good, good);
    }
    for (auto [value, good] : { std::pair { 0u, true }, { 20000u, true }, { 20001u, false }, { 0xffffffffu, false } }) {
        now.rotation = { true, value };
        XCTAssertEqual(rotation(now).good, good);
    }
    now.rotation = { true, 0 };
    now.fault = { true, kFanStands };
    XCTAssertTrue(rotation(now).good); // it stands, and that is true
    now.fans = { true, 0 };
    XCTAssertTrue(fans(now).good && fans(now).value == 0);
    now.fans = { true, 256 }; // would be 0 in the key's one byte
    XCTAssertFalse(fans(now).good);
    now.quiet = { true, 2 };
    XCTAssertFalse(quiet(now).good);
}

@end

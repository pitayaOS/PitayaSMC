//
//  PersonalityTests.mm
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//

#import <XCTest/XCTest.h>

@interface PersonalityTests : XCTestCase
@end

@implementation PersonalityTests

/// How the kernel starts it, and what macOS looks for
- (void)testInfo
{
    NSString *file = [[@__FILE__ stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"../PitayaSMC/Info.plist"];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfURL:[NSURL fileURLWithPath:file] error:nil];
    // All of it: one key more or less, and it does not start, starts too late, or Apple's class is called for its hardware
    NSDictionary *personality = @{
        @"CFBundleIdentifier" : @"$(PRODUCT_BUNDLE_IDENTIFIER)",
        @"IOClass" : @"PitayaSMC",
        @"IOMatchCategory" : @"PitayaSMC",
        @"IOProviderClass" : @"IOResources", // there from the start, whether anybody measures or not
        @"IOResourceMatch" : @"IOKit",
        @"IOUserClientClass" : @"AppleSMCClient", // the only one that the sandbox of PerfPowerServices allows
    };
    XCTAssertEqualObjects(info[@"IOKitPersonalities"], @{ @"PitayaSMC" : personality });
    XCTAssertEqualObjects(info[@"OSBundleRequired"], @"Root");
    XCTAssertNotNil(info[@"OSBundleLibraries"][@"com.apple.driver.AppleSMC"]);
}

@end

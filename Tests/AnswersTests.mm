//
//  AnswersTests.mm
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//
//  Every question that the service knows, byte by byte, and questions by chance.
//

#import <XCTest/XCTest.h>
#include <random>
#include <vector>
#include "../PitayaSMC/Answers.hpp"

using namespace pitaya;

namespace {

struct FakeBoard {
    Published now;
    bool takesWishes = false;
    std::vector<bool> wishes;

    Readings
    readings() const
    {
        Readings all;
        all.add(now);
        return all;
    }
    bool
    wishQuiet(bool wish)
    {
        if (takesWishes) {
            wishes.push_back(wish);
            now.quiet = { true, wish };
        }
        return takesWishes;
    }
};

using Bytes = std::vector<uint8_t>;

void
put(Bytes &bytes, size_t at, uint32_t number)
{
    for (size_t i = 0; i < 4; i++) {
        bytes[at + i] = static_cast<uint8_t>(number >> 8 * i);
    }
}

Bytes
question(size_t size, uint8_t command, uint32_t key, uint32_t length = 0, uint32_t index = 0)
{
    Bytes q(size);
    put(q, 0x00, key);
    put(q, 0x1c, length);
    q[0x2a] = command;
    put(q, 0x2c, index);
    return q;
}

Bytes
ask(FakeBoard &board, const Bytes &q)
{
    Bytes a(q.size(), 0xaa); // old memory, of which nothing may be left
    Answers<FakeBoard>(board).answer(q.data(), a.data(), q.size());
    return a;
}

/// An answer that is 0 but for the bytes that are named
Bytes
only(size_t size, std::initializer_list<std::pair<size_t, std::vector<uint8_t>>> pieces)
{
    Bytes a(size);
    for (const auto &[at, bytes] : pieces) {
        std::copy(bytes.begin(), bytes.end(), a.begin() + static_cast<long>(at));
    }
    return a;
}

FakeBoard
warm()
{
    FakeBoard board;
    board.now = { .temperature = { true, 45750 }, .rotation = { true, 2217 }, .fault = { true, kNoFault }, .fans = { true, 1 }, .quiet = { true, 0 } };
    return board;
}

constexpr size_t kSizes[] = { 0x50, 0xa8 };
const uint32_t kNames[] = { name("#KEY"), name("DICT"), name("F0Ac"), name("FNum"), name("TC0F"), name("TCMb") };

} // namespace

@interface AnswersTests : XCTestCase
@end

@implementation AnswersTests

- (void)setUp
{
    self.continueAfterFailure = NO; // else a mistake is told some 100,000 times
}

- (void)testGoingThroughAllKeysEnds
{
    for (size_t size : kSizes) {
        FakeBoard board = warm();
        const std::vector<std::vector<uint8_t>> names = { { 0x59, 0x45, 0x4b, 0x23 }, { 0x54, 0x43, 0x49, 0x44 }, { 0x63, 0x41, 0x30, 0x46 }, { 0x6d, 0x75, 0x4e, 0x46 }, { 0x46, 0x30, 0x43, 0x54 }, { 0x62, 0x4d, 0x43, 0x54 } };
        for (uint32_t i = 0; i < 6; i++) {
            XCTAssertTrue(ask(board, question(size, 8, 0, 0, i)) == only(size, { { 0x00, names[i] } }), @"index %u", i);
        }
        for (uint32_t i : { 6u, 7u, 100u, 0x7fffffffu, 0x80000000u, 0xffffffffu }) {
            XCTAssertTrue(ask(board, question(size, 8, 0, 0, i)) == only(size, { { 0x28, { 0xb8 } } }), @"index %u", i);
        }
        XCTAssertTrue(ask(board, question(size, 7, 0)) == only(size, { { 0x2c, { 6 } } }));
    }
}

- (void)testInformation
{
    for (size_t size : kSizes) {
        for (FakeBoard board : { warm(), FakeBoard {} }) { // the same with and without values
            XCTAssertTrue(ask(board, question(size, 9, name("#KEY"))) == only(size, { { 0x1c, { 4 } }, { 0x20, { 0x32, 0x33, 0x69, 0x75, 0x80 } } }));
            XCTAssertTrue(ask(board, question(size, 9, name("FNum"))) == only(size, { { 0x1c, { 1 } }, { 0x20, { 0x20, 0x38, 0x69, 0x75, 0x80 } } }));
            XCTAssertTrue(ask(board, question(size, 9, name("DICT"))) == only(size, { { 0x1c, { 1 } }, { 0x20, { 0x20, 0x38, 0x69, 0x75, 0xc0 } } }));
            for (uint32_t key : { name("F0Ac"), name("TC0F"), name("TCMb") }) {
                XCTAssertTrue(ask(board, question(size, 9, key)) == only(size, { { 0x1c, { 4 } }, { 0x20, { 0x20, 0x74, 0x6c, 0x66, 0x80 } } }));
            }
            XCTAssertTrue(ask(board, question(size, 9, name("CHLS"))) == only(size, { { 0x28, { 0x84 } } }));
        }
    }
}

- (void)testValues
{
    for (size_t size : kSizes) {
        FakeBoard board = warm();
        XCTAssertTrue(ask(board, question(size, 5, name("#KEY"), 4)) == only(size, { { 0x30, { 0, 0, 0, 6 } } }));
        XCTAssertTrue(ask(board, question(size, 5, name("FNum"), 1)) == only(size, { { 0x30, { 1 } } }));
        XCTAssertTrue(ask(board, question(size, 5, name("F0Ac"), 4)) == only(size, { { 0x30, { 0x00, 0x90, 0x0a, 0x45 } } }));
        XCTAssertTrue(ask(board, question(size, 5, name("TC0F"), 4)) == only(size, { { 0x30, { 0x00, 0x00, 0x37, 0x42 } } }));
        XCTAssertTrue(ask(board, question(size, 5, name("TCMb"), 4)) == only(size, { { 0x30, { 0x00, 0x00, 0x37, 0x42 } } }));
        board.now.quiet = { true, 1 };
        XCTAssertTrue(ask(board, question(size, 5, name("DICT"), 1)) == only(size, { { 0x30, { 1 } } }));
        for (uint32_t key : kNames) {
            for (uint32_t length : { 0u, 2u, 3u, 5u, 32u, 0x78u, 0x79u, 0xffffffffu }) {
                XCTAssertTrue(ask(board, question(size, 5, key, length)) == only(size, { { 0x28, { 0x87 } } }));
            }
        }
        for (uint32_t key : { name("OSK0"), name("OSK1"), name("BATC"), name("mTPL"), 0u, 0xffffffffu }) {
            XCTAssertTrue(ask(board, question(size, 5, key, 32)) == only(size, { { 0x28, { 0x84 } } }));
        }
    }
}

- (void)testWithoutAnyDriverOnlyTheCountHasAValue
{
    FakeBoard board;
    for (const Key &key : kKeys) {
        const Bytes a = ask(board, question(0x50, 5, key.name, key.size));
        XCTAssertEqual(a[0x28], key.what == What::keys ? 0 : 0x85);
        XCTAssertTrue(key.what == What::keys || a == only(0x50, { { 0x28, { 0x85 } } }));
    }
}

- (void)testOneKeyAloneCanBeWritten
{
    for (size_t size : kSizes) {
        FakeBoard board = warm();
        for (int takes = 0; takes < 2; takes++) {
            board.takesWishes = takes != 0;
            for (uint32_t key : kNames) {
                for (uint32_t length : { 0u, 1u, 2u, 4u, 32u, 0xffffffffu }) {
                    for (int data = 0; data < 256; data++) {
                        Bytes q = question(size, 6, key, length);
                        std::fill(q.begin() + 0x30, q.end(), static_cast<uint8_t>(data));
                        board.wishes.clear();
                        const bool good = takes && key == name("DICT") && length == 1 && data < 2;
                        XCTAssertTrue(ask(board, q) == only(size, { { 0x28, { static_cast<uint8_t>(good ? 0 : 0x86) } } })); // nothing of the data comes back
                        XCTAssertTrue(board.wishes == (good ? std::vector<bool> { data == 1 } : std::vector<bool> {}));
                    }
                }
            }
            XCTAssertTrue(ask(board, question(size, 6, name("HBKP"), 32)) == only(size, { { 0x28, { 0x84 } } }));
        }
        ask(board, question(size, 6, name("DICT"), 1)); // 0
        XCTAssertTrue(ask(board, question(size, 5, name("DICT"), 1)) == only(size, {}));
    }
}

- (void)testOtherCommands
{
    for (size_t size : kSizes) {
        FakeBoard board = warm();
        for (int command = 0; command < 256; command++) {
            if (command >= 5 && command <= 9) {
                continue;
            }
            const uint8_t known = command == 12 ? 0x84 : command == 17 ? 0xcb : 0x82, unknown = command == 12 || command == 17 ? 0x84 : 0x82;
            XCTAssertTrue(ask(board, question(size, static_cast<uint8_t>(command), name("TC0F"), 4)) == only(size, { { 0x28, { known } } }));
            XCTAssertTrue(ask(board, question(size, static_cast<uint8_t>(command), name("nope"), 4)) == only(size, { { 0x28, { unknown } } }));
        }
    }
}

- (void)testSizes
{
    for (size_t q = 0; q < 0x100; q++) {
        for (size_t a = 0; a < 0x100; a++) {
            XCTAssertEqual(Answers<FakeBoard>::fits(q, a), q == a && (q == 0x50 || q == 0xa8));
        }
    }
}

/// Whatever is asked: the answer in the question's own memory is the same, only bytes with a meaning are not 0, and nothing but a good wish reaches the board.
- (void)testQuestionsByChance
{
    std::mt19937 chance(20261229);
    FakeBoard board = warm();
    board.takesWishes = true;
    for (int i = 0; i < 300000; i++) {
        Bytes q(i % 2 ? 0x50 : 0xa8);
        for (uint8_t &byte : q) {
            byte = static_cast<uint8_t>(chance());
        }
        if (chance() % 4) {
            put(q, 0x00, kNames[chance() % 6]);
            q[0x2a] = static_cast<uint8_t>(chance() % 20);
            put(q, 0x1c, chance() % 6);
            q[0x30] = chance() % 3;
        }
        FakeBoard second = board;
        const size_t before = board.wishes.size();
        const Bytes a = ask(board, q);
        Bytes same = q;
        Answers<FakeBoard>(second).answer(same.data(), same.data(), same.size());
        XCTAssertTrue(a == same);
        const bool wish = q[0x2a] == 6 && a[0x28] == 0;
        XCTAssertEqual(board.wishes.size() - before, wish ? 1u : 0u);
        for (size_t at = 0; at < a.size(); at++) {
            const bool may = at < 4 || (at >= 0x1c && at < 0x25) || at == 0x28 || (at >= 0x2c && at < 0x34);
            XCTAssertTrue(may || a[at] == 0);
        }
        if (board.wishes.size() > 1000) {
            board.wishes.clear();
        }
    }
}

- (void)testFloatsAreTheNearest
{
    for (uint32_t i = 0; i <= 200000; i++) {
        const float thousandth = static_cast<float>(static_cast<double>(i) / 1000), whole = static_cast<float>(i);
        uint32_t bits;
        memcpy(&bits, &thousandth, 4);
        XCTAssertEqual(floatBits(i, 1000), bits);
        memcpy(&bits, &whole, 4);
        XCTAssertEqual(floatBits(i, 1), bits);
    }
    for (uint32_t i : { 0xffffffu, 0x1000000u, 0x1000001u, 0x1000003u, 0xfffffffeu, 0xffffffffu }) { // where whole numbers are rounded
        const float whole = static_cast<float>(i);
        uint32_t bits;
        memcpy(&bits, &whole, 4);
        XCTAssertEqual(floatBits(i, 1), bits);
    }
}

@end

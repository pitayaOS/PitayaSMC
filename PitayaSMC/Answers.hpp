//
//  Answers.hpp
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//
//  The questions that macOS asks a Mac's sensor chip, and the answers. No kernel in it, so that the tests run it on a Mac.
//
//  A question and its answer are of one size, 0x50 or 0xa8 bytes. Numbers lie lowest byte first, and a key or a type is a number too, its first letter the highest byte.
//  In the data it depends on the type: a "flt " lies lowest byte first, a "ui.." highest first.
//
//  The keys are the same from the first question to the last, as programs make their lists once. What may be missing is a value: kNotReadable then, never an invented number.
//  Whoever goes through the keys stops at kPastTheEnd and at nothing else: any other answer there makes PerfPowerServices go on for ever.
//

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "Readings.hpp"

namespace pitaya {

/// Results, the byte at Place::result
enum : uint8_t {
    kGood = 0x00,
    kBadCommand = 0x82,
    kNoSuchKey = 0x84,
    kNotReadable = 0x85, // also: there is no value now
    kNotWritable = 0x86,
    kWrongSize = 0x87,
    kPastTheEnd = 0xb8,
    kNotSupported = 0xcb,
};

enum : uint8_t { kRead = 5, kWrite = 6, kCount = 7, kKeyAtIndex = 8, kInformation = 9, kVersion = 12, kReadWithQuestion = 17 };

enum : uint8_t { kMayRead = 0x80, kMayWrite = 0x40 };

/// Where things lie in a question and an answer
struct Place {
    static constexpr size_t key = 0x00, size = 0x1c, type = 0x20, attributes = 0x24, result = 0x28, command = 0x2a, index = 0x2c, data = 0x30;
    static constexpr size_t small = 0x50, large = 0xa8;
};

constexpr uint32_t
name(const char (&letters)[5])
{
    return static_cast<uint32_t>(static_cast<uint8_t>(letters[0])) << 24 | static_cast<uint32_t>(static_cast<uint8_t>(letters[1])) << 16
        | static_cast<uint32_t>(static_cast<uint8_t>(letters[2])) << 8 | static_cast<uint8_t>(letters[3]);
}

enum class What : uint8_t { keys, quiet, rotation, fans, temperature };

struct Key {
    uint32_t name, type;
    uint8_t size, attributes;
    What what;
};

constexpr uint32_t kFloat = name("flt "), kByte = name("ui8 "), kWord = name("ui32");

/// In the order of their names. A key's index is its place here.
constexpr Key kKeys[] = {
    { name("#KEY"), kWord, 4, kMayRead, What::keys },
    { name("DICT"), kByte, 1, kMayRead | kMayWrite, What::quiet }, // dictation: 1 asks for a quiet fan, 0 no longer
    { name("F0Ac"), kFloat, 4, kMayRead, What::rotation },
    { name("FNum"), kByte, 1, kMayRead, What::fans },
    { name("TC0F"), kFloat, 4, kMayRead, What::temperature },
    { name("TCMb"), kFloat, 4, kMayRead, What::temperature }, // the same sensor: some programs ask for the one name, some for the other
};
constexpr uint32_t kKeysCount = sizeof(kKeys) / sizeof(kKeys[0]);

inline const Key *
find(uint32_t name)
{
    for (const Key &key : kKeys) {
        if (key.name == name) {
            return &key;
        }
    }
    return nullptr;
}

/// The bits of the float that is nearest to number / divisor, by whole numbers alone, as a kernel extension has no FPU
constexpr uint32_t
floatBits(uint32_t number, uint32_t divisor)
{
    if (number == 0) {
        return 0;
    }
    uint64_t top = number, bottom = divisor;
    int32_t exponent = 23;
    while (top < bottom << 23) {
        top <<= 1;
        exponent--;
    }
    while (top >= bottom << 24) {
        bottom <<= 1;
        exponent++;
    }
    uint64_t digits = top / bottom; // 24 of them, the first a 1
    const uint64_t rest = top % bottom * 2;
    if (rest > bottom || (rest == bottom && (digits & 1) != 0)) {
        digits++; // may become 1 << 24: the sum below is right then, too
    }
    return (static_cast<uint32_t>(exponent + 127 - 1) << 23) + static_cast<uint32_t>(digits);
}

/// Answers questions. `Board` has two functions:
///     Readings readings();         what is true now
///     bool wishQuiet(bool wish);   hands it on to the fan's driver; false: nobody took it
/// It keeps nothing, so any number of threads may ask at once.
template <class Board>
class Answers {
public:
    explicit Answers(Board &board) : _board(board) {}

    static constexpr bool
    fits(size_t questionSize, size_t answerSize)
    {
        return questionSize == answerSize && (questionSize == Place::small || questionSize == Place::large);
    }

    /// Both are of `size` bytes, for which fits() is true. They may be the same memory. Every byte of the answer that means nothing is 0.
    void
    answer(const uint8_t *question, uint8_t *answer, size_t size)
    {
        const uint32_t name = number(question + Place::key), length = number(question + Place::size), index = number(question + Place::index);
        const uint8_t command = question[Place::command], first = question[Place::data];
        memset(answer, 0, size);
        const Key *key = find(name);
        uint8_t &result = answer[Place::result];
        switch (command) {
        case kRead:
            result = read(name, length, answer + Place::data);
            break;
        case kWrite:
            result = write(name, length, first);
            break;
        case kCount:
            put(answer + Place::index, kKeysCount);
            break;
        case kKeyAtIndex:
            if (index < kKeysCount) {
                put(answer + Place::key, kKeys[index].name);
            } else {
                result = kPastTheEnd;
            }
            break;
        case kInformation:
            if (key == nullptr) {
                result = kNoSuchKey;
                break;
            }
            put(answer + Place::size, key->size);
            put(answer + Place::type, key->type);
            answer[Place::attributes] = key->attributes;
            break;
        case kVersion:
            result = kNoSuchKey; // there is no firmware that has one
            break;
        case kReadWithQuestion:
            result = key != nullptr ? kNotSupported : kNoSuchKey;
            break;
        default:
            result = kBadCommand;
        }
    }

    /// `data` has room for the key's size, 4 bytes at most. It is written only with kGood.
    uint8_t
    read(uint32_t name, uint32_t size, uint8_t *data)
    {
        const Key *key = find(name);
        if (key == nullptr) {
            return kNoSuchKey;
        }
        if (size != key->size) {
            return kWrongSize;
        }
        const Reading reading = value(key->what);
        if (!reading.good) {
            return kNotReadable;
        }
        if (key->type == kFloat) {
            put(data, floatBits(reading.value, key->what == What::temperature ? 1000 : 1));
        } else {
            for (uint32_t i = 0; i < size; i++) {
                data[i] = static_cast<uint8_t>(reading.value >> 8 * (size - 1 - i));
            }
        }
        return kGood;
    }

    /// One key alone can be written, and only with 0 and 1. What is refused is looked at no further, and kept nowhere.
    uint8_t
    write(uint32_t name, uint32_t size, uint8_t data)
    {
        const Key *key = find(name);
        if (key == nullptr) {
            return kNoSuchKey;
        }
        const bool may = key->what == What::quiet && size == key->size && data <= 1;
        return may && _board.wishQuiet(data == 1) ? kGood : kNotWritable;
    }

private:
    Board &_board;

    Reading
    value(What what)
    {
        switch (what) {
        case What::keys:
            return { true, kKeysCount };
        case What::quiet:
            return _board.readings().quiet;
        case What::rotation:
            return _board.readings().rotation;
        case What::fans:
            return _board.readings().fans;
        case What::temperature:
            return _board.readings().temperature;
        }
        return {};
    }

    static uint32_t
    number(const uint8_t *from)
    {
        return static_cast<uint32_t>(from[0]) | static_cast<uint32_t>(from[1]) << 8 | static_cast<uint32_t>(from[2]) << 16 | static_cast<uint32_t>(from[3]) << 24;
    }

    static void
    put(uint8_t *to, uint32_t number)
    {
        for (int i = 0; i < 4; i++) {
            to[i] = static_cast<uint8_t>(number >> 8 * i);
        }
    }
};

} // namespace pitaya

//
//  asksmc.cpp
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//
//  On a board that runs macOS: asks the service AppleSMC as programs do, through Apple's client, and compares every answer with what PitayaSMC has to say. It changes nothing, but for "quiet" as root.
//
//    asksmc          all keys with their values, then all checks. As root the writes are tried too: every one has to be refused, but DICT with 0 and 1 if the fan's driver knows wishes
//    asksmc values   the values alone
//    asksmc quiet    as root: asks for a quiet fan, shows for 15 s what the fan does, and takes the wish back
//    asksmc many     200 times opened and closed, then eight programs at once, of which half are killed in the middle
//  It refuses to go on if the service is not PitayaSMC, so on a Mac it does nothing.
//

#include "../../PitayaSMC/Answers.hpp"
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <initializer_list>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace pitaya;

static int gChecks, gWrong;

#define CHECK(what, ...) \
    do { \
        gChecks++; \
        if (!(what)) { \
            gWrong++; \
            printf("WRONG, line %d: %s; ", __LINE__, #what); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

struct Answer {
    kern_return_t returned;
    uint8_t bytes[Place::large];

    uint8_t result() const { return bytes[Place::result]; }
    uint32_t
    number(size_t at) const
    {
        uint32_t value;
        memcpy(&value, bytes + at, 4);
        return value;
    }
};

static Answer
ask(io_connect_t connection, uint8_t command, uint32_t key, uint32_t length = 0, uint32_t index = 0, size_t size = Place::large, uint8_t data = 0)
{
    uint8_t question[Place::large] = {};
    memcpy(question + Place::key, &key, 4);
    memcpy(question + Place::size, &length, 4);
    memcpy(question + Place::index, &index, 4);
    question[Place::command] = command;
    question[Place::data] = data;
    Answer answer;
    memset(&answer, 0xee, sizeof(answer));
    size_t back = size;
    answer.returned = IOConnectCallStructMethod(connection, 2, question, size, answer.bytes, &back);
    return answer;
}

static io_connect_t
opened(io_service_t service, uint32_t type)
{
    io_connect_t connection = IO_OBJECT_NULL;
    const kern_return_t result = IOServiceOpen(service, mach_task_self(), type, &connection);
    if (result != KERN_SUCCESS) {
        printf("IOServiceOpen: 0x%x\n", result);
        return IO_OBJECT_NULL;
    }
    return connection;
}

static const char *
text(uint32_t name, char (&letters)[5])
{
    for (int i = 0; i < 4; i++) {
        letters[i] = static_cast<char>(name >> 8 * (3 - i));
    }
    letters[4] = 0;
    return letters;
}

static void
showValues(io_connect_t connection)
{
    for (uint32_t i = 0; i < 100; i++) {
        const Answer at = ask(connection, kKeyAtIndex, 0, 0, i);
        if (at.returned != KERN_SUCCESS || at.result() != kGood) {
            printf("%u keys, then: result 0x%02x\n", i, at.result());
            return;
        }
        const uint32_t key = at.number(Place::key);
        const Answer about = ask(connection, kInformation, key), value = ask(connection, kRead, key, about.number(Place::size));
        char name[5], type[5];
        printf("  %s %s, attributes 0x%02x: ", text(key, name), text(about.number(Place::type), type), about.bytes[Place::attributes]);
        if (value.result() != kGood) {
            printf("not now (result 0x%02x)\n", value.result());
        } else if (about.number(Place::type) == kFloat) {
            float number;
            memcpy(&number, value.bytes + Place::data, 4);
            printf("%.3f\n", static_cast<double>(number));
        } else {
            uint32_t number = 0;
            for (uint32_t k = 0; k < about.number(Place::size) && k < 4; k++) {
                number = number << 8 | value.bytes[Place::data + k];
            }
            printf("%u\n", number);
        }
    }
}

static void
check(io_connect_t connection)
{
    const bool root = geteuid() == 0;
    for (size_t size : { Place::small, Place::large }) {
        for (uint32_t i = 0; i < kKeysCount; i++) {
            const Answer a = ask(connection, kKeyAtIndex, 0, 0, i, size);
            CHECK(a.returned == KERN_SUCCESS && a.result() == kGood && a.number(Place::key) == kKeys[i].name, "index %u", i);
        }
        for (uint32_t i : { kKeysCount, kKeysCount + 1, 0x7fffffffu, 0xffffffffu }) {
            const Answer a = ask(connection, kKeyAtIndex, 0, 0, i, size);
            CHECK(a.returned == KERN_SUCCESS && a.result() == kPastTheEnd, "index %u: 0x%x, 0x%02x", i, a.returned, a.result()); // else PerfPowerServices asks for ever
        }
        for (const Key &key : kKeys) {
            char name[5];
            text(key.name, name);
            Answer a = ask(connection, kInformation, key.name, 0, 0, size);
            CHECK(a.returned == KERN_SUCCESS && a.result() == kGood && a.number(Place::size) == key.size && a.number(Place::type) == key.type && a.bytes[Place::attributes] == key.attributes, "%s", name);
            a = ask(connection, kRead, key.name, key.size, 0, size);
            CHECK(a.returned == KERN_SUCCESS && (a.result() == kGood || (a.result() == kNotReadable && key.what != What::keys)), "%s: 0x%x, 0x%02x", name, a.returned, a.result());
            for (size_t at = Place::data + 4; at < size; at++) {
                CHECK(a.bytes[at] == 0, "%s: byte %zu is 0x%02x", name, at, a.bytes[at]); // no old memory of the kernel's
            }
            if (key.what == What::temperature && a.result() == kGood) {
                float degrees;
                memcpy(&degrees, a.bytes + Place::data, 4);
                CHECK(degrees > 5 && degrees < 110, "%s: %f degrees", name, static_cast<double>(degrees));
            }
            a = ask(connection, kRead, key.name, key.size + 1, 0, size);
            CHECK(a.returned == KERN_SUCCESS && a.result() == kWrongSize, "%s: 0x%x, 0x%02x", name, a.returned, a.result());
            a = ask(connection, kWrite, key.name, key.size, 0, size, 2); // 2 is no wish
            CHECK(root ? a.returned == KERN_SUCCESS && a.result() == kNotWritable : a.returned == kIOReturnNotPrivileged, "%s: 0x%x, 0x%02x", name, a.returned, a.result());
        }
        for (uint32_t key : { name("OSK0"), name("OSK1"), name("B0AC"), name("ACSt"), name("mTPL"), name("RPlt"), 0u, 0xffffffffu }) {
            char letters[5];
            text(key, letters);
            const Answer a = ask(connection, kInformation, key, 0, 0, size), b = ask(connection, kRead, key, 4, 0, size);
            CHECK(a.returned == KERN_SUCCESS && a.result() == kNoSuchKey && b.returned == KERN_SUCCESS && b.result() == kNoSuchKey, "%s: 0x%02x, 0x%02x", letters, a.result(), b.result());
        }
        for (uint32_t key : { name("CHLS"), name("BATC") }) { // Apple's client keeps these from programs without a right of Apple's, and we do not have them either
            const Answer a = ask(connection, kInformation, key, 0, 0, size), b = ask(connection, kRead, key, 4, 0, size);
            CHECK((a.returned != KERN_SUCCESS || a.result() == kNoSuchKey) && (b.returned != KERN_SUCCESS || b.result() == kNoSuchKey), "0x%x, 0x%02x; 0x%x, 0x%02x", a.returned, a.result(), b.returned, b.result());
        }
        for (int command : { 0, 1, 2, 3, 4, 10, 11, 13, 14, 15, 16, 18, 200, 255 }) {
            const Answer a = ask(connection, static_cast<uint8_t>(command), name("TC0F"), 4, 0, size);
            CHECK(a.returned != KERN_SUCCESS || a.result() != kGood, "command %d: 0x%x, 0x%02x", command, a.returned, a.result());
        }
    }
    for (size_t size : { size_t(1), size_t(0x4f), size_t(0x51), size_t(0xa7) }) {
        const Answer a = ask(connection, kCount, 0, 0, 0, size);
        CHECK(a.returned != KERN_SUCCESS, "size %zu: 0x%x", size, a.returned);
    }
}

/// Five seconds of questions without a pause
static int
five(io_connect_t connection)
{
    const time_t end = time(nullptr) + 5;
    uint64_t questions = 0;
    while (time(nullptr) < end) {
        const Answer a = ask(connection, kRead, name("TC0F"), 4);
        questions++;
        if (a.returned != KERN_SUCCESS || (a.result() != kGood && a.result() != kNotReadable)) {
            printf("question %llu: 0x%x, 0x%02x\n", questions, a.returned, a.result());
            return 1;
        }
    }
    return questions > 1000 ? 0 : 1;
}

static void
many(io_service_t service, const char *self)
{
    for (int i = 0; i < 200; i++) {
        const io_connect_t connection = opened(service, static_cast<uint32_t>(i & 1));
        CHECK(connection != IO_OBJECT_NULL && IOConnectCallScalarMethod(connection, 0, nullptr, 0, nullptr, nullptr) == KERN_SUCCESS, "round %d", i);
        CHECK(ask(connection, kCount, 0).number(Place::index) == kKeysCount, "round %d", i);
        if (i % 3 != 0) { // some programs forget it
            CHECK(IOConnectCallScalarMethod(connection, 1, nullptr, 0, nullptr, nullptr) == KERN_SUCCESS, "round %d", i);
        }
        IOServiceClose(connection);
    }
    pid_t children[8];
    for (pid_t &child : children) { // programs of their own: a fork alone does not have our connection to the service
        char *arguments[] = { const_cast<char *>(self), const_cast<char *>("five"), nullptr };
        CHECK(posix_spawn(&child, self, nullptr, nullptr, arguments, nullptr) == 0, "cannot start %s", self);
    }
    sleep(2);
    for (int i = 0; i < 4; i++) {
        kill(children[i], SIGKILL);
    }
    for (int i = 0; i < 8; i++) {
        int status = 0;
        waitpid(children[i], &status, 0);
        CHECK(i < 4 ? WIFSIGNALED(status) : WIFEXITED(status) && WEXITSTATUS(status) == 0, "program %d: status 0x%x", i, status);
    }
}

static int
quietFan(io_connect_t connection)
{
    const auto show = [connection](const char *when) {
        const Answer wish = ask(connection, kRead, name("DICT"), 1), fan = ask(connection, kRead, name("F0Ac"), 4), heat = ask(connection, kRead, name("TC0F"), 4);
        float turns = 0, degrees = 0;
        memcpy(&turns, fan.bytes + Place::data, 4);
        memcpy(&degrees, heat.bytes + Place::data, 4);
        printf("%s: DICT %u (result 0x%02x), %.0f rpm, %.1f degrees\n", when, wish.bytes[Place::data], wish.result(), static_cast<double>(turns), static_cast<double>(degrees));
    };
    show("before");
    Answer a = ask(connection, kWrite, name("DICT"), 1, 0, Place::small, 1);
    printf("quiet, please: 0x%x, result 0x%02x%s\n", a.returned, a.result(), a.result() == kNotWritable ? ": no driver of a fan takes wishes" : "");
    for (int i = 1; i <= 5 && a.result() == kGood; i++) {
        sleep(3);
        show("quiet");
    }
    a = ask(connection, kWrite, name("DICT"), 1, 0, Place::small, 0);
    printf("no longer: 0x%x, result 0x%02x\n", a.returned, a.result());
    sleep(3);
    show("after");
    return 0;
}

int
main(int count, char **arguments)
{
    const char *what = count > 1 ? arguments[1] : "";
    const io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("AppleSMC"));
    if (service == IO_OBJECT_NULL) {
        printf("asksmc: there is no AppleSMC\n");
        return 1;
    }
    io_name_t name;
    if (IOObjectGetClass(service, name) != KERN_SUCCESS || strcmp(name, "PitayaSMC") != 0) {
        printf("asksmc: the service is a %s, not PitayaSMC: nothing is asked\n", name);
        return 1;
    }
    const io_connect_t connection = opened(service, 0);
    if (connection == IO_OBJECT_NULL) {
        return 1;
    }
    const kern_return_t open = IOConnectCallScalarMethod(connection, 0, nullptr, 0, nullptr, nullptr);
    CHECK(open == KERN_SUCCESS, "0x%x", open);
    if (strcmp(what, "quiet") == 0) {
        return quietFan(connection);
    }
    if (strcmp(what, "five") == 0) {
        return five(connection);
    }
    if (strcmp(what, "many") == 0) {
        char self[4096];
        uint32_t size = sizeof(self);
        CHECK(_NSGetExecutablePath(self, &size) == 0, "no path");
        many(service, self);
    } else {
        showValues(connection);
        if (strcmp(what, "values") == 0) {
            return 0;
        }
        check(connection);
    }
    IOConnectCallScalarMethod(connection, 1, nullptr, 0, nullptr, nullptr);
    IOServiceClose(connection);
    printf("asksmc%s%s: %s, %d checks, %d wrong%s\n", *what ? " " : "", what, gWrong == 0 ? "ok" : "FAILED", gChecks, gWrong, geteuid() == 0 ? ", as root" : "");
    return gWrong == 0 ? 0 : 1;
}

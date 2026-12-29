//
//  PitayaSMC.cpp
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//

#include "PitayaSMC.hpp"
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOLib.h>
#include <IOKit/pwr_mgt/IOPM.h>

using pitaya::Reading;

OSDefineMetaClassAndStructors(PitayaSMC, AppleSMC)

// Programs take whichever AppleSMC they find, so there may be one only
static bool gThere;

/// Recovery and the second stage of macOS's installer start from the same kernel collection as macOS. Nobody asks for sensors there, and what is not needed for an installation stays out of it.
static bool
isInstalling()
{
    bool installing = false;
    if (IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane)) {
        OSObject *environment = chosen->copyProperty("osenvironment");
        static constexpr char kRecovery[] = "recoveryos";
        if (OSData *name = OSDynamicCast(OSData, environment)) {
            installing = name->getLength() >= sizeof(kRecovery) && memcmp(name->getBytesNoCopy(), kRecovery, sizeof(kRecovery)) == 0;
        }
        OSSafeReleaseNULL(environment);
        chosen->release();
    }
    if (IORegistryEntry *map = IORegistryEntry::fromPath("/chosen/memory-map", gIODTPlane)) {
        OSObject *disk = map->copyProperty("RAMDisk");
        installing = installing || disk != nullptr;
        OSSafeReleaseNULL(disk);
        map->release();
    }
    return installing;
}

bool
PitayaSMC::start(IOService *provider)
{
    const char *why = nullptr;
    if (isInstalling()) {
        why = "nobody asks for sensors in Recovery or while macOS is installed";
    } else if (__atomic_exchange_n(&gThere, true, __ATOMIC_ACQ_REL)) {
        why = "there is one already";
    } else {
        _counted = true;
        _lock = IOLockAlloc();
        why = _lock == nullptr ? "no memory" : !AppleSMCFamily::start(provider) ? "Apple's class does not start" : nullptr;
    }
    if (why != nullptr) {
        static bool told; // IOKit tries it again at each change of its resources
        if (!__atomic_exchange_n(&told, true, __ATOMIC_RELAXED)) {
            IOLog("PitayaSMC: not started: %s\n", why);
        }
        stop(provider); // IOKit does not call it after a refused start, and it alone gives back what init() has made
        return false;
    }
    IOLog("PitayaSMC: %u keys\n", pitaya::kKeysCount);
    __atomic_store_n(&_ready, true, __ATOMIC_RELEASE);
    registerService();
    return true;
}

/// Once for each object: the family's own gives everything back without noting that it did
void
PitayaSMC::stop(IOService *provider)
{
    __atomic_store_n(&_ready, false, __ATOMIC_RELEASE);
    AppleSMCFamily::stop(provider);
    if (_lock != nullptr) {
        IOLockFree(_lock); // no client is left: IOKit waits for them before it calls this
        _lock = nullptr;
    }
    if (_counted) {
        _counted = false;
        __atomic_store_n(&gThere, false, __ATOMIC_RELEASE);
    }
}

bool
PitayaSMC::handleOpen(IOService *client, IOOptionBits options, void *argument)
{
    return __atomic_load_n(&_ready, __ATOMIC_ACQUIRE) && AppleSMCFamily::handleOpen(client, options, argument);
}

bool
PitayaSMC::handleIsOpen(const IOService *client) const
{
    return __atomic_load_n(&_ready, __ATOMIC_ACQUIRE) && AppleSMCFamily::handleIsOpen(client);
}

#pragma mark - The drivers that measure

static Reading
number(IOService *driver, const char *name)
{
    Reading reading;
    OSObject *property = driver->copyProperty(name); // not getProperty(): the driver may replace it at any moment
    if (OSNumber *number = OSDynamicCast(OSNumber, property)) {
        const uint64_t value = number->unsigned64BitValue();
        reading = { value <= UINT32_MAX, static_cast<uint32_t>(value) };
    } else if (OSBoolean *yes = OSDynamicCast(OSBoolean, property)) {
        reading = { true, yes->isTrue() ? 1u : 0u };
    }
    OSSafeReleaseNULL(property);
    return reading;
}

/// Calls `use` with each driver that says it has readings, until one is enough. The iterator holds them, so none goes away meanwhile; one that has just ended answers with its last numbers or none.
template <class Use>
static void
eachDriver(Use use)
{
    static constexpr char kMark[] = "PitayaSensors";
    OSDictionary *mark = OSDictionary::withCapacity(1), *matching = IOService::serviceMatching("IOService");
    if (mark != nullptr && matching != nullptr && mark->setObject(kMark, kOSBooleanTrue) && matching->setObject(kIOPropertyMatchKey, mark)) {
        if (OSIterator *drivers = IOService::getMatchingServices(matching)) {
            while (OSObject *object = drivers->getNextObject()) {
                IOService *driver = OSDynamicCast(IOService, object);
                if (driver != nullptr && use(driver)) {
                    break;
                }
            }
            drivers->release();
        }
    }
    OSSafeReleaseNULL(mark);
    OSSafeReleaseNULL(matching);
}

pitaya::Readings
PitayaSMC::readings()
{
    static constexpr uint32_t kCounts = 250; // milliseconds. Drivers measure every two seconds.
    uint64_t now;
    if (!__atomic_load_n(&_ready, __ATOMIC_ACQUIRE)) {
        return {}; // Apple's client hands on questions of programs that have not opened it, so one can come before start() is through or after a refusal, when there is no lock
    }
    IOLockLock(_lock);
    clock_get_uptime(&now);
    if (now >= _lastEnds) {
        pitaya::Readings found;
        eachDriver([&found](IOService *driver) {
            found.add({
                .temperature = number(driver, "Temperature"),
                .rotation = number(driver, "FanRPM"),
                .fault = number(driver, "FanFaultCode"),
                .fans = number(driver, "FanCount"),
                .quiet = number(driver, "FanQuiet"),
            });
            return found.isComplete();
        });
        _last = found;
        clock_interval_to_deadline(kCounts, kMillisecondScale, &_lastEnds);
    }
    const pitaya::Readings last = _last;
    IOLockUnlock(_lock);
    return last;
}

bool
PitayaSMC::wishQuiet(bool wish)
{
    bool taken = false;
    if (!__atomic_load_n(&_ready, __ATOMIC_ACQUIRE)) {
        return false; // as in readings()
    }
    eachDriver([wish, &taken](IOService *driver) {
        if (driver->isInactive() || !number(driver, "FanCount").good) {
            return false;
        }
        taken = driver->callPlatformFunction("fan-quiet", false, reinterpret_cast<void *>(static_cast<uintptr_t>(wish)), nullptr, nullptr, nullptr) == kIOReturnSuccess;
        return true;
    });
    if (taken) {
        IOLockLock(_lock);
        _lastEnds = 0; // whoever writes a wish reads it again at once
        IOLockUnlock(_lock);
    }
    return taken;
}

#pragma mark - Questions

IOReturn
PitayaSMC::smcHandleYPCEvent(SMCParamStruct *question, SMCParamStruct *answer, unsigned questionSize, unsigned long long *answerSize)
{
    if (question == nullptr || answer == nullptr || answerSize == nullptr || !pitaya::Answers<PitayaSMC>::fits(questionSize, *answerSize)) {
        return kIOReturnBadArgument;
    }
    pitaya::Answers<PitayaSMC>(*this).answer(reinterpret_cast<const uint8_t *>(question), reinterpret_cast<uint8_t *>(answer), questionSize);
    return kIOReturnSuccess; // also with a result that is an error: programs look at that byte only after a success
}

int
PitayaSMC::smcReadKeyWithSMC(unsigned key, unsigned char, unsigned long long size, void *data)
{
    if (data == nullptr || size > UINT32_MAX) {
        return pitaya::kWrongSize;
    }
    return pitaya::Answers<PitayaSMC>(*this).read(key, static_cast<uint32_t>(size), static_cast<uint8_t *>(data));
}

int
PitayaSMC::smcReadKeyHostEndian(unsigned key, unsigned long long size, void *data)
{
    uint8_t bytes[4];
    const pitaya::Key *found = pitaya::find(key);
    if (found == nullptr) {
        return pitaya::kNoSuchKey;
    }
    const int result = data == nullptr || size != found->size ? pitaya::kWrongSize : smcReadKeyWithSMC(key, 0, size, bytes);
    if (result == pitaya::kGood) {
        for (uint32_t i = 0; i < found->size; i++) {
            static_cast<uint8_t *>(data)[i] = bytes[found->type == pitaya::kFloat ? i : found->size - 1 - i];
        }
    }
    return result;
}

int
PitayaSMC::smcWriteKeyWithSMC(unsigned key, unsigned char, unsigned long long size, void *data)
{
    if (data == nullptr || size != 1) { // no other size can be right, and the data is not looked at
        return pitaya::Answers<PitayaSMC>(*this).write(key, 0, 0);
    }
    return pitaya::Answers<PitayaSMC>(*this).write(key, 1, *static_cast<const uint8_t *>(data));
}

int
PitayaSMC::smcGetKeyCount(unsigned *count)
{
    *count = pitaya::kKeysCount;
    return pitaya::kGood;
}

int
PitayaSMC::smcGetKeyFromIndex(unsigned index, unsigned *key)
{
    *key = index < pitaya::kKeysCount ? pitaya::kKeys[index].name : 0;
    return index < pitaya::kKeysCount ? pitaya::kGood : pitaya::kPastTheEnd;
}

int
PitayaSMC::smcGetKeyInfo(unsigned key, SMCKeyInfoData *information)
{
    const pitaya::Key *found = pitaya::find(key);
    bzero(information, sizeof(*information));
    if (found == nullptr) {
        return pitaya::kNoSuchKey;
    }
    information->size = found->size;
    information->type = found->type;
    information->attributes = found->attributes;
    return pitaya::kGood;
}

int
PitayaSMC::smcReadPKeyWithSMC(unsigned key, unsigned char, unsigned long long, void *, unsigned long long, void *)
{
    return pitaya::find(key) != nullptr ? pitaya::kNotSupported : pitaya::kNoSuchKey;
}

int
PitayaSMC::smcTryReadKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data)
{
    return smcReadKeyWithSMC(key, smc, size, data);
}

int
PitayaSMC::smcTryReadPKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data, unsigned long long questionSize, void *question)
{
    return smcReadPKeyWithSMC(key, smc, size, data, questionSize, question);
}

int
PitayaSMC::smcTryWriteKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data)
{
    return smcWriteKeyWithSMC(key, smc, size, data);
}

int
PitayaSMC::smcTryGetKeyInfo(unsigned key, SMCKeyInfoData *information)
{
    return smcGetKeyInfo(key, information);
}

#pragma mark - After a panic

int
PitayaSMC::smcReadKeyWithSMCAfterPanic(unsigned, unsigned char, unsigned long long, void *)
{
    return pitaya::kNoSuchKey;
}

int
PitayaSMC::smcWriteKeyWithSMCAfterPanic(unsigned, unsigned char, unsigned long long, void *)
{
    return pitaya::kNotWritable;
}

int
PitayaSMC::smcGetKeyInfoAfterPanic(unsigned, SMCKeyInfoData *)
{
    return pitaya::kNoSuchKey;
}

#pragma mark - What this board does not have

IOWorkLoop *
PitayaSMC::getWorkLoop() const
{
    return IOService::getWorkLoop();
}

IOReturn
PitayaSMC::callPlatformFunction(const OSSymbol *name, bool wait, void *a, void *b, void *c, void *d)
{
    return IOService::callPlatformFunction(name, wait, a, b, c, d);
}

IOReturn
PitayaSMC::setProperties(OSObject *)
{
    return kIOReturnUnsupported;
}

IOReturn
PitayaSMC::setPowerState(unsigned long, IOService *)
{
    return kIOPMAckImplied;
}

int
PitayaSMC::changePowerState(unsigned long, void *)
{
    return 0;
}

int
PitayaSMC::smcRegisterNotificationController(const OSSymbol *, SMCNotify, OSObject *, unsigned long, OSObject **handle)
{
    if (handle != nullptr) {
        *handle = nullptr;
    }
    return pitaya::kNotSupported;
}

int
PitayaSMC::smcUnregisterNotificationController(OSObject *)
{
    return pitaya::kNotSupported;
}

int
PitayaSMC::sensorHubDirectWriteSensorExchKey(unsigned, void *)
{
    return pitaya::kNotSupported;
}

IOReturn
PitayaSMC::smcHandleYPCEventAction(OSObject *, SMCParamStruct *, SMCParamStruct *, void *)
{
    return kIOReturnBadArgument;
}

int
PitayaSMC::_sendNotify(unsigned char, unsigned char, unsigned char, unsigned char)
{
    return 0;
}

int
PitayaSMC::_sendNotifyDirect(unsigned char, unsigned char, unsigned char, unsigned char)
{
    return 0;
}

int
PitayaSMC::_initKeyEndpoint()
{
    return 0;
}

int
PitayaSMC::smcInitKeyInterface()
{
    return 0;
}

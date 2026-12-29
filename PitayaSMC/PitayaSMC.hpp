//
//  PitayaSMC.hpp
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//
//  The sensor chip of a Mac, for a board that has none: macOS finds the service, goes through its keys and comes to an end. Without it PerfPowerServices asks for ever, on a whole processor core.
//
//  - It is there from the start, as PerfPowerServices looks once and does not wait. The keys never change (Answers.hpp); what may be missing is a value.
//  - The values come from the drivers that measure, by properties that both sides have agreed on (Readings.hpp). It holds on to no driver, but looks who has them: so a driver may come late, go or never be
//    there. Looking goes through all services of the kernel with two of its locks held, so what was found counts for a quarter of a second: programs that ask without a pause cost nobody else anything.
//  - No question reaches hardware, and there is no thread and no timer.
//  - Only a wish for a quiet fan can be written. The fan's driver decides what comes of it.
//
//  Programs open Apple's own AppleSMCClient (IOUserClientClass), which looks at sizes and rights, and which the sandbox of macOS's services names.
//

#pragma once

#include "Answers.hpp"
#include "AppleSMC.hpp"

class PitayaSMC : public AppleSMC {
    OSDeclareDefaultStructors(PitayaSMC)

public:
    /// Never AppleSMC::start(), which waits for Apple's hardware
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;

    /// Only between start() and stop(): a program may find the object in the registry before, or after a refusal, when there is nothing that it could use
    bool handleOpen(IOService *client, IOOptionBits options, void *argument) override;
    bool handleIsOpen(const IOService *client) const override;

    /// All questions of programs. The family's own is never called: it goes through a command gate that is not there for a command that it does not know.
    IOReturn smcHandleYPCEvent(SMCParamStruct *question, SMCParamStruct *answer, unsigned questionSize, unsigned long long *answerSize) override;

    // What other extensions may call. Results are those of Answers.hpp.
    int smcReadKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data) override;
    /// As a number of this processor's. Apple's would turn the bytes of our floats, which lie its way already.
    int smcReadKeyHostEndian(unsigned key, unsigned long long size, void *data) override;
    int smcReadPKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data, unsigned long long questionSize, void *question) override;
    int smcWriteKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data) override;
    int smcGetKeyCount(unsigned *count) override;
    int smcGetKeyFromIndex(unsigned index, unsigned *key) override;
    int smcGetKeyInfo(unsigned key, SMCKeyInfoData *information) override;
    int smcTryReadKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data) override;
    int smcTryReadPKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data, unsigned long long questionSize, void *question) override;
    int smcTryWriteKeyWithSMC(unsigned key, unsigned char smc, unsigned long long size, void *data) override;
    int smcTryGetKeyInfo(unsigned key, SMCKeyInfoData *information) override;

    // After a panic nothing is looked for
    int smcReadKeyWithSMCAfterPanic(unsigned key, unsigned char smc, unsigned long long size, void *data) override;
    int smcWriteKeyWithSMCAfterPanic(unsigned key, unsigned char smc, unsigned long long size, void *data) override;
    int smcGetKeyInfoAfterPanic(unsigned key, SMCKeyInfoData *information) override;

    // What this board does not have. Apple's versions of these reach for its hardware.
    IOWorkLoop *getWorkLoop() const override;
    IOReturn callPlatformFunction(const OSSymbol *name, bool wait, void *a, void *b, void *c, void *d) override;
    IOReturn setProperties(OSObject *properties) override;
    IOReturn setPowerState(unsigned long state, IOService *device) override;
    int changePowerState(unsigned long state, void *context) override;
    int smcRegisterNotificationController(const OSSymbol *type, SMCNotify handler, OSObject *owner, unsigned long context, OSObject **handle) override;
    int smcUnregisterNotificationController(OSObject *handle) override;
    int sensorHubDirectWriteSensorExchKey(unsigned key, void *data) override;
    IOReturn smcHandleYPCEventAction(OSObject *owner, SMCParamStruct *question, SMCParamStruct *answer, void *context) override;
    int _sendNotify(unsigned char, unsigned char, unsigned char, unsigned char) override;
    int _sendNotifyDirect(unsigned char, unsigned char, unsigned char, unsigned char) override;
    int _initKeyEndpoint() override;
    int smcInitKeyInterface() override;

    // For Answers
    pitaya::Readings readings();
    bool wishQuiet(bool wish);

private:
    bool _counted; // it is the one object that there may be
    bool _ready;   // all that a question needs is there; atomic
    IOLock *_lock; // for the two below, and held while it looks. No driver's code runs meanwhile.
    pitaya::Readings _last;
    uint64_t _lastEnds; // _last counts until then, in the kernel's uptime; 0: not at all
};

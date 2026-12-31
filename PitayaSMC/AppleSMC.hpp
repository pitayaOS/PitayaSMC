//
//  AppleSMC.hpp
//  PitayaSMC
//
//  Copyright 2026 Alex Garcia
//  SPDX-License-Identifier: Apache-2.0
//
//  What a class below Apple's AppleSMC (com.apple.driver.AppleSMC 3.1.9, arm64e, macOS 26.5, 26.7.5 and 27.3.1) has to know of it: the order of its virtual functions, their arguments, and its size.
//  An object of Apple's has 0x5F0 bytes in macOS 26 and 0x600 in 27. The larger one is kept free for both: Apple's part begins at the same place, and macOS 26 leaves the last 16 bytes alone.
//  These are facts, read from its symbols and its table; there is no code of Apple's here. The names of the fields inside the structures are our own, as only their places count. The order and the exact types of the arguments matter: each place in the table is signed with a number made of
//  both. Tools/check-slots.py compares all places with Apple's program and has to run at each build.
//  A function marked "= 0" although Apple has one has a body that is not exported, so the class has to bring its own.
//

#pragma once

#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>

struct SMCVersion; // nobody asks us for it
struct SMCKeyInfoData { UInt32 size, type; UInt8 attributes; };                              // 12 bytes
struct SMCParamStruct {                                                                      // 0x50 bytes; the large one has 0x78 data bytes and 0xa8 in all
    UInt32 key; UInt8 notRead[24]; SMCKeyInfoData information; UInt8 result, notRead2, command; UInt32 index; UInt8 value[32];
};
static_assert(__offsetof(SMCParamStruct, information) == 0x1c && __offsetof(SMCParamStruct, result) == 0x28 && __offsetof(SMCParamStruct, command) == 0x2a && __offsetof(SMCParamStruct, index) == 0x2c && __offsetof(SMCParamStruct, value) == 0x30 && sizeof(SMCParamStruct) == 0x50);
typedef int (*SMCNotify)(OSObject *, const OSSymbol *, OSObject *, unsigned long);
class AppleSMCFamily : public IOService {
    OSDeclareAbstractStructors(AppleSMCFamily)
protected:
    UInt8 theirs[0xC0 - 0x88];
public:
    bool init(OSDictionary *) override; bool start(IOService *) override; void stop(IOService *) override;
    bool handleOpen(IOService *, IOOptionBits, void *) override; void handleClose(IOService *, IOOptionBits) override; bool handleIsOpen(const IOService *) const override;
    virtual int smcReadKey(unsigned, unsigned long long, void *);                                          // 272
    virtual int smcReadPKey(unsigned, unsigned long long, void *, unsigned long long, void *);
    virtual int smcReadKeyHostEndian(unsigned, unsigned long long, void *);
    virtual int smcWriteKey(unsigned, unsigned long long, void *);
    virtual int smcWriteKeyHostEndian(unsigned, unsigned long long, void *);
    virtual int smcReadKeyWithSMC(unsigned, unsigned char, unsigned long long, void *) = 0;                // 277
    virtual int smcReadPKeyWithSMC(unsigned, unsigned char, unsigned long long, void *, unsigned long long, void *) = 0;
    virtual int smcWriteKeyWithSMC(unsigned, unsigned char, unsigned long long, void *) = 0;
    virtual int smcGetKeyCount(unsigned *);
    virtual int smcGetKeyFromIndex(unsigned, unsigned *) = 0;
    virtual int smcGetKeyInfo(unsigned, SMCKeyInfoData *) = 0;
    virtual int smcRegisterNotificationController(const OSSymbol *, SMCNotify, OSObject *, unsigned long, OSObject **) = 0;
    virtual int smcUnregisterNotificationController(OSObject *) = 0;
    virtual int smcGetVers(SMCVersion *);
    virtual int smcGetVersWithSMC(unsigned char, SMCVersion *);
    virtual IOReturn smcHandleYPCEvent(SMCParamStruct *, SMCParamStruct *, unsigned, unsigned long long *);  // 287
    using IORegistryEntry::copyProperty;
    virtual OSObject *copyProperty(const char *);
    virtual int changePowerState(unsigned long, void *) = 0;
    virtual void _RESERVEDAppleSMCFamily10();
    virtual int sensorHubDirectWriteSensorExchKey(unsigned, void *) = 0;
    virtual int smcPublishVersion();
    virtual IOReturn smcHandleYPCEventAction(OSObject *, SMCParamStruct *, SMCParamStruct *, void *) = 0;
    virtual int smcTryReadKeyWithSMC(unsigned, unsigned char, unsigned long long, void *) = 0;             // 294
    virtual int smcTryReadPKeyWithSMC(unsigned, unsigned char, unsigned long long, void *, unsigned long long, void *) = 0;
    virtual int smcTryWriteKeyWithSMC(unsigned, unsigned char, unsigned long long, void *) = 0;
    virtual int smcTryGetKeyInfo(unsigned, SMCKeyInfoData *) = 0;
    virtual void _RESERVEDAppleSMCFamily4(); virtual void _RESERVEDAppleSMCFamily5(); virtual void _RESERVEDAppleSMCFamily6();
    virtual void _RESERVEDAppleSMCFamily7(); virtual void _RESERVEDAppleSMCFamily8(); virtual void _RESERVEDAppleSMCFamily9();
};
class AppleSMC : public AppleSMCFamily {
    OSDeclareAbstractStructors(AppleSMC)
protected:
    UInt8 theirs2[0x600 - 0xC0]; // the largest of all
public:
    bool init(OSDictionary *) override; bool start(IOService *) override; void stop(IOService *) override;
    IOWorkLoop *getWorkLoop() const override = 0; IOReturn callPlatformFunction(const OSSymbol *, bool, void *, void *, void *, void *) override;
    IOReturn setPowerState(unsigned long, IOService *) override; IOReturn setProperties(OSObject *) override;
    int smcRegisterNotificationController(const OSSymbol *, SMCNotify, OSObject *, unsigned long, OSObject **) override;
    int smcUnregisterNotificationController(OSObject *) override; int sensorHubDirectWriteSensorExchKey(unsigned, void *) override;
    IOReturn smcHandleYPCEventAction(OSObject *, SMCParamStruct *, SMCParamStruct *, void *) override;
    virtual int smcReadKeyWithSMCAfterPanic(unsigned, unsigned char, unsigned long long, void *) = 0;      // 304
    virtual int smcWriteKeyWithSMCAfterPanic(unsigned, unsigned char, unsigned long long, void *) = 0;
    virtual int smcGetKeyInfoAfterPanic(unsigned, SMCKeyInfoData *) = 0;
    virtual int _sendNotify(unsigned char, unsigned char, unsigned char, unsigned char) = 0;
    virtual int _sendNotifyDirect(unsigned char, unsigned char, unsigned char, unsigned char) = 0;
    virtual int _initKeyEndpoint() = 0;
    virtual int smcInitKeyInterface() = 0;                                                                 // 310
};
static_assert(sizeof(IOService) == 0x88 && sizeof(AppleSMCFamily) == 0xC0 && sizeof(AppleSMC) == 0x600);

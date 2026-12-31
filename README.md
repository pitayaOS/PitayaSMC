# PitayaSMC

PitayaSMC gives macOS the temperature and the fan of a board that has no sensor chip as a Mac has, such as the Raspberry Pi 5. Programs find them where they look for them on a Mac.

Without such a chip one of macOS's services, PerfPowerServices, asks for a list of sensors that never ends, and keeps a whole processor core busy. With PitayaSMC the list has an end.

It is a kernel extension. It measures nothing itself: it reads what the board's drivers publish, and says that a value is not known when nobody has it. It needs no setting and no boot argument.

## What programs get

| Key | What |
|---|---|
| `TC0F`, `TCMb` | the processor's temperature, in degrees Celsius |
| `F0Ac` | the fan's speed, in turns a minute |
| `FNum` | how many fans there are |
| `DICT` | 1 asks for a quiet fan, 0 no longer. The fan's driver decides what comes of it. This is the one key that can be written, by root and by programs of Apple's that may. RP1Fan 1.9.0 or newer takes this wish and turns the fan down to its lowest curve; cooling comes first. With a driver that does not take it, the value is not known and a write is refused |
| `#KEY` | how many keys there are |

There is nothing about power, a battery or a charger. With an uninterruptible power supply that macOS knows, macOS plays its charging sound when the mains come back.

## What you need

- a Raspberry Pi 5 that starts macOS 26.5, 26.7.5 or 27.3.1, with [planckBoot](https://github.com/pitayaOS/planckBoot) and [XNU for the Raspberry Pi 5](https://github.com/pitayaOS/xnu)
- a driver that publishes readings, such as RP1Fan 1.8.3 or newer of [RP1](https://github.com/pitayaOS/RP1). Any driver can: it sets the property `PitayaSensors` to true, and `Temperature`, `FanRPM`, `FanCount` and `FanFaultCode` as [Readings.hpp](PitayaSMC/Readings.hpp) describes them
- a kernel collection with PitayaSMC and Apple's AppleSMC extension in it. It must not have Apple's AppleSmartBatteryManager or KextAudit in it: both start on PitayaSMC as on a Mac's own chip

It does not start in Recovery or while macOS is being installed. The log says so then.

## Building

You need a Mac with Xcode 27.3, and Apple's Kernel Debug Kit for the macOS that the board runs. The unit tests need macOS 27.2 on that Mac.

```sh
Tools/build.sh         # the kernel extension: build/xcode/Build/Products/Release/PitayaSMC.kext
Tools/build.sh test    # the unit tests
```

The script compares the extension with Apple's class in the kit and removes it if they do not fit. Do not use one that has not been compared with the macOS it is for: it could stop the machine.

`Tools/Board/asksmc.cpp` is a program for the board that shows the values and checks every answer. The extension's lines in the log:

```sh
/usr/bin/log show --last boot --style compact --predicate 'eventMessage CONTAINS "PitayaSMC"'
```

## Security

The kernel extension runs inside the kernel: a mistake in it can stop the machine. It is signed ad hoc, without a developer's identity, and the system has to accept that. Any program outside a sandbox can read the values, as on a Mac. If somebody shares analytics with Apple, macOS puts the readings into them, as it does on a Mac.

## Licence

Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). This project is not affiliated with or endorsed by Apple Inc. or Raspberry Pi Ltd. macOS, Mac and Xcode are trademarks of Apple Inc. Raspberry Pi is a trademark of Raspberry Pi Ltd.

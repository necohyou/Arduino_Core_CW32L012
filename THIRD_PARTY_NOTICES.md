# Third-party notices

This repository contains original code released under the MIT licence in
`LICENSE`, plus components that keep their upstream licences.

| Path / component | Origin | Licence |
|---|---|---|
| Original core, libraries, examples, build recipes | necohyou / WHXY CW32L012 Arduino core | MIT (`LICENSE`) |
| `cores/arduino/api/` | ArduinoCore-API 1.5.2, Arduino LLC | LGPL-2.1-or-later; full text in `LICENSES/LGPL-2.1.txt` |
| `mcu/inc/`, `mcu/src/` | CW32L012 Standard Peripheral Library V1.0.5, Wuhan Xinyuan Semiconductor (WHXY) | WHXY code licence; notice in `LICENSES/WCH-SPL.txt` and at the top of each source file |
| `libraries/CW32L012_Basics/examples/` | Adapted from the Arduino IDE built-in examples | LGPL-2.1-or-later, consistent with the Arduino example sketches |

The toolchain and debug components are **not** vendored in this repository.
They are downloaded by the Arduino Board Manager from their upstream releases:

| Tool | Version | Upstream | Licence |
|---|---|---|---|
| Arm Toolchain for Embedded (ATfE) | 23.1.0 | https://github.com/arm/arm-toolchain/releases/tag/release-23.1.0-ATfE | Apache-2.0 with LLVM exceptions |
| xPack OpenOCD | 0.12.0-7 | https://github.com/xpack-dev-tools/openocd-xpack/releases/tag/v0.12.0-7 | GPL-2.0-or-later |
| SEGGER RTT | 8.58.0 | https://github.com/SEGGERMicro/RTT/releases/tag/V8.58.0 | SEGGER RTT licence |
| ARM CMSIS | 6.4.0 | https://github.com/ARM-software/CMSIS_6/releases/tag/v6.4.0 | Apache-2.0 |

The MIT licence applies only to the original work. It does not replace or
override the upstream licences of the components listed above.

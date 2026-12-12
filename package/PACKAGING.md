# Packaging (Windows x64 only)

Release **0.0.3** is distributed as a single Arduino platform archive:

| Item | Value |
|---|---|
| Archive | `dist/WHXY-CW32L012-0.0.3.zip` |
| Archive root | `CW32L012/` |
| Size | 2,139,090 bytes |
| SHA-256 | `8de2392e5101a97254de04b05ee638b3c8f44d3890e1dada0de7fec842366473` |
| Index | `package_whxy_index.json` at repository root |
| Installed path | `packages/WHXY/hardware/CW32L012/0.0.3` |

The index declares only the `x86_64-mingw32` host for ATfE and OpenOCD.
Linux and macOS hosts are intentionally absent; this release is Windows-only.

## Board Manager URL

```text
https://raw.githubusercontent.com/necohyou/Arduino_Core_CW32L012/main/package_whxy_index.json
```

## Tool dependencies

The index downloads these direct from upstream; no tool binary is stored in
this repository. See `tools.txt` for URLs and asset names:

| Tool | Version | Host | Asset |
|---|---|---|---|
| ATfE | 23.1.0 | `x86_64-mingw32` | `ATfE-23.1.0-Windows-x86_64.zip` |
| xpack-openocd | 0.12.0-7 | `x86_64-mingw32` | `xpack-openocd-0.12.0-7-win32-x64.zip` |
| SEGGER.RTT | 8.58.0 | `all` | `RTT-8.58.0.zip` |
| ARM.CMSIS | 6.4.0 | `all` | `CMSIS_6-6.4.0.zip` |

## Rebuilding the archive

The archive contains only files needed by the Arduino platform. From the
repository root, stage a `CW32L012/` directory with:

```text
boards.txt
platform.txt
programmers.txt
README.md
CHANGELOG.md
LICENSE
THIRD_PARTY_NOTICES.md
LICENSES/
docs/
cores/
mcu/
variants/
libraries/
```

Do **not** include `dist/`, `package/`, `package_whxy_index.json`, `.git/` or
`.gitignore`. Zip the staging root so the only top-level directory is
`CW32L012/`, then update `size`, `checksum` in the index and the values in
this file.

`make_release.ps1` does exactly that and prints the numbers to paste:

```powershell
powershell -NoProfile -File package\make_release.ps1 -Version 0.0.3
```

Note that `ZipFile::CreateFromDirectory` is not usable here: on Windows
PowerShell it stores backslashes as separators and drops the root folder,
which the Arduino index rejects. The script writes the entries by hand.

## Install smoke test

```powershell
arduino-cli core update-index --additional-urls https://raw.githubusercontent.com/necohyou/Arduino_Core_CW32L012/main/package_whxy_index.json
arduino-cli core install WHXY:CW32L012 --additional-urls https://raw.githubusercontent.com/necohyou/Arduino_Core_CW32L012/main/package_whxy_index.json
arduino-cli board details -b WHXY:CW32L012:generic
```

Expected: `Board version: 0.0.3` and `SPL Drivers` between LTO and
`printf / scanf`.

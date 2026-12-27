# IntelWBSBridge.kext

Lilu plugin that unlocks **16 kHz HFP mSBC (Wideband Speech)** for **Intel AX101 (`8087:0026`)** on **macOS 26 Tahoe (Build 25G342 / 25G241+)**.

Based on the pure C/C++ mSBC bridge and `bluetoothd` page-patch approach from [Dino-VN/MtkWireless](https://github.com/Dino-VN/MtkWireless) (GPL-3.0-only), adapted for Intel AX101 Full-Speed USB (`bInterval = 1`, alternate setting `6`, 63-byte isochronous packets).

## Features

- Patches `bluetoothd` WBS gate and HFP PCM sender chunking (`25G241+` / `25G342` verified).
- Hooks `vnop_verify` to restore patched bytes during APFS 16 KB block verification (fail-closed if unavailable).
- Intercepts `IOUSBHostFamily` SCO pipes (`0x03` / `0x83`) for `8087:0026` and transcodes 33-byte 16 kHz PCM <-> 63-byte mSBC packets via `google-libsbc`.
- Automatically falls back to native alternate setting `4` (8 kHz CVSD) if the controller rejects alternate setting `6`.

## Build

Requires `clang++`, [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK), and [Lilu](https://github.com/acidanthera/Lilu) headers/library (`plugin_start.cpp`).

Boot arguments:
- `-intelwbsoff`: disable the plugin
- `-intelwbsdbg`: enable Lilu debug logging
- `-intelwbsanybuild`: allow build-scoped patches on unlisted Tahoe builds (use with caution)

## License

GPL-3.0-only.

# 机械革命 恒悦 E14 黑苹果（macOS 26 Tahoe / OpenCore）

本仓库为 **机械革命 恒悦 E14（i7-13620H + Intel UHD `0xA7A8`）** 在 **macOS 26.7.3 Tahoe（Build 25G342）** 下的 OpenCore 1.0.8 RELEASE 配置与折腾记录。

## 硬件配置

| 组件 | 型号 / 规格 |
| --- | --- |
| CPU | Intel Core i7-13620H（13 代 Raptor Lake） |
| 核显 | Intel UHD Graphics（PCI ID `0xA7A8`） |
| 无线网卡 | Intel AX101（Wi-Fi + 蓝牙 `8087:0026`） |
| 声卡 | Realtek ALC256（`layout-id = 70`） |
| 触控板 | PixArt I2C HID（`0x093A:0x0005`） |
| 有线网卡 | Realtek RTL8111 |

## 硬件工作状态

| 功能 | 状态 | 说明 |
| --- | --- | --- |
| 核显 Metal 加速 | 正常 | `WhateverXe` + `AMFIAnchor` + `WhateverXe-Graphics`（1.5 GB 显存） |
| 原生 S0ix 真睡眠 | 正常 | 含合盖睡眠、自带键盘一键唤醒、`-s0ixacnortc` 拦截插电 RTC DarkWake |
| USB 睡眠防误唤醒 | 正常 | `SSDT-GPRW` 撤防 GPE `0x6D`，避免外接 USB 接收器误唤醒 |
| Wi-Fi | 正常 | `AirportItlwm` v2.4.0-alpha（Tahoe 原生 WCL 接口） |
| 蓝牙 | 正常 | `IntelBluetoothFirmware` / `IntelBTPatcher` 2.5.0 + `BlueToolFixup` 2.7.2 |
| 蓝牙 16 kHz 语音 | 正常 | 自编 `IntelWBSBridge.kext` 解锁 HFP mSBC 宽带语音（源码见 `src/IntelWBSBridge/`） |
| 扬声器音频 | 正常 | `SimpleHDA` + `alcid=70` |
| Fn 快捷键 | 正常 | `BrightnessKeys` + `VoodooPS2Keyboard`（亮度、睡眠、锁屏） |
| 有线网卡 / USB | 正常 | `RealtekRTL8111` + `UTBMap.kext` |
| 内置阵列麦克风 | 不支持 | 13 代平台 DMIC 通常走 Intel SST，macOS 无解，建议用蓝牙耳机 |
| 指纹识别 | 不支持 | 无驱动 |
| 触控板物理微动 | 固件限制 | Precision 模式下不上报按键位，已启用「轻点来点按」规避 |

## 使用前必读

1. **生成你自己的 SMBIOS 三码**：本公开分支的 `EFI/OC/config.plist` 已脱敏。请使用 **GenSMBIOS** 生成 `MacBookPro16,2` 的 `MLB`、`SystemSerialNumber`、`SystemUUID` 与 `ROM` 后再使用。
2. **安装核显驱动包**：进入系统后需安装 `WhateverXe-Graphics` 安装包以开启 Metal 硬件加速。
3. **先 U 盘测试再写本机**：建议先将 `EFI/` 放入 FAT32 应急 U 盘测试引导稳定，再同步到本机 EFI 分区。

## 相关文档

- [ROADMAP.md](ROADMAP.md)：阶段进度、实测记录与已知限制
- [docs/hackintosh-assessment.md](docs/hackintosh-assessment.md)：硬件可行性调研
- [docs/sleep-diagnostics-win.md](docs/sleep-diagnostics-win.md)：Windows 侧睡眠状态检测
- [docs/nodc9-sleep-debug-guide.md](docs/nodc9-sleep-debug-guide.md)：S0ix 睡眠与长息屏排查记录

## 致谢

- Acidanthera（OpenCore / Lilu / VirtualSMC / BlueToolFixup / BrightnessKeys / NVMeFix）
- WhateverXe / S0ixStandby / DeepIdleInputWake
- OpenIntelWireless / laobamac（AirportItlwm / IntelBluetoothFirmware / IntelBTPatcher）
- SimpleHDA / VoodooI2C / VoodooPS2Controller / USBToolBox
- [Dino-VN/MtkWireless](https://github.com/Dino-VN/MtkWireless)（`IntelWBSBridge.kext` 参考实现）

## 许可协议与使用限制

- **本仓库原创配置与文档（`EFI/OC/config.plist`、`docs/`、`README.md`、`ROADMAP.md` 等）明确禁止 Anthropic / Claude 以任何形式使用**（包括模型训练、微调、抓取、检索与生成），欢迎个人用户与同机型爱好者免费学习与自用。
- **`src/IntelWBSBridge/`** 派生自 `Dino-VN/MtkWireless`，严格保留 **GPL-3.0-only** 协议（不附加额外限制）；其余第三方组件遵循各自原开源协议。详见 [LICENSE](LICENSE)。

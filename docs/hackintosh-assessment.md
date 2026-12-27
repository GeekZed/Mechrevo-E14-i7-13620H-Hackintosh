# 机械革命 恒悦 E14 黑苹果（macOS 26 Tahoe）可行性调研与配置清单

- 更新时间：2026-12-07
- 目标系统：macOS 26 Tahoe（x86 架构最终版本）
- 总体结论：**具备刷机条件，属于进阶折腾级别；可实现 Metal 硬件加速与日常办公开发，但指纹与内置麦克风无解，隔空投送（AirDrop）属实验性可用。**

---

## 一、2026 年黑苹果最新进展

1. **版本天花板明确**：**macOS 26 Tahoe** 是苹果最后一个包含 x86-64 内核与驱动的版本；**macOS 27** 已彻底移除 Intel / x86 支持，仅支持 Apple Silicon。传统黑苹果最高止步于 macOS 26 Tahoe（可依靠未来约 2--3 年安全补丁维持使用）。
2. **Intel Xe 核显突破（WhateverXe）**：开源项目 `b00t0x/WhateverXe` 配合 `b00t0x/WhateverXe-Graphics` 已为 Intel Xe-LP 核显（Tiger Lake 11 代、Alder Lake 12 代、部分 Raptor Lake 13 代等）带来 Metal / OpenGL 硬件加速、内屏 eDP 输出及 H.264 / HEVC 硬解，最高支持到 macOS 26 Tahoe。
3. **Intel 网卡隔空投送突破（AWDL）**：社区实验性分支（如 `retropineaple/ForbiddenItlwm`、`kevineduardo/ax210-airdrop-awdl-hackintosh`、`AirportItlwm-Tahoe`）已通过 `awdl0` 虚拟接口与魔改版 `BlueToolFixup` 实现双向 AirDrop，主要在 AX210 / AX201 / AX211 / BE200 上验证较充分，AX101 属于可尝试但不保证稳定的状态。

---

## 二、本机硬件基线（实测）

| 部件 | 实测型号 / 关键 ID | macOS 26 Tahoe 兼容状态 |
| --- | --- | --- |
| 整机 / 主板 | MECHREVO HENGYUE E14（`HENGYUE E14-T140-RPL`） | 可引导 |
| BIOS | INSYDE Corp. `T140RPLTFV0403`（2025-03-21） | 需关闭 Secure Boot / Fast Boot / VMD |
| CPU | Intel Core i7-13620H（Raptor Lake-H，6P+4E） | 需 CPUID 仿冒 + `CpuTopologyRebuild.kext` |
| 核显 | Intel UHD Graphics（`PCI\VEN_8086&DEV_A7A8`） | `0xA7A8` 在 WhateverXe 支持列表中，可开 Metal 加速 |
| 声卡 | Realtek ALC256（`VEN_10EC&DEV_0256`） | 扬声器与 3.5mm 耳机口可用 `AppleALC.kext` 驱动；内置 Intel SST 阵列麦克风无解 |
| 有线网卡 | Realtek PCIe GbE Family Controller | 可用 `RealtekRTL8111.kext` |
| 无线网卡 | Intel Wi-Fi 6 AX101（CNVi） | 联网可用 `itlwm` / `AirportItlwm`；AirDrop 需实验性 `ForbiddenItlwm` |
| 蓝牙 | Intel Bluetooth（`USB\VID_8087&PID_0026`） | `IntelBluetoothFirmware` + `IntelBTPatcher` + `BlueToolFixup` |
| 触控板 | I2C HID（`HID\VEN_YML&DEV_1176`，PixArt） | `VoodooI2C.kext` + `VoodooI2CHID.kext` |
| 硬盘 | KINGSTON `OM8TAP41024K1-A00`（1TB NVMe） | 可用，建议配 `NVMeFix.kext` |
| 指纹 | 笔记本自带指纹模块 | **不可用**（Touch ID 强绑定苹果安全隔区） |

---

## 三、OpenCore + WhateverXe 专属配置清单

### 1. 必备 Kext 驱动

- **基础框架**：`Lilu.kext`（1.7.2+，排首位）、`VirtualSMC.kext`、`SMCProcessor.kext`、`SMCBatteryManager.kext`
- **核显与安全锚点**：`WhateverXe.kext`（替代 WhateverGreen）、`AMFIAnchorInjector.kext`；系统安装完成后需运行 `WhateverXe-Graphics` 的 `.pkg` 安装包重建 AuxKC 开启 Metal 加速
- **13 代大小核调度**：`CpuTopologyRebuild.kext`
- **声卡与输入**：`AppleALC.kext`、`VoodooPS2Controller.kext`、`VoodooI2C.kext`、`VoodooI2CHID.kext`
- **网络与蓝牙**：`RealtekRTL8111.kext`、`itlwm.kext`（配 HeliPort）或稳定版 `AirportItlwm.kext`、`IntelBluetoothFirmware.kext`、`IntelBTPatcher.kext`、`BlueToolFixup.kext`
- **存储与 USB**：`NVMeFix.kext`、`USBToolBox.kext` + Windows 下定制生成的 `UTBMap.kext`

### 2. ACPI（SSDT）清单

在 Windows 下使用 **SSDTTime** 提取原厂 DSDT 并生成：
- `SSDT-PLUG-ALT`（13 代 CPU 电源管理）
- `SSDT-EC-USBX`（嵌入式控制器与 USB 供电）
- `SSDT-AWAC`（系统时钟修复）
- `SSDT-PNLF`（内屏背光调节）
- `SSDT-XOSI`（I2C 触控板支持）

### 3. `config.plist` 核心参数

- **SMBIOS**：`MacBookPro16,1` 或 `MacBookPro16,3`
- **CPUID 仿冒（`Kernel -> Emulate`）**：
  - `Cpuid1Data`：`55060A00 00000000 00000000 00000000`
  - `Cpuid1Mask`：`FFFFFFFF 00000000 00000000 00000000`
- **启动参数（`boot-args`）**：
  - 基础建议：`-v keepsyms=1 debug=0x100 -allow3d -disablegfxfirmware alcid=11`
  - ALC256 常见 layout-id 备选：`11` / `13` / `21` / `66` / `69`
  - 若显存分配报错按 WhateverXe 文档补充 `-igfxdvmt`
  - 后续单独测试 Intel 隔空投送时再追加 `-itlawdl -btleadv`
- **SIP 与安全（`NVRAM` / `Misc`）**：
  - `csr-active-config`：`03080000`
  - `SecureBootModel`：`Disabled`
- **Kernel / Booter Quirks**：
  - `Kernel -> Quirks` 开启 `AppleXcpmCfgLock`、`AppleCpuPmCfgLock`（应对 Insyde BIOS 锁定 CFG Lock）
  - `Booter -> Quirks` 开启 `RebuildAppleMemoryMap`、`SyncRuntimePermissions`、`SetupVirtualMap`

### 4. BIOS 设置要点

- 关闭 **Secure Boot**
- 关闭 **Fast Boot**
- 关闭 **Intel VMD**（修改前需先确保 Windows 已切换 AHCI 防止蓝屏）
- 关闭 **VT-d**（或在 OpenCore 中开启 `DisableIoMapper`）

---

## 四、可用性预期与已知限制

- **基本正常**：上网、文档写作、代码开发、浏览器影音、扬声器与 3.5mm 耳机口、蓝牙外设、触控板手势、屏幕亮度调节。
- **确定不可用**：指纹识别（Touch ID）、内置 Intel SST 阵列麦克风（建议用蓝牙耳机或 USB 麦克风替代）。
- **需实测或存在短板**：
  - 合盖睡眠与唤醒（易出现黑屏或重启，常需 `pmset` 调优或改为仅息屏）
  - 外接显示器（HDMI / Type-C 输出依赖主板端口映射）
  - 硬件视频编码与 FairPlay DRM 原生客户端
  - 离电续航较 Windows 略短
  - AX101 隔空投送（建议先跑通基础系统并备份保底 EFI，再用独立 U 盘测试 `ForbiddenItlwm`）

---

## 五、下一步实操路线

1. 在 Windows 下使用 **USBToolBox** 完成本机 USB 端口映射，生成 `UTBMap.kext`。
2. 在 Windows 下使用 **SSDTTime** 提取 DSDT 并生成所需 SSDT。
3. 组装基础版 OpenCore EFI（先用稳定版 `itlwm` / `AirportItlwm`，不叠加实验性 AWDL），制作 macOS 26 Tahoe 安装 U 盘。
4. 安装系统并运行 `WhateverXe-Graphics` 安装包开启 Metal 加速，验证核心功能并备份保底 EFI。
5. 单独用测试 U 盘尝试 `ForbiddenItlwm` 验证 AX101 隔空投送。

---

## 参考来源

- https://github.com/b00t0x/WhateverXe
- https://github.com/b00t0x/WhateverXe-Graphics
- https://github.com/retropineaple/ForbiddenItlwm
- https://github.com/kevineduardo/ax210-airdrop-awdl-hackintosh
- https://dortania.github.io/OpenCore-Install-Guide/

# 项目进度（ROADMAP）

- 项目：机械革命 恒悦 E14（i7-13620H + Intel UHD `0xA7A8`）黑苹果折腾记录
- 当前阶段：**阶段八（macOS 26.7.3 日常完全可用，S0ix 真睡眠与合盖睡眠均已打通，锁屏轻点已启用）**
- 更新时间：2026-12-27 15:05

---

## 一、已完成且验证通过的产物

- **2026-12-27 15:05** | **Intel AX101 蓝牙 16 kHz HFP mSBC（WBS）宽带语音解锁**：基于 `Dino-VN/MtkWireless` 方案抽离编译纯 C/C++ Lilu 插件 `IntelWBSBridge.kext`（适配 Intel AX101 `8087:0026` Full-Speed USB `bInterval = 1`、Alt Setting 6 63B ISOC 软编解码桥接、`bluetoothd` 25G342 双页补丁及 APFS `verifyOp` 校验还原钩子）；经应急 U 盘 `OC_TEST` 实测 `FIIL Atom` 录音清晰可辨，`WBS (mSBC): 1`、`16000 Hz`、`Codec = 2`、`RxDecodedFrames = 809`、`RxCrcFailures = 0`、`TxErrors = 0`、`VerifyFailed = 0`，已同步至仓库 `EFI/` 并已同步至本机 `disk0s5`。

- **2026-12-27 14:58** | **屏蔽 USB 睡眠误唤醒（`SSDT-GPRW` 撤防 GPE `0x6D`）**：导出原厂 `DSDT.aml` 核验 `Method (GPRW, 2, NotSerialized)` 唯一签名（偏移 `0x2255e`，`XPRW` 0 冲突），启用官方 `SSDT-GPRW.aml` + `GPRW -> XPRW` 重命名（仅 macOS 生效）配合 `-s0ixacnortc`；插着 `GM3323D` 无线鼠标接收器与 U 盘实测插电合盖深睡 5 分 44 秒（344 秒），`Wake GPEs armed during halt = GPE 0x69`（`0x6D` 已撤防）、晃动鼠标无误唤醒、0 次 DarkWake、`PC10 = 99%`、显示引擎完整进出 DC9、开盖 `0.611s` 秒醒（`EC wakes = 1`），已同步至仓库 `EFI/`（待执行 `.tmp/sync-local-efi-gprw.sh` 同步至本机 `disk0s5`）。

- **2026-12-27 13:41** | **插电合盖高频 DarkWake 止血修复（启用 `-s0ixacnortc`）**：在应急 U 盘 `OC_TEST` 撤回已证伪的 `-noDC9` 并新增 `S0ixStandby` 参数 `-s0ixacnortc`（硬件层拦截插电状态每小时 RTC Maintenance DarkWake，核验 `AC RTC wake block = armed`）；拔除外接 USB（`GM3323D` / U 盘）后实测插电合盖连续深睡 4 小时 42 分钟（16924 秒），0 次 DarkWake、`PC10 = 99%`、`CC7 = 99%`、开盖 `0.727s` 秒醒且零 `setPowerState` 超时，已同步至仓库 `EFI/OC/config.plist`（待黑苹果侧同步至本机 `disk0s5`）。

- **2026-12-22 17:36** | **移除 VoodooPS2Keyboard 宏反转与虚拟 ADB 映射**：清理 `VoodooPS2Keyboard.kext` 中 `Default` 配置下的 `Macro Inversion`、`MaximumMacroTime` 及 `e061=6a` / `e062=40` 映射，恢复原生按键处理；已通过 `plutil -lint` 校验并同步至本机 `disk0s5` EFI，重启后经 `ioreg` 核验已生效。

- **2026-12-14 16:23** | **Fn 快捷键全面修复（亮度 / 睡眠 / 锁屏）**：集成 Acidanthera `BrightnessKeys.kext` 1.0.3 修复 `Fn+F11` / `Fn+F12` 屏幕亮度调节；移除 `VoodooPS2Keyboard.kext` 中旧的 `e05f=0` 屏蔽恢复 `Fn+F6` 睡眠；抓码确认 `Fn+F2`（`e05b+26`，3.2 ms）为硬件组合宏，通过 `Macro Inversion`（35 ms 阈值）反转为独立键 `F16` 并在 macOS 侧绑定「锁定屏幕」（不影响正常 `Cmd+L`）；经 U 盘 `OC_TEST` 实测全部正常，已同步至仓库 `EFI/`。
- **2026-12-14 10:04** | **长息屏后黑屏卡死修复（兼顾 S0ix 真睡眠）**：在 `boot-args` 中补回 `dc6config=0`（与 `-nodisplaysleepDC6 -wex-d13-sleep-wells` 共存，不加 `-noDC9`），修复长时间息屏（约 10 分钟）后 `AppleIntelTGLGraphicsFramebuffer` 卡死在 `Doze` / `Sleep` 状态导致无法点亮背光（`'bklt'` 被拒）的问题；通过 U 盘实测 10 分钟长息屏唤醒（`Doze --> Wake` 正常）与 3 分钟合盖 S0ix 睡眠唤醒（0.46s 秒醒）均通过，插电息屏调整为 10 分钟，已同步至仓库 `EFI/`（静默开机）。
- **2026-12-12 21:14** | **触摸板物理按键定论、锁屏轻触与合盖睡眠配置完成**：通过原始 HID 报告抓包证实 PixArt 触摸板（`0x093A:0x0005` / `YML11767`）在 `Mode 0`（鼠标模式）下物理微动正常上报 `ReportID=2, BUTTON=0x01`，但在 `Mode 3`（Precision 模式）下无论 Windows 原生驱动还是 macOS 均不上报按键位（`Byte 27 = 0x00`），确认属芯片固件/BIOS 层行为而非 `VoodooI2CHID` 驱动问题；已在 macOS 侧开启全局与锁屏界面「轻点来点按（Tap to Click）」，并将电池/插电息屏设为 1 分钟（`displaysleep = 1`）、启用合盖睡眠（`disablesleep = 0`、`lidwake = 1`），实测 `Clamshell Sleep` 正常进入 `Deep Idle` 并按键秒醒。
- **2026-12-12 15:18** | **原生 S0ix 真睡眠彻底打通**：本地合并 `WhateverXe` Issue `#299` 双补丁分支（`fix/display13-s0ix-sleep-wells-and-dbuf` + `fix/tgl-csb-s0ix-wake`）并编译 RELEASE 版 `WhateverXe.kext`，配合 `S0ixStandby 0.9.4`、`DeepIdleInputWake 1.1.1`、`SSDT-DEEPIDLE.aml` 及 `boot-args`（`-nodisplaysleepDC6 -wex-d13-sleep-wells -s0ixpwrbtnwake -s0ixecwake -s0ixwifipm -s0ixhdapm s0ixhdapg=0`）；实测 `SleepType = 7`、`PC10 = 99%`、`CC7 = 99%`、显示引擎完整进出 `DC9`、自带键盘一键 FullWake 亮屏（0 DarkWake），已同步至仓库 `EFI/`（移除 `-v` 保持静默开机）。
- **2026-12-12 01:10** | **Intel AX101 原生蓝牙跑通**：升级 `IntelBluetoothFirmware.kext` 与 `IntelBTPatcher.kext` 至 **2.5.0（`a414375` Tahoe 构建）**，配合 `BlueToolFixup.kext` 2.7.2、`-ibtcompatbeta` 及小写 NVRAM 键名（`bluetoothExternalDongleFailed` / `bluetoothInternalControllerInfo`），实测固件成功加载（`8087:0026`，`FirmwareLoaded = Yes`）、蓝牙开关正常、扫描并成功连接蓝牙鼠标；已同步至仓库 `EFI/`（关闭 `-v` 保持静默开机）。
- **2026-12-12 00:24** | **熄屏黑屏假死修复**：在 `boot-args` 中加入 `-nodisplaysleepDC6 -noDC9 dc6config=0` 绕过 `WhateverXe` DC6 / DC9 低功耗门控，实测熄屏后正常亮屏唤醒，`pmset` 日志干净无报错；已同步至仓库 `EFI/`。

- **2026-12-09 22:58** | **睡眠排查文档落盘**：新增 `docs/sleep-diagnostics-win.md`，记录 Windows 侧 `powercfg /a` 检测 S3 / S0ix 方法及 macOS 侧 `pmset` 禁用系统/合盖睡眠命令。
- **2026-12-09 16:14** | **声卡 layout-id 精准匹配**：将 ALC256 声卡 `layout-id` 从 `11` 调整为 `70`，匹配同方模具原厂硬件 ID。
- **2026-12-09 10:16** | **静默开机**：移除 `boot-args` 中的 `-v` 参数，关闭开机跑码。
- **2026-12-08 23:44** | **Fn 快捷键误触发修复**：通过 `VoodooPS2Keyboard.kext` 抓取并屏蔽 `e006` / `e05f` 扫描码，修复 Fn 快捷键误触发亮度与睡眠，并关闭 `LogScanCodes`。
- **2026-12-08 23:04** | **声卡音量与触控板驱动更新**：切换 `SimpleHDA` 原生后端修复音量调节；更新 `VoodooI2C` / `VoodooI2CHID` 以支持 TigerLake GPIO。
- **2026-12-08 22:11** | **声卡与电源管理接入**：新增 `SimpleHDA.kext` 声卡驱动，启用电源、电池（`SMCBatteryManager`）与 NVMe 管理（`NVMeFix`），并修正声卡 `DeviceProperties` 路径。
- **2026-12-08 14:10** | `CpuTopologyRebuild.kext` + `-ctrsmt` 回退关闭（恢复流畅并保持 `ocvalidate` 0 错），完成内置 1 GB EFI 分区 `config.plist` 同步。
- **2026-12-08 10:54** | **脱离 U 盘与引导页美化完成**：将验证通过的 `EFI/` 迁入磁盘 0 分区 5（1024 MB 独立 EFI 分区，未触碰 Windows 100 MB EFI），注册 UEFI 第一启动项 `OpenCore`，并启用 `OpenCanopy.efi` + Acidanthera `GoldenGate` 主题。
- **2026-12-08 10:48** | **原生 Wi-Fi 跑通**：替换旧版 `itlwm 2.3.0` 为 `laobamac/itlwm` v2.4.0-alpha（`AirportItlwm-Tahoe`，原生 WCL 接口），Intel AX101 直接通过系统自带 Wi-Fi 菜单联网；补齐 `VoodooI2C.kext` 13 代 I2C 控制器 PCI ID（`51E8` / `51C5` / `51C6`）。
- **2026-12-08 10:01** | **核显 Metal 硬件加速跑通（1.5 GB 显存）**：在 macOS 26.7.3（25G342）中启用 `WhateverXe.kext` 0.8.7 + `AMFIAnchor.kext` 0.1.2 + `AMFIAnchorInjector.kext` + `-allow3d -disablegfxfirmware -igfxdvmt` + 60MB DVMT `DeviceProperties` 补丁，并安装 `WhateverXe-Graphics-0.4.6.pkg`（`InstallStatus = 1`）；Debian 13 随身 WiFi（左侧 Type-C）通过 `HoRNDIS.kext` 9.3_2 正常识别。
- **2026-12-08 08:29** | **macOS 26.7.3 Tahoe 安装成功**：通过安卓手机 USB 网络共享（`HoRNDIS.kext` 9.3_2）稳定下载并完成安装至磁盘 0 199 GB APFS 分区。
- **2026-12-07 23:05** | **里程碑：成功进入 macOS 26 Tahoe（Darwin 25.6.0）恢复/安装界面**：确立黄金基线配置（`OpenCore 1.0.8 RELEASE` + `CpuTscSync.kext` + `TSC_sync_margin=0` + `DisableIoMapper = False` + `DisableIoMapperMapping = True` + `DevirtualiseMmio = False`）。
- **2026-12-07 15:03** | 本机原厂 DSDT 提取、6 个专属 SSDT 编译（`SSDT-EC` / `PLUG-ALT` / `PNLF` / `RTCAWAC` / `USBX` / `XOSI`）与 USB 端口映射（`UTBMap.kext`）完成。
- **2026-12-07 14:44** | 可行性调研与硬件基线落盘：`docs/hackintosh-assessment.md`。

---

## 二、当前已知限制 / 备忘

### 1. 触摸板物理按键（2026-12-12 排查定论）

- **现象与根因**：`0x093A:0x0005`（`YML11767`）在 `Mode 3`（Windows Precision Touchpad）下不上报物理按键位，Windows 原生驱动与 macOS 表现一致（`Mode 0` 鼠标模式下微动正常），疑似 BIOS/EC 更新或模组固件导致；可后续尝试断电长按电源键重置 EC 或核对 BIOS 版本。
- **日常体验已规避**：已为 macOS 锁屏界面启用「轻点来点按（Tap to Click）」，日常与锁屏均无需依赖物理按压。
- **双指滚动方向与鼠标相反**：属 macOS 原生「自然滚动」全局绑定特性（非驱动 Bug），可通过安装 LinearMouse / Mos / Scroll Reverser 单独反转鼠标滚轮解决。

### 2. CPU 型号展示为 `Unknown`（2026-12-17 实测定论）

- **现象与影响**：「关于本机」与 `system_profiler` 显示 `Processor Name: Unknown`，但内核底层已完整识别 `13th Gen Intel(R) Core(TM) i7-13620H`（`sysctl -n machdep.cpu.brand_string`），核心调度、睿频、电源管理与 S0ix 睡眠均不受影响，属纯展示问题。
- **决策**：实测引入 `RestrictEvents.kext`（1.1.6）+ `ProcessorType = 3841` 在 macOS 26.7.3 下会导致本机引导异常，已回退并恢复本机 `disk0s5` 与仓库配置（与应急 U 盘 `OC_TEST` 三端保持 100% 一致），确定不再为纯展示项引入额外驱动。

### 3. 内置麦克风无输入设备（2026-12-25 排查记录）

- **现象与排查结果**：腾讯会议等应用无麦克风输入。`system_profiler SPAudioDataType` 与 `ioreg` 实测确认，当前 `SimpleHDA 1.0.3` + `alcid=70`（ALC256）仅发布 1 个输出引擎（`AppleHDAEngineOutput` / `内建输出`），未发布任何内建输入引擎（`AppleHDAEngineInput`），系统默认输入被 `OrayVirtualAudioDevice`（向日葵虚拟音频设备）顶替。
- **根因与待核对项**：13 代平台（i7-13620H）内置阵列麦克风通常走 Intel SST（DMIC），Windows 依赖官方 SST 驱动正常可用，但 macOS 黑苹果生态无解；待切回 Windows 时通过设备管理器核对麦克风归属（若属 `Intel SST` 则彻底无解；若属 `Realtek(R) Audio` 或需用 3.5mm 模拟麦，可后续在应急 U 盘测试其他 ALC256 `layout-id`）。
- **日常规避**：开会语音优先使用蓝牙耳机（Intel AX101 蓝牙已可用）、USB 麦克风或手机端接管音频，并在腾讯会议音频设置中避免选中 `OrayVirtualAudioDevice`。

### 4. 长息屏与插电高频 DarkWake 黑屏卡死排查中（2026-12-27）

- **最新实测与根因定论**：在 `-noDC9` 下，短合盖 S0ix（101s，0.616s 唤醒）与纯插电锁屏息屏（2h37m，0.29s 亮屏）均通过，但通宵插电合盖仍复现黑屏锁死，**正式排除 DC9**。内核日志与 `.spin` 堆栈已锁定 `2026-12-27 01:33:18` 为第一案发现场：合盖态下 USB 外设（`GM3323D` 经 `XHCI`）触发 `XDCI/HID Activity` 满血唤醒，`PMRD` 移除 `FB0` `power clamp` 后 `FB0` 未做 `Sleep --> Wake` 仍留在 `sleep state`，20 秒后 `DW forceIdle` 请求 `setPowerState(2 -> 1)` 首次超时 45.774 秒，此后 7 小时所有 `setPowerState` 全部 45 秒超时，最终在 `08:30` 开盖时将 `WindowServer` 锁死在 `IOGraphicsFamily` 并连爆两次 `userspace_watchdog_timeout`（证据已归档至黑苹果 `~/projects/hactonish/.tmp/sleep-logs/20261227-hang/`）。
- **当前进展（止血已验证并落盘仓库）**：`-s0ixacnortc` 已在应急 U 盘 `OC_TEST` 实测通过 4 小时 42 分钟插电合盖连续深睡（0 次 DarkWake、`0.727s` 秒醒）并同步至仓库 `EFI/OC/config.plist`。后续仅剩黑苹果侧同步至本机内置 `disk0s5`、可选的 `GM3323D` / `XHCI` 唤醒屏蔽对照测试，以及结合 `WhateverXe`（`test/s0ix-combined`）的 `kern_display13_framebuffer_power.inc` 与上游 `#383` / `#315` / `#141` 推进治本分析。详见 `docs/nodc9-sleep-debug-guide.md`。
- **USB 唤醒屏蔽推进（2026-12-27 14:58）**：已通过临时 DEBUG `SysReport` 导出原厂 `DSDT.aml` 并核验 `GPRW(0x6D)` 唯一签名（偏移 `0x2255e`，`XPRW` 0 冲突），在应急 U 盘 `OC_TEST`（已还原 RELEASE）启用 `SSDT-GPRW.aml` + `GPRW -> XPRW` 重命名与 `-s0ixacnortc` 组合并实测通过（插着 `GM3323D` 与 U 盘合盖 344 秒，0 次 DarkWake、`PC10 = 99%`、`0.611s` 秒醒），已同步至仓库 `EFI/`，待同步至本机 `disk0s5`；后续仅剩可选的 `WhateverXe` `wrapDisplay13SetPowerState` 内核层治本分析与上游 PR。详见 `docs/nodc9-sleep-debug-guide.md` 第七节。

# Windows 侧睡眠（S3 / S0ix）检测命令

用于在机械革命 恒悦 E14 的 Windows 环境下确认主板固件实际支持的睡眠状态，排查 macOS 睡眠报 `0x82000000 0x0000001f`（EFI/Bootrom Failure）的问题。

## 1. 查看系统当前可用的睡眠状态（最核心）

在 Windows 打开 **终端 / PowerShell / CMD**，直接运行：

```powershell
powercfg /a
```

重点看输出里有没有 **`待机 (S3)`**（英文系统为 `Standby (S3)`）：

- 如果显示 **`待机 (S3)` 可用**：说明主板 BIOS 确实保留了传统 S3 睡眠，问题在 macOS / OpenCore 配置（例如 `ResetHwSig`、ACPI 补丁或驱动唤醒）。
- 如果只显示 **`待机 (S0 低功耗空闲) 网络已连接/已断开`**（`Standby (S0 Low Power Idle)`），且提示 **「系统固件不支持此待机状态：待机 (S3)」**：说明 13 代主板默认只开放了 Modern Standby（S0ix），传统 S3 被 BIOS 隐藏或禁用。

## 2. 顺手导出完整睡眠与电源报告（可选）

如果只看 `powercfg /a` 信息不够，可继续运行下面两行，把结果保存成文本后切回 macOS 查看：

```powershell
powercfg /a > "$env:USERPROFILE\Desktop\win_powercfg.txt"
reg query "HKLM\SYSTEM\CurrentControlSet\Control\Power" /v PlatformAoAcOverride >> "$env:USERPROFILE\Desktop\win_powercfg.txt" 2>&1
```

（若提示找不到 `PlatformAoAcOverride` 属于正常现象，说明未做过注册表强制覆盖。）


## macOS 侧：关闭系统睡眠与合盖睡眠（仅熄屏）

由于当前主板固件默认启用 S0 低电量待机（Modern Standby）且禁用 S3，为避免 macOS 合盖或睡眠时出现睡死、掉电或无法唤醒，建议在 macOS 终端中执行以下命令关闭系统睡眠与休眠，仅保留空闲熄屏：

```bash
sudo pmset -a sleep 0 disksleep 0 hibernatemode 0 standby 0 autopoweroff 0 powernap 0 displaysleep 10
sudo pmset -a disablesleep 1
```

- `displaysleep 10`：10 分钟无操作仅关闭显示器（可按需调整分钟数）。
- `disablesleep 1`：禁止合盖或任何事件触发系统睡眠。
- 恢复允许睡眠：`sudo pmset -a disablesleep 0 sleep 10`。

# `-noDC9` 睡眠与长息屏远程排查指南

本文档记录 2026-12-26 针对「插电合盖睡死」与「纯锁屏长息屏后黑屏卡死」的 `-noDC9` 对照测试基线、Windows 侧 SSH 远程捞日志操作，以及后续攻克与上游贡献路线。

---

## 一、当前测试基线（2026-12-26）

- **引导介质**：应急 U 盘 `OC_TEST`（本机内置 `disk0s5` 与仓库 `EFI/` 保持原稳定基线未动）。
- **已做的两处改动（仅写入 `OC_TEST`）**：
  1. 同步 2026-12-22 清理后的 `VoodooPS2Keyboard.kext/Contents/Info.plist`。
  2. 在 `boot-args` 中补回 `-noDC9`（位于 `-nodisplaysleepDC6` 与 `dc6config=0` 之间），已通过 `nvram boot-args` 确认生效。
- **当前生效 `boot-args`**：
  ```text
  keepsyms=1 debug=0x100 -lilubetaall TSC_sync_margin=0 -allow3d -disablegfxfirmware -igfxdvmt alcid=70 -ibtcompatbeta -nodisplaysleepDC6 -noDC9 dc6config=0 -wex-d13-sleep-wells -s0ixpwrbtnwake -s0ixecwake -s0ixwifipm -s0ixhdapm s0ixhdapg=0
  ```
- **SSH（远程登录）信息**：
  - 用户名：`zed`
  - 当前局域网 IP：`<mac-ip>`
  - mDNS 主机名：`<mac-hostname>.local`
  - 状态：22 端口已确认监听。

---

## 二、用另一台 Windows 电脑 SSH 连接与查看 / 抢救日志

### 1. 连接 macOS（Windows PowerShell / CMD）

```powershell
ssh <user>@<mac-ip>
```

如局域网 IP 变化，改用 mDNS 主机名：

```powershell
ssh <user>@<mac-hostname>.local
```

### 2. 测试前开启实时日志落盘（防止强关丢内核缓冲）

在 SSH 会话里执行，测试期间保持该窗口运行：

```bash
mkdir -p ~/projects/hactonish/.tmp/sleep-logs
sudo log stream --style compact --predicate 'process == "kernel" OR process == "WindowServer" OR process == "powerd"' | grep --line-buffered -iE 'WhateverXe|Framebuffer|AppleIntel|IOGraphics|bklt|Doze|DC9|DC6|S0ix|Deep Idle|Sleep|Wake|SetState|WindowServer|watchdog' | tee ~/projects/hactonish/.tmp/sleep-logs/live-$(date +%Y%m%d-%H%M).log
```

### 3. 正常唤醒后的验收命令（在 Windows SSH 窗口执行）

```bash
pmset -g log | grep -vE 'Assertions|Summary-' | tail -n 50
pmset -g stats
```

重点核对：
- `WakeTime`：正常应在 1 秒左右。
- 是否出现异常 `DarkWake` 或 `timed out`。
- `Display is turned on` 是否正常触发。

### 4. 一旦黑屏点不亮，先别长按电源键 -- 立刻抢救现场

在 Windows 新开一个 SSH 窗口执行以下命令，先把关键状态和内核日志落盘：

```bash
TS=$(date +%Y%m%d-%H%M)
OUT=~/projects/hactonish/.tmp/sleep-logs
mkdir -p "$OUT"
pmset -g log | tail -n 120 > "$OUT/pmset-hang-$TS.log"
ioreg -r -c AppleIntelFramebufferController -l > "$OUT/ioreg-fb-$TS.log"
ioreg -r -c IODisplayWrangler -l > "$OUT/ioreg-wrangler-$TS.log"
sudo log show --last 15m --style compact --predicate 'process == "kernel" OR process == "WindowServer"' | grep -iE 'WhateverXe|Framebuffer|AppleIntel|IOGraphics|bklt|Doze|DC9|DC6|SetState|watchdog|timeout|fail|err' > "$OUT/kernel-hang-$TS.log"
ls -lt /Library/Logs/DiagnosticReports/ | head -n 15 > "$OUT/diag-list-$TS.log"
```

- 抢救完成后优先用 `sudo reboot` 优雅重启（保留磁盘缓冲）。
- 如果 SSH 也彻底连不上（整机死锁或仍处于深睡眠），再长按电源键强关；重启后检查 `~/projects/hactonish/.tmp/sleep-logs/live-*.log` 和 `/Library/Logs/DiagnosticReports/` 中新生成的 `.diag` / `.spin` / `.ips`。

### 5. 将日志拉回 Windows 本地查看（在 Windows PowerShell 执行）

```powershell
scp -r <user>@<mac-ip>:~/projects/hactonish/.tmp/sleep-logs/ .\mac-sleep-logs\
```

---

## 三、阶段一对照测试步骤（`-noDC9`）

### 测试 A：合盖 S0ix 睡眠（3 分钟）

1. 在 Windows 保持 SSH 开启实时落盘（合盖进深睡眠时 SSH 会暂时断开，属正常现象）。
2. 合盖静置 3 分钟，开盖敲自带键盘，观察能否秒亮及机身是否发热。
3. 唤醒后重连 SSH，执行 `pmset -g log | grep -vE 'Assertions|Summary-' | tail -n 50` 与 `pmset -g stats`。

### 测试 B：插电锁屏长息屏（30--60 分钟以上）

1. 插电、不合盖、锁屏熄屏（保留正常通知，复现此前场景）。
2. Windows SSH 保持实时落盘。
3. 30--60 分钟后敲键盘测试是否秒亮不黑屏；若黑屏立刻按第二节第 4 步抢救日志。

---

## 四、按实测结果的后续攻克与社区贡献路线

- **情况 A（加 `-noDC9` 后彻底不黑屏）**：确认病根在 DC9 断电恢复路径。先评估 S0ix 唤醒与待机功耗决定是否将 `-noDC9` 同步到硬盘 `disk0s5` 保底，再切调试版 `WhateverXe` 抓 DC9 恢复现场写最小补丁。
- **情况 B（加 `-noDC9` 依然黑屏）**：确认病根在普通 `Doze -> Wake` eDP 链路训练或 `IOGraphicsFamily` 显示锁（与上游 `b00t0x/WhateverXe#383` 同源）。将 `.tmp/WhateverXe` 对齐 `0.9.0` + `#299`，结合 SSH 抓到的黑屏现场日志定位修复。
- **回馈上游**：双场景回归稳定后，整理 `0xA7A8`（RPL-P）日志、根因分析与最小补丁，提交给 `b00t0x/WhateverXe`（关联 `#299` 或 `#383`）。

---

## 五、2026-12-26--27 实测结论与根因定论（已证伪 DC9，进入情况 B）

### 1. 三组对照实测结果

- **测试 A（101s 合盖 S0ix 睡眠）**：`20:47:16` 入睡、`20:48:57` 唤醒，`Wake from Deep Idle [CDNVA]`，`WakeTime: 0.616 sec`，0 次 DarkWake，正常。
- **测试 B（2h37m 纯插电锁屏长息屏）**：`20:59:08` 熄屏进 `Doze`、`23:36:03` 亮屏，`FB0: Doze --> Wake` 用时 290 ms，0 次睡眠，正常。
- **通宵插电合盖（在 `-noDC9` 生效下）**：依然复现黑屏锁死，正式排除 DC9 断电恢复路径为本次根因（归入「情况 B」）。

### 2. 第一案发现场证据链（`2026-12-27 01:33:18`）

1. `01:31:20`：`FB0: Doze --> Sleep` 正常完成，进入合盖 S0ix 深睡。
2. `01:33:18`：合盖状态下，USB 外设（`GM3323D` 经 `XHCI`）触发 `XDCI/HID Activity` 满血唤醒 `Wake from Deep Idle [CDNVA]`。`PMRD` 移除 `FB0` `power clamp`（认为进入 `ps = 2`），但因处于合盖态，`FB0` 未执行 `Sleep --> Wake`，内部仍留在 `sleep state`（`01:33:18.248` 已报 `FB0: setAttributeForConnection called when FB is in a sleep state - attribute: 'bklt'`）。
3. `01:33:38` -- `01:34:24`：20 秒后 `kernel_task` 触发 `DW forceIdle` 请求 `setPowerState(2 -> 1)`，回调永远不返回，`01:34:24.530` 首次超时 **45.774 秒**。
4. `01:35` -- `08:30`：随后 7 小时内每一次通宵 RTC DarkWake 及唤醒的 `AppleIntelFramebuffer::setPowerState` 全部超时 45.4--46.1 秒。
5. `08:30:20` -- `08:32:10`：开盖唤醒 `setPowerState(0 -> 2)` 超时 **45.447 秒**，`FB0` 拒绝 `'bklt'` / `'prob'` / `'wsrv'` 请求，`WindowServer` 主线程死锁在 `IOGraphicsFamily`，连续两次触发 `userspace_watchdog_timeout`。

### 3. 归档现场证据

已备份至黑苹果本地：`~/projects/hactonish/.tmp/sleep-logs/20261227-hang/`（含两份 `.spin`、两份 `.ips`、`kernel-0133-trigger.log`、`kernel-0830-hang.log`、`pmset-overnight.log`）。

### 4. 下一阶段双轨推进方案

1. **止血测试（U 盘 `OC_TEST`）**：已撤回无效的 `-noDC9`，并新增 `-s0ixacnortc` 开启 `S0ixStandby` 的 AC RTC 唤醒拦截（重启后核对 `ioreg -r -c S0ixStandby` 中 `AC RTC wake block` 变为 `armed`）。通宵合盖前先拔掉外接 USB 接收器 `GM3323D` 做对照验证；如确认有效，后续再补 ACPI `XHCI` 唤醒屏蔽 SSDT。
2. **治本分析（`WhateverXe` 上游）**：对照 `b00t0x/WhateverXe` 的 `#383` / `#315` / `#141` 及本地 `~/projects/WhateverXe`（分支 `test/s0ix-combined`，commit `f30ed53` + `7bca316`）中 `kern_display13_framebuffer_power.inc` 的 `wrapDisplay13SetPowerState`，定位为何合盖 FullWake 时 `FB0` 未做 `Sleep --> Wake` 却让 `setPowerState` 永久超时。

---

## 六、2026-12-27 `-s0ixacnortc` 止血复测通过

- **测试条件**：`2026-12-27 08:56:16` -- `13:38:20` 插电合盖连续深睡 **4 小时 42 分钟（16924 秒）**；应急 U 盘 `OC_TEST` 已撤回 `-noDC9` 并新增 `-s0ixacnortc`，已拔除 `GM3323D` 无线接收器与 U 盘。
- **硬件拦截确认**：`S0ixStandby` 核验 `AC RTC wake block = armed (PM1_EN at I/O 0x1802, RTC_EN now clear)`，原本预约的 3 次 RTC 唤醒（`09:01` / `10:57` / `12:51`）全部被拦截。
- **验收指标**：`Sleep Count: 1 / Dark Wake Count: 0 / User Wake Count: 1`、`SleepType = 7`、`PC10 = 99%`、`CC7 = 99%`、`WakeTime = 0.727 sec`、`FB0: Sleep --> Wake` 至 `Complete modeset` 仅用 435 ms，全程零 `setPowerState timed out`，零新增崩溃或卡死诊断报告。
- **落盘状态**：已将 `-s0ixacnortc` 同步至仓库 `EFI/OC/config.plist`（待黑苹果侧同步至本机内置 `disk0s5`）。

---

## 七、2026-12-27 `SSDT-GPRW`（屏蔽 GPE `0x6D` USB 唤醒）实测阶段

- **目标**：解决「合盖睡眠前必须拔掉所有 USB 设备」的痛点，禁止 `XHCI@140000`、`XDCI@140001`、`TXHC@d0000`（均共用 GPE `0x6D` / `109`）在合盖深睡期间误唤醒机器，同时保留自带键盘、触控板、开盖与电源键唤醒。
- **原厂 DSDT 核对**：通过 `OC_TEST` 临时 OpenCore 1.0.8 DEBUG + `SysReport` 导出完整 `DSDT.aml`（636,450 字节，已备份至 `.tmp/sysreport-acpi/DSDT.aml`）。核验确认 `Method (GPRW, 2, NotSerialized)`（`4750525702`）在 DSDT 中仅出现 1 次（偏移 `0x2255e`），`XPRW` 全表 0 冲突，`GPRW(0x6D)` 在 DSDT 被调用 6 次、在 `SSDT-6` 被调用 4 次。
- **当前 `OC_TEST` 基线（已恢复 RELEASE）**：
  - OpenCore 1.0.8 RELEASE（`SysReport = false`），`boot-args` 保持含 `-s0ixacnortc`（`AC RTC wake block = armed`、`EC wake = armed`）。
  - 已注入官方 Dortania `SSDT-GPRW.aml`（101 字节，仅在 `_OSI("Darwin")` 下将 `0x6D` 返回 `{ 0x6D, 0 }`，不影响 Windows）并启用 `ACPI -> Patch`：`Method(GPRW,2,N)` -> `XPRW`（`Find: R1BSVwI=`、`Replace: WFBSVwI=`、`Count: 1`、`TableSignature: DSDT`）。
  - 仓库 `EFI/` 与本机内置 `disk0s5` 保持未动，待本轮实测通过后再同步。
- **本机 SSH 就绪状态**：`ssh <user>@<mac-ip>`（或 `ssh <user>@<mac-hostname>.local`），22 端口已监听。
- **本轮实测与 Windows SSH 验收命令**：
  1. 保持 `GM3323D` 无线鼠标接收器及其他 USB 设备全部插着，插电合盖 2--3 分钟；合盖 1 分钟后刻意晃动/点击外接鼠标确认不会误唤醒；满 2--3 分钟后开盖敲自带键盘唤醒。
  2. 唤醒后在 Windows SSH 执行以下两行核对结果：
     ```bash
     pmset -g log | grep -vE 'Assertions|Summary-' | tail -n 50
     ioreg -r -c S0ixStandby -l | grep -iE 'Last C-state|Sleep count|EC wakes|AC RTC|Recent log'
     ```
  3. 若复现黑屏/卡死，先勿长按电源键，直接按第二节第 4 步从 Windows SSH 抢救日志。
- **实测验收通过（2026-12-27 14:51:11 -- 14:56:55，344 秒）**：插着 `GM3323D` 无线鼠标接收器与 `DataTraveler 2.0` U 盘插电合盖，期间晃动鼠标未触发误唤醒；`S0ixStandby` 确认 `Wake GPEs armed during halt = GPE 0x69`（`GPE 0x6D` 已撤防）、`Sleep Count: 1 / Dark Wake Count: 0 / User Wake Count: 1`、`PC10 = 99%`、显示引擎完整进出 DC9、`WakeTime = 0.611 sec`（`EC wakes = 1`）、`AC RTC wake blocks = 1`，0 超时、0 崩溃。已将 `SSDT-GPRW.aml` 与 `config.plist` 同步至仓库 `EFI/`。

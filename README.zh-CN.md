# ATS-Mini V4 上的 PCSK-225（225 kHz）原子钟授时接收机

[🇵🇱 Polski](README.md) | [🇬🇧 English](README.en.md) | **🇨🇳 简体中文**

[![CI](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml/badge.svg)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/actions/workflows/ci.yml)
[![Web Flasher](https://img.shields.io/badge/Web%20Flasher-%E4%B8%80%E9%94%AE%E7%83%A7%E5%BD%95-2563eb?logo=espressif&logoColor=white)](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=zh)
[![Latest Release](https://img.shields.io/github/v/release/cino893/odbiornik-czasu-polskiego-225khz-ats-mini?label=%E6%9C%80%E6%96%B0%E7%89%88%E6%9C%AC&color=16a34a)](https://github.com/cino893/odbiornik-czasu-polskiego-225khz-ats-mini/releases/latest)

开源（MIT）、低成本的波兰官方标准时间接收机：接收 **PCSK-225**（波兰 225 kHz 官方原子钟相位调制授时信号，Solec Kujawski 发射台，e-Czas Radio 服务）以及**波兰广播电台第一套节目（Jedynka）**，运行在口袋收音机 **ATS-Mini V4（`ESP32-S3` + `SI4732-A10`）** 上。只需 **1 个 `1 kΩ` 电阻** 和一根简单的磁棒天线——甚至可以直接使用 DCF77 电波钟里的磁棒线圈。

**目录：** [状态](#状态) · [快速开始](#快速开始) · [5 步上手](#组装后-5-步上手) · [225 kHz 天线](#225-khz-天线) · [USB 模式](#3-种-usb-模式免驱) · [文档](#更多信息与文档)

## 状态

> [!IMPORTANT]
> **✅ 已在实体 ATS-Mini V4 上验证（2026-12-16）：** 屏幕显示绿色 `SYNCHR.`（已同步）、LCD 上显示精确的官方时间，并且仅通过 USB 数据线即可提供 **NTP Stratum 1 服务器 `192.168.7.1`**——Windows 10/11 免驱即用（已在 Windows 11 ARM64 上验证，`w32tm` 延迟约 2 ms）。

![实体 ATS-Mini V4 上已同步的 PCSK-225 原子钟：SYNCHR. 21:26:51，2026-12-16 星期三 CET，CNR +14.7 dB，使用 DCF77 电波钟的磁棒天线](doc/images/20261216_212651.jpg)

| 电路板背面（焊接前） | ⭐ 方案 B：仅 1 个 `1 kΩ` 电阻（`SI4732` 第 1 脚 `LOUT` → `IO11`） |
| :---: | :---: |
| ![焊接前的 ATS-Mini V4 电路板背面](doc/images/ats_mini_v4_pcb_back.jpg) | ![已焊接 1 kΩ 电阻的 ATS-Mini V4 电路板](doc/images/ats_mini_v4_1k_mod_pcb.jpg) |

## 快速开始

- ⚡ **[Web Flasher——在浏览器中一键烧录固件](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=zh)**（Chrome / Edge，默认已选中 ATS-Mini V4；页面右上角可切换为 `中文`，也支持波兰语和英语）
- 🖥️ **[在线 LCD 屏幕模拟器](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/simulator.html?lang=zh)**——无需硬件即可体验菜单
- 🌐 **LCD 屏幕与内置网页面板 `http://192.168.7.1/` 支持波兰语、英语和中文（`Polski / English / 中文`）** —— 在 `MENU PROJEKTU → Język` 中选择 `中文`（单击 → 旋转 → 单击，保存在 NVS），或通过 USB 命令 `LANG ZH` 切换；默认波兰语。

### 组装后 5 步上手

1. **烧录固件 + SSB 补丁：** 在 [Web Flasher](https://cino893.github.io/odbiornik-czasu-polskiego-225khz-ats-mini/?lang=zh) 中完成（`patch_full.h` 需自行下载——没有它只能收听 Jedynka AM 广播）。
2. **焊接 `1 kΩ` 电阻——⭐ 推荐方案 B：** `SI4732-A10` 第 1 脚（`LOUT`）→ `ESP32-S3` 第 19 脚（`IO11`）。[高清接线图与说明（波兰语）](doc/ATS_MINI.md#3-krok-2--modyfikacja-audio--adc-pin-19--io11--adc2_ch0)。
3. **天线：** 将 225 kHz 磁棒天线拧到 SMA 接口上，让磁棒**侧面朝向（垂直于）Solec Kujawski 方向**，并远离笔记本电脑和开关电源。
4. **保持 `内置扬声器：关闭`**（`Głośnik wewnętrzny: WYŁ`，默认设置——扬声器功放会严重干扰 225 kHz 接收），然后运行 **`Menu Projektu → Auto-strojenie ant.`**（天线自动调谐）。稍等片刻，屏幕将显示绿色 **`SYNCHR.`**。
5. **USB 连接 Windows：** 收音机会成为一块网卡 **`192.168.7.1`**（NTP Stratum 1）。双击 [`tools/windows-ntp-usb.cmd`](tools/windows-ntp-usb.cmd) 即可设置 Windows 时钟，或在 `timedate.cpl` →「Internet 时间」中填入 `192.168.7.1`。

### 225 kHz 天线

<details>
<summary><b>📡 如何进一步增强 225 kHz 天线接收效果？</b></summary>

1. **更长、更粗的磁棒** —— 例如用 `Ø 10 × 140–200 mm` 的磁棒代替 DCF77 电波钟里的短磁棒。更大的有效截获面积能让 225 kHz 长波信号明显增强。
2. **优质铜线** —— 使用 `0.2–0.3 mm` 漆包线或高频利兹线（Litz 线）绕制，并用较短的铜导线连接 SMA 插头。绕组电阻越小，谐振回路的品质因数 $Q$ 越高，接收越强。
3. **远离干扰源** —— 笔记本电脑、USB 线、显示器、开关电源。最好使用电池供电，或使用短的屏蔽线。
4. **侧面朝向（垂直于）Solec Kujawski 方向** —— 此时磁棒拾取的发射台磁场最强。
5. **通常无需外加电容** —— 实测表明：当 `Auto-strojenie ant.`（天线自动调谐）落在 `ANTCAP` 刻度中部（DCF77 线圈约为 `2900/6143`）时，回路已经谐振，无需再外接电容。

</details>

### 3 种 USB 模式（免驱）

`Monitor`（监视器：供 Web Monitor 与 SSB 补丁使用的 COM 口）· **`Zegar NTP`**（NTP 时钟：网卡 `192.168.7.1`，烧录补丁后自动启用）· `Własny`（自定义：可选组合 NTP / USB 麦克风 / NMEA——默认关闭）。

## 更多信息与文档

- 📘 **[ATS-Mini V4 完整指南](doc/ATS_MINI.md)**（波兰语）——高清接线图、方案 B 与备选方案 A、菜单、全部 CLI 命令、`xx:57` 授时窗口、`Własny` 模式。
- 🛠️ **[固件：架构、编译、测试](ESP32/firmware/README.md)**（波兰语）
- 📚 **[文档索引与 PCSK-225 规范（IEEE Access 2026）](doc/README.md)**
- 🧪 **理论方案——尚未在实物上测试：** 作者自行设计的双板 DIY 方案 **Seeed Studio XIAO ESP32-S3 Rev 2.2**（`HEAD` + `MAIN`，KiCad 10 / JLCPCB PCBA，1PPS + NMEA）。仓库中已包含原理图、PCB、Gerber 与代码，并已通过 CI/DRC，但**尚未在实体电路板上测试**：[`doc/START.md`](doc/START.md) · [`ESP32/hardware/README.md`](ESP32/hardware/README.md)。
- ⚖️ **MIT** 许可证——[`LICENSE`](LICENSE)。

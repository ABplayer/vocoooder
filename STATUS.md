# 开发进度 · beta2.9.0

[首页](README.md) · [版本记录](CHANGELOG.md) · [第三方许可](THIRD_PARTY.md)

音色以 [beta2.8.1 清晰档](sampler/CLARITY.md)为基准。目标硬件为思澈 SF32LB52-DevKit-Nano R16N16 与 A1-SMD，当前优先实板验证。

| 模块 | 已完成 | 下一项验证 |
| --- | --- | --- |
| [Windows x64](desktop/BUILD.md) | Studio、波形选区、WAV/VCS、清晰档、三轨录音与报告，Wine 和虚拟声卡回归 | 真实声卡、长时间录制和快弹 |
| [Mac 通用包](macos/README.md) | AppKit 与 PortAudio 适配，自动切片、读取工程、实时处理和录音，主机音频测试 | 两种 Mac 的启动、授权和实机采集，补齐手工编辑 |
| [浏览器](web/README.md) | 离线试听、修边、导出 VCB1，已做 Chromium 回归 | 与实验工作台互操作。没有 A1 直写协议 |
| [Nano A1](hardware/sifli/A1.md) | 18 音区、按需读取 PCM16、DMA 与串口自检，已交叉编译和主机对比 | 烧录、冷启动、最坏耗时和往返延迟 |
| [A1-SMD](hardware/analog-a1-smd/README.md) | KiCad 原理图、PCB、物料与贴片坐标通过数字检查 | 审核 DFM、打样，测偏置、增益、底噪、削波和频响 |

## 下一台样机

1. **裸板。** 确认板型并备份 NOR。核对上电状态和第 17 次触发回到首片。先验证输出再接吉他。
2. **台架。** 用同一条干声比较桌面与板端的低音、换弦、闷音、延音和推弦。连续运行 10 分钟，检查 DMA 计数与超时，再用双轨回录量实际延迟。
3. **装壳。** 按[布局草图](hardware/enclosure.md)复测插座和 USB-C 间隙。上盖前后对比底噪与干扰。
4. **音色管理。** 将来再设计 USB 试听、板载多音色切换和写入失败恢复。当前板载音色需重新生成并随配套镜像烧写。无显示屏、无蓝牙、无旁通。

四音区对照保留 [Nano A0](hardware/sifli/README.md) 和 [Daisy Seed3](hardware/seed3.md)。[旧算法工作台](desktop/BUILD.md#实验工作台) 和 [Python 原型](prototype/README.md) 用于对照，不能与 A1 固件互刷。

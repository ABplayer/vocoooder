# 硬件搭建

[首页](../README.md) · [电路图](../docs/A1-SMD.pdf) · [装壳构想](enclosure.md) · [固件与自检](sifli/A1.md)

## 先搭一台 A1

使用 **SF32LB52-DevKit-Nano R16N16 V1.0.0**。核心板的 ADC 和差分 DAC 负责转换，模拟板负责阻抗匹配、限幅和音量。无需额外数字音频模块、蓝牙或显示屏。

```text
吉他 TS → J2 → 高阻缓冲 / 输入微调 → MIC_ADC → Nano 采样播放器
音箱 TS ← J3 ← 音量 / 输出缓冲 ← 差分接收 ← DACP、DACN
```

| 要做的事 | 文件与限制 |
| --- | --- |
| 嘉立创贴片 | [A1-SMD](analog-a1-smd/README.md)，64 × 42 mm，顶面贴片，J1–J5 留孔 |
| 自己焊接 | [A1 直插](analog-a1/README.md)，100 × 69 mm，另用一套 BOM、Gerber 和孔位 |
| 在 Nano 运行清晰档 | [A1 固件](sifli/A1.md)，18 音区。先备份，再进行裸板自检 |
| 复现四音区对照 | [Nano A0](sifli/README.md) 或 [Daisy Seed3](seed3.md)。分区和固件不能混用 |

1. 先用 USB 单独启动 Nano 并核对诊断结果。烧写 A1 会覆盖原文件系统。公开桌面包不含预编译固件。
2. 断电后连接音频板。模拟板 J1.5 接 **Nano J1.16 VBUS**，Nano J1.5 留空。DACN 和音量电位器 VM 都不能接地。禁止接 9 V。
3. 先用仪表确认电源与中点电压，再接低音量的音箱输入或声卡线路输入。输出不能直推喇叭或耳机。检查触顶计数和底噪。
4. 验证单音、连拨、闷音和延音，再测往返延迟。通过后才按实物定位机壳。当前无硬件旁通。

[KiCad 原理图](analog-a1-smd/Vocoooder-A1-SMD.kicad_sch) · [PCB](analog-a1-smd/Vocoooder-A1-SMD.kicad_pcb) · [物料表](analog-a1-smd/BOM.csv) · [导出生产资料](analog-a1-smd/export.py)

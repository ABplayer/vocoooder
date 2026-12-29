# Vocoooder beta2.8.1

用吉他演奏采样音节。每次有效拨弦切到下一个音节，推弦和滑音改变当前音高，停弦后声音淡出。效果输出只播放采样，吉他干声可在电脑上单独录制和回放。

**硬件移植的声音基准已冻结为 Windows beta2.8.1「清晰」档。** 保留 18 个预制音区、原速辅音和纯效果输出。后续优化存储和读取时，用同一套音色、同一份单音干声对比起音与输出。见[冻结范围与复测方法](sampler/CLARITY.md)。

**Windows 支持直接在波形上框选和试听。** 拖入 WAV，拖动选区后松手试听。按回车加入切片，或点「只取这段」保留单个音节。可以先试听 220 Hz 效果再决定。演奏台保留原版、字头和清晰三档，详见[发音对照](sampler/CLARITY.md)。

**硬件试机采用思澈 SF32LB52-DevKit-Nano R16N16。** [A1 清晰档](hardware/sifli/A1.md)新增独立 NOR 音色区与 [KiCad 直插音频板](hardware/analog-a1/README.md)。已交叉编译和主机回放，实板待测。A0 与 Seed3 保留四音区用于对照。A1 与 A0 的分区不同，刷写前请备份。

[Nano A0 对照](hardware/sifli/README.md) · [Seed3 台架](hardware/README.md) · [开发路线](STATUS.md) · [版本变更](CHANGELOG.md) · [Windows 构建](desktop/BUILD.md) · [第三方许可](THIRD_PARTY.md)

## 先在台架上验证

1. 确认板型。Nano 的固件、接线和下载方式独立于 Seed3。首次只用 USB 数据线供电，暂不接琴和音箱。
2. 按 [Nano A1 指南](hardware/sifli/A1.md)备份和刷写。确认 A1 会重新划分存储空间，旧文件系统和升级区将失效。用 `voco demo` 检查 17 次触发、首片回绕和处理耗时。
3. 断电接入差分转单端输出级与高阻吉他前级。从低电平线路信号开始，录回板端声音与电脑端对照。

## 用自己的 WAV 试弹

Windows 主线支持本地导入。先读或唱 3 个清晰分开的字，每字约 350 毫秒，间隔约 150 毫秒。拖入 WAV 自动分字，点编号试听，满意后点「应用到演奏」。可选保存工程。再连接声卡并打开「纯效果」。详见[录音规格、波形编辑与试弹步骤](sampler/WAV.md)。

## 选择入口

| 你想做什么 | 入口 | 音色来源 |
| --- | --- | --- |
| 接声卡试弹，调整咬字、延音和快弹响应 | [Windows 单音采样器](sampler/README.md#电脑试弹) | 内置 16 片或本地 WAV / VCS 工程 1–16 片，4 或 18 个音区 |
| 验证低成本无屏原型 | [Nano A1](hardware/sifli/A1.md) · [手焊模拟板](hardware/analog-a1/README.md) | 16 片、18 音区，独立音色分区，板载 ADC、DAC，实板待测 |
| 复测备用核心板 | [Seed3 台架验证](hardware/README.md) | 共用播放器，使用编译时写入的 16 片，实板待测 |
| 导入 WAV、拖动边界和试听切片 | [浏览器编辑器](web/README.md) | 在本地导出 VCB1 包 |
| 试用 VCB1、24 频带声码器或 TD-PSOLA | [Windows 实验工作台](desktop/BUILD.md#实验工作台) | 支持运行时导入 1–64 片 |
| 做离线渲染和自动切片实验 | [Python 原型工具](prototype/README.md) | WAV 或切片目录 |

## 从合成测试音色开始

在 Linux 上准备 Python 3.12、C++17 编译器、GNU Make 4.3+ 和 Rubber Band 动态库 `librubberband.so.2`。在仓库根目录执行以下命令。

```sh
python -m venv .venv
. .venv/bin/activate
CC=gcc CXX=g++ python -m pip install -r requirements.txt
make sampler-test
make desktop-test
```

首次运行会在本地生成测试音色。离线生成使用 Rubber Band 与 WORLD，编译完成后运行程序无需安装 Python。如需更新编译时的内置音色，请按[音色准备说明](sampler/README.md#使用自己的音色)重新生成并编译。Windows 使用 `sampler/build/desktop-bank.cpp`，Nano 和 Seed3 使用 `sampler/build/bank.cpp`。两份文件各自复用。主线暂不直接加载网页导出的 `.vcb`，也不支持通过 USB 单独更换板载音色。

装好 [Windows 交叉编译工具](desktop/BUILD.md)后，按说明运行 `make windows` 并指定 POSIX 编译器。打开 `sampler/build/Vocoooder-beta2.8.1.exe`，选择同一声卡的输入和输出，关闭 Direct Monitor，调低耳机音量后点击「纯效果」。

## 发声路径

```mermaid
flowchart LR
  A[吉他输入] --> B[门限与拨弦检测]
  B --> C[先播放采样字头]
  B --> D[MPM 音高跟踪]
  C --> E[淡入变调元音]
  D --> E
  E --> F[延音循环与停弦释放]
  F --> G[纯效果输出]
```

主线以 48 kHz 播放，每 5 ms 更新一次检测。5 ms 是分析步长，听到声音还需要经过输入缓冲、拨弦检测、字头启动及输出缓冲。混弦可能暂时沿用上一个音高，建议先用单音测试。

## 许可

原创代码与文档使用 [GPL-2.0-only](LICENSE)。随源码保留 Bellows 的 [MIT 声明](sampler/third_party/bellows/LICENSE)和[改动记录](sampler/third_party/bellows/README.md)。Windows 的 WAV 导入使用 [WORLD](sampler/third_party/world/LICENSE.txt) 和 [miniaudio](desktop/miniaudio-license.txt)。请使用有权处理的音频。录音、音色工程和生成的音色库保留在本机。Nano 与 Seed3 的 SDK 依赖另有[固件分发限制](THIRD_PARTY.md#构建与分发边界)。

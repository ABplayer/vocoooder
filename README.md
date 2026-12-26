# Vocoooder beta2.7.0

用吉他演奏采样音节。每次有效拨弦切到下一个音节，推弦和滑音改变当前音高，停弦后声音淡出。效果输出只播放采样，吉他干声可在电脑上单独录制和回放。

**当前阶段是 Daisy Seed3 硬件验证。** Windows 的 `beta2.7.0` 作为声音和演奏响应的对照版本。第一版踏板采用 Seed3 核心板与自制底板，无屏，单音输入，纯效果输出。固件已通过交叉编译，实板引导、音频和延迟待测。

[硬件台架与接线](hardware/README.md) · [开发路线](STATUS.md) · [版本变更](CHANGELOG.md) · [主线采样器](sampler/README.md) · [Windows 构建](desktop/BUILD.md) · [第三方许可](THIRD_PARTY.md)

## 先在台架上验证

1. 用同一份内置音色构建 Windows 和 Seed3 程序，保留电脑端的三轨录音作对照。公开源码默认生成合成测试音色。
2. 按[硬件清单和接线步骤](hardware/README.md)准备核心板、音频接口和测试线。先用低电平线路信号检查音频通路和 16 片回绕。
3. 确认线路测试通过后，接入高阻吉他前级和输出级，测量削波余量、噪声及延迟，再确定踏板电路。

## 用自己的 WAV 试弹

Windows 主线支持本地导入。先读或唱 3 个清晰分开的字，每字约 350 毫秒，间隔约 150 毫秒。点「导入 WAV」，逐片试听，保存工程，点击「应用到演奏」。再连接声卡并打开「纯效果」。详见[录音规格、波形编辑与试弹步骤](sampler/WAV.md)。

## 选择入口

| 你想做什么 | 入口 | 音色来源 |
| --- | --- | --- |
| 接声卡试弹，调整咬字、延音和快弹响应 | [Windows 单音采样器](sampler/README.md#电脑试弹) | 内置 16 片或本地 WAV / VCS 工程 1–16 片，四个音区 |
| 搭建无屏踏板的测试台 | [Seed3 台架验证](hardware/README.md) | 共用播放器，使用编译时写入的 16 片，实板待测 |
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
```

首次运行会在本地生成测试音色。离线生成使用 Rubber Band 与 WORLD，编译完成后运行程序无需安装 Python。如需更新编译时的内置音色，请按[音色准备说明](sampler/README.md#使用自己的音色)重新生成并编译。已有 `sampler/build/bank.cpp` 时会复用它。主线暂不直接加载网页导出的 `.vcb`，也不支持通过 USB 单独更换板载音色。

装好 [Windows 交叉编译工具](desktop/BUILD.md)后，按说明运行 `make windows` 并指定 POSIX 编译器。打开 `sampler/build/Vocoooder-beta2.7.0.exe`，选择同一声卡的输入和输出，关闭 Direct Monitor，调低耳机音量后点击「纯效果」。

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

原创代码与文档使用 [GPL-2.0-only](LICENSE)。随源码保留 Bellows 的 [MIT 声明](sampler/third_party/bellows/LICENSE)和[改动记录](sampler/third_party/bellows/README.md)。Windows 的 WAV 导入使用 [WORLD](sampler/third_party/world/LICENSE.txt) 和 [miniaudio](desktop/miniaudio-license.txt)。请使用有权处理的音频。录音、音色工程和生成的音色库保留在本机。Seed3 依赖还有独立的[固件分发限制](THIRD_PARTY.md#构建与分发边界)。

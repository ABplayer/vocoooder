# Vocoooder v2.6.0

用吉他演奏采样音节。每次有效拨弦切到下一个音节，推弦和滑音改变当前音高，停弦后声音淡出。效果输出只播放采样，吉他干声可在电脑上单独录制和回放。

**当前主线是 Windows 与 Daisy Seed3 共用的单音采样器。** 已完成离线验证和交叉编译，下一步是实测声卡往返延迟与 Seed3 板上音频。公开仓库只提供源码和合成测试信号的生成脚本。

[开发路线](STATUS.md) · [版本变更](CHANGELOG.md) · [主线采样器](sampler/README.md) · [Windows 构建](desktop/BUILD.md) · [第三方许可](THIRD_PARTY.md)

## 选择入口

| 你想做什么 | 入口 | 音色来源 |
| --- | --- | --- |
| 接声卡试弹，调整咬字、延音和快弹响应 | [Windows 单音采样器](sampler/README.md#电脑试弹) | 构建时写入 16 片，四个音区 |
| 用无屏踏板脱离电脑演奏 | [Seed3 台架验证](sampler/README.md#板上试验) | 与 Windows 采样器共用预制音色和播放代码，实板待测 |
| 导入 WAV、拖动边界和试听切片 | [浏览器编辑器](web/README.md) | 在本地导出 VCB1 包 |
| 试用 VCB1、24 频带声码器或 TD-PSOLA | [Windows 实验工作台](desktop/BUILD.md#实验工作台) | 支持运行时导入 1–64 片 |
| 做离线渲染和自动切片实验 | [Python 原型工具](prototype/README.md) | WAV 或切片目录 |

## 从合成测试音色开始

在 Linux 上准备 Python 3.12、C++17 编译器、GNU Make 4.3+ 和 Rubber Band 动态库 `librubberband.so.2`。在仓库根目录执行以下命令。

```sh
python -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
make sampler-test
```

首次运行会在本地生成测试音色。已有 `sampler/build/bank.cpp` 时会复用它。使用自己的音节前，请阅读[音色准备说明](sampler/README.md#使用自己的音色)。主线暂不直接加载网页导出的 `.vcb`，也不支持通过 USB 单独更换板载音色。

装好 [Windows 交叉编译工具](desktop/BUILD.md)后，执行 `make windows`。打开 `sampler/build/Vocoooder-2.6.0.exe`，选择同一声卡的输入和输出，关闭 Direct Monitor，调低耳机音量后点击「纯效果」。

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

原创代码与文档使用 [GPL-2.0-only](LICENSE)。随源码保留 Bellows 的 [MIT 声明](sampler/third_party/bellows/LICENSE)和[改动记录](sampler/third_party/bellows/README.md)。使用自备音频前请确认授权。Seed3 依赖还有独立的[固件分发限制](THIRD_PARTY.md#构建与分发边界)。

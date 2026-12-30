# Vocoooder

用吉他弹奏人声采样。每次拨弦触发下一个音节，推弦改变音高，长音保持元音，闷弦收声。适合单音旋律，监听只输出采样声。

**[下载 Windows / macOS](https://github.com/ABplayer/vocoooder/releases/tag/beta2.9.0)** · [WAV 录制与切片](sampler/WAV.md) · [搭建音频板](hardware/README.md) · [开发进度](STATUS.md)

| 演奏与三轨录音 | WAV 选区与切片 |
| --- | --- |
| [![Windows 演奏台](docs/img/desk.png)](docs/img/desk.png) | [![Windows 切片台](docs/img/sliced.png)](docs/img/sliced.png) |

## 先弹三个字

1. 录一条清唱的「啦、咿、呜」，每字约 350 毫秒，字间停 150 毫秒。导入 WAV，程序按停顿分成三片。
2. 吉他接声卡 Hi-Z 输入，戴耳机并关闭声卡直通。连接声卡，确认 DRY 有电平，再开启纯效果监听。
3. 连拨四次，依次听到「啦、咿、呜、啦」。点「回到首字」重新开始。录音会保留干声、效果声、实际监听输出和测量报告。

公开版内置合成测试音色。图中为 [Windows 版](desktop/BUILD.md)，支持手动修边与 VCS 工程。[macOS 预览版](macos/README.md) 可自动分字、读取 VCS 和录音。[网页切片器](web/README.md) 面向实验工作台。

## 声音怎么生成

[播放器](sampler/player.h) 每 240 帧更新一次音高和触发状态。清晰档保留原速字头，再从 18 个音区中选择元音并循环延音。下面是最小调用方式，完整的 [C++ 例子](examples/README.md) 可离线渲染一条干声。

```cpp
std::vector<float> pcm(fixed::frames);
fixed::Player player;
player.init(pcm.data());
player.requestedStyle = 2;        // 清晰档
player.process(dry, wet, frames); // 每块调用，48 kHz 单声道 float
```

| 开源模块 | 在项目中的作用 |
| --- | --- |
| [Bellows Embedded](sampler/third_party/bellows/README.md) | MPM 估计吉他基频，采样播放器插值、变调与循环 |
| [WORLD](sampler/render.cpp) / [Rubber Band](sampler/prepare.py) | 前者处理导入的人声，后者在构建时准备内置音色 |
| [miniaudio](desktop/audio.h) / [PortAudio](macos/main.mm) | WAV 解码与 Windows 声卡 I/O，以及 Mac 的 Core Audio 输入输出 |

项目代码采用 [GPL-2.0-only](LICENSE)。[第三方许可](THIRD_PARTY.md) · [版本记录](CHANGELOG.md)

## 做成无屏效果器

[思澈 Nano R16N16](hardware/sifli/A1.md) 处理音频，A1-SMD 提供高阻输入、差分输出和音量控制。双层板 64 × 42 mm，顶面 32 个贴片位号。只从 Nano USB 取电，**勿接 9 V**。电路与布局已做设计检查，实板音质、时延和装配仍待验证。

| [原理图 · PDF](docs/A1-SMD.pdf) | [PCB · KiCad 与贴片清单](hardware/analog-a1-smd/README.md) |
| --- | --- |
| [![A1-SMD 原理图](docs/img/circuit.png)](docs/A1-SMD.pdf) | [![A1-SMD 三维预览](docs/img/pcb.png)](docs/img/pcb.png) |

**上壳构想**　音量旋钮居中，侧面接吉他与音箱，后沿留 USB-C。下图为概念渲染，开孔与指示灯位置须按实物复核。[内部布局与装配顺序](hardware/enclosure.md)

<img src="docs/img/enclosure.jpg" alt="A1 单旋钮无屏效果器概念渲染" width="580">

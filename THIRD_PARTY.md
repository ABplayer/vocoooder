# 第三方组件与许可

项目原创代码和文档使用 GPL-2.0-only。第三方组件按各自许可使用。分发可执行文件时请同时履行 GPL 第 3 条的对应源码提供义务，并核对实际打包的依赖和运行库。

- Windows 和 macOS 构建下载 [miniaudio 0.11.22](https://github.com/mackron/miniaudio/tree/0.11.22) 并验证 SHA-256，选择其 MIT No Attribution 选项。见 [原许可文本](desktop/miniaudio-license.txt)。
- Python 工具通过 pip 安装 [NumPy](https://github.com/numpy/numpy)、[SciPy](https://github.com/scipy/scipy)（BSD-3-Clause）和 [miniaudio Python 绑定](https://github.com/irmen/pyminiaudio)（MIT）。浏览器自动化测试使用 [Playwright](https://github.com/microsoft/playwright)（Apache-2.0）。这些依赖不随本仓库代码分发。
- [GuitarVocoder](https://github.com/duncanwold/GuitarVocoder/tree/3343aaf8f1654b0a8b223a3fee442be6f7b8bc34)（Duncan Wold / Yacht Pockets，MIT）提供清辅音处理的设计参考。本项目自行实现采样字头分析，没有引入该项目的代码、音频或 JUCE 依赖。
- [GuitarPedal](https://github.com/ABplayer/GuitarPedal) 提供了浏览器配置和离线切换的设计参考。[Daisy](https://docs.daisy.audio/hardware/) 是硬件选型参考。本仓库未复制这些项目的固件或 PCB 文件。
- 演示信号由本项目脚本生成。外部音频及其生成的音色包须另行取得授权，本项目许可不授予第三方音频的使用权。

## 单音采样器的第三方代码

| 组件 | 用途和许可 | 仓库收录范围 |
| --- | --- | --- |
| [Bellows Embedded](https://github.com/virgilvox/bellows-embedded/tree/7045243a710e9df8175991737f193a9dfd2d7243) | MPM 音高检测与采样播放。MIT，Copyright (c) 2026 Moheeb Zara | 收录 5 个 C++ 头文件，仅修改采样器。见[逐文件说明](sampler/third_party/bellows/README.md)和[完整许可](sampler/third_party/bellows/LICENSE)。 |
| [Rubber Band Library](https://breakfastquay.com/rubberband/license.html) 3.3.0 | GPL-2.0-or-later 或商业许可。预处理脚本通过 ctypes 调用本机的 R3 引擎进行离线变调、变速。 | 库由开发者单独安装。播放器运行时不链接此库。 |
| [WORLD](https://github.com/mmorise/World) 与 [pyworld 0.3.5](https://pypi.org/project/pyworld/0.3.5/) | 采用 CheapTrick 估计频谱包络，D4C 估计非周期成分，用 WORLD 合成延音。WORLD 采用 [BSD-3-Clause](https://github.com/mmorise/World/blob/master/LICENSE.txt)，Copyright (c) 2010 M. Morise。pyworld 采用 [MIT](https://github.com/JeremyCCHsu/Python-Wrapper-for-World-Vocoder/blob/master/LICENSE)，Copyright 2016 pyworld contributors。 | Windows 导入从校验过的 pyworld 0.3.5 源码包编译并链接 WORLD C++ 代码。见[完整许可](sampler/third_party/world/LICENSE.txt)及[构建来源](sampler/world.mk)。pyworld 绑定只用于 Python 离线预处理。板端不链接 WORLD。 |
| [libDaisy](https://github.com/electro-smith/libDaisy/tree/d74d16d43e4b3079725552ea9bbabc0114292ce7) | Seed3 音频回调、初始化及构建支持。[MIT](https://github.com/electro-smith/libDaisy/blob/d74d16d43e4b3079725552ea9bbabc0114292ce7/LICENSE)，Copyright (c) 2019 Electrosmith | SDK、子模块和引导程序由开发者单独获取。 |
| [miniaudio](desktop/miniaudio-license.txt) 0.11.22 | Windows 录音、监听和回放。选用 MIT-0，Copyright 2025 David Reid | 复用工作台的下载与校验步骤，仓库保留所选许可文本。 |

## Mac 与发布包

- [PortAudio](https://www.portaudio.com/) 通过 Core Audio 接收与播放音频。[许可](macos/portaudio-license.txt)为 MIT。采用 v19.7.0 头文件和 [sounddevice 0.5.2](https://pypi.org/project/sounddevice/0.5.2/) 发布的 Universal 2 动态库，分发时保留许可。只提取动态库，不运行 Python 绑定。[下载脚本](macos/deps.py)固定来源与 SHA-256。
- macOS 使用系统 AppKit、QuartzCore 和 Foundation。miniaudio 在该平台只解码 WAV。交叉构建使用 Zig 0.14.1 提供的 LLVM libc++ 运行库，遵循 [Apache-2.0 WITH LLVM-exception](https://llvm.org/LICENSE.txt)。本地临时签名由 apple-codesign 工具完成。
- [上壳构想](docs/img/enclosure.jpg) 为本项目生成的外观示意。原理图、PCB 与渲染图供工程评审，机械与电气性能需在实板复核。

## 构建与分发边界

- 本仓库发布源代码。自备音频、预制 PCM、录音、生成的 `bank.cpp` 与可执行文件均不随代码发布。使用者需确认嵌入音频的授权范围。
- 分发桌面构建时，请保留本项目 GPL-2.0-only、WORLD BSD-3-Clause 和 Bellows MIT 声明，另附所用字体、平台音频库与运行库许可，按实际构建提供对应源码、生成音色及构建所需的脚本与说明。合成测试素材可以由仓库脚本本地生成。
- libDaisy 的 [SDK 子模块](https://github.com/electro-smith/libDaisy/blob/d74d16d43e4b3079725552ea9bbabc0114292ce7/.gitmodules) 有各自的许可。固定版本中，[CMSIS_5](https://github.com/ARM-software/CMSIS_5/blob/2b7495b8535bdcb306dac29b9ded4cfb679d7e5c/LICENSE.txt)、[CMSIS-DSP](https://github.com/ARM-software/CMSIS-DSP/blob/3a04f817a4380c00ff51f9bcdc6c4e4bb7a18b80/LICENSE.txt) 和 [STM32H7 设备支持](https://github.com/STMicroelectronics/cmsis_device_h7/blob/6dac8c24d7b38ab20806d27dd7d8285a6433b8f7/LICENSE.md) 的顶层许可为 Apache-2.0，[STM32H7 HAL](https://github.com/STMicroelectronics/stm32h7xx_hal_driver/blob/404a70d4c19c124636c78801ff7c0dbc87bc4256/LICENSE.md) 为 BSD-3-Clause，[USB Device](https://github.com/STMicroelectronics/stm32_mw_usb_device/blob/7b5e6886d2f11ad15d2b46364e8a96984358f639/LICENSE.md) 使用 ST SLA0044。
- **本仓库不发布合并后的 Seed3 固件。** Apache-2.0 与 GPL-2.0-only 存在[许可兼容性问题](https://www.gnu.org/licenses/license-list.html#apache2)，ST 专用条款也有额外限制。公开分发前须按实际包含、链接的文件和运行库逐项核对，先解决冲突或取得相应授权。仅附上许可文件不能消除这些冲突。

### 思澈 Nano R16N16

- [SiFli-SDK 5b8ac5d](https://github.com/OpenSiFli/SiFli-SDK/tree/5b8ac5d71be828e42d626174420aa57706da2137) 的顶层 [Apache-2.0 许可](https://github.com/OpenSiFli/SiFli-SDK/blob/5b8ac5d71be828e42d626174420aa57706da2137/LICENSE)及各组件的许可分别适用。RT-Thread、HAL、CMSIS、引导及芯片补丁由开发者本地获取。项目使用 SDK 接口，板级初始化参考官方 [AUDPRC 录放例程](https://github.com/OpenSiFli/SiFli-SDK/tree/5b8ac5d71be828e42d626174420aa57706da2137/example/rt_device/audprc)，DMA 回调语义依据 [drv_audprc.c](https://github.com/OpenSiFli/SiFli-SDK/blob/5b8ac5d71be828e42d626174420aa57706da2137/rtos/rtthread/bsp/sifli/drivers/drv_audprc.c)。本仓库不收录厂商 SDK 或示例源码。
- 电脑辅助工具以独立进程调用 [OpenSiFli/sftool 0.2.7](https://github.com/OpenSiFli/sftool/releases/tag/0.2.7)，按 SDK 清单校验厂商 Windows 压缩包。sftool 使用 [Apache-2.0](https://github.com/OpenSiFli/sftool/blob/0.2.7/LICENSE)，请保留相应声明。
- 目前仅供本地开发验证。与 Seed3 相同，项目 GPL-2.0-only 与 Apache-2.0 的许可兼容问题尚未解决，不能将链接了 SDK 的固件直接作为公开发行物。个人音色库、引导程序、工具二进制和组合镜像均不提交，勿将私人试机包上传到公开仓库。

## A1 模拟板

原理图符号和 PCB 封装取自 [KiCad 标准库](https://www.kicad.org/libraries/license/)，按 CC BY-SA 4.0 及其电子设计例外使用。A1 电路与布线是本项目设计。

## 界面素材

- [Inter](https://github.com/rsms/inter) Regular 和 SemiBold 由 Google Fonts 提供，Copyright 2020 The Inter Project Authors。分发字体时保留 [SIL Open Font License 1.1](sampler/art/inter-OFL.txt)。
- [Cormorant Garamond](https://github.com/CatharsisFonts/Cormorant) Medium Italic 由 Google Fonts 提供，Copyright 2015 the Cormorant Project Authors。分发字体时保留 [SIL Open Font License 1.1](sampler/art/cormorantgaramond-OFL.txt)。
- `sampler/art/pavilion.jpg` 是为本项目生成的吉他场景，可随项目按 GPL-2.0-only 使用。Windows 主线通过系统 GDI+ 绘制，网页使用本地资源。两者均无需联网下载图片、字体或视频。

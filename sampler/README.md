# Vocoooder beta2.9.0 · 单音采样器

[项目首页](../README.md) · [开发路线](../STATUS.md) · [硬件台架](../hardware/README.md) · [Windows 构建](../desktop/BUILD.md) · [从旧版迁移](../CHANGELOG.md)

Windows、[macOS](../macos/README.md)、思澈 Nano 和 Daisy Seed3 共用 [player.h](player.h)。播放器按顺序触发当前音色的所有音节，下一次从第一片重新开始。吉他控制触发、门控和音高，延音随琴弦衰减小幅减弱。效果输出只有采样声。Windows 支持[导入 WAV、编辑、试听和保存工程](WAV.md)。内置音色在编译时写入。浏览器导出的 VCB1 包请在[实验工作台](../desktop/BUILD.md#实验工作台)中试用。

## 本地构建与验证

在 Linux 上准备 Python 3.12、C++17、GNU Make 4.3+、[Python 依赖](../requirements.txt)和系统库 `librubberband.so.2`。已验证 Rubber Band 3.3.0 的 R3 引擎。从仓库根目录执行下列命令。

```sh
make sampler-test
make desktop-test
make slice-test
python -m unittest discover -s sampler -p test_vowel.py -v
make windows CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix
```

切片测试检查解码、间距分割、音色工程和循环。Python 测试检查元音选择、音色区分和循环边界。采样器测试检查静音、16 个字头与元音的衔接、板端 64 个、桌面 288 个采样区域的启动、循环和释放。交叉编译需要 MinGW-w64 POSIX、curl、sha256sum、tar、gzip 和 cmp，输出 `sampler/build/Vocoooder-beta2.9.0.exe`。首次编译会下载并校验 miniaudio 和 WORLD 的源代码。

`make sampler-test`、`make nano` 和 `make seed3` 使用 `sampler/build/bank.cpp`。`make desktop-test` 和 `make windows` 单独使用 `sampler/build/desktop-bank.cpp`。缺少该文件时生成合成测试音色，存在时直接复用。修改素材或预处理脚本后请主动重新生成。清理构建目录前请备份原始素材。

如需验证不同分块方式，额外提供 48 kHz 单声道小端 float32 输入，按整组 240 帧处理。

```sh
sampler/build/test < test.f32 > wet.f32 2> sampler/trace.csv
```

`trace.csv` 各列依次为 5 ms 块序号、累计音节、当前目标 Hz、音区索引、最近置信度、静音计数和等待状态。Windows 采样器的 `--sampler-test` 参数从当前目录读取 `test.f32`，生成三轨和报告。旧参数 `--fixed-test` 仍可使用。

## 电脑试弹

以下步骤以 Windows 为例。Mac 预览版见[平台使用说明](../macos/README.md)。只想读核心逻辑可先跑[最小例子](../examples/README.md)。

1. 吉他接声卡 INST / Hi-Z 输入，选择同一声卡的输入、输出和吉他所在通道。关闭 Direct Monitor，先把耳机或音箱音量调低。
2. 连接后确认 DRY 有信号。建议最重拨弦峰值在 −12 到 −6 dBFS 之间。点击「纯效果」开始监听。默认请求 128 帧缓冲，若有爆音，先断开再试 256 或 512 帧。
3. 默认自动门限基准为 −38 dBFS，音量为 −12 dB。「回到首字」让下次有效拨弦从首字开始。开始录音不会自动归零。
4. 在「发音」切换[原版、字头和清晰](CLARITY.md)，从下一次拨弦生效。比较同一字时，每轮先点「回到首字」。
5. 分别录制低音长音、同音重拨、闷音、快速换弦和推弦。停止后查看录音目录中的 `report.html`。三轨电平包络的外层为峰值，内层为 RMS。要观察单周期形状请放大 WAV。

### 读懂 metrics.csv

| 字段 | 含义 |
| --- | --- |
| `algorithm`、`version` | 主线算法名为 `sampler`。版本单独记录，便于跨版本对比 |
| `input_hz`、`slot` | 当前播放目标音高及最近启动元音的音节编号 |
| `pick_count`、`head_count` | 拨弦检测和字头启动的累计次数 |
| `head_wait_ms`、`vowel_wait_ms` | 最近一次检测后到启动字头、元音的等待毫秒数，尚未启动为 −1 |
| `articulation_mode` | 拨弦时选定的发音档，0 原版、1 字头、2 清晰 |
| `zone_midi` | 当前元音的预制根音 MIDI 键号，静音时为 −1 |
| `detail_end_ms` | 辅音补充层相对于字头起点的预计结束毫秒数，无补充时为 0，消音或重拨可提前结束 |
| `carried_count` | 混弦时借用上一音高启动元音的累计次数 |

状态按 5 ms 块末记录，音频变化在下一块生效。比较每次拨弦时应按计数变化取值，避免把持续多行的等待数字重复计入统计。等待时间不含检测前后的设备缓冲。工作台的 `rescue_active` 和 `freeze_active` 在主线中不使用。

## 使用自己的音色

**电脑试弹请直接[导入 WAV](WAV.md)。** 以下仅说明如何替换编译时的内置 16 片音色。

在 `sampler/` 中运行 `python prepare.py 音色目录 --desktop` 制作 Windows 库。板端运行 `python prepare.py 音色目录`。再回到仓库根目录重新构建目标程序。提供有权使用的 16 个单声道 48 kHz PCM16 文件，从 `001.wav` 到 `016.wav`，每段至少 80 ms，包含有效声音。目录中的 `bank.json` 须有 `slices` 数组，依次给出 16 个对象。每项填写正数 `root_hz`，可选 `articulation` 默认为 `natural`，另有 `nasal` 与 `sibilant` 两种字头处理方式。优先用短片，板端预制结果合计不得超过 1,600,000 个采样点。

默认从每片内选择能量充足、相邻周期相似的元音。若自动选中了鼻音、过渡音等不适合延长的部分，可以在对应项中增加 `"vowel_ms": 90`，表示取原片第 90 毫秒附近的声音。该点按离线拉伸比例换算，须位于拉伸后 35–304 毫秒之间，并距离片尾至少 35 毫秒。请避开字头、尾部静音和其他音节。各音区共用这个取样点。

若提供第二个目录参数，脚本将按各项 `source` 的文件名读取原始 48 kHz 整数 PCM 文件提取字头和元音。该文件起点应与对应的编号 WAV 对齐。若文件编号与演奏顺序相反，可加 `--reverse`。脚本在本地生成并覆盖对应的 `sampler/build/desktop-bank.cpp` 或 `sampler/build/bank.cpp`，其中含有可还原的音频数据。请勿提交生成文件，换音色后重新编译。执行清理命令前请备份自己的原始音色。

## Windows 导入音色

[slices.cpp](slices.cpp) 用 miniaudio 解码为 48 kHz，按每 5 毫秒的 RMS 与安静时长切片。在片内用 Bellows MPM 分析 40 毫秒窗口，结合能量、周期相似度和邻近基频一致性选择元音。允许用鼠标指定位置并修正一个八度。[render.cpp](render.cpp) 在应用音色时使用 WORLD CheapTrick、D4C 和 Synthesis，保留原采样的短字头，制作 18 个根音的发音与延音循环。导入音色和内置音色共用播放器和门控。Windows 导入没有使用 Python 预处理的 Rubber Band 字头变调，听感可能有差别。

编辑工程 VCS1 按小端保存。头部为四字节魔数 VCS1、uint32 总帧数和 uint32 片数。每片四个 uint32 依次为起点、终点（不含）、延音中心帧、八度偏移加一。末尾是 48 kHz 单声道 float32。重新加载后按保存的位置重做分析。工程包含原始导入音频转换后的完整波形，请勿公开上传。

## 构建 Seed3 应用

准备 GNU Arm Embedded 14.2、newlib 和 libstdc++ nano。以下命令在仓库旁边放置 SDK，适用于本地台架试验。编译前阅读[第三方声明与固件分发限制](../THIRD_PARTY.md#构建与分发边界)。

```sh
git clone https://github.com/electro-smith/libDaisy.git ../libDaisy
git -C ../libDaisy checkout d74d16d43e4b3079725552ea9bbabc0114292ce7
git -C ../libDaisy submodule update --init --recursive
make -C ../libDaisy -j4
make seed3
```

目标为 `sampler/build/Vocoooder-Seed3-beta2.9.0.bin`，使用 Daisy Bootloader 的 QSPI 布局。SDK 位于其他目录时请传入 `LIBDAISY_DIR` 的绝对路径。电脑端的门限调整和监听设置不会写入板上。

## 板上试验

先核对[首轮台架接线、测试信号与记录表](../hardware/seed3.md)。Windows 的临时音色和 VCS 工程不会随固件自动写入板上。

**这是 QSPI 应用，不能直接用 STM32 内置 DFU 写入 0x08000000。** 首次刷机将覆盖已有程序，先保存已有工程、可恢复的固件和必要数据。确认实物型号为 Daisy Seed3。仅编译和离线验证，尚未实测实板。

1. 先断电接线。按 [Seed3 手册](https://daisy.nyc3.cdn.digitaloceanspaces.com/products/seed3/Daisy_Seed3_datasheet.pdf) 图 1.5 在板外连接 20 脚 AGND 和 40 脚 DGND。复核引脚方向。吉他通过高阻缓冲及配套耦合和偏置电路进 16 脚 Audio In 1。18 脚 Audio Out 1 经输出电路接音箱乐器输入。19 脚输出相同的单声道信号，两个输出不要短接。图 3.4、3.5 是乐器级接法。用声卡线路信号上台架时参考图 3.2、3.3。不可用功放扬声器输出驱动板子，也不要让裸板直接驱动无源音箱或耳机。
2. 用 USB-C 数据线连接。若没有兼容的 Daisy Bootloader，按住 BOOT，按下再松开 RESET，再松开 BOOT，进入 STM32 系统 DFU。使用 [官方 Web Programmer](https://flash.daisy.audio/) 安装官方 Daisy Bootloader（板载 USB，约 2 秒等待版本）。命令行方案为在仓库根目录执行 `make -C sampler program-boot`，使用指定 libDaisy 自带的 v6.4 intdfu-2000ms。已有兼容引导时跳过这一步。
3. 正常复位，**不按住 BOOT 复位**。在 Daisy 引导灯呼吸时按一下 BOOT 延长等待窗口。通过官方网页选本地 `Vocoooder-Seed3-beta2.9.0.bin`，或执行 `make -C sampler program-dfu`。写入起始地址应为 0x90040000。若设备只显示内部 128 KB Flash，请停止并检查当前模式。详见 [官方引导说明](https://docs.daisy.audio/tutorials/_a7_Getting-Started-Daisy-Bootloader/)。
4. 正常重启，初始化后每次采样启动，板载用户 LED 点亮约 40 ms。先以低音量弹 17 次单音，确认第 17 次回到首字。再检查快速闷音、长音循环、滑音是否误换字和静音时有无噪声触发。LED 有响应但无声时先核对 18 脚输出与地，完全无响应时检查引导、输入电平与通道。板上无录音、无软件旁通，接通后始终输出纯效果，固定衰减 12 dB。

## 实现与边界

- 48 kHz。复用已有干扰抑制、自动门限和拨弦检测。Bellows MPM 用 6 kHz、192 点窗口，每 5 ms 分析。拨弦检测通过后再检查一个 5 ms 块。若电平足够，优先播放从同一原音提取的短字头。音高确认后跳过字头已播部分，淡入对应变调音节。元音启动才推进序号，音高等待上限 100 ms。敲击、过短或很弱的音仍有可能只听到字头。
- 混弦导致音高不明确时，若上一个音的周期仍有连续证据且信号足够强，短暂沿用它，之后继续跟音。这可能让真正的换音短暂偏低或偏高。没有周期支持的失锁最多 200 ms，有支持时最多 600 ms。门控优先，消音后释放 10 ms，未强制延长短音。
- 内置音色默认按文件编号升序播放，支持在构建时倒排片段顺序。保留原采样中的辅音与高频细节，仅在原音节范围内拉伸短片，离线对齐元音循环。音头长短随音区和实际播放速率而变。
- 板端、原版与字头使用 MIDI 键号 43、55、67、79 的四个根音。Windows 清晰档使用 37 至 88、间隔 3 半音的 18 个根音。首次发音选最近音区，随后修改播放速率，无需重新触发。较长片段降调时，字头会少量混合保留共振峰和自然降调的两个版本。
- 内置音色通过 WORLD 离线制作延音。从同一片元音的 11 个相邻帧提取频谱包络和非周期成分，参考已变调字头的频谱，在约 267 毫秒的循环内平滑改变音色。基频围绕目标轻微起伏，设计上限约 ±10 音分。循环长度取整周期，平滑拼接边缘，再与字头对齐淡入。运行时无需重算音色。
- 拨弦后若电平降到该音峰值的 32% 以下，优先修正接近半频、二、三或四倍频的突跳。新拨弦不受这个限制。弱连奏中真实的八度变化仍可能被误修正。未增加最短发声时间。部分很短的音节仍有合成感，降调会让音色偏暗。音区外或大幅推弦仍会改变时长和音色。
- Seed3 以 120 帧为一个回调，预算 2.5 ms。样本只读数据与程序同在 QSPI，启动后解码至 SDRAM。回调内不读文件、不分配内存。实际回调耗时、噪声、编解码器增益、板上 USB 引导流程与往返延迟待测。板上调试可查看 main.cpp 中的 load。

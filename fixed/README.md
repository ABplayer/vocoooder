# Vocoooder Fixed 03 · 固定音色工程样机

Windows 和 Seed3 共用 player.h。工作台旧版本和编辑器仍保留。此构建没有运行时导入、在线换音色、蓝牙、旁通、踏板开关或屏幕。当前版本只适合单音。上电从第 1 片开始，16 片后循环。吉他只控制触发、门控和音高，延音随琴弦衰减小幅减弱。只有采样进入效果输出。

## 电脑端

运行 Vocoooder-Fixed03.exe，选择同一声卡的输入、输出和吉他所在通道。用 INST/Hi-Z，关闭 Direct Monitor，先把耳机或音箱音量调低。连接后确认 DRY 有信号，建议最重拨弦峰值 −12 至 −6 dBFS。点「纯效果」才开始监听。默认请求 128 帧缓冲，系统可能调整实际大小。若有爆音，先断开再试 256 或 512 帧。默认自动门限基准 −38 dBFS，音量 −12 dB。「回到首字」在下次有效拨弦从首字开始。仅在电脑端可以记录或单独回放干声。

测试时录下同音连拨、低音弦、闷音、长音、推弦和高把位，查看录音目录的 report.html。三条曲线的外层显示峰值，内层显示均方根电平（RMS），单周期的形状需放大原始 WAV 判断。metrics.csv 中 input_hz 是当前采样播放目标，slot 表示最后启动的音节，算法名 fixed03。pick_count、head_count 分别是拨弦检测和字头启动的累计次数。head_wait_ms、vowel_wait_ms 表示最近一次检测后，到开始字头和开始元音各等待了多少毫秒。尚未开始时显示 −1。按 5 ms 的块末记录状态，该事件在下一块起生效。carried_count 记录混弦时沿用前一音高启动元音的累计次数。旧版 rescue_active 和 freeze_active 两列均不使用。先按相同输入电平测试，软件的门限改动不会传到板上。

## 板上试验

**这是 QSPI 应用，不能直接用 STM32 内置 DFU 写入 0x08000000。** 首次刷机将覆盖已有程序，先保存已有工程、可恢复的固件和必要数据。确认实物型号为 Daisy Seed3。仅编译和离线验证，尚未实测实板。

1. 先断电接线。按 [Seed3 手册](https://daisy.nyc3.cdn.digitaloceanspaces.com/products/seed3/Daisy_Seed3_datasheet.pdf) 图 1.5 在板外连接 20 脚 AGND 和 40 脚 DGND。复核引脚方向。吉他通过高阻缓冲及配套耦合和偏置电路进 16 脚 Audio In 1。18 脚 Audio Out 1 经输出电路接音箱乐器输入。19 脚输出相同的单声道信号，两个输出不要短接。图 3.4、3.5 是乐器级接法。用声卡线路信号上台架时参考图 3.2、3.3。不可用功放扬声器输出驱动板子，也不要让裸板直接驱动无源音箱或耳机。
2. 用 USB-C 数据线连接。若没有兼容的 Daisy Bootloader，按住 BOOT，按下再松开 RESET，再松开 BOOT，进入 STM32 系统 DFU。使用 [官方 Web Programmer](https://flash.daisy.audio/) 安装官方 Daisy Bootloader（板载 USB，约 2 秒等待版本）。命令行方案为在本工程执行 make program-boot，使用指定 libDaisy 自带的 v6.4 intdfu-2000ms。已有兼容引导时跳过这一步。
3. 正常复位，**不按住 BOOT 复位**。在 Daisy 引导灯呼吸时按一下 BOOT 延长等待窗口。通过官方网页选本地 Vocoooder-Seed3-Fixed03.bin，或执行 make program-dfu。写入起始地址应为 0x90040000。若设备只显示内部 128 KB Flash，请停止并检查当前模式。详见 [官方引导说明](https://docs.daisy.audio/tutorials/_a7_Getting-Started-Daisy-Bootloader/)。
4. 正常重启，初始化后每次采样启动，板载用户 LED 点亮约 40 ms。先以低音量弹 17 次单音，确认第 17 次回到首字。再检查快速闷音、长音循环、滑音是否误换字和静音时有无噪声触发。LED 有响应但无声时先核对 18 脚输出与地，完全无响应时检查引导、输入电平与通道。板上无录音、无软件旁通，接通后始终输出纯效果，固定衰减 12 dB。

## 实现与边界

- 48 kHz。复用已有干扰抑制、自动门限和拨弦检测。Bellows MPM 用 6 kHz、192 点窗口，每 5 ms 分析。拨弦检测通过后再检查一个 5 ms 块。若电平足够，优先播放从同一原音提取的短字头。音高确认后跳过字头已播部分，淡入对应变调音节。元音启动才推进序号，音高等待上限 100 ms。敲击、过短或很弱的音仍有可能只听到字头。
- 混弦导致音高不明确时，若上一个音的周期仍有连续证据且信号足够强，短暂沿用它，之后继续跟音。这可能让真正的换音短暂偏低或偏高。没有周期支持的失锁最多 200 ms，有支持时最多 600 ms。门控优先，消音后释放 10 ms，未强制延长短音。
- 默认按文件编号升序播放，支持在构建时倒排片段顺序。保留原采样中的辅音与高频细节，仅在原音节范围内拉伸短片，离线对齐元音循环。音头长短随音区和实际播放速率而变。
- 每片离线预制四个根音版本，MIDI 键号 43、55、67、79。首次发音选最近音区，随后修改播放速率，无需重新触发。低音区在预处理时混合保留共振峰和自然下移共振峰的两个版本，均来自同一采样。保留起音后，按相邻周期相似度和能量选择元音，叠合相邻周期，减弱持续的齿音并对齐循环首尾相位。仅在起音转到延音时交叉淡化一次。运行时无需重算音色。
- 拨弦后若电平降到该音峰值的 32% 以下，优先修正接近半频、二、三或四倍频的突跳。新拨弦不受这个限制。弱连奏中真实的八度变化仍可能被误修正。未增加最短发声时间。部分很短的音节仍有合成感，降调会让音色偏暗。音区外或大幅推弦仍会改变时长和音色。
- ARM 以 120 帧为一个回调，预算 2.5 ms。样本只读数据与程序同在 QSPI，启动后解码至 SDRAM。回调内不读文件、不分配内存。实际回调耗时、噪声、编解码器增益、板上 USB 引导流程与往返延迟待测。板上调试可查看 main.cpp 中的 load。

## 本地构建与验证

从仓库根目录开始。使用 Linux、Python 3.12、GNU Make 和 C++17。先安装 [requirements.txt](../requirements.txt) 中的 Python 依赖和系统的 `librubberband.so.2`（已验证 Rubber Band 3.3.0 的 R3 引擎）。执行下列命令可从仓库脚本生成合成测试信号并完成本地检查，无需外部录音。

~~~sh
python desktop/fixtures.py
cd fixed
python prepare.py ../desktop/build/fixtures
g++ -I. -Ithird_party -O3 -std=c++17 test.cpp build/bank.cpp -o build/test
build/test </dev/null
cd ..
~~~

测试会检查静音、16 个字头的起音和衔接、64 个区域的启动与循环以及释放。若要验证不同分块方式的结果，可另用 48 kHz 单声道小端 float32 输入，按整组 240 帧处理。

~~~sh
fixed/build/test < test.f32 > wet.f32 2> trace.csv
~~~

`trace.csv` 各列依次为 5 ms 块序号、累计音节、当前目标 Hz、音区索引、最近置信度、静音计数和等待状态。Windows 程序在测试目录加 `--fixed-test` 参数时读取当前目录中的 `test.f32` 并离线生成三轨。正常启动不读取该文件。

### 使用自己的音色

在 `fixed/` 中运行 `python prepare.py 音色目录`。提供有权使用的 16 个单声道 48 kHz PCM16 文件，从 `001.wav` 到 `016.wav`，每段至少 80 ms，包含有效声音。目录中的 `bank.json` 须有 `slices` 数组，依次给出 16 个对象。每项填写正数 `root_hz`，可选 `articulation` 默认为 `natural`，另有 `nasal` 与 `sibilant` 两种字头处理方式。优先用短片，预制结果合计不得超过 1,600,000 个采样点。

若提供第二个目录参数，脚本将按各项 `source` 的文件名读取原始 48 kHz 整数 PCM 文件提取字头。若文件编号与演奏顺序相反，可加 `--reverse`。脚本在本地生成并覆盖 `fixed/build/bank.cpp`，其中含有可还原的音频数据。请勿提交生成文件，换音色后重新编译。执行清理命令前请备份自己的原始音色。

### 构建目标程序

完成以上音色预处理后，从仓库根目录按需选择目标。Windows 交叉编译需要 MinGW-w64 POSIX。首次构建会下载并校验 miniaudio。

~~~sh
make -C fixed -f windows.mk CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix
~~~

Seed3 本地验证使用 GNU Arm Embedded 14.2、newlib 和 libstdc++ nano。单独获取 SDK，先阅读[第三方声明与固件分发限制](../THIRD_PARTY.md#构建与分发边界)。

~~~sh
git clone https://github.com/electro-smith/libDaisy.git ../libDaisy
git -C ../libDaisy checkout d74d16d43e4b3079725552ea9bbabc0114292ce7
git -C ../libDaisy submodule update --init --recursive
make -C ../libDaisy -j4
make -C fixed -j4
~~~

程序输出到 `fixed/build/`。这里只验证了离线行为与编译结果，实际声卡往返延迟、板上负载和输入电路仍需实测。

# Windows x64 构建与录音验证

[项目首页](../README.md) · [版本迁移](../CHANGELOG.md) · [使用说明](使用说明.txt) · [第三方许可](../THIRD_PARTY.md)

两种 Windows 程序共用声卡接口、录音和报告模块。打开后看窗口顶部的「演奏台」或「实验工作台」即可区分。两者都从根目录的 [VERSION](../VERSION) 读取构建版本。本版为 `beta2.9.0`。硬件移植以[清晰档](../sampler/CLARITY.md)为目标。[Nano A1](../hardware/sifli/A1.md)使用清晰档。[Nano A0](../hardware/sifli/README.md)和 [Seed3 台架](../hardware/seed3.md)均用「原版」对照。报告和 CSV 保留完整版本字符串，Windows 数字字段为 `2.9.0.0`。

## 单音采样器

Windows、[macOS](../macos/README.md)、Nano 和 Seed3 共用播放器。先准备 Linux、GNU Make 4.3+、Python 3.12、[项目依赖](../requirements.txt)、Rubber Band 3.3.0、MinGW-w64 x64 POSIX、curl 和 sha256sum。首次构建会下载 miniaudio 0.11.22 及 pyworld 0.3.5 源码包中的 WORLD，校验 SHA-256。需 tar、gzip 和 cmp。

在仓库根目录运行以下命令。

```sh
make desktop-test
make slice-test
make windows CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix
```

输出为 `sampler/build/Vocoooder-beta2.9.0.exe`。Windows 默认音色由 `sampler/build/desktop-bank.cpp` 嵌入。已有四音区板端音色时，需用相同素材加 `--desktop` 生成桌面库，否则首次构建使用合成示例。参见[三档回放](../sampler/CLARITY.md)。[Windows WAV 编辑器](../sampler/WAV.md)可以在本地制作并应用新音色。自备音色、硬件接线和测量字段见[采样器说明](../sampler/README.md)。

### Studio 界面

启动后按回车或空格进入演奏台。先关闭声卡直通，选择输入、输出、通道和缓冲，再连接声卡并点「纯效果」。断开声卡且结束回放后，按 Esc 可回到首页。右下角可以暂停首页动效。录音和演奏时首页不刷新。

在首页或切片台拖入 WAV 或 VCS，或按 Ctrl+O 选择文件。演奏时用「暂停并切片」切换，退出切片台时恢复原连接。录音和回放期间禁用切换。编辑时按 Esc 依次停止试听、取消选区、返回演奏。

窗口资源由 MinGW-w64 的 windres 嵌入。构建请保留 `sampler/art` 整个目录。字体与图片出处见[第三方声明](../THIRD_PARTY.md#界面素材)。

### 无声卡复测

使用仓库的合成测试信号时，执行以下命令将演示输入转换为单声道小端 float32。请在可写目录运行程序，测试参数会从当前目录读取 `test.f32`。

```sh
python desktop/fixtures.py
python -c "from scipy.io.wavfile import read; x=read('desktop/build/fixtures/pluck.wav')[1]; (x/32768).astype('<f4').tofile('test.f32')"
```

把 `test.f32` 和采样器程序放到同一目录，在该目录的 PowerShell 运行以下命令。

```powershell
.\Vocoooder-beta2.9.0.exe --sampler-test
```

合成输入长 8 秒。检查新建的 `Demo-*` 目录，预期 16 次触发、无削波和丢块。`metrics.csv` 的 `algorithm` 应为 `sampler`，`version` 应与程序版本一致。

### 导入测试

在 Linux 仓库根目录执行 `make slice-test`，覆盖手选范围、替换重叠片、区内自动分字、单片、三片、16 片、超限转手选、格式、反相立体声、无音高输入和工程保存恢复。在有写权限的单独测试目录内提供 `input.wav` 和 `test.f32`，运行 `Vocoooder-beta2.9.0.exe --wav-test`。此命令会生成或替换 `test.vcs` 和 `cuts.csv`，重新加载工程，再产生三轨报告。默认自动门限，初始计数 0。状态码 2 表示缺少演奏输入，3 表示音色制作失败。也可将 WAV 或 VCS 绝对路径作为第一个参数直接打开编辑器。

## 实验工作台

用于对比 24 频带声码器与 TD-PSOLA，支持[浏览器编辑器](../web/README.md)导出的 VCB1。此目标只需 Python 与 NumPy 生成测试素材，无需 Rubber Band 和 ARM 工具链。

```sh
make workbench CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix
```

输出仍为 `desktop/build/Vocoooder.exe`。默认由 `fixtures.py` 生成 16 片合成音色和 8 秒测试输入。可通过 `BANK` 和 `DEMO` 自定义资源，路径相对 `desktop/`，音频会嵌入程序。请确认分发权限。

在可写目录运行 `Vocoooder.exe --vocoder-test`、`--self-test` 或 `--fallback-test`，分别验证声码器、采样变调和强制续音。每次生成独立的 `Demo-*` 目录。在仓库根目录执行 `python desktop/check_take.py 录音目录`，强制续音时追加 `--fallback-test`。该检查脚本针对工作台的默认合成测试数据。

## 声卡与三轨录音

输入来自声卡第一对通道中的一路。监听可选静音或纯效果。请关闭声卡直通，先调低音量，再接入耳机或音箱。

| 文件 | 内容 |
| --- | --- |
| `01-Dry.wav` | 选定的声卡输入，便于定位实际拨弦 |
| `02-Wet.wav` | 音量调整前的纯效果 |
| `03-Out.wav` | 程序交给驱动的数字信号，包含静音和监听增益 |
| `metrics.csv`、`summary.csv` | 每 5 ms 的状态、版本、各轨电平及会话汇总 |
| `report.html` | 离线查看波形、音高与试听，需保留同目录的 WAV |

声卡回调不写文件，数据通过队列交给窗口线程。若界面阻塞导致录音丢块，报告将提示。处理耗时不含设备缓冲、数模转换或物理输出延迟。

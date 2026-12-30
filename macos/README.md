# macOS Studio 预览版

[首页](../README.md) · [下载](https://github.com/ABplayer/vocoooder/releases/tag/beta2.9.0) · [WAV 要求](../sampler/WAV.md) · [许可](../THIRD_PARTY.md)

面向 macOS 12 及以上的 Apple Silicon 和 Intel Mac。AppKit 窗口通过 PortAudio 连接 Core Audio，复用 Windows 的 C++ 播放器、音色制备和三轨录音。此版本已交叉编译，音频逻辑通过主机测试。**尚未在真实 Mac 验证首次启动、麦克风授权和声卡时延。** 使用本地临时签名，未经 Developer ID 签名和 Apple 公证。系统可能拦截下载的应用。需要时可在自己的 Mac 上从源码构建。

## 试弹

1. 确认声卡可使用 48 kHz、一个或两个输入通道和立体声输出。先接耳机、降低音量并关掉声卡直通。首次使用允许麦克风访问，否则无法读到吉他输入。
2. 选输入、通道和输出。可直接用内置的 16 片合成音色。导入素材时先断开声卡，设置分字间隔，选择 WAV 或已有的 VCS。等待 18 音区采样制作完成后再连接声卡。
3. 连接默认静音。检查 DRY 有电平再点「纯效果监听」。演奏时可切换原版、字头、清晰三档，或回到首字。
4. 点击「开始录音」，结束后点「停止并保存」。在 `~/Music/Vocoooder/Take-*/` 查看三轨 WAV、CSV 与 `report.html`。可用系统播放器对比各轨。断开设备会停止录制。

Mac 首版固定请求 256 帧缓冲，支持 1–16 片自动切分，未移植手动框选、循环试听、VCS 保存与内置录音回放。需要手动确定边界时，可在 Windows 切片台保存 VCS，再在 Mac 导入。

## 从源码构建

需要 Python 3.9+、Xcode 命令行工具、GNU Make 和 curl。推荐使用发布页配套源码包，内含由公开测试信号生成的 `sampler/build/desktop-bank.cpp`。如果使用 Git 检出，在装有[音色工具链](../desktop/BUILD.md)的 Linux 中执行 `make desktop-fixtures`，只需把生成的上述文件放回 Mac 同一路径。不要用四音区的 bank.cpp 替代。

在 Mac 的仓库根目录执行以下命令。脚本下载并校验 miniaudio、WORLD、PortAudio 头文件和通用动态库，使用系统 SDK 构建两个架构，再合并和本地签名。运行不需要 Python 和网络。

```sh
bash macos/build.sh
open macos/build/Vocoooder.app
```

## 复测音频逻辑

在 Linux 根目录完成 `make slice-test desktop-test` 和 [test.f32 准备](../desktop/BUILD.md#无声卡复测)后运行以下命令。测试指定右侧输入，循环跑内置音色与 WAV 自动切片两条路径，检查触发、帧数、左右一致性、丢块和录音报告。不会启动 AppKit 或声卡。

```sh
make -C sampler -f ../macos/test.mk build/mac-test
sampler/build/mac-test test.f32 desktop/build/fixtures/sequence.wav desktop/build/mac-test
```

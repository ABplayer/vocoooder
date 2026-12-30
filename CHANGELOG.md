# 版本记录

当前项目版本由 [VERSION](VERSION) 定义。Windows 采样器、Nano 与 Seed3 应用和实验工作台共用版本号。硬件验证进度单独记录在[开发路线](STATUS.md)。

## beta2.9.0 · Studio 与 A1-SMD

- Windows 和网页更新界面。Windows 支持从首页直接导入 WAV/VCS，实时监测时停用首页动效。
- 新增 [macOS 预览版](macos/README.md)，复用清晰档、WAV 自动切片及三轨录音。尚待实机验证。
- 新增 [最小 C++ 示例](examples/README.md)、[贴片板](hardware/analog-a1-smd/README.md)、[上壳构想](hardware/enclosure.md)。公开包使用脚本生成的 16 片测试音色，未包含个人音频或固件镜像。

## 硬件试验 A1 · 沿用 beta2.8.1 声音基准

- [Nano 清晰档](hardware/sifli/A1.md) 增加独立音色分区、KEY2 回首字、清除峰值和双实现对照测试。
- [模拟板 A1](hardware/analog-a1/README.md) 增加 KiCad 双层板和前后级小信号检查。待上板及手焊验证。

## beta2.8.1 · 冻结清晰档，更新 Windows 波形选区与试听

- 确定 Windows「清晰」档为硬件移植的[声音基准](sampler/CLARITY.md)。新增 17 次合成拨弦的 120 帧与 160 帧分块对照。当前 Nano 和 Seed3 台架仍使用四音区，板端「清晰」档尚待移植。
- 全波形拖选，松手试听。支持选区内循环、变调预听、单片提取、按停顿分字、加入列表、撤销和重做。超出自动切片上限的 WAV 可先打开手选。参见[采样指南](sampler/WAV.md)。
- 演奏台显示音名、片序和三轨峰值与 RMS。录音和回放期间保护当前会话，平时允许暂停声卡进入切片台，返回后尝试重连。
- 沿用三档发音、VCS1、录音格式和板端音色布局。未修改固件发声路径。

## beta2.8.0 · Windows 发音对照

- 增加「原版」「字头」「清晰」三档。原版保留 beta2.7.0 的四音区播放，字头档按片补充原速辅音，清晰档再将音区加密到 18 个。默认使用清晰档。切换时保留正在发声的字。
- 内置音色和 WAV / VCS1 使用相同的实时播放器。导入试听改为 110、220 Hz，跟随演奏页的发音选择。新增三列录音指标和[离线回放命令](sampler/CLARITY.md)。
- Windows 改用独立的 `desktop-bank.cpp`，自备音色请用 `prepare.py --desktop` 重新生成。Nano 与 Seed3 仍使用四音区，未将桌面音色库放入固件。实板验证进度不变。

## beta2.7.0 · Nano R16N16 硬件验证分支

- 新增[思澈 Nano 板端工程](hardware/sifli/README.md)，复用既有播放器和 16 片音色。48 kHz 单声道，160 帧 DMA，串口自检、触发灯与性能计数。
- 增加主机分块回归、镜像布局检查和 Windows 本地刷写及诊断工具。尚未接实板。Windows 采样器和 Seed3 发声逻辑保持不变。

## beta2.7.0 · 桌面试弹基线与硬件启动

原试弹版 2.7.0 定名为 `beta2.7.0`。保留已试弹的发声、跟音和门控逻辑，后续用它对照 [Seed3 台架测试](hardware/seed3.md)。已有的 VCS 工程可以继续打开。

- Windows 主线支持本地 WAV 导入，按停顿切成 1–16 片。可拖动边缘、拆分、合并、删除、撤销、调整延音位置和修正分析基频。可试听原声及 98、196 Hz 效果。
- 增加可重新打开的 VCS 工程与后台四音区制作。连接声卡前应用，按实际片数循环，保留内置音色与三轨录音。详见[采样指南](sampler/WAV.md)。
- Windows 导入直接链接 WORLD。Seed3 共用播放器，仍然使用编译时的内置音色。
- Windows 标题、报告、CSV 和版本字符串采用 `beta2.7.0`。系统数字版本为 `2.7.0.0`，带预发布标记。此前录音仍保留原始版本号。

## v2.6.1 · 试弹版

- 延音取自当前字的元音。用 WORLD 离线保留元音的频谱特征和部分气声，减少长音逐渐听成同一种嗡声的问题。字头仍然只播放一次。
- `bank.json` 可选 `vowel_ms`，用于指定适合延长的原片位置。未填写时自动选择。更新 Python 依赖后，用原始音色重新运行 [prepare.py](sampler/README.md#使用自己的音色)，再重新编译。直接复用旧的 `bank.cpp` 会保留旧延音。
- 触发、跟音、门限和停弦释放逻辑保持不变。极低音和超长延音仍可能有合成感，需通过实际试弹判断。

## v2.6.0

将 [PR #1](https://github.com/ABplayer/vocoooder/pull/1) 中的 Fixed 03 纳入正式版本序列。以 Windows 与 Daisy Seed3 共用的单音采样器为主线，沿用原有发声算法。声码器、TD-PSOLA 和 VCB1 导入保留在实验工作台中。

### 从旧构建迁移

| 原有标识 | v2.6.0 |
| --- | --- |
| `fixed/` | [sampler/](sampler/README.md)，从仓库根目录执行 `make sampler-test`、`make windows` 或 `make seed3` |
| `Vocoooder-Fixed03.exe` | `sampler/build/Vocoooder-2.6.0.exe` |
| `Vocoooder-Seed3-Fixed03.bin` | `sampler/build/Vocoooder-Seed3-2.6.0.bin` |
| `--fixed-test` | 推荐 `--sampler-test`，继续接受旧参数 |
| CSV 的 `algorithm=fixed03` | `algorithm=sampler`，新增末列 `version=2.6.0`。旧报告可继续打开 |
| 2.5.1 工作台 | `make workbench`，保留 `desktop/build/Vocoooder.exe` 文件名。CSV 中的 `vocoder` 与 `psola` 标识不变 |

旧目录里的本地生成物不会随 Git 迁移。请保留原始素材，按[音色准备说明](sampler/README.md#使用自己的音色)重新生成，或在首次构建前将自己有权使用的 Fixed 03 `fixed/build/bank.cpp` 复制到 `sampler/build/bank.cpp`。两个目录的音色数据都不应提交。

### 历史版本

- 2.5.1 工作台加入纯效果监听、可切换门限和工频干扰抑制。
- 2.3 公开了桌面 DSP 原型与浏览器切片编辑器。

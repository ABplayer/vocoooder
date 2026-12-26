# 版本记录

当前项目版本由 [VERSION](VERSION) 定义。Windows 采样器、Seed3 应用和实验工作台共用版本号。硬件验证进度单独记录在[开发路线](STATUS.md)。

## beta2.7.0 · 桌面试弹基线与硬件启动

原试弹版 2.7.0 定名为 `beta2.7.0`。保留已试弹的发声、跟音和门控逻辑，后续用它对照 [Seed3 台架测试](hardware/README.md)。已有的 VCS 工程可以继续打开。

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

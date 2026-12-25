# 版本记录

当前项目版本由 [VERSION](VERSION) 定义。Windows 采样器、Seed3 应用和实验工作台共用版本号。硬件验证进度单独记录在[开发路线](STATUS.md)。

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

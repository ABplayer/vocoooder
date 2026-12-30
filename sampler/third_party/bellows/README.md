# Bellows Embedded

这 5 个头文件取自 [virgilvox/bellows-embedded](https://github.com/virgilvox/bellows-embedded/tree/7045243a710e9df8175991737f193a9dfd2d7243/src/bellows)，对应提交 `7045243a710e9df8175991737f193a9dfd2d7243` 的 `src/bellows/`。保留上游 [MIT 许可和版权声明](LICENSE)，Copyright (c) 2026 Moheeb Zara。复制或分发这些文件及其重要部分时须一并保留声明。

| 相对路径 | 用途 | 本项目修改 |
| --- | --- | --- |
| `analysis/pitch.h` | MPM 音高检测 | 无 |
| `config.h` | 类型与配置 | 无 |
| `core/fastmath.h` | 数学运算 | 无 |
| `dsp/envelopes.h` | 音量包络 | 无 |
| `engines/sampler.h` | 采样播放、插值及循环 | 添加来源说明、`Sampler::SetFrequency` 和每层的 `frames_per_hz`。在启动时预计算调速系数，跟音时修改播放步长并保留当前播放位置。 |

A1 在 `engines/sampler.h` 增加 `VOCO_PCM16` 分支，按需将插值点转为浮点。默认保持浮点样本。

其他播放器逻辑位于 [player.h](../../player.h)。更新上游版本时，请复核本地调速改动以及 MPM 使用的归一化相关性数组。

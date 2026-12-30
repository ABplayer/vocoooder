# 离线原型与自动切片

保留早期对照实验。当前单音播放器从 [C++ 示例](../examples/README.md) 开始，直接试弹请看 [Windows](../desktop/BUILD.md) 或 [macOS](../macos/README.md)。

[项目首页](../README.md) · [主线采样器](../sampler/README.md) · [实验工作台](../desktop/BUILD.md)

以下工具用于算法验证。所有命令在仓库根目录执行。早期[企划书](../proposal.html)保留作设计背景，当前硬件与实现状态请看[开发路线](../STATUS.md)。

## 本地开发

在 Linux 上准备 Python 3.12、C++17 编译器和 GNU Make。以下命令运行回归测试、生成离线演示页面与测试音频，再用实时引擎做离线渲染。

```sh
python -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python prototype/demo.py
python prototype/render.py demo/guitar.wav demo/voice.wav demo/wet.wav
make test
python prototype/package.py
python prototype/library_bank.py demo/voice.wav demo-bank
python prototype/stream.py demo-bank --vocoder --wav demo/guitar.wav demo/output.wav
```

生成的 `vocoooder.html` 演示早期离线变速算法。桌面实时声码器结果见 `demo/output.wav`。再次生成音色库时请使用新的目录。

## 自动切片与录入

采样录入与演奏分开进行。输入一段有停顿的 WAV，或一个已切好、按文件名数字顺序排列的 WAV 文件夹。输出目录必须是新目录，原件不会被修改。

```sh
python prototype/library_bank.py take.wav my-bank
python prototype/render.py my-guitar.wav my-bank performance.wav
# 可选，改用已有切片或自定切点
python prototype/library_bank.py clips/ batch-bank
python prototype/library_bank.py take.wav edited-bank --cuts 0.34 0.75
```

- 单段录音按 5 ms 能量窗检测，默认至少 45 ms 间隙，忽略不足 35 ms 的短段。用 --gap-ms 70 减少误切，或 --gate 0.015 保留较弱声音。阈值针对峰值归一化后的 RMS。无停顿连读仍需指定切点。文件夹模式每个 WAV 保留一段，仅裁剪首尾。

## 实验工作台的声码器信号链

每次起音推进一个片段，播完循环。短暂停顿保留序号，手动回到首字或重新连接可复位。

- **起音路径**　独立提取攻击瞬态，对电平和高频变化作平方根压缩与快慢包络比较。连续弹奏时，即使底音没有回到门限以下，也可用拨片的瞬态重新触发。连续发声时根据瞬态强度设置 50 至 100 ms 防抖。检测支路不裁剪载波与录制干声。
- **调制路径**　加载时通过 24 个频带分析原始采样，每 5 ms 保存一帧频带包络。冻结时机由该采样的实际 RMS 决定。以相对峰值 −12 dB 的最后有效块为保持点，预分析能跳过内部静音。最后一帧频谱持续调制吉他，不循环字头。尾部噪声仍可能影响冻结音色。
- **载波路径**　吉他信号经压缩、非对称饱和及预加重补足谐波，分频后逐带乘以调制包络，最后混合、压缩并软限幅。音高跟随来自实际琴弦。YIN 在此模式只用于显示。用 5 ms 延时对齐触发分析，不代表声卡往返延迟。
- **释放路径**　琴弦低于关门阈值后淡出，两个安静块后复位冻结；新起音从下一片开始。持续噪声与弱拨会影响识别。

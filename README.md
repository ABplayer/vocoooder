# vocoooder · 吉他采样声码器

让吉他的每次拨弦依次触发一个音节，用琴弦控制旋律。[Fixed 03](fixed/README.md) 是固定 16 音节的 Windows 与 Daisy Seed3 验证版，已交叉编译，实板待测。旧版工作台和浏览器编辑器保留。

[阶段总结与硬件计划](STATUS.md) · [Windows 构建](desktop/BUILD.md) · [使用说明](desktop/使用说明.txt) · [音色编辑与文件格式](web/README.md)

## Fixed 03 单音采样器

从 [Fixed 03 构建说明](fixed/README.md#本地构建与验证) 开始。使用合成测试音色可在 Linux 验证采样器，也可交叉编译 Windows 或 Seed3 目标。开始演奏前先选输入通道、关闭声卡直通，再开启「纯效果」。该版本的音色在构建时写入，运行时不导入音色。

项目采用 GPL-2.0-only。第三方代码的来源、修改记录与固件分发限制见[第三方声明](THIRD_PARTY.md)。

## 使用原有工作台与浏览器编辑器

1. 下载源码，用 Chrome 或 Edge 打开 `web/editor.html`，选择有权使用的 WAV。调整切点、试听并下载 .vcb 文件。处理在本地完成。
2. 按构建说明生成 Windows 程序。无需声卡即可点击「演示录制」，检查合成音色和三轨测量报告。
3. 断开声卡时点击「导入音色」，先降低监听音量，再连接吉他和声卡。优先选择声码器模式。

公开仓库不含录音、音色包和预编译程序。构建和测试使用脚本合成演示信号。

## 工作台的声码器信号链

每次起音推进一个片段，播完循环。短暂停顿保留序号，手动回到首字或重新连接可复位。

- **起音路径**　独立提取攻击瞬态，对电平和高频变化作平方根压缩与快慢包络比较。连续弹奏时，即使底音没有回到门限以下，也可用拨片的瞬态重新触发。连续发声时根据瞬态强度设置 50 至 100 ms 防抖。检测支路不裁剪载波与录制干声。
- **调制路径**　加载时通过 24 个频带分析原始采样，每 5 ms 保存一帧频带包络。冻结时机由该采样的实际 RMS 决定。以相对峰值 −12 dB 的最后有效块为保持点，预分析能跳过内部静音。最后一帧频谱持续调制吉他，不循环字头。尾部噪声仍可能影响冻结音色。
- **载波路径**　吉他信号经压缩、非对称饱和及预加重补足谐波，分频后逐带乘以调制包络，最后混合、压缩并软限幅。音高跟随来自实际琴弦。YIN 在此模式只用于显示。用 5 ms 延时对齐触发分析，不代表声卡往返延迟。
- **释放路径**　琴弦低于关门阈值后淡出，两个安静块后复位冻结；新起音从下一片开始。持续噪声与弱拨会影响识别。

## 本地开发

在 Linux 上准备 Python 3.12、C++17 编译器和 GNU Make。以下命令运行回归测试、生成离线企划书与演示音频，再用实时引擎做离线渲染。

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

## P1.1 · 自动切片与录入（电脑端）

采样录入与演奏分开进行。输入一段有停顿的 WAV，或一个已切好、按文件名数字顺序排列的 WAV 文件夹。输出目录必须是新目录，原件不会被修改。

```sh
python prototype/library_bank.py take.wav my-bank
python prototype/render.py my-guitar.wav my-bank performance.wav
# 可选，改用已有切片或自定切点
python prototype/library_bank.py clips/ batch-bank
python prototype/library_bank.py take.wav edited-bank --cuts 0.34 0.75
```

- 单段录音按 5 ms 能量窗检测，默认至少 45 ms 间隙，忽略不足 35 ms 的短段。用 --gap-ms 70 减少误切，或 --gate 0.015 保留较弱声音。阈值针对峰值归一化后的 RMS。无停顿连读仍需指定切点。文件夹模式每个 WAV 保留一段，仅裁剪首尾。

## 许可

原创代码和文档采用 [GNU GPL 第 2 版](LICENSE)（SPDX 标识 GPL-2.0-only）。本项目按现状提供，无任何担保。依赖、参考设计及音频权利见 [第三方声明](THIRD_PARTY.md)。

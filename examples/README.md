# 从一条干声到纯效果

[首页](../README.md) · [播放器](../sampler/player.h) · [采样库构建](../sampler/README.md)

在 Linux 上按[构建说明](../desktop/BUILD.md)安装依赖。进入仓库根目录执行下列命令。首次运行 `make example` 会在缺少桌面音色时生成合成示例，已有桌面音色则继续使用它。

```sh
make example
python desktop/fixtures.py
python - <<'PY'
import subprocess
import numpy as np
from scipy.io import wavfile
rate, dry = wavfile.read('desktop/build/fixtures/pluck.wav')
assert rate == 48000 and dry.ndim == 1 and dry.dtype == np.int16
data = subprocess.check_output(['sampler/build/example'], input=(dry/32768).astype('<f4').tobytes())
wet = np.frombuffer(data, dtype='<f4')
assert len(dry) == len(wet) and np.isfinite(wet).all() and np.max(np.abs(wet)) > 0
wavfile.write('desktop/build/wet.wav', rate, (wet*32767).astype('<i2'))
PY
```

示例输入有 16 次单音拨弦，持续 8 秒。终端应显示 `16 triggers`，用耳机小音量播放 `desktop/build/wet.wav`。这里直接写入纯效果，未经过监听音量控制。

## 接声卡时改哪里

1. 每条流初始化一个播放器和一份音色缓存。缓存要在播放器停止后才释放。
2. 从输入通道取单声道 float 样本，按实际帧数调用 `process`。内部按 240 帧分析一次，设备回调可使用其他块长。
3. 在音频回调外解码音频、制备音色和写文件。可参考 [Studio](../desktop/studio.hpp) 的队列与 [Mac 适配](../macos/session.hpp)。`engine_bank` 只能在设备启动前调用。

已有 48 kHz 单声道 PCM16 干声时，可把上面的输入路径换成自己的文件，省略重新生成示例这一步。

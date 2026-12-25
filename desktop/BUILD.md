# Windows x64 工作台 2.5.1

在 Debian 13 安装 GNU Make 4.3+、MinGW-w64 x64、Python 3 和 NumPy、curl、sha256sum。首次构建下载 miniaudio 0.11.22 头文件并校验 SHA-256，许可见 [第三方声明](../THIRD_PARTY.md)。

在仓库根目录运行以下命令。

```sh
make -C desktop CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix
```

程序位于 desktop/build/Vocoooder.exe。默认由 fixtures.py 生成 16 片合成音色和 8 秒拨弦信号。自行指定 BANK 和 DEMO 时路径相对于 desktop，资源会嵌入可执行文件。请确认分发权限。

在可写目录运行 Vocoooder.exe --vocoder-test、--self-test 或 --fallback-test，分别验证声码器、采样变调和强制续音。每次生成独立 Demo 目录。用 python desktop/check_take.py 路径 验证，强制续音时追加 --fallback-test。测试以默认合成信号为准，不能测量声卡往返延迟。

## 数据路径

声卡回调 → 提取左右通道之一 → C++ 采样引擎 → 纯效果信号与平滑监听增益 → 双声道输出。回调不访问磁盘，5 ms 数据包通过单生产者单消费者环形队列送到窗口线程绘图和录制。队列约可缓存 5 秒。录音启停按数据包边界量化。每秒回写 WAV 头，停录后完成报告和汇总。若系统长时间阻塞窗口线程，丢包会使保存的时间线缩短，报告会给出警告。不同设备的时钟漂移以及驱动层丢帧不在队列统计内。

C++ 引擎不依赖 Windows。后续 STM32 移植应保留分块接口，替换设备、UI、文件后端和内存管理。桌面版的队列和历史数据不能直接照搬到 MCU。

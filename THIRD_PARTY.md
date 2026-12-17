# 第三方组件与许可

项目原创代码和文档使用 GPL-2.0-only。第三方组件按各自许可使用。分发可执行文件时请同时履行 GPL 第 3 条的对应源码提供义务，并核对实际打包的依赖和运行库。

- Windows 构建下载 [miniaudio 0.11.22](https://github.com/mackron/miniaudio/tree/0.11.22) 并验证 SHA-256，选择其 MIT No Attribution 选项。见 [原许可文本](desktop/miniaudio-license.txt)。
- Python 工具通过 pip 安装 [NumPy](https://github.com/numpy/numpy)、[SciPy](https://github.com/scipy/scipy)（BSD-3-Clause）和 [miniaudio Python 绑定](https://github.com/irmen/pyminiaudio)（MIT）。浏览器自动化测试使用 [Playwright](https://github.com/microsoft/playwright)（Apache-2.0）。这些依赖不随本仓库代码分发。
- [GuitarPedal](https://github.com/ABplayer/GuitarPedal) 提供了浏览器配置和离线切换的设计参考。[Daisy](https://docs.daisy.audio/hardware/) 是硬件选型参考。本提交不含其固件或 PCB 文件。
- 演示信号由本项目脚本生成。外部音频及其生成的音色包须另行取得授权，本项目许可不授予第三方音频的使用权。

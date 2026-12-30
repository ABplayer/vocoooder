# Vocoooder A1 / 直插模拟板

[对应固件](../sifli/A1.md) · [元件明细](BOM.csv) · [Nano 官方资料](https://wiki.sifli.com/board/sf32lb52x/SF32LB52-DevKit-Nano.html)

A1 是单音台架的前级、差分接收和音量板，搭配外置 Nano R16N16 V1.0.0。仅从已接 USB 的 Nano 取 5 V。暂不接 9 V，不接耳机、扬声器或功放喇叭输出。板上无旁通和脚钉，核心板另行固定。尚未手焊或测量，不建议批量生产。

## 制板和装配

- KiCad 9 项目。100 × 69 mm，FR-4 双层，建议 1.6 mm、1 oz 铜，四个 3.2 mm 安装孔，中心距 90 × 59 mm。推荐先按 100% 打印核对孔距、运放座、3296W 和薄膜电容。板上 J1–J5 是 2.54 mm 间距镀通孔，可直接焊线。J5 留作仪表测试。机壳插座、电位器和 Nano 均用短线外接。
- 沿用 A0 立创电路件。先电阻、二极管、IC 座，再电容和微调，最后线束。1N4148 有色环端对 K，电解长脚对 +，座缺口朝上，U1/U2 使用 MCP6022-I/P。原理图使用引脚相同的 LM2904 双运放符号。IC 座先留空。C2/C3 紧靠两片 8 脚。R8/R9 为 20 kΩ，R10/R11 为 10 kΩ，均用 0.1%。
- J1 从正面看左至右为 5V、A、D−、D+、G。方焊盘是第 1 脚。**两端第 5 脚不能直连**，在 Nano 端分开走线。外接电位器和两个 TS 插座先用万用表查脚，插头插入后以通断为准，Ring 和切换脚悬空。

| A1 | 接到 |
| --- | --- |
| J1.1 G | Nano J1.1 GND |
| J1.2 D+ | Nano J1.2 DACP |
| J1.3 D− | Nano J1.3 DACN，不能接地 |
| J1.4 A | Nano J1.4 MIC_ADC |
| J1.5 5V | Nano J1.16 VBUS，Nano J1.5 MIC_BIAS 留空 |
| J2.1 / J2.2 | 吉他输入 Tip / Sleeve |
| J3.1 / J3.2 | 音箱或线路输入 Tip / Sleeve |
| J4.1 / J4.2 / J4.3 | 外置 A10K 的逆时针端 VM / 滑端 W / 顺时针端 HI。VM 不接地 |
| J5.1 / J5.2 / J5.3 | GND / VM / VA，测试用 |

## 先测后接

1. 断电，检查短路、极性。将 RV1 滑端调到接地端，RV2 最小。第一次仅接 J1 的 G 和 5V。空座上电后先确认 J5.3 有接近 5 V 的正电压，两座第 8 脚对第 4 脚为正。空座时 J5.2 不作为合格判据。
2. 断电装运放，重复测量。R1 有压降，VA 低于 VBUS，VM 约为 VA 的一半。检查 J2/J3 Tip 直流稳定后接近 0 V。电压异常、芯片发热或输出有持续直流时立即断电。
3. 断电连 D+/D−，两线靠拢且等长。J3 接关闭幻象供电的声卡线路输入，监听音量最低。用固件 demo 验证输出后再断电连 A。不要接 J1.5 MIC_BIAS。关闭声卡直通，逐渐调输入微调和音量。
4. R5 为 1 MΩ，C7、线材和拾音器会让阻抗随频率变化。D3/D4 仅粗限幅。实际电平、削波、底噪、差分抑制和输入阻抗需测量。

## 复核

装好 KiCad 9 标准库和 Python NumPy，执行 `python hardware/analog-a1/check.py` 检查 ERC、DRC、网表和小信号传输。模型采用理想运放、二极管截止、ADC 23 kΩ、输入微调 50%、输出接近最大、100 kΩ 外部负载。220 Hz 下计算输入阻抗约 1.00 MΩ，输入至 ADC 约 0.285 V/V，差分到输出约 0.499 V/V。未包含芯片非线性和寄生参数。

原理图与 PCB 使用 [KiCad 标准库](https://www.kicad.org/libraries/license/) 的符号和封装，适用其设计使用例外。项目中的自有文件遵循仓库许可证。

## 嘉立创代焊

按单板、顶面插件询价。A1 没有表贴器件。先确认服务支持纯插件手焊，并逐项检查可焊物料、交期和报价。[工艺能力](https://www.jlc-smt.com/vtechnology)列出的标准型有尺寸、工艺边和 Mark 点要求，A1 裸板为 100 × 69 mm，无工艺边和 Mark 点。如订单需要拼板，请先确认平台的代拼方式。

使用 KiCad 9、Python 3 和 openpyxl，从原 A1 单板 Gerber 压缩包生成[坐标](https://www.jlc-smt.com/help_document/id/53182.html)和[装配 BOM](https://www.jlc-smt.com/help_document/id/19337.html)。运行目录为工程根目录。

```sh
python hardware/analog-a1/assembly.py Vocoooder-A1-Gerber.zip /tmp/a1-assembly
```

- 上传同一批生成的 A1CPL.xlsx 和 A1BOM.xlsx。CSV 是备用格式。原 BOM.csv 是备料清单，包含另装件和备品数量，不能直接配坐标上传。
- 16 种、32 位、77 个插件焊点。U1、U2 只装 C2874007 圆孔座，两个缺口朝 J1。C640399 运放另备两片，检查电源后断电插入。J1–J5 留空。RV2、音频插座和核心板均在板外。
- 中心坐标原点为板框左下角，毫米，X 向右、Y 向上。转换为原 Gerber 坐标时，X 加 55，Y 减 132。KiCad 直插封装的原点在 1 脚，不能直接用作中心。角度沿用 KiCad 顶视方向，平台封装零度可能不同，请复核预览和 DFM。
- J1 朝上时，D1、D2 色环朝右，D3、D4 色环朝上。C1、C4、C8、C11 正极均朝左。RV1 的第 1 脚在右。

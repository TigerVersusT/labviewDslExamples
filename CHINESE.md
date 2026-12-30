**[LabX 官网](https://122.51.97.68/)** · [English](README.md) · **简体中文** · [GitHub](https://github.com/TigerVersusT/labviewDslExamples) · [Gitee](https://gitee.com/smolensk/labview-dsl-examples)

# LabX Examples · 从文本源码到 LabVIEW VI

[八条框架路径与可编辑源码](frameworks/README.md) · RC25 · 六工位 AF 和双实例 DQMH

**左侧 34 步，右侧 27 步。一个工位失败，另一个还能继续吗？** 下面是 LabX 生成的 Pure G 双工位程序在 LabVIEW 2021 SP1 中的运行实录。

[![双工位 EOL 原生前面板实录，左右两张测试表独立刷新，一侧失败清理，另一侧继续，复测双侧通过](dual-eol/labview-eol.gif)](dual-eol/labview-eol.gif)

左侧在第 20 步测得 **−66 dBm**，低于 **−65 dBm** 的下限，随即执行 4 步清理。右侧继续跑完 27 步。将左侧模拟输入调到 **−43 dBm** 后，两侧复测通过。

录屏来自完整离线模拟工站，已脱敏。[可下载的教学版](dual-eol/README.md)使用精简面板和合成 Echo 调用，便于跟踪并发调度与结果判定。

**在 Git 里审查一次改动，在 LabVIEW 里验证它。** 这里把 LVQML 前面板、CDSL 事件代码、生成的 VI 和可复现实验放在一起。从一个电压换算函数开始，也可以直接拆解双工位测试系统。

[下载全部示例](https://github.com/TigerVersusT/labviewDslExamples/archive/refs/heads/main.zip)　·　[双工位 EOL](dual-eol/README.md)　·　[VISA 虚拟台架](visa/README.md)　·　[LTC2500](ltc-pure/README.md)　·　[多通道 XY](xy/README.md)

## 选一个问题开始

| 你想验证什么？ | 示例与操作指南 | 随附 VI 的 Windows 开发环境 |
|---|---|---|
| 两个工位并发执行，条码会不会串到另一边？ | [EOL · 双工位迁移教学版](dual-eol/README.md) | 2021 SP1 · 32 位 |
| 串口第 11 次不回包，如何停止并重连？ | [VISA · 组帧、单次收发、轮询、资源与四通道控制](visa/README.md) | 2025 · 64 位，另附 DLL 控制器源码 |
| 100 万点中丢了 366 点，波形该如何显示？ | [LTC2500 · Pure G UDP 接收与解码](ltc-pure/README.md) | 2026 Q3 · 64 位 |
| 改变时间窗，原始数据还在吗？ | [LTC2500 · DLL 采集与游标导出](ltc2500/README.md) | 2026 Q1 · 32 位 |
| 在任意图上缩放，另外两路能否对齐？ | [SQDWave · ADC、解调、积分与 NPZ](sqdwave/README.md) | 2026 Q1 · 32 位 |
| 八个通道怎么放进一个前面板？ | [XY 查看器 · TCP 数据流与分页](xy/README.md) | 2026 · 64 位 |

**还没安装 LabVIEW？** 用 Python 3.10+ 在仓库根目录运行 `python -B ltc-pure/source/check_loopback.py`，几秒内对比正常传输和故意丢一包的结果。再试 [VISA 离线实验](visa/README.md)，两项都不需要外接设备。

## 第一次看 LabX，先打开一个小 VI

在 [采集源码](ltc-pure/source/application.native.cdsl.c) 中找到这个函数。用 LabVIEW 打开 [volts.vi](ltc-pure/vi/volts.vi)，按 **Ctrl+E**，看看条件、减法和比例换算在框图上如何连接。

```c
static double volts(uint32_t word) {
    double code = (double)word;
    if (word >= 0x80000000u) code -= 4294967296.0;
    return code * (4.096 / 2147483648.0);
}
```

输入 `0x80000000`，预期是 −4.096 V。再往前走一步，把本地模拟器换成[丢包版本](ltc-pure/source/drop_one.py)。缺失数据在图上留下空白，在 CSV 里留下索引跳变。

[![正常采集首段与丢包采集末段交替显示](ltc-pure/windows.gif)](ltc-pure/README.md)

## 多通道 XY 查看器

[![LabVIEW 实拍：左侧看 XY 轨迹，右侧对照三路时域信号](xy/live.gif)](xy/README.md)

**同一帧数据，四张图。** [Python 模拟器](xy/source/simulator.py) 在本机发送信号，[LVQML](xy/source/xy.lvqml) 声明图表和配色，[CDSL](xy/source/application.cdsl.c) 负责通道切换和显示。上图取自八帧实际前面板截图。[打开 XY 实验 →](xy/README.md)

## 给 AI 一个能验收的改动

> 给三路波形增加“导出选区”。保留原来的整段导出。放大 ADC 图后，三个通道必须使用同一段采样索引。

先看 [界面布局](sqdwave/source/sqdwave.lvqml)，再审查 [事件处理](sqdwave/source/application.cdsl.c) 和 [文件写入](sqdwave/source/npz_write.c) 的差异。用[两次导出的数组对比](sqdwave/README.md)检查原功能。需求、文本改动和运行结果都能放进同一次评审。

[![三路信号在同一时间区间内显示](sqdwave/panel.jpg)](sqdwave/README.md)

## 使用边界

- 下载后完整解压到短路径，按分册打开入口 VI。请保留相对目录，一次只打开一个工程。新版保存的 VI 可能无法在旧版打开。
- Pure G 示例可以在 LabVIEW 里检查生成的框图。Native DLL 示例还依赖相应位数的 DLL 和辅助 VI。开发环境、NI 驱动和 LabX 编译工具需另备。旧版工程定义记录的是原构建配置，重建需兼容的工具链。
- 直接阅读源码和已有 VI 不需要 LabX 账号。修改文本后需要重新生成，手工编辑 VI 不会反写文本。使用云编译前请核对账号和额度。
- 仅用合成序列、本机模拟器或隔离虚拟串口。请勿接入产线或实际仪器。先把导出路径改到自己的空目录。
- [文件校验清单](SHA256SUMS.txt) 覆盖仓库示例与文档。查看 [验证记录](CHECKS.md) 了解哪些结果来自本次测试，哪些是复现实验的预期值。

[← LabX Examples](../README.md)

# LTC2500 Pure G · 少一个 UDP 包，图上会发生什么？

![正常窗口与缺包窗口交替显示](windows.gif)

两幅图分别导自正常采集的起始窗口和丢包采集的末尾窗口。空白段对应缺失采样，连线补齐会掩盖这次故障。[正常原图](examples/waveform.png) · [缺包原图](examples/gap.png)

## 先看一个函数

用 LabVIEW 2026 Q3 64 位打开 [volts.vi](vi/volts.vi)，按 Ctrl+E，对照 [CDSL 中的 volts](source/application.native.cdsl.c)。输入 `2147483648` 应对应 −4.096 V。再看 [send_command.vi](vi/send_command.vi) 和主 VI 的接收、解码循环。三个 VI 放在一起即可，不需要应用 DLL。

## 只用 Python 验证发送端

在本目录运行 `python -B source/check_loopback.py`。脚本通过本机临时 UDP 端口向模拟器发送停止、设置时长和启动命令，检查大小端、序号和每包首个样本。正常组应收 2,733 包，缺包组应收 2,732 包。这一步无需 LabVIEW。

## 在本机复现

1. 在本目录执行 `python source/simulate_fpga.py`（Python 3.10+）。运行 [Ltc2500NativeCapture.vi](vi/Ltc2500NativeCapture.vi)，**打开 UDP 前**把 FPGA 地址改为 `127.0.0.1`，本地端口 1234，目标端口 1235，采集时长 1 秒。
2. 缓存文件指定可写目录下全新的 BIN 完整路径，点击输入框外确认。**目标文件会被覆盖**。点「打开 UDP」和「开始采集」。正常应收 2,733 包、1,000,000 点，完成灯亮。把窗口起点设为 0 ms 查看首段。
3. 关闭 UDP，Ctrl+C 停止模拟器。换成 `python source/drop_one.py`，换新 BIN 路径，重复采集，窗口起点设为 −1。发送端跳过序号 2731。超时后预期少 366 点，剩 999,634 点，待收 1 包，完成灯灭。结束时关闭 UDP 并停掉发送端。

在 [界面文件](source/ltc2500.native.lvqml) 找到采样点数，再追踪 `receive_packets` 和 `decode_packets`。BIN 按到达顺序记录，CSV 保留原始索引。可以先改模拟器的缺包位置，预测空白会移到哪个窗口，再验证。

[English walkthrough](GUIDE.en.md) · [工程定义](source/ltc2500.native.project.json)

[← LabX Examples](../../README.md)

# 先组一帧，暂时不接串口

[虚拟台架与环境准备](../README.md) · [入口 VI](vi/BenchStFrame.vi) · [工程](app.project.json) · [前面板](panel.lvqml) · [事件代码](main.cdsl.c)

把功率、时间和重复次数编码成固定 95 字节。头部占 8 字节，28 行各 3 字节，最后是 00 0D 0A。

## 动手验证

设 power=60、seconds=10、count=1，按 encode，检查 length=95 和 190 个十六进制字符。再试 count=29，输出应清空且长度为 0。与 [vectors.py](../vectors.py) 的第一条向量逐字节比较。

使用 Windows LabVIEW 2025 64 位开发环境。涉及 I/O 时只允许隔离虚拟端口，勿连接设备。一次只打开一个工程，避免同名子 VI 混用。

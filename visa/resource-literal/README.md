[← LabX Examples](../../README.md)

# 选择器为何没有影响打开结果？

[虚拟台架与环境准备](../README.md) · [入口 VI](vi/BenchResourceLiteral.vi) · [工程](app.project.json) · [前面板](panel.lvqml) · [事件代码](main.cdsl.c)

打开函数直接使用字面量 VIRTUAL_ONLY，面板保留原生选择器。对照 [循环版](../resource-loop/main.cdsl.c) 的数据来源。

## 动手验证

先确认 VIRTUAL_ONLY 未分配。按 start，active 应保持关闭。在框图里追踪 Open 的输入来源，解释为什么修改选择器无法改变这个字面量。

使用 Windows LabVIEW 2025 64 位开发环境。涉及 I/O 时只允许隔离虚拟端口，勿连接设备。一次只打开一个工程，避免同名子 VI 混用。

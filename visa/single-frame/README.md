[← LabX Examples](../../README.md)

# 一次点击，一次完整事务

[虚拟台架与环境准备](../README.md) · [入口 VI](vi/BenchSingleFrame.vi) · [工程](app.project.json) · [前面板](panel.lvqml) · [事件代码](main.cdsl.c)

once 事件依次打开、配置、写、读和关闭。读缓冲区只有 4 字节，先判断驱动状态，后判断长度，最后才比较内容。

## 动手验证

用隔离虚拟串口对，启动对端时加 `--fault short --at 1`。点 once，若 LF 正常终止，收到 2 字节、status 为 −101。换新日志，用 wrong 重试应为 −102。

使用 Windows LabVIEW 2025 64 位开发环境。涉及 I/O 时只允许隔离虚拟端口，勿连接设备。一次只打开一个工程，避免同名子 VI 混用。

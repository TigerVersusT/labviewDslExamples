[← LabX Examples](../../README.md)

# 第十一次请求为何没有回复？

[虚拟台架与环境准备](../README.md) · [入口 VI](vi/BenchPoll.vi) · [工程](app.project.json) · [前面板](panel.lvqml) · [事件代码](main.cdsl.c)

start 持有会话，tick 以 500 ms 减去本轮耗时，至少延迟 1 ms。disconnect_demo 关闭后清零引用。

## 动手验证

按默认对端启动，点 start，观察 replies 到 10 后保持，下一次请求超时。点 stop，等至少 1.5 秒再 start，收到三个新回复后停止。用 [校验器](../check_poll.py) 验证日志，而非仅凭指示灯。

使用 Windows LabVIEW 2025 64 位开发环境。涉及 I/O 时只允许隔离虚拟端口，勿连接设备。一次只打开一个工程，避免同名子 VI 混用。

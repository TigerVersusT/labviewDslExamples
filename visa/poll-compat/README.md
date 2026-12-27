[← LabX Examples](../../README.md)

# 用 ready 管理会话生命周期

[虚拟台架与环境准备](../README.md) · [入口 VI](vi/BenchPollCompat.vi) · [工程](app.project.json) · [前面板](panel.lvqml) · [事件代码](main.cdsl.c)

这一版本用普通 String 传端口，并用 ready 避免访问关闭后的句柄。对照 [poll](../poll/main.cdsl.c) 的 VisaResource.text 与引用复位。

## 动手验证

按轮询步骤运行。活动时再点 start 不应重复打开。连续停止两次，等待至少 1.5 秒再连接。沿着 stop 和 shutdown 两个入口确认它们共用清理逻辑。

使用 Windows LabVIEW 2025 64 位开发环境。涉及 I/O 时只允许隔离虚拟端口，勿连接设备。一次只打开一个工程，避免同名子 VI 混用。

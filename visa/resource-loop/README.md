[← LabX Examples](../../README.md)

# 循环中的资源名与句柄

[虚拟台架与环境准备](../README.md) · [入口 VI](vi/BenchResourceLoop.vi) · [工程](app.project.json) · [前面板](panel.lvqml) · [事件代码](main.cdsl.c)

循环局部变量保存会话，VisaResource.text 向打开函数提供文本。运行即自动尝试两次，间隔包含 500 ms 等待。

## 动手验证

先确认 VIRTUAL_ONLY 未绑定任何资源。保持默认值，预期打开失败且状态为负。检查生成的文本输入控件。不要填真实端口。

使用 Windows LabVIEW 2025 64 位开发环境。涉及 I/O 时只允许隔离虚拟端口，勿连接设备。一次只打开一个工程，避免同名子 VI 混用。

[← LabX Examples](../../README.md)

# 四通道控制器 · Windows VISA 适配层

[虚拟台架](../README.md) · [可打开的 Pure G 版本](../controller-g/README.md) · [工程](app.project.json) · [面板](panel.lvqml) · [源码](main.cdsl.c)

此目录提供 Native DLL **源码**。Windows 适配层从 System32 加载与位数匹配的 VISA 驱动，解析入口点，保存资源管理器和会话。沿着 start → sample → stop 阅读，可以看到每次查询如何复用会话，以及退出时如何释放资源。采样事件可能等待 I/O 完成，连续点击不会让多个线程共享句柄。

在安装了匹配 NI-VISA 的 LabX 环境，用 `labx.cmd build <此工程的绝对路径> --backend native-dll` 重新生成。构建可能计费。本次未生成此版本的宿主 VI。请勿把另一个目录的 VI 与本工程的 DLL 混用。

按 [四路查询实验](../controller-g/README.md) 验证 0–3 和无效通道 4。若驱动缺少所需入口，检查 −127，打开失败时先核对位数和安装路径。只连接隔离虚拟端口。

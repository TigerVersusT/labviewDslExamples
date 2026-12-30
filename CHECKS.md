# 验证记录

[回到首页](README.md)

在仓库根目录运行 `python -B verify.py`。脚本使用标准库，核对下载文件与 [SHA-256 清单](SHA256SUMS.txt)。这能发现文件损坏或改动，无法验证发布者身份。编辑源码或在 LabVIEW 中重新保存文件会改变哈希。

| 范围 | 已核对 | 仍需在目标环境验证 |
|---|---|---|
| [双工位](dual-eol/README.md) | 核对公开版四个项目源码与原构建副本，随附 52 个 VI。合成序列重建一致。在 LabVIEW 2025 x64 预加载 Echo、DispatchDeviceC 和 RunnerRunnerC 后，已[实测五轮](dual-eol/recording.json) | 异机冷启动和并发时序 |
| [VISA](visa/README.md) | 7 个 Pure G 工程在 LabVIEW 2025 x64 生成，逐个核对入口路径和 ExecState=1。向量及合成轮询日志通过。用 Clang 编译 mock.py 中的测试，6 组 C 事件逻辑通过 | 未运行真实或虚拟串口 VI。DLL 控制器的业务代码编译通过，宿主 VI 因本机 COM 注册与活动实例不一致未生成 |
| [LTC Pure G](ltc-pure/README.md) | Python 回环实测正常组 2,733 包、1,000,000 点，缺包组 2,732 包、999,634 点 | 本次未运行 VI 端接收与绘图 |
| [单通道](ltc2500/README.md) 和 [三通道](sqdwave/README.md) | 主 VI 的 SHA-256 与各自通过的历史验收记录一致，按 VI 引用补入共享辅助 VI | 本次未在新机器复测 DLL 加载和完整依赖解析 |
| [XY](xy/README.md) | 核对原构建运行依赖清单内所有文件的哈希。动图来自 8 张已有前面板截图 | 未复测异机启动或硬件时序 |

三个历史 DLL 工程保留原来的相对目录，源码工程的头文件路径调整到本仓库的 contracts。模拟数据只用于演示和回归，不代表实际设备性能。

## RC25 · 框架源码

Windows x64 和 LabVIEW 25.1f0 x64。六个 CDSL 工程通过离线编译和 build-vi，重新打开后核对状态、队列、消息与退出。两条 Assembly 路径使用本机框架，原生 AF 检查单站、父子、六站共同运行、站 3 故障替换和修改业务。DQMH 7.1.2 示例使用同一纯软件模块的两个 ID，核对广播来源、独立停止及继续应答。只读取每条广播的 Module ID。其他版本、设备及 TestStand 联动不在此验证范围。

Run `python -B verify.py` after download. Check [expected results](frameworks/ENGLISH.md) on your own system.

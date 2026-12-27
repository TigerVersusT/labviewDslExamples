[← LabX Examples](../README.md)

# VISA 虚拟台架 · 从 95 字节到超时重连

| 工程 | 实验 | 后端 |
|---|---|---|
| [st-frame](st-frame/README.md) | 先组一帧，暂时不接串口 | Pure G |
| [single-frame](single-frame/README.md) | 一次点击，一次完整事务 | Pure G |
| [poll](poll/README.md) | 第十一次请求为何没有回复？ | Pure G |
| [poll-compat](poll-compat/README.md) | 用 ready 管理会话生命周期 | Pure G |
| [resource-loop](resource-loop/README.md) | 循环中的资源名与句柄 | Pure G |
| [resource-literal](resource-literal/README.md) | 选择器为何没有影响打开结果？ | Pure G |
| [controller-g](controller-g/README.md) | 在框图中验证四路查询与响应校验 | Pure G |
| [controller](controller/README.md) | 四路轮询前，先验证通道选择 | Native DLL 源码 |

## 三条命令看完整时序

在本目录使用 Python 3.10+，无需 LabVIEW 或串口。每次为日志选择新文件名。

```powershell
python -B vectors.py
python -B peer.py --log dry.jsonl
python -B check_poll.py dry.jsonl
```

`3F 30 0A` 发出，`4F 4B 30 0A` 返回。第 11 次请求被丢弃，安静一段时间后重新连接，接着收到三次回复。这里核对的是合成时间戳和字节序列。要对照实际代码，可在配好 MinGW-w64 GCC 的环境运行 `python mock.py`，用假时钟和模拟 I/O 测试事件函数。

## 再用 VI 做实验

使用 Windows LabVIEW 2025 64 位。涉及串口的示例还需相应 NI-VISA 串口支持。只用隔离的虚拟串口对，禁止真实设备，保持 VIRTUAL_ONLY 未分配。一次只打开一个工程，多个示例都有同名的 disconnect_demo.vi。先在 NI MAX 核对虚拟资源并关闭测试面板。

```powershell
python -m pip install pyserial
$peer = Read-Host "输入虚拟串口对的对端 COM 名"
python peer.py --virtual-port $peer --confirm-isolated-pair --log trial.jsonl
```

VI 的 port 填另一端对应的 `ASRL编号::INSTR`。参数为 9600、8N1、LF 终止和 300 ms 超时。按各工程步骤测试后，先停止客户端，再 Ctrl+C 结束对端。轮询实验可执行 `python check_poll.py trial.jsonl`。切换故障模式前新开日志。

重建时在 LabX 目录执行 `.\labx.cmd build <工程目录> --backend pure-g`。controller 改用 `native-dll`。编译可能计费。[详细故障表与英文手册](GUIDE.en.md)

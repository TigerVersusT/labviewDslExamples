[← LabX Examples](../README.md)

# 双工位 EOL · 原生 LabVIEW 运行实录

![双工位离线模拟工站实录](labview-eol.gif)

上图录自运行中的 LabVIEW 2021 SP1 32 位前面板。演示序列中，左侧第 20 步的模拟 WiFi 读数低于下限，首错显示 20，清理显示 4，累计执行 24 步。右侧独立完成。复测时左右分别完成 34 和 27 步。画面裁掉了窗口标题，略过部分初始化和输入过程，播放速度已调整。

## 公开教学版 · 两个工位会串号吗？

下方的源码和 VI 使用精简界面。完整工站的客户工程、设备库和原始测试序列未随仓库分发。

一条测试序列，两个并发工位。如果它们误用同一个引用，左边的序列号就可能出现在右边。这个公开教学版保留了并发调度、变量绑定、动态调用和失败轨迹。使用合成 MSEQ 和 Echo，未包含客户工艺、生产数据或设备库。

```mermaid
flowchart LR
  P[PairC 启动与汇总] --> A[RunnerC 左工位]
  P --> B[RunnerC 右工位]
  S[normal.mseq] --> A
  S --> B
  A --> C[DeviceC 绑定左侧 SN]
  B --> D[DeviceC 绑定右侧 SN]
  C --> E[Echo 独立克隆 A]
  D --> F[Echo 独立克隆 B]
```

## 第一次运行

用 Windows LabVIEW 2021 SP1 32 位开发环境打开 [StationPairC.vi](vi/PairC/StationPairC.vi)。先按运行箭头，`folder` 填本地 `dual-eol` 目录的绝对路径，末尾不加反斜杠。只使用可信目录，程序会动态加载其中的 VI。保持 `src=normal.mseq`、`dst=0` 和两条默认条码，点面板 Run 一次。

`done` 应加一，`code` 和 `status` 均为 0。重点看 `value` 的左右两段。

```text
DEMO0000000000000001/0/1/1/1/1.1+|DEMO0000000000000002/0/1/1/1/1.1+
```

每段依次记录条码、首个失败步骤、参数数、结果行数、变量写入数和匹配数，`.1+` 表示第一步完成。交换两个 20 字节条码再跑，输出应跟着互换。只看绿色状态会漏掉串号。

## 教学版实验 · 检查无效条码

[五轮实测记录](recording.json)来自教学版在 LabVIEW 2025 64 位下的独立测试。首轮使用短码检查输入校验，随后验证正常输入、交换条码、再次拦截和恢复。

交换条码后，把 left 设成 SHORT 并点击 Run。观察 done 增加、value 变为 invalid、code 为 0、status 为 3。[run 函数](PairC/main.cdsl.c)在调用 TwinsPairC 前检查两个条码是否都为 20 字节。检查失败时没有发起调用，io 仍为 0，HealthPairC 对 invalid 返回 3。恢复原条码再运行即可。

## 沿着一次调用读四个工程

| 模块 | 跟踪任务 | 生成结果 |
|---|---|---|
| [PairC](PairC/main.cdsl.c) | 在 [Assembly](PairC/unit0.lvasm) 中找创建两份引用、并发启动、等待和释放的位置 | [调度 VI](vi/PairC/StationPairC.vi) |
| [RunnerC](RunnerC/main.cdsl.c) | 解析变量与 26 张表，把 SN 送入参数，结果回写 last | [执行 VI](vi/RunnerC/StationRunnerC.vi) |
| [DeviceC](DeviceC/main.cdsl.c) | 按白名单、方向和标签定位端口，写入并读回后调用 | [绑定 VI](vi/DeviceC/StationDeviceC.vi) |
| [Mocks](Mocks/echo.lvasm) | 对照 serial 与 `$return`，检查预分配重入设置 | [Echo.vi](vi/Mocks/Echo.vi) |

`!call1096` 先查重入和同名 VI，`!call1055` 查控件方向和标签，`!path` 先查目录。用 [stage.py](stage.py) 的 `recipe()` 理解二进制格式。运行 `python stage.py ../fresh-demo --sample-only` 可在新目录重建样例，无需 LabVIEW。修改后用 LabX Pure G 分别重建 Mocks、DeviceC、RunnerC 和 PairC，再执行 `python stage.py ../new-build` 校验并组装新目录。

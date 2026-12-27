[← LabX Examples](../README.md)

# 五菱 EOL 迁移案例 · 两个工位会串号吗？

一条测试序列，两个并发工位。如果它们误用同一个引用，左边的序列号就可能出现在右边。这个公开教学版保留了并发调度、变量绑定、动态调用和失败轨迹。使用合成 MSEQ 和 Echo，未包含客户工艺、生产数据或设备库。案例名称仅说明迁移背景。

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

## 沿着一次调用读四个工程

| 模块 | 跟踪任务 | 生成结果 |
|---|---|---|
| [PairC](PairC/main.cdsl.c) | 在 [Assembly](PairC/unit0.lvasm) 中找创建两份引用、并发启动、等待和释放的位置 | [调度 VI](vi/PairC/StationPairC.vi) |
| [RunnerC](RunnerC/main.cdsl.c) | 解析变量与 26 张表，把 SN 送入参数，结果回写 last | [执行 VI](vi/RunnerC/StationRunnerC.vi) |
| [DeviceC](DeviceC/main.cdsl.c) | 按白名单、方向和标签定位端口，写入并读回后调用 | [绑定 VI](vi/DeviceC/StationDeviceC.vi) |
| [Mocks](Mocks/echo.lvasm) | 对照 serial 与 `$return`，检查预分配重入设置 | [Echo.vi](vi/Mocks/Echo.vi) |

`!call1096` 先查重入和同名 VI，`!call1055` 查控件方向和标签，`!path` 先查目录。用 [stage.py](stage.py) 的 `recipe()` 理解二进制格式。运行 `python stage.py ../fresh-demo --sample-only` 可在新目录重建样例，无需 LabVIEW。修改后用 LabX Pure G 分别重建 Mocks、DeviceC、RunnerC 和 PairC，再执行 `python stage.py ../new-build` 校验并组装新目录。

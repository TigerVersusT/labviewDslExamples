# NI Actor Framework · 六工位故障替换

提示词示例：“请用 Assembly 从源码生成六个原生 NI Actor，给每站独立的请求 ID 和应答队列。让第 3 站报告故障，停止并替换它，其他五站继续运行。”

本例只用 Assembly。打开一个空闲的 LabVIEW 25.1f0 x64 实例，确保有 VI Scripting、随附的 NI Actor Framework 和面向对象示例。关闭自己的工程后再操作。请勿并行运行两个副本。

## 从源码生成

从解压后的 `labx skill` 目录运行。脚本把源码复制到新目录。每次生成都使用新输出路径。project-plan 仅编译，project-build 重新编译并生成 VI，无需云端凭据。

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$work = Join-Path $env:TEMP ('Actors-' + [guid]::NewGuid())
Copy-Item -Recurse .\examples\frameworks\af $work
.\labx.cmd project-plan "$work\Recover6.lvasm" --out "$work\plan" --labview-dir $lv
if ($LASTEXITCODE) { throw 'Review the Assembly diagnostic' }
.\labx.cmd project-build "$work\Recover6.lvasm" --out "$work\original" --labview-dir $lv
~~~

保存整个输出目录。冷重开时用同版本新会话打开 `original\vi\Recover6.vi`。只打开同一份工程的类和 VI，避免同名类型交叉加载。默认值使用模拟输入。运行后检查 Reply 的 ID、结果、开始与结束时钟、故障码，以及每站 Expired、Transport 和 Stop。

| 源码 | 入口 | 预期 |
|---|---|---|
| [单站](One.lvasm) | Single.vi | 输入 12 得到 24，超时为假，通信与停止无错 |
| [父子](Family.lvasm) | Family.vi | 父 Actor 与子 Actor 传递消息，输入 12 得到 30，即 (12 + 3) × 2 |
| [六工位](Recover6.lvasm) | Recover6.vi | 样本 11、12、−7、14、15、16 对应结果 22、24、−14、28、30、32。第 3 站报告 4103。替换站 S3R 样本 17 对应 34。Old address 应返回 1556，表示旧地址已失效 |
| [修改后的业务](offset/Recover6.lvasm) | Recover6.vi | 改成采样值加 5，11 得 16，17 得 22。故障规则和替换过程保留 |

用同一命令换入表中其他源码，并指定另一新目录。对六站结果，把开始和结束毫秒计数相对首站起始值按 32 位回绕换算，最早结束减最晚开始应大于零。用 S3R 替换 S3 再算一次。两次都为正才能确认共同运行区间。

## 修改和排错

从 RequestDo 的 gain 节点开始，比较两份 Recover6 的第二根输入线。调整 offset 常量，保存后用 project-build 重建。每站 Channel 必须唯一。请求 ID 用于区分应答。新增消息时检查消息类的 Do.vi 覆盖、连接器和父类身份。

若报会话不一致，请检查所选安装、LabVIEW 位数、当前实例和 COM 绑定，不要修改注册或自动确认弹窗。若生成失败，先保留 result.json 检查失败步骤。实际时钟受主机负载影响。该例不含硬件与 TestStand，不代表全部 NI AF 接口。

# 生产者消费者 · Producer and consumer

可以这样提问：“用队列缓冲 8 条读数，收到结束标记后排空退出。保留可编辑的 CDSL 和面板，在新目录生成。”

完整源码见 [main.cdsl.c](main.cdsl.c)、[panel.lvqml](panel.lvqml) 和 [工程声明](app.project.json)。在 Windows 的 LabVIEW 25.1 x64 启用 VI Scripting，按[首次使用](../RC25.md)配置云编译。无需另装第三方框架。本例使用纯软件输入。每次只运行一份，避免同名队列互相影响。

从解压后的 `labx skill` 目录执行，选择一个尚不存在的目标目录。云编译前确认授权和费用。

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$project = Join-Path $env:TEMP ('LabX-producer-consumer-' + [guid]::NewGuid())
Copy-Item -Recurse .\examples\frameworks\producer-consumer $project
.\labx.cmd check $project --backend pure-g --labview-dir $lv
if ($LASTEXITCODE) { throw 'Check failed' }
.\labx.cmd build $project --backend pure-g --labview-dir $lv
~~~

打开输出中的入口 VI，运行并查看面板。sent 和 backlog 均为 9，包含 1 个停止标记。consumed 为 8，sum 为 36，两个错误码都为 0。

**改业务**　将样本 k 改为 k*2，保持停止标记 −1，重建后 sum 为 72。只改新目录里的源码，然后重跑 check 和 build。

**排查**　若没有读数，先核对队列名称、容量和 ready，再检查超时。 若出现结果未知，先检查 LabVIEW 和 build.log，勿重复提交。

# 状态机 · State machine

可以这样提问：“建立一个有上下限检查、故障分支和统一清理的测试流程。保留可编辑的 CDSL 和面板，在新目录生成。”

完整源码见 [main.cdsl.c](main.cdsl.c)、[panel.lvqml](panel.lvqml) 和 [工程声明](app.project.json)。在 Windows 的 LabVIEW 25.1 x64 启用 VI Scripting，按[首次使用](../RC25.md)配置云编译。无需另装第三方框架。本例使用纯软件输入。每次只运行一份，避免同名队列互相影响。

从解压后的 `labx skill` 目录执行，选择一个尚不存在的目标目录。云编译前确认授权和费用。

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$project = Join-Path $env:TEMP ('LabX-state-machine-' + [guid]::NewGuid())
Copy-Item -Recurse .\examples\frameworks\state-machine $project
.\labx.cmd check $project --backend pure-g --labview-dir $lv
if ($LASTEXITCODE) { throw 'Check failed' }
.\labx.cmd build $project --backend pure-g --labview-dir $lv
~~~

打开输出中的入口 VI，运行并查看面板。输入 12，trace 为 124 且 result 为 1。输入 −1，trace 为 1234 且 result 为 −1。两次 cleaned 均为真。

**改业务**　把上限 20 改为 10，重建后 12 应走故障分支。只改新目录里的源码，然后重跑 check 和 build。

**排查**　若 trace 缺少 4，检查 FAULT 到 CLEANUP 的转移。 若出现结果未知，先检查 LabVIEW 和 build.log，勿重复提交。

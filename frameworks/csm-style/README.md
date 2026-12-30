# CSM 风格模块通信 · Module messaging

可以这样提问：“用两个模块演示异步更新、订阅、取消订阅和同步读取。保留可编辑的 CDSL 和面板，在新目录生成。”

完整源码见 [main.cdsl.c](main.cdsl.c)、[panel.lvqml](panel.lvqml) 和 [工程声明](app.project.json)。在 Windows 的 LabVIEW 25.1 x64 启用 VI Scripting，按[首次使用](../RC25.md)配置云编译。无需另装第三方框架。本例使用纯软件输入。每次只运行一份，避免同名队列互相影响。

从解压后的 `labx skill` 目录执行，选择一个尚不存在的目标目录。云编译前确认授权和费用。

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$project = Join-Path $env:TEMP ('LabX-csm-style-' + [guid]::NewGuid())
Copy-Item -Recurse .\examples\frameworks\csm-style $project
.\labx.cmd check $project --backend pure-g --labview-dir $lv
if ($LASTEXITCODE) { throw 'Check failed' }
.\labx.cmd build $project --backend pure-g --labview-dir $lv
~~~

打开输出中的入口 VI，运行并查看面板。第一次通知 update 为 12，取消订阅后再加 7，answer 与 serverValue 为 19，afterUnsubscribe 为 0。两项错误码都为 0。

**改业务**　把取消订阅后的增量改为 9，重建后 answer 为 21，update 仍为 12。只改新目录里的源码，然后重跑 check 和 build。

**排查**　−21 表示应答或通知数量异常。检查订阅与取消订阅相对更新的顺序。 若出现结果未知，先检查 LabVIEW 和 build.log，勿重复提交。

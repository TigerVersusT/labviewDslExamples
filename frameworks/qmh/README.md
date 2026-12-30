# 队列消息处理 · Queued message handler

可以这样提问：“用定时事件入队，独立处理普通消息、错误消息和退出消息。保留可编辑的 CDSL 和面板，在新目录生成。”

完整源码见 [main.cdsl.c](main.cdsl.c)、[panel.lvqml](panel.lvqml) 和 [工程声明](app.project.json)。在 Windows 的 LabVIEW 25.1 x64 启用 VI Scripting，按[首次使用](../RC25.md)配置云编译。无需另装第三方框架。本例使用纯软件输入。每次只运行一份，避免同名队列互相影响。

从解压后的 `labx skill` 目录执行，选择一个尚不存在的目标目录。云编译前确认授权和费用。

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$project = Join-Path $env:TEMP ('LabX-qmh-' + [guid]::NewGuid())
Copy-Item -Recurse .\examples\frameworks\qmh $project
.\labx.cmd check $project --backend pure-g --labview-dir $lv
if ($LASTEXITCODE) { throw 'Check failed' }
.\labx.cmd build $project --backend pure-g --labview-dir $lv
~~~

打开输出中的入口 VI，运行并查看面板。定时事件依次提交 7、−2 和 0。processed 为 2，result 为 21，errorCode 为预设的 −2，dispatchError 为 0。

**改业务**　把 7 改成 9，重建后 result 为 27。只改新目录里的源码，然后重跑 check 和 build。

**排查**　−99 表示等待消息超时。先核对 timer 1 注册和入队返回值。 若出现结果未知，先检查 LabVIEW 和 build.log，勿重复提交。

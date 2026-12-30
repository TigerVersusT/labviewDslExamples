# DQMH 风格双循环 · Request and reply

可以这样提问：“用基础队列实现消息循环，写入后发首条通知，读取应答并测试超时释放。保留可编辑的 CDSL 和面板，在新目录生成。”

完整源码见 [main.cdsl.c](main.cdsl.c)、[panel.lvqml](panel.lvqml) 和 [工程声明](app.project.json)。在 Windows 的 LabVIEW 25.1 x64 启用 VI Scripting，按[首次使用](../RC25.md)配置云编译。无需另装第三方框架。本例使用纯软件输入。每次只运行一份，避免同名队列互相影响。

从解压后的 `labx skill` 目录执行，选择一个尚不存在的目标目录。云编译前确认授权和费用。

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$project = Join-Path $env:TEMP ('LabX-dqmh-style-' + [guid]::NewGuid())
Copy-Item -Recurse .\examples\frameworks\dqmh-style $project
.\labx.cmd check $project --backend pure-g --labview-dir $lv
if ($LASTEXITCODE) { throw 'Check failed' }
.\labx.cmd build $project --backend pure-g --labview-dir $lv
~~~

打开输出中的入口 VI，运行并查看面板。stored、reply、firstBroadcast 均为 37。第二次空读等待 100 毫秒，expired 为真，两个错误码为 0。

**改业务**　将 write 的初值改为 62，重建后这三项都应为 62。只改新目录里的源码，然后重跑 check 和 build。

**排查**　若首条通知丢失，先确保订阅者在写入前持有队列。此例为单订阅者。 若出现结果未知，先检查 LabVIEW 和 build.log，勿重复提交。

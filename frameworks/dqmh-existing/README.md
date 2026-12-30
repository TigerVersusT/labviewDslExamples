# 通过公开 VI 调用已有 DQMH 模块

提示词示例：“在新目录为已安装的纯软件 Cloneable 模块编写 Assembly 客户端。验证两个 ID 的广播来源不同，停止 A 后 B 还能发送并应答。保留原工程。”

需要 Windows、LabVIEW 25.1f0 x64、VI Scripting 和 DQMH 7.1.2 的 Delacor QMH 工程模板。用一个空闲的对应版本实例。示例提供 [Twins.lvasm](Twins.lvasm) 和[相对路径声明](Twins.json)。模板由本机安装提供，脚本只复制模板到隔离目录。禁止把该命令直接指向生产模块或有设备动作的示例。

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$template = Join-Path $lv 'ProjectTemplates\Source\Delacor\Delacor QMH\Project Template'
if (!(Test-Path "$template\Delacor QMH Project Template.lvproj")) { throw 'Install the DQMH project template first' }
$work = Join-Path $env:TEMP ('Twins-' + [guid]::NewGuid())
Copy-Item -Recurse .\examples\frameworks\dqmh-existing $work
Copy-Item -Recurse $template "$work\src"
.\labx.cmd project-plan "$work\Twins.lvasm" --imports "$work\Twins.json" --out "$work\plan" --labview-dir $lv
if ($LASTEXITCODE) { throw 'Review the module interface' }
.\labx.cmd project-build "$work\Twins.lvasm" --imports "$work\Twins.json" --out "$work\generated" --labview-dir $lv
~~~

冷重开 `generated\vi\Twins.vi` 后运行。保留整个工作目录，生成的 VI 引用本地模块。Start 和 Sync 取得两个独立 ID，注册 Did Something 事件。分别发送消息，按 Module ID 检查广播。A 完成同步应答后执行等待式停止，再向 B 发送第三条消息，读取 B 的应答并停止它。

- idA 与 idB 应不同。senderA 等于 idA，senderB 和 senderAfter 都等于 idB。
- 观察 valueA、valueB，示例以 2 和 5 为请求参数，回值带模拟变化。所有 expired 和 timed 指示均为假，Status 无错。
- 修改 textA、textB 或两个数值常量。用新的输出目录重建。接入自己的纯软件模块时，先核对公开 API 的连接器、方向、类型定义和同步约定，再同步修改声明与接线。

接口不匹配时检查 DQMH 版本、库路径及工程相对位置。遇到超时，先确认同步和消息目标以及旧实例是否退出。不要并行运行两个客户端。该模板按 ID 读取广播，未验证在同一事件帧取多个字段。新建不依赖官方库的示例见[基础双循环](../dqmh-style/README.md)。

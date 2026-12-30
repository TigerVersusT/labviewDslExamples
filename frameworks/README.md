# 框架示例 · Framework examples

[English guide](ENGLISH.md)

先按[安装说明](RC25.md)选好环境。从新目录开始，保留已有工程。普通业务优先 CDSL，已有模块通过公开接口调用。每个目录内有完整源码、提示词、命令、预期和修改练习。

| 场景 | 入口 | 语言 |
|---|---|---|
| 建立一个有上下限检查、故障分支和统一清理的测试流程。 | [状态机 · State machine](state-machine/README.md) | CDSL |
| 用队列缓冲 8 条读数，收到结束标记后排空退出。 | [生产者消费者 · Producer and consumer](producer-consumer/README.md) | CDSL |
| 用定时事件入队，独立处理普通消息、错误消息和退出消息。 | [队列消息处理 · Queued message handler](qmh/README.md) | CDSL |
| 从 Init 开始，插入带参数的测试步骤，然后执行翻倍并退出。 | [JKI 风格字符串队列 · String state queue](jki-style/README.md) | CDSL |
| 用两个模块演示异步更新、订阅、取消订阅和同步读取。 | [CSM 风格模块通信 · Module messaging](csm-style/README.md) | CDSL |
| 用基础队列实现消息循环，写入后发首条通知，读取应答并测试超时释放。 | [DQMH 风格双循环 · Request and reply](dqmh-style/README.md) | CDSL |
| 调用已有模块并区分两份实例 | [DQMH Cloneable](dqmh-existing/README.md) | Assembly |
| 单站、父子、六工位和故障替换 | [NI Actor Framework](af/README.md) | Assembly |

JKI、CSM 和 DQMH 风格模板演示基础通信模式。原生 AF 和已有 DQMH 的构建需要安装相应组件。所有路径使用模拟数据。

[← LabX Examples](../../README.md)

# 四路查询 · 在 G 框图里追踪一个字节

[虚拟台架](../README.md) · [入口 VI](vi/BenchControllerG.vi) · [事件源码](main.cdsl.c) · [面板](panel.lvqml) · [工程](app.project.json)

这是本仓库根据 [DLL 控制器](../controller/README.md) 改写的 Pure G 版本。端口、会话状态和响应校验保留在同一工程，VISA 操作由编译器生成 G 节点。打开 `query` 对应逻辑，跟踪 `tx[1]`，它把 0–3 变成 ASCII 数字。回包第三字节必须等于这个数字，长度正确的错误通道响应也要丢弃。

## 验证边界

只用隔离虚拟串口。运行后、连接前按 sample，应看到 −105。在台架命令末尾加 `--fault ok`，选正确的虚拟客户端资源并点 start。依次输入通道 0、1、2、3，每次点 sample。成功时 last 跟随输入，最终 replies=4。输入 4 应得到 −104，对端日志没有新请求。最后按 stop 再结束。

换新日志，用 `--fault wrong --at 1` 重试，第一帧应报告 −102。比较 [peer.py](../peer.py) 构造的响应和接收条件，解释为什么 replies 不应增长。

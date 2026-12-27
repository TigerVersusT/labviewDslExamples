[← LabX Examples](../README.md)

# 用一张 XY 图看相位，用三张时域图找原因

![八帧实拍，模拟信号在 XY 图和右侧时域图同步变化](live.gif)

左侧曲线向右走时，X 和 Y 分别在做什么？选一条彩色曲线，在右侧同色小图中对照灰色 X 和彩色 Y。两种视图来自同一帧。

## 跑起来

1. 保留本目录的 `labview` 层级。使用 Windows 上 LabVIEW 2026 64 位开发环境。先在本目录执行 `python -m pip install numpy` 和 `python source/simulator.py --channels 3`。
2. 打开 [Main_2094b3e40c35bb35.vi](labview/output/labx-xy-promo-r5/vi/Main_2094b3e40c35bb35.vi) 并运行。模拟器仅监听本机 TCP 17620 端口。试试「Auto 自动适应」与「通道侧栏」。
3. 停止 VI 和模拟器。把通道数改成 8 再启动，切换到 CH 7–8，观察最后一页如何处理空位。结束时用 Ctrl+C 停止模拟器。

## 从数据到面板

[模拟器](source/simulator.py) 每帧发送 20 字节小端头、一个 X 数组和每通道一个 Y 数组。每路 10,000 点，间隔 80 µs。三路负载是 160,000 字节，另加帧头。[接收器](source/receiver.c) 处理字节流，[显示逻辑](source/application.cdsl.c) 用 `VIEW_POINTS` 把单次绘制控制在 768 点。采样间隔决定横轴，发送间隔决定动画刷新，两者可以独立变化。

![LVQML 中的通道选项和 XY 图声明](cursor.png)

打开 [xy.lvqml](source/xy.lvqml)，找到 `xMode: "explicit"` 和 `plotColors`。练习把第二路改为紫色，同时更新对应小图，再重建并检查两处颜色是否一致。当前附带的是历史构建，直接编辑文本不会修改已有 VI。

[完整前面板](panel.jpg) · [另一帧界面](diagram.jpg) · [工程定义](source/xy.project.json)

[← LabX Examples](../README.md)

# 单通道采集 · 一百万点和一万个可见点

![协议自检导出的图像](selftest.png)

用 LabVIEW 2026 Q1 32 位打开 [主 VI](labview/output/ltc2500-nov29-final/Main_52844437196e5786_038e9c0ab721.vi)。运行后点「演示1秒」，无需打开 UDP。演示信号是 1 kHz，整段有 1,000,000 点。把显示时间窗改为 10 ms，显示点数应变成 10,000，采样总数保持不变。

## 读代码时跟着一个按钮走

在 [LVQML](source/ltc2500.lvqml) 搜索 `sim1s`，到 [CDSL](source/application.cdsl.c) 查找同名事件，再看 [adc_core.c](source/adc_core.c) 中的采集缓存和绘图。界面、交互和底层数据处理可以分别审查。[验收文件](source/ltc2500.acceptance.json) 把显示点数和总点数写成两条独立断言。

在文件页先把默认路径改为自己的可写目录，为 CSV 和 PNG 各选一个不存在的文件。移动游标后各导出一次。PNG 记录当前窗口和游标，CSV 保存整段。想在程序框图里直接追踪 UDP 接收与解码，请看 [Pure G 版](../ltc-pure/README.md)。

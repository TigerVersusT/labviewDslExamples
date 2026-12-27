[← LabX Examples](../README.md)

# 三路波形联动 · 放大一处，追踪同一时刻

![三路波形在同一时间窗内对齐](panel.jpg)

ADC 出现尖峰时，解调和积分输出是否同时变化？在上图缩小时间窗，再看下面两张图。三条信号的量程不同，比较时需要对齐的是时间。

## 不接板卡的实验

在 LabVIEW 2026 Q1 32 位中打开 [主 VI](labview/output/sqdwave-nov29-final/Main_686b6c760621d473_f1f026784600.vi)，保留整个目录。运行后点「模拟1秒」，不要启动真实采集。框选一段 ADC 波形，检查三图的起止时间。点「恢复整段波形」，再从积分图反向验证。

[界面](source/sqdwave.lvqml) 定义三张图。[事件代码](source/application.cdsl.c) 的 `push_axes` 对三张图应用同一对 X 边界，Y 边界按通道取值。[采集核心](source/wave_core.c) 管理数据和导出任务，[NPZ 写入器](source/npz_write.c) 单独处理文件布局。

## 缩放会改变导出数据吗？

在同一次模拟采集里，缩放前后用两个全新文件名保存 NPZ，等待各自保存完成。把下面的 Python 脚本放在文件旁运行。若每个数组都一致，两次操作改变的只是视窗。

```python
import numpy as np
with np.load("full.npz") as a, np.load("zoom.npz") as b:
    assert set(a.files) == set(b.files)
    for key in ("sample_rate", "sample_index", "adc", "demod", "integral"):
        np.testing.assert_array_equal(a[key], b[key])
    print(len(a["sample_index"]))
```

[验收步骤](source/sqdwave.acceptance.json) 还给出了 8 点协议自检、CSV/NPZ 保存和窗口伸缩的判据。试着向 AI 提要求「增加一个只导出选区的按钮，保留现有整段导出」，再用上面的实验检查旧行为。

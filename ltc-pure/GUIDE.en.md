# LTC2500 single-channel UDP capture in LabVIEW

This example pairs a text project with its generated, editable G diagrams. The local sender emulates the FPGA side of this particular application protocol. You do not need an ADC board or a LabX account to inspect the VIs or run the loopback example.

## Inspect first

Extract the whole ZIP. Keep the three files in `vi/` together. Use the LabVIEW development environment. The supplied VIs were saved and tested on Windows with LabVIEW 2026 Q3 (26.3.1, 64-bit). Earlier LabVIEW releases may be unable to open them.

1. Open `vi/volts.vi` and press Ctrl+E to see the diagram. Compare it with `volts()` in `source/application.native.cdsl.c`. For an unsigned input of 2147483648, the expected result is −4.096 V.
2. Open `vi/send_command.vi` to inspect the command queue. Run the main VI for the demonstration.
3. Open `vi/Ltc2500NativeCapture.vi`. Compare its UDP receive and decode loops with `receive_packets()` and `decode_packets()`. The two loops start in `app_init()`.

## Run one second on localhost

Use Python 3.10 or newer for the external simulator. It uses only the standard library. The VI runs in LabVIEW and needs no application DLL or Python node. Run only one instance of the example at a time.

1. From the extracted `ltc-pure` directory, start the sender with `python source/simulate_fpga.py`. Leave it running.
2. Run the main VI. **Before opening UDP or starting a capture**, replace the default FPGA address with `127.0.0.1`. Use two different ports. Set local UDP to `1234` and the FPGA destination to `1235`. Select `1 s`. The sender waits for commands from the VI.
3. Create a writable folder such as `C:\Temp\LTCdemo`. Enter a full, unused path such as `C:\Temp\LTCdemo\complete.bin` in the archive field. Confirm edits by clicking outside each field. **The VI replaces existing destination files. Use separate new paths for BIN, CSV and PNG.**
4. Click 打开 UDP (Open UDP), then 开始采集 (Start capture). Expect 2,733 unique packets, 1,000,000 samples and the complete LED on. The last packet contributes 88 samples. The 4,000,000-byte BIN holds payloads in arrival order. Use the CSV for ordered data.
5. The default plot shows the last 4,096 sample positions. To reproduce `examples/waveform.png`, enter 0 in the window start field (ms) and click 查看波形 (Show waveform). Enter full CSV and PNG file paths in the bottom row, then use their respective export buttons. Allow roughly 40 MB for the one-second CSV. Its columns are sample index, time (s), signed ADC code and voltage (V).
6. Click 关闭 UDP (Close UDP) after acquisition ends and stop the sender with Ctrl+C.

## Reproduce a missing packet

Start `python source/drop_one.py` in place of the first sender. Keep the same localhost settings and one-second duration. Pick a new archive path such as `gap.bin` in the same folder. Open UDP and start again. Leave the plot on the last window. If necessary, set window start to −1 and click Show waveform.

The sender skips packet 2731 (zero-based). After timeout, expect 999,634 samples, one outstanding packet and the complete LED off. See `examples/gap.png`. The last window begins at 0.995904 s. Within it, offsets 3642 through 4007 inclusive are NaN. The CSV writer skips missing rows and preserves the original sample indices. Close UDP before ending the demo.

If the local port is busy, change only the local port to another unused port. If extra packets go missing, check CPU load, loopback settings and the two port values. The one-second rate describes a software simulation, not a physical ADC benchmark.

## Panel key

| Panel label | Meaning |
| --- | --- |
| 本地 UDP 端口 | Local UDP port |
| FPGA 地址 / 端口 | Destination address and port |
| 采集缓存文件 | Archive file path |
| 有效包 / 异常包 / 重复包 | Unique / malformed / duplicate packets |
| 采样点数 / 待收包 | Sample count / outstanding packets |
| 采集完成 / 正在接收 | Complete / receiving |
| 停止采集 | Stop capture |
| 导出 CSV / 导出 PNG | Export CSV / export PNG |

## Source and rebuild scope

`source/ltc2500.native.project.json` identifies the LVQML panel and CDSL entry file. They are inputs to the LabX Pure G compiler. The compiler supplies API headers and generates the panel bindings. A regular C compiler alone cannot rebuild the VIs. The compiler, its runtime tools and any account credentials are outside this example. If rebuilding with LabX, explicitly select `--backend pure-g` and use a fresh output directory. Manual changes to the VIs do not propagate back into the text files.

The original simulator is unchanged. The optional `drop_one.py` wrapper selects the missing sequence for this test. The two PNGs are exports of different display windows. File hashes are listed in `../SHA256SUMS.txt`.

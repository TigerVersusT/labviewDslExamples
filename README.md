# LabX Examples | Generate LabVIEW VIs from text

**[LabX website](https://122.51.97.68/)** · English · [简体中文](CHINESE.md) · [GitHub](https://github.com/TigerVersusT/labviewDslExamples) · [Gitee](https://gitee.com/smolensk/labview-dsl-examples) · [Download ZIP](https://github.com/TigerVersusT/labviewDslExamples/archive/refs/heads/main.zip)

[Eight framework examples](frameworks/ENGLISH.md) · RC25 · CDSL, DQMH and NI Actor Framework

**Two stations, 34 and 27 steps. What happens when one fails?** Watch a LabX-generated Pure G application running in LabVIEW 2021 SP1.

[![LabVIEW front panel recording of a dual-station end-of-line test with two live measurement tables, independent timers, failure cleanup and a successful retest](dual-eol/labview-eol.gif)](dual-eol/labview-eol.gif)

At step 20, the left station reads **−66 dBm** against a **−65 dBm** limit. It runs four cleanup steps while the right station finishes all 27 steps. With the left input changed to **−43 dBm**, both pass.

This is a screen recording of the full offline simulator with anonymized inputs. The [downloadable teaching example](dual-eol/README.md) uses a smaller panel and synthetic Echo calls to demonstrate parallel dispatch and result checking.

## How LabX generates LabVIEW VIs

LabX generates LabVIEW virtual instruments (VIs) from text projects. **LVQML** describes the front panel. **CDSL** defines event handlers and application logic. The **Pure G** backend generates editable LabVIEW block diagrams. The **Native DLL** backend pairs a LabVIEW host VI with compiled application code.

This repository puts the source files beside the generated VIs. You can review a change in Git, ask an AI coding assistant to edit a specific handler, then open the result in LabVIEW and test the behavior.

## LabVIEW example index

Each row links to readable source and the generated entry VI. Download the full project before opening a VI so that its dependencies stay together.

| Example | Source and walkthrough | Entry VI | Windows LabVIEW |
|---|---|---|---|
| Dual-station end-of-line (EOL) testing | [Parallel dispatch](dual-eol/PairC/main.cdsl.c), [MSEQ parser](dual-eol/RunnerC/main.cdsl.c), [station guide](dual-eol/README.md) | [StationPairC.vi](dual-eol/vi/PairC/StationPairC.vi) | 2021 SP1 32-bit |
| NI-VISA serial communication | [Polling and reconnect](visa/poll/main.cdsl.c), [virtual bench guide](visa/GUIDE.en.md) | [BenchPoll.vi](visa/poll/vi/BenchPoll.vi) | 2025 64-bit |
| LTC2500 single-channel UDP acquisition in Pure G | [Packet decoder](ltc-pure/source/application.native.cdsl.c), [loopback guide](ltc-pure/GUIDE.en.md) | [Ltc2500NativeCapture.vi](ltc-pure/vi/Ltc2500NativeCapture.vi) | 2026 Q3 64-bit |
| LTC2500 waveform capture with a native DLL | [Acquisition buffer](ltc2500/source/adc_core.c), [cursor and export guide](ltc2500/README.md) | [Main VI](ltc2500/labview/output/ltc2500-nov29-final/Main_52844437196e5786_038e9c0ab721.vi) | 2026 Q1 32-bit |
| SQDWave synchronized three-channel plots | [Axis synchronization](sqdwave/source/application.cdsl.c), [CSV and NPZ guide](sqdwave/README.md) | [Main VI](sqdwave/labview/output/sqdwave-nov29-final/Main_686b6c760621d473_f1f026784600.vi) | 2026 Q1 32-bit |
| Multichannel XY graph over TCP | [Channel paging](xy/source/application.cdsl.c), [viewer guide](xy/README.md) | [Main VI](xy/labview/output/labx-xy-promo-r5/vi/Main_2094b3e40c35bb35.vi) | 2026 64-bit |

## Start with Python, without LabVIEW or hardware

Run these commands from the repository root with Python 3.10 or later. The UDP test uses localhost. The VISA test uses synthetic timestamps and opens no serial port. Choose a fresh log filename each time.

```powershell
python -B verify.py
python -B ltc-pure/source/check_loopback.py
python -B visa/vectors.py
python -B visa/peer.py --log dry.jsonl
python -B visa/check_poll.py dry.jsonl
```

- **UDP packet loss.** The complete run receives 2,733 packets and 1,000,000 samples. Skipping sequence 2731 removes 366 samples. The receiver counts 999,634 samples.
- **VISA timeout recovery.** The trace contains ten successful replies, a dropped response, a quiet interval, a reconnect and three more replies.

These checks exercise the simulators and reference code. They do not execute the VIs.

## Compare a CDSL function with its LabVIEW block diagram

Open [volts.vi](ltc-pure/vi/volts.vi) and press **Ctrl+E**. Find the comparison, subtraction and scaling operations from [application.native.cdsl.c](ltc-pure/source/application.native.cdsl.c).

```c
static double volts(uint32_t word) {
    double code = (double)word;
    if (word >= 0x80000000u) code -= 4294967296.0;
    return code * (4.096 / 2147483648.0);
}
```

The unsigned input `2147483648` represents the most negative signed 32-bit code. Expect **−4.096 V**. Next, follow the [UDP walkthrough](ltc-pure/GUIDE.en.md) to see how the main VI handles missing samples.

[![Two exported LTC2500 waveform windows alternating between a complete capture and a gap caused by a missing UDP packet](ltc-pure/windows.gif)](ltc-pure/GUIDE.en.md)

The first image shows the beginning of a complete capture. The second shows the end of a capture with one missing packet. The gap preserves the time occupied by the missing samples.

## Find a VISA example by task

| Task | Project |
|---|---|
| Encode a 95-byte frame offline | [st-frame](visa/st-frame/main.cdsl.c) |
| Open, configure, write, read and close once | [single-frame](visa/single-frame/main.cdsl.c) |
| Poll every 500 ms and recover after a timeout | [poll](visa/poll/main.cdsl.c) and [poll-compat](visa/poll-compat/main.cdsl.c) |
| Compare text inputs with a fixed VISA resource name | [resource-loop](visa/resource-loop/main.cdsl.c) and [resource-literal](visa/resource-literal/main.cdsl.c) |
| Query four channels and reject an invalid channel | [Pure G source](visa/controller-g/main.cdsl.c), [BenchControllerG.vi](visa/controller-g/vi/BenchControllerG.vi), [Windows DLL source](visa/controller/main.cdsl.c) |

The seven Pure G projects include generated VIs. The separate DLL controller is source-only. Use the [isolated virtual serial pair procedure](visa/GUIDE.en.md) for I/O. Keep `VIRTUAL_ONLY` unassigned.

## Test parallel stations with synthetic data

Open the EOL entry VI and set `folder` to the absolute path of the local `dual-eol` directory. Keep `src` set to `normal.mseq` and `dst` set to `0`. Run the VI and click **Run** on the panel. Swap the two 20-byte serial numbers and repeat. The left and right results should swap too. A success status alone cannot detect crossed station identities.

The [sequence generator](dual-eol/stage.py) creates synthetic inputs. The [Echo mock](dual-eol/Mocks/echo.lvasm) lets you inspect dynamic VI calls and reentrant execution without production equipment.

## Multichannel XY viewer over TCP

[![LabVIEW XY viewer showing a simulated TCP stream as one XY graph and three synchronized time traces](xy/live.gif)](xy/README.md)

The [XY viewer](xy/source/xy.lvqml) shows the same scan in four graphs. Follow one frame from the [Python TCP simulator](xy/source/simulator.py) through the [C receiver](xy/source/receiver.c) to the [CDSL display code](xy/source/application.cdsl.c). The animation uses eight captured front-panel frames.

## Try an AI-assisted LabVIEW change

> Add an “Export selection” button to SQDWave. Keep full-capture export unchanged. Use the same sample indices for ADC, demodulated and integrated signals.

Review the [LVQML layout](sqdwave/source/sqdwave.lvqml), [event handlers](sqdwave/source/application.cdsl.c) and [NPZ writer](sqdwave/source/npz_write.c) together. Export the full recording before and after zooming. The [NumPy comparison](sqdwave/README.md) should still pass. For the new button, check that all three arrays cover the selected interval.

[![LabVIEW front panel with ADC, demodulated and integrated waveforms sharing a time window](sqdwave/panel.jpg)](sqdwave/README.md)

## Opening and rebuilding projects

- Keep the relative directory structure and open one project at a time. Some examples share subVI names. Older LabVIEW versions may be unable to open newer VIs.
- Reading source and inspecting existing VIs requires no LabX account. Rebuilding requires a compatible LabX toolchain. Check account and usage requirements before cloud compilation.
- Edit the text project and regenerate the VI. Manual diagram edits do not propagate back to the source. Native DLL projects require matching DLL bitness and helper VIs.
- Use synthetic sequences, local simulators and isolated virtual ports only. Use fresh output paths because some exports overwrite existing files.
- [Verification notes in Chinese](CHECKS.md) distinguish local checks from historical acceptance results. [SHA-256 manifest](SHA256SUMS.txt) covers the distributed files.

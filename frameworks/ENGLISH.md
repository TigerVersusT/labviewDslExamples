# Eight LabVIEW project templates

[简体中文](README.md) · [Setup and compatibility](RC25.md)

Use LabX Skill 0.9.21 RC25 on Windows with LabVIEW 25.1f0 x64 and VI Scripting. All samples use synthetic data. Keep extracted tools together. Work in new folders. Each linked guide includes the source, a PowerShell build command and an edit to try. The scripts use the matching examples in the extracted Skill. To build this checkout's sources, replace each example source path in Copy-Item with the corresponding folder in this repository.

| Try this prompt | Source | Expected behavior |
|---|---|---|
| Build a test with a fault path and unconditional cleanup. | [State machine](state-machine/README.md) | Try 12 and −1. The traces are 124 and 1234. |
| Drain a queue before stopping. | [Producer and consumer](producer-consumer/README.md) | Eight samples total 36. The ninth item requests shutdown. |
| Route a timer event to a message loop. | [QMH](qmh/README.md) | Process two messages, report 21 and the deliberate error −2, then exit. |
| Insert a parameterized step before exiting. | [JKI style](jki-style/README.md) | Test:12 precedes Double, yielding 24. |
| Subscribe once, cancel, then read synchronously. | [CSM style](csm-style/README.md) | Receive 12 once. The final read returns 19. |
| Write, broadcast and read in a two-loop module. | [DQMH style](dqmh-style/README.md) | Get 37 on both paths. An extra read times out. |
| Call two instances of one installed module. | [DQMH Cloneable](dqmh-existing/README.md) | Observe two distinct IDs. Stop A and confirm B still responds. |
| Replace a faulty actor while five stations keep working. | [NI Actor Framework](af/README.md) | Station 3 reports 4103. Its replacement returns 34. The retired address reports 1556. |

The first six examples use CDSL and the Pure G compiler. Online compilation submits source and may incur charges. Confirm authorization before use. The style examples use basic LabVIEW primitives. They require no third-party framework. The final two use Assembly locally. Install the DQMH 7.1.2 project template for Twins or the NI Actor Framework and object-oriented programming examples for the actor samples. The repository contains no third-party module binaries.

Run the following from the extracted labx skill folder in PowerShell. Start one clean LabVIEW 25.1 x64 session. For local Assembly projects, choose a new output directory on every build.

~~~powershell
$lv = Join-Path $env:ProgramW6432 'National Instruments\LabVIEW 2025'
$out = Join-Path $env:TEMP ('AF-' + [guid]::NewGuid())
.\labx.cmd project-build .\examples\frameworks\af\Recover6.lvasm --labview-dir $lv --out $out
~~~

Reopen vi/Recover6.vi in a clean session. Run with default inputs and inspect each Reply, Expired, Transport and Stop field. For the alternate calculation, use af/offset/Recover6.lvasm in a new folder. The input 11 should yield 16 instead of 22. This release uses Assembly for the NI AF layer. No TestStand or hardware is required.

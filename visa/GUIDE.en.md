# Virtual VISA bench

Use isolated virtual endpoints only. Leave VIRTUAL_ONLY unassigned. Run commands in this folder. For rebuild instructions see [the guide](README.md).

## Frame

[st-frame](st-frame/main.cdsl.c) has no serial I/O. Press encode with power=60, seconds=10, count=1. Expect length=95 and 190 uppercase hex digits. Copy hexout to compare with the first vector. The 8-byte header 42 58 00 59 01 00 01 01 carries body length 89 (including the reserved byte), count at offset 6. Repeat the same 3-byte row count times (power 0–100 integer, seconds 0–999.9 in tenths rounded half up, high byte first). Fill remaining rows to 28 with 00 00 01, then 00 0D 0A. Use finite inputs. Try count=28, seconds=999.9, power=100 for 28 copies of 64 27 0F. Count=0 or 29, nonintegral count, or power=101 clears the output and returns length=0. Zero seconds is valid. Empty payload cannot be encoded. Stop the VI after comparison.

## Pair

To test the serial examples install NI-VISA with serial support matching LabVIEW bitness. Obtain an **isolated virtual null-modem pair** from a trusted virtual serial driver and verify both ends in Windows Device Manager. The peer does not create ports. Verify the client resource in NI MAX, close its test panel and any competing clients. Use the NI resource name for the client end (ASRL followed by its virtual number and ::INSTR). Use the opposite virtual COM name for Python. The following prompt requires explicit selection. Install pyserial into your chosen Python environment.

```powershell
python -m pip install pyserial
$peer = Read-Host "Virtual peer COM name (opposite end only)"
python -B .\peer.py --virtual-port $peer --confirm-isolated-pair --log trial.jsonl
```

Leave this terminal running. In the VI set **port** to the virtual client resource before pressing any button. 9600 baud, 8 data bits, no parity, one stop bit (VISA value 10), LF enabled, 300 ms timeout. Use Ctrl+C in the peer terminal after a test. It closes its port and appends end_ms. Start a fresh peer with a fresh log for each test. Keep logs outside projects. Remove only your test logs after review.

## Poll

[Compatible version](poll-compat/main.cdsl.c) uses String and a ready flag guarding every access to the closed handle. [Updated version](poll/main.cdsl.c) reads VisaResource.text and resets the reference to zero after close. The code keeps ownership from start to stop or shutdown. It ignores a second start while active. Timer 1 compensates for elapsed transaction time toward 500 ms with a minimum 1 ms delay. The target is not a real-time guarantee. Keep the peer command above unchanged for this test.

1. Press start. Expect active, replies growing to 10 and status=0. Each request is 3F 30 0A. Expect 4F 4B 30 0A. The peer drops request 11 and subsequent requests until a pause of at least 1500 ms. Expect negative VISA status and replies holding at 10. Record the code before restarting.
2. Press stop, wait for active=false and wait two seconds. Replies must stay at 10 and the peer must receive nothing. Each switch transition invokes its handler. Do not abort the VI.
3. Press start again. Wait for at least two more replies (total ≥12), press stop again, wait two seconds without changes, then Ctrl+C the peer. Stop the VI normally after releasing the session.
4. Run `python -B .\check_poll.py trial.jsonl`. Expect PASS. It checks two quiet periods ≥1500 ms and allows 350–850 ms within a run. These are test thresholds. On failure compare the raw peer log against active, status and replies. The log alone cannot prove the UI stopped.

## Single

The updated examples clear received on a new connection or query. If open, setup or write fails, no response was read. Always check status before using received or last.

[single-frame](single-frame/main.cdsl.c) opens, configures, sends once, reads and closes per **once** click. The peer defaults work for the first ten requests. For a fault, restart the peer with the Pair command, choose a new --log filename and append one option pair below. Use a fresh VI run for each row.

| Extra arguments | Peer output | Expected UI |
|---|---|---|
| --fault ok --at 1 | OK0 plus LF | received=4, status=0, replies=1 |
| --fault short --at 1 | O plus LF | received=2, status=-101, replies=0 when LF terminates successfully |
| --fault wrong --at 1 | NO0 plus LF | received=4, status=-102, replies=0 |
| --fault timeout --at 1 | no response | negative driver status, replies=0 |

The receive request equals the four-byte buffer capacity. Test driver status before using the returned length. A timeout can leave partial bytes. Reject a nonnegative read shorter than four before checking content. Never parse old buffer contents. The example maps validated nonnegative completions to zero. A short write gives -103 and skips the read. A failed open does not own a session. Failed configuration closes the newly opened handle with a separate error slot. Negative close status replaces the displayed transaction status. Check driver diagnostics and competing processes before retrying. A disabled LF terminator can turn a short frame into a timeout. Use the code returned by your own driver and its error lookup.

## Controller

[controller](controller/main.cdsl.c) uses **native-dll** on Windows. Its private adapter loads visa32.dll or visa64.dll from System32 and resolves the VISA ABI. For a separate Pure G implementation see [controller-g](controller-g/README.md). Pure G polling does not verify a four-channel Pure G implementation. Keep session operations serialized on the DLL event worker. The worker may wait for I/O before accepting the next action. No background thread shares a handle or UI state. The Pure G disconnect helper in poll is a generated subVI boundary. Do not pass opaque VISA references as numeric connector values between separately built VIs.

Use the Pair procedure with --fault ok. Before start, **sample** must give -105. Press **start**, then set **channel** to 0, 1, 2 and 3 in turn, pressing **sample** once per value. Each successful reply increments replies, last follows the channel digit, ending at last=3 and replies=4. Only virtual queries are sent. Channel 4 gives -104 without a write. With a fresh peer using --fault wrong --at 1 the first sample gives -102. Press **stop** before changing port. Active must clear. Start again to confirm the session can be reopened. Stop again and end both processes normally. Open failures include a missing driver (negative Windows error), missing export (-127) or a VISA error. Verify bitness and installation before retrying. Stop and shutdown release session, resource manager and driver.

## Resources

Optional Pure G build probes, for compiler comparison only. Keep VIRTUAL_ONLY unassigned. Inspect the generated front panel before execution.

```powershell
labx.cmd build .\resource-loop --backend pure-g
labx.cmd build .\resource-literal --backend pure-g
```

[resource-loop](resource-loop/main.cdsl.c) starts automatically on run and attempts open/close twice with 500 ms waits. Expect negative status with an invalid name. It uses .text like the polling timer and should generate a text field. It owns a loop-local handle. Do not share static UI state with a spawned loop. [resource-literal](resource-literal/main.cdsl.c) uses a literal invalid name instead. The unused VisaResource stays a native selector. Changing it cannot change the literal. Start should leave active false. Stop the VI normally after testing.


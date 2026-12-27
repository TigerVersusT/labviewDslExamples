"""Loopback LTC2500 FPGA simulator for the native LabVIEW acquisition VI."""

from __future__ import annotations

import argparse
import socket
import struct
from threading import Event, Thread
import time


SAMPLES_PER_PACKET = 366
SAMPLE_RATE = 1_000_000
DURATIONS = {b"T001": 1, b"T002": 2, b"T005": 5, b"T010": 10, b"T060": 60}


def sample_code(index: int) -> int:
    """Signed ADC ramp, including both signs and exactly representable codes."""
    return (index % 512 - 256) * 4_194_304


def datagram(sequence: int, endian: str) -> bytes:
    start = sequence * SAMPLES_PER_PACKET
    return struct.pack(f"{endian}II366i", 0xAABBCCDD, sequence,
                       *(sample_code(i) for i in range(start, start + SAMPLES_PER_PACKET)))


class FpgaSimulator:
    def __init__(self, port: int = 0, *, rate: int = SAMPLE_RATE,
                 swap: bool = False, duplicate: int | None = None,
                 omit: int | None = None, malformed: bool = False):
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind(("127.0.0.1", port))
        self.socket.settimeout(0.05)
        self.port = self.socket.getsockname()[1]
        self.rate = rate
        self.swap = swap
        self.duplicate = duplicate
        self.omit = omit
        self.malformed = malformed
        self.commands: list[tuple[bytes, float, tuple[str, int]]] = []
        self.transmitted = 0
        self.transmit_seconds = 0.0
        self.closed = Event()
        self.stop = Event()
        self.done = Event()
        self.error: Exception | None = None
        self._server = Thread(target=self._serve, daemon=True)
        self._stream: Thread | None = None

    def __enter__(self):
        self._server.start()
        return self

    def __exit__(self, *_):
        self.closed.set()
        self.stop.set()
        self._server.join()
        if self._stream is not None:
            self._stream.join()
        self.socket.close()

    def _serve(self):
        seconds = 0
        peer = None
        started = False
        while not self.closed.is_set():
            try:
                command, source = self.socket.recvfrom(64)
            except TimeoutError:
                continue
            except OSError as exc:
                self.error = exc
                return
            self.commands.append((command, time.monotonic(), source))
            if command == b"BBBB":
                self.stop.set()
                peer = source
                seconds = 0
                started = False
            elif source == peer and command in DURATIONS and not started:
                seconds = DURATIONS[command]
            elif source == peer and command == b"AAAA" and seconds and not started:
                if self._stream is not None:
                    self._stream.join()
                self.stop.clear()
                self.done.clear()
                self.transmitted = 0
                self.transmit_seconds = 0.0
                self._stream = Thread(target=self._transmit, args=(source, seconds), daemon=True)
                self._stream.start()
                started = True

    def _transmit(self, peer: tuple[str, int], seconds: int):
        count = (seconds * SAMPLE_RATE + SAMPLES_PER_PACKET - 1) // SAMPLES_PER_PACKET
        try:
            # Precompute a full ramp cycle outside the paced loop and reuse
            # its payloads with updated sequence numbers.
            period = 512
            payloads = [datagram(i, "<" if i % 2 else ">") for i in range(period)]
            start = time.perf_counter_ns()
            for index in range(count):
                seq = index
                if self.swap and index in (1, 2):
                    seq = 3 - index
                target = start + (index * SAMPLES_PER_PACKET * 1_000_000_000) // self.rate
                while time.perf_counter_ns() < target and not self.stop.is_set():
                    remaining = target - time.perf_counter_ns()
                    if remaining > 2_000_000:
                        self.stop.wait((remaining - 1_000_000) / 1e9)
                if self.stop.is_set():
                    break
                if seq == self.omit:
                    continue
                endian = "<" if seq % 2 else ">"
                payload = payloads[seq % period]
                if seq >= period:
                    payload = payload[:4] + struct.pack(endian + "I", seq) + payload[8:]
                self.socket.sendto(payload, peer)
                self.transmitted += 1
                if seq == self.duplicate:
                    self.socket.sendto(payload, peer)
                if seq == 3 and self.malformed:
                    self.socket.sendto(b"truncated", peer)
            self.transmit_seconds = (time.perf_counter_ns() - start) / 1e9
        except OSError as exc:
            self.error = exc
        finally:
            self.done.set()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=1235)
    parser.add_argument("--rate", type=int, default=SAMPLE_RATE, help="samples sent per second")
    args = parser.parse_args()
    if args.rate <= 0:
        parser.error("--rate must be positive")
    with FpgaSimulator(args.port, rate=args.rate) as simulator:
        print(f"Simulated LTC2500 listening on 127.0.0.1:{simulator.port}", flush=True)
        while not simulator.closed.wait(0.25):
            if simulator.error:
                raise simulator.error


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass

"""Check both local senders using loopback UDP only, without running a VI."""
import socket
import struct
from simulate_fpga import FpgaSimulator, SAMPLE_RATE, SAMPLES_PER_PACKET, sample_code


def check(omit):
    seen = set()
    samples = 0
    expected = set(range((SAMPLE_RATE + SAMPLES_PER_PACKET - 1) // SAMPLES_PER_PACKET))
    expected.discard(omit)
    with FpgaSimulator(omit=omit) as fpga, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
        client.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 * 1024 * 1024)
        client.connect(("127.0.0.1", fpga.port))
        client.settimeout(2)
        for command in (b"BBBB", b"T001", b"AAAA"):
            client.send(command)
        while True:
            try:
                packet = client.recv(2048)
            except TimeoutError:
                break
            order = ">" if packet[:4] == bytes.fromhex("AA BB CC DD") else "<"
            magic, seq, first = struct.unpack_from(order + "IIi", packet)
            if len(packet) != 1472 or magic != 0xAABBCCDD or seq in seen or seq not in expected:
                raise ValueError(f"Unexpected datagram {seq}")
            start = seq * SAMPLES_PER_PACKET
            if first != sample_code(start):
                raise ValueError(f"Incorrect first sample in {seq}")
            seen.add(seq)
            samples += min(SAMPLES_PER_PACKET, SAMPLE_RATE - start)
        if fpga.error or seen != expected or fpga.transmitted != len(expected):
            raise RuntimeError(f"Missing {len(expected - seen)} packets, sender error {fpga.error}")
    print(f"PASS omit={omit}, packets={len(seen)}, samples={samples}")


if __name__ == "__main__":
    check(None)
    check(2731)

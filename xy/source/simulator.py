"""Send simulated scan frames using the local little-endian LXY1 TCP protocol."""

import argparse
import socket
import struct
import time

import numpy as np


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--channels", type=int, choices=range(1, 9), default=3)
    args = parser.parse_args()
    points = 10_000
    interval_us = 80
    x = np.linspace(-1, 1, points, dtype="<f4")
    with socket.create_server(("127.0.0.1", 17620)) as listener:
        print("LXY1 listening on 127.0.0.1:17620", flush=True)
        while True:
            client, _ = listener.accept()
            with client:
                client.settimeout(3)
                try:
                    for seq in range(0x100000000):
                        payload = [x]
                        for channel in range(args.channels):
                            phase = seq * .21 + channel * 1.04
                            y = .67*np.sin((2.1+channel*.29)*np.pi*x+phase)
                            y += .19*np.sin(5.6*np.pi*x-phase*.36)
                            payload.append(y.astype("<f4"))
                        header = struct.pack("<4sIIII", b"LXY1", seq, args.channels, points, interval_us)
                        client.sendall(header + b"".join(values.tobytes() for values in payload))
                        time.sleep(.28)
                except (ConnectionError, TimeoutError):
                    pass


if __name__ == "__main__":
    main()

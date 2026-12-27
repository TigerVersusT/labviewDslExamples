"""Loopback sender for the one-second loss demonstration."""
from simulate_fpga import FpgaSimulator


if __name__ == "__main__":
    try:
        with FpgaSimulator(port=1235, omit=2731) as simulator:
            print("UDP 127.0.0.1:1235, skipping sequence 2731. Select 1 s in the VI.", flush=True)
            while not simulator.closed.wait(0.25):
                if simulator.error:
                    raise simulator.error
    except KeyboardInterrupt:
        pass

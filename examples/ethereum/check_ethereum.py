"""Run the simulator-only Ethereum app self-test using public fixtures."""
import argparse
import socket
from speculos.client import SpeculosClient

PUBLIC_VECTOR = "abandon " * 23 + "art"
OTHER_PHRASE = " ".join(["all"] * 12)
ETH_PATH = bytes.fromhex("05 8000002c 8000003c 80000000 00000000 00000000")


def check(elf, phrase, expected, malformed=False):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    args = ["--seed", phrase, "--api-port", str(port), "--apdu-port", "0"]
    with SpeculosClient(elf, args, api_url=f"http://127.0.0.1:{port}") as client:
        before = client.apdu_exchange(0xE0, 0x02, ETH_PATH)
        if len(before) != 107 or before[0] != 65 or before[66] != 40:
            raise RuntimeError("Unexpected Ethereum public key and address response")

        def probe(status, **kw):
            data, sw = client.apdu_exchange_with_status(0xE0, 0xFE, **kw)
            if data or sw != status:
                raise RuntimeError(f"Expected {status:04x} and empty body, got {sw:04x} with {len(data)} bytes")

        probe(expected)
        if malformed:
            probe(0x6B00, p1=1)
            probe(0x6B00, p2=1)
            probe(0x6A87, data=b"x")
            probe(expected)
        after = client.apdu_exchange(0xE0, 0x02, ETH_PATH)
        if before != after:
            raise RuntimeError("Ethereum address changed after the test")
        print(f"PASS {elf} status {expected:04x}, no data, stable legacy address")
        return before


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preview")
    parser.add_argument("--stock", help="Unmodified app built for the same device")
    parser.add_argument("--denied", help="Self-test enabled with a different SLIP21 prefix")
    options = parser.parse_args()
    normal = check(options.preview, PUBLIC_VECTOR, 0x9000, malformed=True)
    if check(options.preview, OTHER_PHRASE, 0x6A80) == normal:
        raise RuntimeError("Different phrases returned the same address")
    if options.stock and check(options.stock, PUBLIC_VECTOR, 0x6D00) != normal:
        raise RuntimeError("Legacy address differs from the original Ethereum app")
    if options.denied and check(options.denied, PUBLIC_VECTOR, 0x6982) != normal:
        raise RuntimeError("Legacy address changed with the SLIP21 permission")

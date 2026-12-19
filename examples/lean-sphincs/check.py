"""Run leanSPHINCS public-key tests with public 24-word fixtures in Speculos."""
import argparse
import hashlib
import json
from pathlib import Path
import socket
import struct
import time

from speculos.client import SpeculosClient

ABANDON = "abandon " * 23 + "art"
GLORY = ("glory promote mansion idle axis finger extra february uncover one trip resource "
         "lawn turtle enact monster seven myth punch hobby comfort wild raise skin")
TREZOR = "hex:" + hashlib.pbkdf2_hmac("sha512", ABANDON.encode(), b"mnemonicTREZOR", 2048).hex()
ETH_PATH = bytes.fromhex("05 8000002c 8000003c 80000000 00000000 00000000")


def check_invalid(client):
    for p1, p2, payload, expected in [
        (2, 0, bytes(8), 0x6B00), (0, 1, bytes(8), 0x6B00),
        (0, 0, b"", 0x6A87), (1, 0, bytes(9), 0x6A87),
        (0, 0, bytes.fromhex("8000000000000000"), 0x6A80),
        (1, 0, bytes.fromhex("0000000080000000"), 0x6A80),
    ]:
        data, sw = client.apdu_exchange_with_status(0xE0, 0xFD, payload, p1=p1, p2=p2)
        if data or sw != expected:
            raise RuntimeError(f"Expected empty response and {expected:04x}, got {len(data)} bytes and {sw:04x}")


def check_app(elf, phrase, vectors):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    args = ["--seed", phrase, "--api-port", str(port), "--apdu-port", "0"]
    with SpeculosClient(elf, args, api_url=f"http://127.0.0.1:{port}") as client:
        before = client.apdu_exchange(0xE0, 0x02, ETH_PATH)
        if len(before) != 107:
            raise RuntimeError("Unexpected Ethereum address response")
        check_invalid(client)
        for v in vectors:
            p1 = 1 if v["case"] == "preview" else 0
            payload = struct.pack(">II", v["account"], v["index"])
            name = f'{v["case"]} account {v["account"]} index {v["index"]}'
            start = time.monotonic()
            key = client.apdu_exchange(0xE0, 0xFD, payload, p1=p1)
            if len(key) != 40 or key.hex() != v["public"]:
                raise RuntimeError(f"{name} public key mismatch ({len(key)} bytes)")
            print(f"PASS {name} ({time.monotonic() - start:.2f}s) {key.hex()}", flush=True)
        if client.apdu_exchange(0xE0, 0x02, ETH_PATH) != before:
            raise RuntimeError("Legacy Ethereum key or address changed")
        print("PASS malformed commands and stable Ethereum address", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf")
    parser.add_argument("--full", action="store_true", help="Also test other phrases and indices")
    args = parser.parse_args()
    vectors = json.loads(Path(__file__).with_name("vectors.json").read_text())
    if not args.full:
        vectors = [v for v in vectors if v["account"] == v["index"] == 0]
    for label, phrase in [("default", ABANDON), ("trezor", TREZOR), ("glory", GLORY)]:
        names = ("wallet", "preview") if label == "default" else (label,)
        group = [v for v in vectors if v["case"] in names]
        if group and (args.full or label == "default"):
            check_app(args.elf, phrase, group)


if __name__ == "__main__":
    main()

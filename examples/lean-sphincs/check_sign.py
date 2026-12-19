"""Approve a simulated test transfer and verify the ARM signature in an offline EVM."""
import argparse
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time

from elftools.elf.elffile import ELFFile
from eth_abi import encode
from eth_tester import EthereumTester, PyEVMBackend
from eth_utils import keccak
import rlp
from speculos.client import SpeculosClient

from check import ABANDON, ETH_PATH
from reference import REVISION, preview_seed

LIMIT = 130687
SIZE = 6772
CODEHASH = "7f4f01064748f915da5d2761162d0899c90e50e4071630be24cde7e2200375ba"
TO = bytes(range(20))


def require(ok, description):
    if not ok:
        raise RuntimeError(description)


def message(to, nonce, amount):
    unsigned = [11155111, nonce, 10**9, 10**9, 21000, to, amount, b"", []]
    return b"LSPH-TX1" + keccak(b"\x02" + rlp.encode(unsigned))


def verify_evm(checkout, pk, msg, sig, changed):
    chain = EthereumTester(backend=PyEVMBackend())
    sender = chain.get_accounts()[0]
    code = (checkout / "evm/bytecode/leansphincs_initcode.hex").read_text().strip()
    deployment = chain.send_transaction({"from": sender, "gas": 5000000, "data": "0x" + code})
    address = chain.get_transaction_receipt(deployment)["contract_address"]
    runtime = bytes.fromhex(chain.get_code(address)[2:])
    require(keccak(runtime).hex() == CODEHASH, "Unexpected EVM verifier")
    selector = keccak(text="verify(bytes,bytes,bytes)")[:4]
    damaged = sig[:-1] + bytes([sig[-1] ^ 1])
    for m, s, valid in [(msg, sig, True), (changed, sig, False), (msg, damaged, False)]:
        data = selector + encode(["bytes"] * 3, [pk, m, s])
        result = chain.call({"from": sender, "to": address, "gas": 1000000, "data": "0x" + data.hex()})
        require(bytes.fromhex(result[2:]) == int(valid).to_bytes(32, "big"), "EVM verification mismatch")
    print("PASS EVM accepted the signature and rejected changes to the recipient and signature")


def verify(checkout, mode, account, index, nonce, amount, key, sig):
    sys.path.insert(0, str(checkout / "wallet"))
    import key_derivation as wallet
    wallet.reference(pure=False)
    import sphincs

    master = wallet.bip39_seed(ABANDON)
    seed = (preview_seed if mode else wallet.seed)(master, account, index)
    pk, sk = sphincs.keygen(seed, sphincs.STANDARD)
    msg = message(TO, nonce, amount)
    require(pk == key, "Public key mismatch")
    require(sphincs.sign(sk, msg) == sig, "Reference signature mismatch")
    require(sphincs.verify(pk, msg, sig), "Upstream Python verifier rejected the signature")
    print("PASS exact match to upstream public key and all 6,772 signature bytes")
    verify_evm(checkout, pk, msg, sig, message(TO[::-1], nonce, amount))


def simulator(elf, reload=False):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    args = ["--seed", ABANDON, "--api-port", str(port), "--apdu-port", "0", "--save-nvram"]
    if reload:
        args.append("--load-nvram")
    return SpeculosClient(str(elf), args, api_url=f"http://127.0.0.1:{port}")


def symbols(elf):
    with elf.open("rb") as f:
        return {s.name: s["st_value"] for s in ELFFile(f).get_section_by_name(".symtab").iter_symbols()}


def stack_peak(client, layout, operation):
    peak = int.from_bytes(client.apdu_exchange(0xB0, 0x57, p1=1, p2=1), "big")
    available = layout["_estack"] - layout["_stack"]
    reserved = layout["_stack"] - layout["_ram"]
    require(0 < peak < available, "Stack watermark outside the app stack")
    print(f"{operation} used {peak}/{available} stack bytes, "
          f"{reserved + peak} bytes including static RAM and the entire app arena")


def expect_error(client, ins, data=b"", p1=0, p2=0, expected=0x6985):
    response, status = client.apdu_exchange_with_status(0xE0, ins, data, p1=p1, p2=p2)
    require(not response and status == expected, f"Unexpected response to {ins:02x}, status {status:04x}")


def counter(client, mode, path, count):
    result = client.apdu_exchange(0xE0, 0xFA, path, p1=mode)
    require(result == struct.pack(">II", count, LIMIT), f"Expected count {count}, got {result.hex()}")


def invalid(client, mode, data):
    expect_error(client, 0xFB)
    expect_error(client, 0xFB, b"x", expected=0x6A87)
    expect_error(client, 0xFA, data, expected=0x6A87)
    expect_error(client, 0xFC, data[:-1], mode, expected=0x6A87)
    expect_error(client, 0xFC, data, 2, expected=0x6B00)
    expect_error(client, 0xFC, data, mode, 1, 0x6B00)
    for malformed in [b"\x80" + data[1:], data[:4] + b"\x80" + data[5:],
                      data[:12] + bytes(20) + data[32:], data[:32] + bytes(8)]:
        expect_error(client, 0xFC, malformed, mode, expected=0x6A80)
    counter(client, mode, data[:8], 0)


def review(client, stax, mode, data, approve):
    account, index, nonce, to, amount = struct.unpack(">III20sQ", data)
    expected = ["ReviewleanSPHINCStransfer", "NetworkSepoliatest",
                "Derivation" + ("SLIP-28preview" if mode else "Wallet"),
                f"Account{account}", f"Keyindex{index}", "To0x" + to.hex().upper(),
                f"Amount(wei){amount}", "Maxfee(wei)21000000000000", f"Nonce{nonce}"]
    with client.apdu_exchange_nowait(0xE0, 0xFC, data, p1=mode) as result:
        seen = ""
        for _ in range(24):
            time.sleep(0.3)
            events = client.get_current_screen_content()["events"]
            screen = "".join("".join(e["text"].split()) for e in events)
            if not seen and expected[0] not in screen:
                continue
            seen += screen
            if stax:
                if not approve:
                    if "Yes,reject" in screen:
                        client.finger_touch(200, 540, delay=0.1)
                        break
                    client.finger_touch(76, 620, delay=0.1)
                elif "Holdtosign" in screen:
                    require(all(field in seen for field in expected), f"Incomplete review {seen}")
                    client.finger_touch(345, 510, delay=2)
                    break
                else:
                    client.finger_touch(330, 330, 60, 330, delay=0.25)
            elif ("Signtransfer" if approve else "Rejectoperation") in screen:
                require(all(field in seen for field in expected), f"Incomplete review {seen}")
                client.press_and_release("both")
                break
            else:
                client.press_and_release("right")
        else:
            raise RuntimeError(f"Unable to navigate review {seen}")
        first, sw = result.receive_with_status()
    if approve:
        require(sw == 0x9000 and len(first) == 220, f"Signing failed {sw:04x}")
    else:
        require(sw == 0x6985 and not first, "Expected rejection without signature")
    return first


def full_table(elf, storage, pos):
    # Fill all slots in the isolated simulator image and check both ends of the table.
    snapshot = bytearray(storage.read_bytes())
    for i in range(16):
        struct.pack_into("<IIII", snapshot, pos + i * 16, 0, 0, i, 1 + i)
    storage.write_bytes(snapshot)
    with simulator(elf, reload=True) as client:
        for i in [0, 15]:
            counter(client, 0, struct.pack(">II", 0, i), i + 1)
        new_path = struct.pack(">III20sQ", 0, 16, 0, TO, 1)
        expect_error(client, 0xFC, new_path)
        counter(client, 0, bytes(8), 1)
        print("PASS a full counter table refuses new paths without eviction")


def run(elf, checkout, mode, interrupt):
    layout = symbols(elf)
    stax = elf.stem == "stax"
    # Exercise short and multi-byte RLP integer encodings and both key paths.
    account, index, nonce, amount = (10, 7, 128, 1) if mode else (0, 0, 7, 10**18)
    data = struct.pack(">III20sQ", account, index, nonce, TO, amount)
    path = data[:8]
    with simulator(elf) as client:
        before = client.apdu_exchange(0xE0, 0x02, ETH_PATH)
        invalid(client, mode, data)
        client.apdu_exchange(0xB0, 0x57, p2=1)
        key = client.apdu_exchange(0xE0, 0xFD, path, p1=mode)
        stack_peak(client, layout, "Public key")
        review(client, stax, mode, data, False)
        expect_error(client, 0xFB)
        counter(client, mode, path, 1)
        counter(client, 1 - mode, path, 0)
        print("PASS malformed requests, rejection, isolated counters")
    with simulator(elf, reload=True) as client:
        counter(client, mode, path, 1)
        client.apdu_exchange(0xB0, 0x57, p2=1)
        start = time.monotonic()
        sig = review(client, stax, mode, data, True)
        while len(sig) < SIZE:
            chunk = client.apdu_exchange(0xE0, 0xFB, p1=len(sig) >> 8, p2=len(sig) & 255)
            require(len(chunk) == min(220, SIZE - len(sig)), "Unexpected chunk length")
            sig += chunk
        print(f"PASS review, signing and readout in {time.monotonic() - start:.1f}s")
        stack_peak(client, layout, "Signing")
        expect_error(client, 0xFB)
        counter(client, mode, path, 2)
        require(client.apdu_exchange(0xE0, 0x02, ETH_PATH) == before, "Ethereum address changed")
        if interrupt:
            first = review(client, stax, mode, data, True)
            require(sig.startswith(first), "Repeated signature mismatch")
            expect_error(client, 0xFB, p2=221)
            expect_error(client, 0xFB, p2=220)
            counter(client, mode, path, 3)
            print("PASS an incorrect chunk offset discarded the remaining signature")
    # Only edit our temporary simulator fixture. Put the first slot one request from exhaustion.
    storage = Path("main_nvram.bin")
    snapshot = bytearray(storage.read_bytes())
    pos = layout["N_lean_counts"] - layout["_nvram_data"]
    require(struct.unpack_from("<IIII", snapshot, pos) == (mode, account, index, 3 if interrupt else 2),
            "Unexpected NVRAM layout")
    struct.pack_into("<I", snapshot, pos + 12, LIMIT - 1)
    storage.write_bytes(snapshot)
    with simulator(elf, reload=True) as client:
        counter(client, mode, path, LIMIT - 1)
        review(client, stax, mode, data, False)
        counter(client, mode, path, LIMIT)
        expect_error(client, 0xFC, data, mode)
        counter(client, 1 - mode, path, 0)
        print("PASS persisted counter and last-request boundary")
    full_table(elf, storage, pos)
    verify(checkout, mode, account, index, nonce, amount, key, sig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("checkout", type=Path, help="Pinned ethereum/lean-sphincs checkout")
    parser.add_argument("--preview", action="store_true", help="Use the local SLIP-28 labels")
    parser.add_argument("--interrupt", action="store_true", help="Repeat signing and interrupt readout")
    args = parser.parse_args()
    elf, checkout = args.elf.resolve(), args.checkout.resolve()
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=checkout, text=True)
    require(rev.strip() == REVISION, f"Use ethereum/lean-sphincs at {REVISION}")
    previous = Path.cwd()
    with tempfile.TemporaryDirectory() as work:
        try:
            os.chdir(work)
            run(elf, checkout, int(args.preview), args.interrupt)
        finally:
            os.chdir(previous)


if __name__ == "__main__":
    main()

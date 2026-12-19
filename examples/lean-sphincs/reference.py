"""Recompute the public test keys using ethereum/lean-sphincs and native hash functions."""
import hashlib
import hmac
import json
from pathlib import Path
import subprocess
import sys

REVISION = "8cc0d76056d9a102bb08fd245d96bb08e77b3e0a"


def preview_seed(master, account, index):
    labels = ["SLIP-0028", "60", str(account), "example.org/lean-160-v1",
              "example.org/lean-sphincs-160-v1", str(index), "seed"]
    node = hmac.digest(b"Symmetric key seed", master, "sha512")
    for label in labels:
        node = hmac.digest(node[:32], b"\0" + label.encode("ascii"), "sha512")
    return node[32:]


def cases(wallet):
    master = wallet.bip39_seed(wallet.ABANDON)
    yield "wallet", 0, 0, wallet.seed(master)
    yield "preview", 0, 0, preview_seed(master, 0, 0)
    yield "wallet", 0, 1, wallet.seed(master, 0, 1)
    yield "wallet", 1, 0, wallet.seed(master, 1, 0)
    yield "trezor", 0, 0, wallet.seed(wallet.bip39_seed(wallet.ABANDON, "TREZOR"))
    yield "glory", 0, 0, wallet.seed(wallet.bip39_seed(wallet.GLORY))
    yield "preview", 10, 2147483647, preview_seed(master, 10, 2147483647)


def main():
    checkout = Path(sys.argv[1]).resolve()
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=checkout, text=True)
    if rev.strip() != REVISION:
        raise SystemExit(f"Use ethereum/lean-sphincs at {REVISION}")
    sys.path.insert(0, str(checkout / "wallet"))
    import key_derivation as wallet

    wallet.self_checks()
    keygen, profile, _ = wallet.reference(pure=False)
    if profile != 10:
        raise RuntimeError("Unexpected STANDARD profile")
    keys = []
    for case, account, index, seed in cases(wallet):
        public = keygen(seed)
        if len(public) != 40:
            raise RuntimeError("Unexpected public key length")
        keys.append(dict(case=case, account=account, index=index, public=public.hex()))
        print(f"Generated {case} {account}/{index}", file=sys.stderr, flush=True)
    print(json.dumps(keys, indent=2))


if __name__ == "__main__":
    main()

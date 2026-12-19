# leanSPHINCS keys and test transfers in the simulated Ethereum app

This experiment builds [Ledger Ethereum 1.24.0](https://github.com/LedgerHQ/app-ethereum/tree/692cf0f760171281234b75ae353ad1aa9e03cded) with [SDK 27.5.3](https://github.com/LedgerHQ/ledger-secure-sdk/tree/6748542c2e1e611f8cf49d5305a945209dc50b3f) for Speculos28 Preview 2. A test-only APDU derives a 32-byte seed inside the ARM app and computes the 40-byte public key for [leanSPHINCS:160-v1](https://github.com/ethereum/lean-sphincs/blob/8cc0d76056d9a102bb08fd245d96bb08e77b3e0a/formal/Scheme/Spec.lean#L227-L238), STANDARD profile 10. The APDU returns only the 20-byte public seed followed by the 20-byte Merkle root.

**Simulator only.** Use public test fixtures in an isolated environment. Speculos can listen on all network interfaces. Public-key requests need no approval. Signing requires an on-screen review. Never load the patched app onto a device or use a real recovery phrase. The upstream wallet requires 24 words. The app receives derived bytes from the OS and cannot enforce the word count. The tests use public 24-word phrases.

## Run

From the repository root, activate an environment with the Preview 2 wheel and `qemu-arm-static` on PATH. If the example ELF is already built, run the two account-zero checks.

```sh
. .venv/bin/activate
python examples/lean-sphincs/check.py dist/lean-sphincs/nanox.elf
```

Add `--full` for all seven public-key cases, including a passphrase, another phrase, another account, the next key and the maximum accepted index. Each invocation also checks invalid commands and stability of the legacy Ethereum address. The full check can take several minutes.

To build from source on Ubuntu 24.04, follow the [Preview 2 setup](../../README.md#try-it-on-ubuntu-2404) and return to the root of this checkout with that environment active. Preview 2 supplies the simulator. The new app lives in this checkout.

```sh
sudo apt-get install -y --no-install-recommends git make clang-18 lld-18 llvm-18 gcc-arm-none-eabi libnewlib-dev
export PATH="/usr/lib/llvm-18/bin:$PATH"
TARGET=nanox ./examples/lean-sphincs/run.sh --full
```

The script uses a temporary checkout with the pinned SDK, app and plugin, builds only the ELF, writes it to `dist/lean-sphincs/` and runs the checks. The other targets are `nanos2` (Nano S+) and `stax`. This is a separate build from the [ERC-8499 self-test](../ethereum/README.md).

## Public key

Send `E0 FD P1 00 08` followed by account and key index as two big-endian unsigned 32-bit integers. Both must be less than 2³¹. The app fixes the remaining path components. For the upstream wallet at account 0, index 0 the full request is `E0 FD 00 00 08 00 00 00 00 00 00 00 00`.

| P1 | Derivation | Path |
| --- | --- | --- |
| 00 | [Upstream wallet](https://github.com/ethereum/lean-sphincs/blob/8cc0d76056d9a102bb08fd245d96bb08e77b3e0a/wallet/key-derivation.md) | `m/44'/1272979177'/account'/0'/index'` |
| 01 | Local SLIP-0028 experiment | `["SLIP-0028", "60", account, "example.org/lean-160-v1", "example.org/lean-sphincs-160-v1", index, "seed"]` |

P1 00 uses the Ledger SDK's hardened SLIP-0010 byte-string derivation with master key string `leanSPHINCS seed`. No Ed25519 public key is computed. The simulator build adds the Ed25519 permission and path prefix `44'/1272979177'`. Hardware support for the custom master key string remains unconfirmed.

P1 01 uses the fork's mode `0x80` with the SLIP-21 permission and prefix `SLIP-0028`. The two example.org labels are local test values only. Each slash is part of a single label. Account and key index use decimal ASCII. This path produces different keys from P1 00 and has no registered account type or address calculation.

A successful command returns 40 bytes and status `9000`. Invalid parameters, length and out-of-range values return `6B00`, `6A87` and `6A80` respectively. Derivation or key-generation errors return an empty response with an error status.

## Sign a test transfer

The original Ethereum commands and public-key APDU keep their wire formats. The optional [approval flow](lean_review.c) uses three new commands. All numbers on the wire are big-endian. The same P1 modes and path bounds apply as for the public key.

| Command | Data | Response on success |
| --- | --- | --- |
| `E0 FA P1 00 08` | Account and index | Request count and limit, each 4 bytes |
| `E0 FC P1 00 28` | Account (4), index (4), nonce (4), recipient (20), amount in wei (8) | First 220 signature bytes after approval |
| `E0 FB hi lo 00` | None, P1 and P2 encode the next byte offset | Up to 220 more bytes |

The total signature is 6,772 bytes. Read offsets 220, 440 and so on through 6,600. The last response contains 172 bytes. Each successful response ends with status `9000`. Finishing, an incorrect offset or another Ethereum command discards unread bytes. Rejection, missing chunks and exhausted counters return `6985` without signature data.

The app rejects a zero recipient or zero amount. It displays the network, derivation, account, key index, recipient, amount, maximum fee and nonce. It constructs a fixed-format Sepolia transfer internally. Both fee caps are 1 gwei, the gas limit is 21,000 and the maximum fee is 21,000,000,000,000 wei. The following 40-byte message format is local to this example.

```python
fields = [11155111, nonce, 10**9, 10**9, 21000, recipient, amount, b"", []]
message = b"LSPH-TX1" + keccak(b"\x02" + rlp.encode(fields))
```

This proves a signature over the test message. Ethereum's normal transaction envelope still requires its usual signature. No smart account, on-chain replay protection, ERC-8499 integration or transaction broadcast is included.

### Request budget

The [STANDARD signing limit](https://github.com/ethereum/lean-sphincs/tree/8cc0d76056d9a102bb08fd245d96bb08e77b3e0a) is 130,687 requests per key. A valid request consumes one slot in that budget before review, including repeated, rejected and failed attempts. Malformed commands, key generation and reads are free. The app stores 16 counters by mode, account and index in app NVRAM. A full table refuses new paths. Changing the simulator seed while reusing storage retains the same counters.

By default, restarting Speculos loses this state. Use `--save-nvram` on first launch and both `--load-nvram --save-nvram` on later launches in the same private working directory. Deleting, replacing or rolling back the file, using another instance or reinstalling the app can reset the effective budget. An untrusted client can consume the budget by requesting reviews. This mechanism only tests local accounting.

## Memory and timing

The opt-in build enables the SDK’s stack measurement command. The test paints unused stack before key generation and again before approval, then reads the high-water mark with `B0 57 01 01 00`. The table shows observed bytes for these fixtures. The RAM estimate includes everything up to the ELF’s `_stack` symbol, including the full 16 KiB arena, plus observed signing stack usage.

| Simulated model | Key generation stack | Review and signing stack | Available stack | RAM estimate while signing |
| --- | ---: | ---: | ---: | ---: |
| Nano X | 2,745 | 2,873 | 6,228 | 25,317 |
| Nano S+ | 2,717 | 2,865 | 18,532 | 25,293 |
| Stax | 2,717 | 3,049 | 13,164 | 26,749 |

In a local run, automated approval through final readout took 25–30 seconds. Simulated timings depend on the host. Stack measurements cover these executions only and exclude OS stack usage. Hardware performance and worst-case memory remain unverified.

## Verification and limits

The [ARM implementation](lean_keygen.c) uses SDK SHAKE256 and Keccak-256. It generates 1,024 WOTS+C leaves, each with 40 chains of 15 hashes. An incremental Merkle calculation keeps one pending node per height and extends the retained tree with ten surrogate nodes. It clears the derived seed and workspace at the end. Signing caches 32 subtree roots for the duration of one request and streams FORS secrets using the pinned SDK’s little-endian SHAKE state. The secret workspace and output use the existing 16 KiB app arena. The automated profile and recovery are outside this experiment. The 40-byte format differs from older leanSPHINCS variants.

With the same virtual environment active, fetch the pinned reference and install the test dependencies. The EVM test deploys the [upstream verifier](https://github.com/ethereum/lean-sphincs/tree/8cc0d76056d9a102bb08fd245d96bb08e77b3e0a/evm) into a temporary local PyEVM chain and checks its runtime hash.

```sh
python -m pip install pycryptodome 'eth-tester[py-evm]==0.14.0b1' rlp
work=$(mktemp -d)
git init -q "$work"
git -C "$work" fetch --depth=1 https://github.com/ethereum/lean-sphincs.git 8cc0d76056d9a102bb08fd245d96bb08e77b3e0a
git -C "$work" checkout --detach FETCH_HEAD
python examples/lean-sphincs/check_sign.py dist/lean-sphincs/nanox.elf "$work" --interrupt
python examples/lean-sphincs/check_sign.py dist/lean-sphincs/nanox.elf "$work" --preview
```

The test drives the approval UI with a public phrase, checks every displayed field, reassembles the signature, compares every byte with the upstream signer and checks both Python and EVM verification. The EVM must reject a changed recipient and a damaged signature. The test also rejects a request, restarts the simulator and uses an isolated NVRAM fixture to exercise the last allowed request and a full counter table. Add `--interrupt` for a repeated request with a wrong read offset. Use the generated filenames `nanos2.elf` and `stax.elf` for other models.

To reproduce [vectors.json](vectors.json) independently with the same checkout, run the following commands. Only public keys are saved.

```sh
python "$work/wallet/key_derivation.py" --check
python examples/lean-sphincs/reference.py "$work" > "$work/keys.json"
diff -u examples/lean-sphincs/vectors.json "$work/keys.json"
```

The reference implementation is distributed under [MIT terms](LICENSE.lean-sphincs). This experiment is unaudited.

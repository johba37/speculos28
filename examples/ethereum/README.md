# Test SLIP-0028 in the Ledger Ethereum app

This simulator-only patch adds one command to [Ledger Ethereum 1.24.0](https://github.com/LedgerHQ/app-ethereum/tree/692cf0f760171281234b75ae353ad1aa9e03cded). It compares the ML-DSA-65 seed and application secret for account 0 against the first [ERC-8499 fixture](https://github.com/ethereum/ERCs/blob/899c3000c277870836e9985f36102da250c09cb4/assets/erc-8499/vectors.json). It accepts no paths or comparison values and returns only a status word. The app wipes the derived bytes after each comparison.

Use public test mnemonics only. Never install this build on hardware. Run Speculos in an isolated environment because it can listen on all network interfaces.

## Run both models on Ubuntu 24.04

Start in the extracted [Preview 2 kit](https://github.com/johba37/speculos28/releases/tag/slip28-preview2) with the virtual environment from the [quick start](../../README.md) activated. The script fetches the pinned app and [SDK v27.5.3](https://github.com/LedgerHQ/ledger-secure-sdk/tree/6748542c2e1e611f8cf49d5305a945209dc50b3f) in a temporary directory, builds the stock, restricted and preview variants, runs all checks and removes the temporary checkout.

```sh
sudo apt-get update
sudo apt-get install -y --no-install-recommends git make clang-18 lld-18 llvm-18 \
    gcc-arm-none-eabi libnewlib-dev qemu-user-static
export PATH="/usr/lib/llvm-18/bin:$PATH"
python -m pip install ./dist/speculos-*.whl -r examples/ethereum/requirements.txt
./examples/ethereum/run.sh
```

The [GitHub Actions workflow](../../.github/workflows/ethereum.yml) also builds Speculos from source and runs the same script on pushes to main and pull requests. A failure exits with a nonzero status.

## Check an existing app build

In a fresh checkout of the pinned app with its `ethereum-plugin-sdk` submodule initialized, apply [app-ethereum.patch](app-ethereum.patch) and copy the [Preview 2 header](../../slip28-preview/slip28_preview.h) into `src/`. Build with `SPECULOS_SLIP28_PREVIEW=1` and API 27. Use `TARGET=stax` or `TARGET=nanos2`. Clean between builds to pick up permission changes. Run the following from the kit root, substituting your ELF paths. The two control builds are optional. For the restricted build, override `PATH_SLIP21_APP_LOAD_PARAMS=SLIP-0027`.

```sh
python examples/ethereum/check_ethereum.py path/to/preview.elf \
    --stock path/to/stock.elf --denied path/to/denied.elf
```

| Test for command `E0 FE 00 00 00` | Expected status |
| --- | --- |
| Both fixture values match | `9000` |
| Different public mnemonic | `6A80` |
| Nonzero P1 or P2 | `6B00` |
| Unexpected payload | `6A87` |
| Stock app | `6D00` |
| App with SLIP-0027 permission only for SLIP21 | `6982` |

The runner checks for empty responses, retries after malformed commands and compares the Ethereum public key and address at `44'/60'/0'/0/0` before and after each sequence and across builds.

The automated run also executes [eight existing Ethereum test cases per device](regress.sh) covering configuration, address checks, EIP-1559 signing, personal message signing and rejection. This is a subset of the upstream suite.

## Next check

Generate an ML-DSA-65 public key inside the app from the matching seed. Compare the SHA-256 digest of its 1,952 raw bytes with the [first public-key vector](https://github.com/ethereum/ERCs/blob/899c3000c277870836e9985f36102da250c09cb4/assets/erc-8499/public-keys.json) and measure peak memory. This patch only verifies derivation. Post-quantum key generation, signing and hardware support remain untested.
